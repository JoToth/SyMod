#include "service.hpp"
#include <symod/plugin_manager.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <dlfcn.h>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {
constexpr auto id = "symod.example.counter";
struct LibraryRef {
    void* handle;
    ~LibraryRef() { if (handle) dlclose(handle); }
};
unsigned parse_unsigned(std::string_view text) {
    unsigned value{};
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size())
        throw std::runtime_error{"invalid numeric option"};
    return value;
}
CounterStep tick(symod::PluginManager& manager, unsigned expected_version) {
    auto lease = manager.try_acquire_plugin(id);
    if (!lease || (*lease)->metadata().release_version.major != expected_version)
        throw std::runtime_error{"unexpected counter version"};
    LibraryRef library{dlopen((*lease)->artifact_path().c_str(), RTLD_NOW | RTLD_NOLOAD)};
    if (!library.handle) throw std::runtime_error{"counter library not loaded"};
    auto call = reinterpret_cast<CounterTick>(dlsym(library.handle, "symod_counter_tick"));
    if (!call) throw std::runtime_error{"counter symbol missing"};
    return call();
}
}
int main(int argc, char** argv) {
    if (argc < 5 || argc > 7) {
        std::cerr << "usage: counter_live_update <v1.so> <v2.so> <failing-v3.so> <v4.so> [tick-ms [seed]]\n";
        return 2;
    }
    try {
        unsigned tick_ms = argc >= 6 ? parse_unsigned(argv[5]) : 1000;
        if (tick_ms == 0 || tick_ms > 60000) throw std::runtime_error{"tick-ms must be 1..60000"};
        std::mt19937 random(argc == 7 ? parse_unsigned(argv[6]) : std::random_device{}());
        const unsigned upgrade_tick = std::uniform_int_distribution<unsigned>{5, 10}(random);
        const std::array releases{symod::PluginVersion{1,0,0}, symod::PluginVersion{2,0,0},
            symod::PluginVersion{3,0,0}, symod::PluginVersion{4,0,0}};
        symod::PluginManager manager;
        manager.load(argv[1]);
        manager.start(id);
        unsigned version = 1, elapsed = 0;
        std::int64_t previous = 0;
        std::cout << "v1 started; first update after " << upgrade_tick << " ticks\n" << std::flush;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(tick_ms));
            auto result = tick(manager, version);
            const int expected_increment = version == 1 ? 1 : version == 2 ? 2 : -1;
            const auto expected = std::max<std::int64_t>(0, previous + expected_increment);
            if (result.increment != expected_increment || result.value != expected)
                throw std::runtime_error{"counter state or increment mismatch"};
            previous = result.value;
            ++elapsed;
            std::cout << "count=" << result.value << " delta=" << result.increment
                      << " version=v" << version << '\n' << std::flush;
            if (version == 1 && elapsed == upgrade_tick) {
                manager.reload_stateful(id, argv[2], releases, {});
                version = 2;
                std::cout << "UPDATE v1 -> v2 committed; count=" << previous << '\n' << std::flush;
            } else if (version == 2 && elapsed == upgrade_tick + 3) {
                bool failed = false;
                try { manager.reload_stateful(id, argv[3], releases, {}); }
                catch (const symod::PluginLifecycleError&) { failed = true; }
                if (!failed) throw std::runtime_error{"v3 was expected to fail"};
                // The next tick checks the restored version and exact state.
                std::cout << "UPDATE v2 -> v3 failed; rollback to v2; count=" << previous << '\n' << std::flush;
            } else if (version == 2 && elapsed == upgrade_tick + 6) {
                manager.reload_stateful(id, argv[4], releases, {});
                version = 4;
                std::cout << "UPDATE v2 -> v4 committed; countdown begins at " << previous << '\n' << std::flush;
            } else if (version == 4 && previous == 0) {
                break;
            }
        }
        manager.shutdown();
        std::cout << "COUNTDOWN PASS; stopped at zero\n";
    } catch (const std::exception& e) {
        std::cerr << "counter demo failed: " << e.what() << '\n';
        return 1;
    }
}
