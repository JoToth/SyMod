#include "service.hpp"
#include <symod/plugin_manager.hpp>
#include <array>
#include <atomic>
#include <chrono>
#include <dlfcn.h>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace std::chrono_literals;
constexpr auto id = "symod.example.live-service";
struct LibraryRef {
    void* handle;
    ~LibraryRef() { if (handle) dlclose(handle); }
};
struct Observation {
    std::atomic<unsigned> v1{0}, v2{0};
    std::atomic<std::uint64_t> count{0};
    std::atomic<bool> failed{false};
};
void wait_for_calls(const Observation& o, unsigned version, unsigned target) {
    auto deadline = std::chrono::steady_clock::now() + 10s;
    while ((version == 1 ? o.v1.load() : o.v2.load()) < target) {
        if (o.failed.load()) throw std::runtime_error{"service worker failed"};
        if (std::chrono::steady_clock::now() > deadline) throw std::runtime_error{"service worker timed out"};
        std::this_thread::sleep_for(1ms);
    }
    if (o.failed.load()) throw std::runtime_error{"service worker failed"};
}
}
int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "usage: symod_live_update_demo <v1.so> <v2.so> <failing-v3.so>\n";
        return 2;
    }
    try {
        symod::PluginManager manager;
        manager.load(argv[1]);
        manager.start(id);
        Observation observed;
        std::jthread worker([&](std::stop_token stop) {
            try {
                std::uint64_t previous = 0;
                while (!stop.stop_requested()) {
                    auto lease = manager.try_acquire_plugin(id);
                    if (lease) {
                        auto version = (*lease)->metadata().release_version.major;
                        LibraryRef library{dlopen((*lease)->artifact_path().c_str(), RTLD_NOW | RTLD_NOLOAD)};
                        if (!library.handle) throw std::runtime_error{"cannot access loaded service"};
                        auto process = reinterpret_cast<DemoProcess>(dlsym(library.handle, "symod_demo_process"));
                        if (!process) throw std::runtime_error{"service symbol missing"};
                        const auto result = process(7);
                        if ((version != 1 && version != 2) ||
                            result.output != (version == 1 ? 14 : 21) || result.processed <= previous)
                            throw std::runtime_error{"invalid service result or state regression"};
                        previous = result.processed;
                        observed.count.store(previous);
                        if (version == 1) ++observed.v1; else ++observed.v2;
                    }
                    std::this_thread::sleep_for(1ms);
                }
            } catch (...) { observed.failed.store(true); }
        });
        wait_for_calls(observed, 1, 10);
        std::cout << "v1 serving requests output=14 state=" << observed.count.load() << std::endl;
        const std::array releases{symod::PluginVersion{1,0,0}, symod::PluginVersion{2,0,0},
                                  symod::PluginVersion{3,0,0}};
        manager.reload_stateful(id, argv[2], releases, {});
        auto v2_before = observed.v2.load();
        wait_for_calls(observed, 2, v2_before + 10);
        std::cout << "v2 committed state preserved output=21 state=" << observed.count.load() << std::endl;
        bool rolled_back = false;
        try { manager.reload_stateful(id, argv[3], releases, {}); }
        catch (const symod::PluginLifecycleError&) { rolled_back = true; }
        if (!rolled_back) throw std::runtime_error{"expected v3 start failure"};
        auto v2_after = observed.v2.load();
        wait_for_calls(observed, 2, v2_after + 10);
        {
            auto lease = manager.try_acquire_plugin(id);
            if (!lease || (*lease)->metadata().release_version.major != 2)
                throw std::runtime_error{"rollback did not restore v2"};
        }
        std::cout << "v3 start failed; rollback to v2 verified state=" << observed.count.load() << std::endl;
        worker.request_stop();
        worker.join();
        if (observed.failed.load()) throw std::runtime_error{"service worker failed"};
        manager.shutdown();
        std::cout << "live update demo PASS; shutdown complete\n";
    } catch (const std::exception& e) {
        std::cerr << "live update demo failed: " << e.what() << '\n';
        return 1;
    }
}
