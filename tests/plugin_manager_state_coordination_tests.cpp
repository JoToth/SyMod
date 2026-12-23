#include <symod/plugin_manager.hpp>
#include "plugin_manager_test_access.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <optional>
#include <string>
#include <thread>



TEST_CASE("plugin manager coordinates container reads and lifecycle mutations") {
    using namespace std::chrono_literals;

    SECTION("call admission waits while manager state is exclusively locked") {
        symod::PluginManager manager;
        manager.load(SYMOD_VALID_PLUGIN_PATH);

        std::optional<symod::ManagerStateCoordinator::WriteLease> write_lease{
            symod::detail::PluginManagerStateTestAccess::acquire_write(manager)};

        auto admission = std::async(std::launch::async, [&manager] {
            return manager.try_acquire_call("symod.test.valid").has_value();
        });

        const auto before_release = admission.wait_for(50ms);
        write_lease.reset();

        CHECK(before_release == std::future_status::timeout);
        CHECK(admission.get());
    }

    SECTION("lifecycle mutation waits while manager state is shared locked") {
        symod::PluginManager manager;
        manager.load(SYMOD_VALID_PLUGIN_PATH);

        std::optional<symod::ManagerStateCoordinator::ReadLease> read_lease{
            symod::detail::PluginManagerStateTestAccess::acquire_read(manager)};

        auto unload = std::async(std::launch::async, [&manager] {
            manager.unload("symod.test.valid");
            return true;
        });

        const auto before_release = unload.wait_for(50ms);
        read_lease.reset();

        CHECK(before_release == std::future_status::timeout);
        CHECK(unload.get());
        CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);
    }
}


TEST_CASE("manager state readers block destructive shutdown mutation") {
    using namespace std::chrono_literals;

    struct EnvironmentCleanup final {
        std::filesystem::path log_path;
        ~EnvironmentCleanup() {
            (void)::unsetenv("SYMOD_TEST_SHUTDOWN_LOG");
            std::error_code error;
            std::filesystem::remove(log_path, error);
        }
    } cleanup{std::filesystem::temp_directory_path() / "symod-state-reader-shutdown-barrier.log"};

    std::filesystem::remove(cleanup.log_path);
    REQUIRE(::setenv("SYMOD_TEST_SHUTDOWN_LOG", cleanup.log_path.c_str(), 1) == 0);

    symod::PluginManager manager;
    manager.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);
    manager.start("symod.test.shutdown.a");

    std::optional<symod::ManagerStateCoordinator::ReadLease> read_lease{
        symod::detail::PluginManagerStateTestAccess::acquire_read(manager)};

    auto shutdown = std::async(std::launch::async, [&manager] {
        manager.shutdown();
        return true;
    });

    auto gate_closed = std::async(std::launch::async, [&manager] {
        for (int attempt = 0; attempt < 500; ++attempt) {
            if (!manager.try_acquire_call("symod.test.shutdown.a").has_value()) {
                return true;
            }
            std::this_thread::sleep_for(1ms);
        }
        return false;
    });

    REQUIRE(gate_closed.get());
    CHECK(shutdown.wait_for(50ms) == std::future_status::timeout);

    // RED #7: a manager-state read lease protects the visible Plugin object,
    // not just the vector/map erase at the end of shutdown. Destructive
    // lifecycle mutation must therefore not reach stop()/unload() while a
    // reader still owns the shared state lease. The gate-closure handshake
    // above ensures shutdown has entered its quiescent phase before this
    // bounded observation window begins.
    bool stop_reached_while_read_locked = false;
    for (int attempt = 0; attempt < 200; ++attempt) {
        if (std::filesystem::exists(cleanup.log_path)) {
            stop_reached_while_read_locked = true;
            break;
        }
        std::this_thread::sleep_for(1ms);
    }
    CHECK_FALSE(stop_reached_while_read_locked);

    read_lease.reset();
    REQUIRE(shutdown.get());

    std::ifstream log{cleanup.log_path};
    const std::string contents{
        std::istreambuf_iterator<char>{log},
        std::istreambuf_iterator<char>{}};
    CHECK(contents == "A");
}

TEST_CASE("manager state readers block destructive unload mutation") {
    using namespace std::chrono_literals;

    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);

    auto* const visible_plugin =
        symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(visible_plugin != nullptr);
    REQUIRE(visible_plugin->state() == symod::PluginState::loaded);

    std::optional<symod::ManagerStateCoordinator::ReadLease> read_lease{
        symod::detail::PluginManagerStateTestAccess::acquire_read(manager)};

    auto unload = std::async(std::launch::async, [&manager] {
        manager.unload("symod.test.valid");
        return true;
    });

    auto gate_closed = std::async(std::launch::async, [&manager] {
        for (int attempt = 0; attempt < 500; ++attempt) {
            if (!manager.try_acquire_call("symod.test.valid").has_value()) {
                return true;
            }
            std::this_thread::sleep_for(1ms);
        }
        return false;
    });

    REQUIRE(gate_closed.get());
    CHECK(unload.wait_for(50ms) == std::future_status::timeout);

    // RED #8: a manager-state read lease protects the visible Plugin object
    // through the complete destructive unload transition. Closing/draining the
    // call gate is not sufficient: Plugin::unload() clears callback pointers,
    // unloads the shared object and changes PluginState, so it must not execute
    // until all manager-state readers have released their shared leases.
    CHECK(visible_plugin->state() == symod::PluginState::loaded);

    read_lease.reset();
    REQUIRE(unload.get());
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);
}



TEST_CASE("manager state readers block destructive reload replacement") {
    using namespace std::chrono_literals;

    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);

    auto* const visible_plugin =
        symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(visible_plugin != nullptr);
    REQUIRE(visible_plugin->metadata().name == "SyMod reload test plugin v1");

    std::optional<symod::ManagerStateCoordinator::ReadLease> read_lease{
        symod::detail::PluginManagerStateTestAccess::acquire_read(manager)};

    std::promise<void> reload_started;
    auto reload_started_future = reload_started.get_future();
    auto reload = std::async(std::launch::async, [&manager, &reload_started] {
        reload_started.set_value();
        manager.reload("symod.test.reload", SYMOD_RELOAD_V2_PLUGIN_PATH);
        return true;
    });

    REQUIRE(reload_started_future.wait_for(1s) == std::future_status::ready);

    // GREEN #9e: the manager-state lease itself is the contract boundary.
    // While a reader owns a shared lease, reload must neither finish nor mutate
    // the registry-owned Plugin object. The reload fixtures distinguish v1/v2 via
    // metadata.name; they do not declare release_version values. This avoids
    // coupling the barrier proof to metadata the fixtures never provided.
    CHECK(reload.wait_for(250ms) == std::future_status::timeout);
    CHECK(visible_plugin->metadata().name == "SyMod reload test plugin v1");

    read_lease.reset();
    REQUIRE(reload.get());

    const auto* const reloaded_plugin =
        symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(reloaded_plugin != nullptr);
    CHECK(reloaded_plugin->metadata().name == "SyMod reload test plugin v2");
}

TEST_CASE("manager state readers block destructive stateful reload replacement") {
    using namespace std::chrono_literals;

    struct EnvironmentCleanup final {
        ~EnvironmentCleanup() { (void)::unsetenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE"); }
    } cleanup;

    (void)::unsetenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE");

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto* const visible_plugin =
        symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(visible_plugin != nullptr);
    REQUIRE(visible_plugin->metadata().name == "SyMod stateful reload test plugin v1");
    REQUIRE(visible_plugin->state() == symod::PluginState::running);

    std::optional<symod::ManagerStateCoordinator::ReadLease> read_lease{
        symod::detail::PluginManagerStateTestAccess::acquire_read(manager)};

    std::promise<void> reload_started;
    auto reload_started_future = reload_started.get_future();
    auto reload = std::async(std::launch::async, [&manager, &reload_started] {
        reload_started.set_value();
        manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_V2_PLUGIN_PATH);
        return true;
    });

    REQUIRE(reload_started_future.wait_for(1s) == std::future_status::ready);

    // RED #12: stateful reload mutates the same registry-owned Plugin object
    // through stop/move/replacement, and may also invoke candidate import/start.
    // A manager-state reader must protect that visible object for the complete
    // transaction, not merely block the final call-gate publication.
    bool candidate_started_while_read_locked = false;
    for (int attempt = 0; attempt < 500; ++attempt) {
        if (::getenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE") != nullptr) {
            candidate_started_while_read_locked = true;
            break;
        }
        std::this_thread::sleep_for(1ms);
    }

    CHECK(reload.wait_for(50ms) == std::future_status::timeout);
    CHECK_FALSE(candidate_started_while_read_locked);
    CHECK(visible_plugin->metadata().name == "SyMod stateful reload test plugin v1");
    CHECK(visible_plugin->state() == symod::PluginState::running);

    read_lease.reset();
    REQUIRE(reload.get());

    const auto* const reloaded_plugin =
        symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(reloaded_plugin != nullptr);
    CHECK(reloaded_plugin->metadata().name == "SyMod stateful reload test plugin v2");
    CHECK(reloaded_plugin->state() == symod::PluginState::running);
}

TEST_CASE("manager state readers block start mutation") {
    using namespace std::chrono_literals;

    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);

    auto* const visible_plugin =
        symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(visible_plugin != nullptr);
    REQUIRE(visible_plugin->state() == symod::PluginState::loaded);

    std::optional<symod::ManagerStateCoordinator::ReadLease> read_lease{
        symod::detail::PluginManagerStateTestAccess::acquire_read(manager)};

    std::promise<void> start_started;
    auto start_started_future = start_started.get_future();
    auto start = std::async(std::launch::async, [&manager, &start_started] {
        start_started.set_value();
        manager.start("symod.test.valid");
        return true;
    });

    REQUIRE(start_started_future.wait_for(1s) == std::future_status::ready);

    // RED #10: a manager-state reader protects the visible Plugin object from
    // lifecycle state mutation as well as destructive removal/replacement.
    // start() changes PluginState from loaded to running, so it must wait for
    // all shared manager-state readers before invoking Plugin::start().
    CHECK(start.wait_for(250ms) == std::future_status::timeout);
    CHECK(visible_plugin->state() == symod::PluginState::loaded);

    read_lease.reset();
    REQUIRE(start.get());
    CHECK(visible_plugin->state() == symod::PluginState::running);
}


TEST_CASE("manager state readers block destructive move assignment mutation") {
    using namespace std::chrono_literals;

    symod::PluginManager source;
    source.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);

    symod::PluginManager target;
    target.load(SYMOD_SHUTDOWN_B_PLUGIN_PATH);

    std::optional<symod::ManagerStateCoordinator::ReadLease> read_lease{
        symod::detail::PluginManagerStateTestAccess::acquire_read(target)};

    std::promise<void> assignment_started;
    auto assignment_started_future = assignment_started.get_future();
    auto assignment = std::async(std::launch::async, [&source, &target, &assignment_started] {
        assignment_started.set_value();
        target = std::move(source);
        return true;
    });

    REQUIRE(assignment_started_future.wait_for(1s) == std::future_status::ready);

    // RED #11: a manager-state reader protects the target manager's visible
    // registry and Plugin ownership from wholesale replacement just as it
    // protects unload/reload/shutdown mutations. Move-assignment must therefore
    // wait until all target shared state leases have been released.
    CHECK(assignment.wait_for(250ms) == std::future_status::timeout);

    read_lease.reset();
    REQUIRE(assignment.get());

    auto transferred = target.try_acquire_plugin("symod.test.shutdown.a");
    REQUIRE(transferred.has_value());
    CHECK(transferred->get()->metadata().id == "symod.test.shutdown.a");
    CHECK_FALSE(target.try_acquire_plugin("symod.test.shutdown.b").has_value());
}

TEST_CASE("manager state readers block destructive move construction mutation") {
    using namespace std::chrono_literals;

    symod::PluginManager source;
    source.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);

    std::optional<symod::ManagerStateCoordinator::ReadLease> read_lease{
        symod::detail::PluginManagerStateTestAccess::acquire_read(source)};

    std::promise<void> construction_started;
    auto construction_started_future = construction_started.get_future();
    auto construction = std::async(std::launch::async, [&source, &construction_started] {
        construction_started.set_value();
        symod::PluginManager moved{std::move(source)};
        auto transferred = moved.try_acquire_plugin("symod.test.shutdown.a");
        return transferred.has_value();
    });

    REQUIRE(construction_started_future.wait_for(1s) == std::future_status::ready);

    // RED #13: a manager-state reader protects the source manager's visible
    // registry and Plugin ownership from wholesale move-construction transfer.
    // Move construction must therefore wait until all source shared state
    // leases have been released before moving registry/state ownership away.
    CHECK(construction.wait_for(250ms) == std::future_status::timeout);

    read_lease.reset();
    REQUIRE(construction.get());
}

TEST_CASE("manager state readers block destructive manager destruction") {
    using namespace std::chrono_literals;

    auto manager = std::make_unique<symod::PluginManager>();
    manager->load(SYMOD_VALID_PLUGIN_PATH);

    auto* const visible_plugin =
        symod::detail::PluginManagerStateTestAccess::find(*manager, "symod.test.valid");
    REQUIRE(visible_plugin != nullptr);
    REQUIRE(visible_plugin->state() == symod::PluginState::loaded);

    std::optional<symod::ManagerStateCoordinator::ReadLease> read_lease{
        symod::detail::PluginManagerStateTestAccess::acquire_read(*manager)};

    std::promise<void> destruction_started;
    auto destruction_started_future = destruction_started.get_future();
    auto destruction = std::async(std::launch::async, [&manager, &destruction_started] {
        destruction_started.set_value();
        manager.reset();
        return true;
    });

    REQUIRE(destruction_started_future.wait_for(1s) == std::future_status::ready);

    // RED #14: the same shared manager-state lease that protects registry-owned
    // Plugin objects from explicit unload/reload/shutdown/move mutations must
    // also protect them from implicit destruction of the owning manager.
    CHECK(destruction.wait_for(250ms) == std::future_status::timeout);
    CHECK(visible_plugin->state() == symod::PluginState::loaded);

    read_lease.reset();
    REQUIRE(destruction.wait_for(1s) == std::future_status::ready);
    CHECK(destruction.get());
    CHECK(manager == nullptr);
}
