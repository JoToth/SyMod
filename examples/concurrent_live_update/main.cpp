#include "../live_update_demo/service.hpp"
#include <symod/plugin_manager.hpp>
#include <array>
#include <atomic>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
namespace {
constexpr auto id = "symod.example.live-service";
constexpr unsigned workers = 4;
struct Progress {
    std::atomic<unsigned> v1{0}, v2{0};
};
void wait_for(std::array<Progress, workers>& progress, bool v2,
              std::array<unsigned, workers> baseline, const std::atomic<bool>& failed) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    for (;;) {
        bool ready = true;
        for (unsigned i = 0; i < workers; ++i)
            ready &= (v2 ? progress[i].v2.load() : progress[i].v1.load()) >= baseline[i] + 10;
        if (failed.load()) throw std::runtime_error{"worker observed invalid service state"};
        if (ready) return;
        if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error{"workers timed out"};
        std::this_thread::sleep_for(1ms);
    }
}
std::array<unsigned, workers> counts(std::array<Progress, workers>& p) {
    std::array<unsigned, workers> result{};
    for (unsigned i = 0; i < workers; ++i) result[i] = p[i].v2.load();
    return result;
}
}
int main(int argc, char** argv) {
    if (argc != 4) { std::cerr << "usage: concurrent-demo v1.so v2.so failing-v3.so\n"; return 2; }
    try {
        symod::PluginManager manager;
        manager.load(argv[1]);
        manager.start(id);
        std::array<Progress, workers> progress;
        std::atomic<bool> failed{false};
        std::vector<std::jthread> threads;
        for (unsigned i = 0; i < workers; ++i) {
            threads.emplace_back([&, i](std::stop_token stop) {
                try {
                    std::uint64_t previous = 0;
                    while (!stop.stop_requested()) {
                        {
                            auto lease = manager.try_acquire_plugin(id);
                            if (lease) {
                                auto version = (*lease)->metadata().release_version.major;
                                auto process = reinterpret_cast<DemoProcess>(lease->find_symbol("symod_demo_process"));
                                if (!process || (version != 1 && version != 2)) throw 1;
                                auto result = process(7);
                                if (result.processed <= previous || result.output != (version == 1 ? 14 : 21)) throw 1;
                                previous = result.processed;
                                if (version == 1) ++progress[i].v1; else ++progress[i].v2;
                            }
                        }
                        std::this_thread::sleep_for(1ms);
                    }
                } catch (...) { failed.store(true); }
            });
        }
        wait_for(progress, false, {}, failed);
        std::cout << "v1 served requests on " << workers << " threads\n";
        const std::array releases{symod::PluginVersion{1,0,0}, symod::PluginVersion{2,0,0}, symod::PluginVersion{3,0,0}};
        manager.reload_stateful(id, argv[2], releases, {});
        wait_for(progress, true, {}, failed);
        std::cout << "v2 committed; all threads resumed\n";
        bool rollback = false;
        try { manager.reload_stateful(id, argv[3], releases, {}); }
        catch (const symod::PluginLifecycleError&) { rollback = true; }
        if (!rollback) throw std::runtime_error{"expected failed v3"};
        wait_for(progress, true, counts(progress), failed);
        for (auto& thread : threads) thread.request_stop();
        for (auto& thread : threads) thread.join();
        if (failed.load()) throw std::runtime_error{"worker failed"};
        std::uint64_t total = 0;
        for (auto& p : progress) total += p.v1.load() + p.v2.load();
        {
            auto lease = manager.try_acquire_plugin(id);
            if (!lease || (*lease)->metadata().release_version.major != 2) throw std::runtime_error{"rollback failed"};
            auto process = reinterpret_cast<DemoProcess>(lease->find_symbol("symod_demo_process"));
            if (!process || process(7).processed != total + 1) throw std::runtime_error{"lost requests"};
        }
        manager.shutdown();
        std::cout << "CONCURRENT PASS; rollback restored v2; requests=" << total << '\n';
    } catch (const std::exception& e) { std::cerr << "concurrent demo failed: " << e.what() << '\n'; return 1; }
}
