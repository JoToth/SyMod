#include <catch2/catch_test_macros.hpp>

#include <symod/plugin_manager.hpp>

#include <atomic>
#include <chrono>
#include <future>
#include <thread>
#include <utility>

using namespace std::chrono_literals;

TEST_CASE("plugin manager move assignment waits for active target call handles") {
    symod::PluginManager source;
    source.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);

    symod::PluginManager target;
    target.load(SYMOD_SHUTDOWN_B_PLUGIN_PATH);

    auto handle = target.try_acquire_plugin("symod.test.shutdown.b");
    REQUIRE(handle.has_value());

    std::atomic<bool> assignment_started{false};
    auto assignment = std::async(std::launch::async, [&] {
        assignment_started.store(true, std::memory_order_release);
        target = std::move(source);
    });

    while (!assignment_started.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }

    CHECK(assignment.wait_for(100ms) == std::future_status::timeout);

    handle.reset();

    REQUIRE(assignment.wait_for(1s) == std::future_status::ready);
    CHECK_NOTHROW(assignment.get());

    auto transferred = target.try_acquire_plugin("symod.test.shutdown.a");
    REQUIRE(transferred.has_value());
    CHECK(transferred->get()->metadata().id == "symod.test.shutdown.a");
}
