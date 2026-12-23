#include <symod/plugin_manager.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdlib>
#include <string_view>
#include <future>
#include <optional>
#include <thread>

TEST_CASE("plugin manager serializes lifecycle transactions while shutdown waits for in-flight calls") {
    using namespace std::chrono_literals;

    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);

    std::optional<symod::ActiveCallGate::Lease> in_flight{
        manager.try_acquire_call("symod.test.valid")};
    REQUIRE(in_flight.has_value());

    auto shutdown = std::async(std::launch::async, [&manager] {
        manager.shutdown();
        return true;
    });

    // Wait until shutdown has closed the plugin's call gate. At this point it is
    // blocked only by the lease above, so starting a second lifecycle operation
    // is safe and deterministically exercises manager-level serialization.
    bool gate_closed = false;
    for (int attempt = 0; attempt < 200; ++attempt) {
        if (!manager.try_acquire_call("symod.test.valid").has_value()) {
            gate_closed = true;
            break;
        }
        std::this_thread::sleep_for(1ms);
    }
    REQUIRE(gate_closed);

    auto start = std::async(std::launch::async, [&manager] {
        manager.start("symod.test.valid");
        return true;
    });

    const auto before_release = start.wait_for(50ms);
    in_flight.reset();

    CHECK(shutdown.get());
    CHECK(start.get());
    CHECK(before_release == std::future_status::timeout);
}


TEST_CASE("stateful reload closes the call gate before exporting or importing state") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() { (void)unsetenv("SYMOD_TEST_STATEFUL_IMPORT_CALLED"); }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_STATEFUL_IMPORT_CALLED");

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto in_flight = manager.try_acquire_plugin("symod.test.stateful-reload");
    REQUIRE(in_flight.has_value());

    auto reload = std::async(std::launch::async, [&manager] {
        manager.reload_stateful(
            "symod.test.stateful-reload",
            SYMOD_STATEFUL_RELOAD_IMPORT_OBSERVER_V2_PLUGIN_PATH);
        return true;
    });

    bool gate_closed = false;
    for (int attempt = 0; attempt < 200; ++attempt) {
        if (!manager.try_acquire_call("symod.test.stateful-reload").has_value()) {
            gate_closed = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    REQUIRE(gate_closed);

    CHECK(std::getenv("SYMOD_TEST_STATEFUL_IMPORT_CALLED") == nullptr);

    in_flight.reset();
    CHECK(reload.get());

    const char* import_called = std::getenv("SYMOD_TEST_STATEFUL_IMPORT_CALLED");
    REQUIRE(import_called != nullptr);
    CHECK(std::string_view{import_called} == "1");
}

TEST_CASE("plugin snapshots remain owned and consistent during lifecycle changes") {
    symod::PluginManager manager;
    auto writer = std::async(std::launch::async, [&] {
        for (int i = 0; i < 50; ++i) {
            manager.load(SYMOD_VALID_PLUGIN_PATH);
            manager.start("symod.test.valid");
            manager.shutdown();
        }
    });
    bool valid = true;
    do {
        const auto snapshot = manager.snapshot();
        if (snapshot.size() > 1) valid = false;
        for (const auto& entry : snapshot) {
            if (entry.id != "symod.test.valid" || entry.parent_id ||
                (entry.state != symod::PluginState::loaded &&
                 entry.state != symod::PluginState::running)) valid = false;
        }
        std::this_thread::yield();
    } while (writer.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready);
    writer.get();
    CHECK(valid);
    CHECK(manager.snapshot().empty());
}
