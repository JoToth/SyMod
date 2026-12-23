#include <symod/plugin_manager.hpp>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <string_view>
#include <thread>
#include <vector>

TEST_CASE("plugin manager survives repeated call-handle and unload-load races") {
    using namespace std::chrono_literals;

    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);

    std::atomic<bool> stop{false};
    std::atomic<bool> invalid_metadata{false};
    std::atomic<unsigned> successful_reads{0};

    std::vector<std::jthread> readers;
    readers.reserve(4);
    for (int index = 0; index < 4; ++index) {
        readers.emplace_back([&] {
            while (!stop.load(std::memory_order_relaxed)) {
                auto handle = manager.try_acquire_plugin("symod.test.valid");
                if (handle) {
                    if ((*handle)->metadata().id != std::string_view{"symod.test.valid"}) {
                        invalid_metadata.store(true, std::memory_order_relaxed);
                    }
                    successful_reads.fetch_add(1, std::memory_order_relaxed);
                }
                std::this_thread::yield();
            }
        });
    }

    for (int attempt = 0; attempt < 200 && successful_reads.load(std::memory_order_relaxed) == 0; ++attempt) {
        std::this_thread::sleep_for(1ms);
    }
    REQUIRE(successful_reads.load(std::memory_order_relaxed) > 0);

    for (int iteration = 0; iteration < 20; ++iteration) {
        manager.unload("symod.test.valid");
        manager.load(SYMOD_VALID_PLUGIN_PATH);
    }

    stop.store(true, std::memory_order_relaxed);
    readers.clear();

    CHECK_FALSE(invalid_metadata.load(std::memory_order_relaxed));
    CHECK(successful_reads.load(std::memory_order_relaxed) > 0);
    REQUIRE(manager.try_acquire_plugin("symod.test.valid").has_value());
}
