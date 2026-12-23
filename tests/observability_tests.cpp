#include <symod/event_sink.hpp>
#include <symod/plugin_manager.hpp>
#include <symod/live_change_orchestrator.hpp>
#include <symod/state_migration_executor.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <condition_variable>
#include <future>
#include <mutex>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace {

class RecordingEventSink final : public symod::EventSink {
public:
    void emit(const symod::Event& event) noexcept override {
        events.push_back(event);
    }

    std::vector<symod::Event> events;
};

class ThreadSafeRecordingEventSink final : public symod::EventSink {
public:
    void emit(const symod::Event& event) noexcept override {
        {
            std::lock_guard lock{mutex_};
            events_.push_back(event);
        }
        changed_.notify_all();
    }

    bool wait_for(std::size_t count, std::chrono::milliseconds timeout = std::chrono::seconds{1}) {
        std::unique_lock lock{mutex_};
        return changed_.wait_for(lock, timeout, [&] { return events_.size() >= count; });
    }

    std::vector<symod::Event> snapshot() const {
        std::lock_guard lock{mutex_};
        return events_;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::vector<symod::Event> events_;
};

} // namespace

TEST_CASE("plugin manager emits structured lifecycle events through a replaceable sink") {
    symod::PluginManager manager;
    auto sink = std::make_shared<RecordingEventSink>();
    manager.set_event_sink(sink);

    manager.load(SYMOD_VALID_PLUGIN_PATH);

    REQUIRE(sink->events.size() == 2);

    CHECK(sink->events[0].kind == symod::EventKind::lifecycle);
    CHECK(sink->events[0].operation == symod::LifecycleOperation::load);
    CHECK(sink->events[0].outcome == symod::EventOutcome::started);
    CHECK(sink->events[0].plugin_id == "symod.test.valid");
    CHECK(sink->events[0].message.empty());

    CHECK(sink->events[1].kind == symod::EventKind::lifecycle);
    CHECK(sink->events[1].operation == symod::LifecycleOperation::load);
    CHECK(sink->events[1].outcome == symod::EventOutcome::succeeded);
    CHECK(sink->events[1].plugin_id == "symod.test.valid");
    CHECK(sink->events[1].message.empty());
}

TEST_CASE("plugin manager emits a failed lifecycle event when load is rejected") {
    symod::PluginManager manager;
    auto sink = std::make_shared<RecordingEventSink>();
    manager.set_event_sink(sink);

    manager.load(SYMOD_VALID_PLUGIN_PATH);
    sink->events.clear();

    REQUIRE_THROWS_AS(manager.load(SYMOD_VALID_PLUGIN_PATH), symod::PluginManagerError);

    REQUIRE(sink->events.size() == 2);
    CHECK(sink->events[0].operation == symod::LifecycleOperation::load);
    CHECK(sink->events[0].outcome == symod::EventOutcome::started);
    CHECK(sink->events[0].plugin_id == "symod.test.valid");

    CHECK(sink->events[1].operation == symod::LifecycleOperation::load);
    CHECK(sink->events[1].outcome == symod::EventOutcome::failed);
    CHECK(sink->events[1].plugin_id == "symod.test.valid");
    CHECK_FALSE(sink->events[1].message.empty());
}

TEST_CASE("plugin manager emits structured lifecycle events for manager lifecycle operations") {
    SECTION("start") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_VALID_PLUGIN_PATH);
        sink->events.clear();

        manager.start("symod.test.valid");

        REQUIRE(sink->events.size() == 2);
        CHECK(sink->events[0].operation == symod::LifecycleOperation::start);
        CHECK(sink->events[0].outcome == symod::EventOutcome::started);
        CHECK(sink->events[0].plugin_id == "symod.test.valid");
        CHECK(sink->events[1].operation == symod::LifecycleOperation::start);
        CHECK(sink->events[1].outcome == symod::EventOutcome::succeeded);
        CHECK(sink->events[1].plugin_id == "symod.test.valid");
    }

    SECTION("reload") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);
        sink->events.clear();

        manager.reload("symod.test.reload", SYMOD_RELOAD_V2_PLUGIN_PATH);

        REQUIRE(sink->events.size() == 2);
        CHECK(sink->events[0].operation == symod::LifecycleOperation::reload);
        CHECK(sink->events[0].outcome == symod::EventOutcome::started);
        CHECK(sink->events[0].plugin_id == "symod.test.reload");
        CHECK(sink->events[1].operation == symod::LifecycleOperation::reload);
        CHECK(sink->events[1].outcome == symod::EventOutcome::succeeded);
        CHECK(sink->events[1].plugin_id == "symod.test.reload");
    }

    SECTION("unload") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_VALID_PLUGIN_PATH);
        sink->events.clear();

        manager.unload("symod.test.valid");

        REQUIRE(sink->events.size() == 2);
        CHECK(sink->events[0].operation == symod::LifecycleOperation::unload);
        CHECK(sink->events[0].outcome == symod::EventOutcome::started);
        CHECK(sink->events[0].plugin_id == "symod.test.valid");
        CHECK(sink->events[1].operation == symod::LifecycleOperation::unload);
        CHECK(sink->events[1].outcome == symod::EventOutcome::succeeded);
        CHECK(sink->events[1].plugin_id == "symod.test.valid");
    }

    SECTION("shutdown") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);
        sink->events.clear();

        manager.shutdown();

        REQUIRE(sink->events.size() == 2);
        CHECK(sink->events[0].operation == symod::LifecycleOperation::shutdown);
        CHECK(sink->events[0].outcome == symod::EventOutcome::started);
        CHECK(sink->events[0].plugin_id == "symod.test.shutdown.a");
        CHECK(sink->events[1].operation == symod::LifecycleOperation::shutdown);
        CHECK(sink->events[1].outcome == symod::EventOutcome::succeeded);
        CHECK(sink->events[1].plugin_id == "symod.test.shutdown.a");
    }
}

TEST_CASE("plugin manager emits failed structured lifecycle events for manager lifecycle operations") {
    SECTION("start failure") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_FAILING_LIFECYCLE_PLUGIN_PATH);
        sink->events.clear();

        REQUIRE_THROWS_AS(manager.start("symod.test.failing-lifecycle"), symod::PluginLifecycleError);

        REQUIRE(sink->events.size() == 2);
        CHECK(sink->events[0].operation == symod::LifecycleOperation::start);
        CHECK(sink->events[0].outcome == symod::EventOutcome::started);
        CHECK(sink->events[0].plugin_id == "symod.test.failing-lifecycle");
        CHECK(sink->events[1].operation == symod::LifecycleOperation::start);
        CHECK(sink->events[1].outcome == symod::EventOutcome::failed);
        CHECK(sink->events[1].plugin_id == "symod.test.failing-lifecycle");
        CHECK_FALSE(sink->events[1].message.empty());
    }

    SECTION("reload failure") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_RELOAD_FAILING_STOP_V1_PLUGIN_PATH);
        manager.start("symod.test.reload-stop-failure");
        sink->events.clear();

        REQUIRE_THROWS_AS(
            manager.reload(
                "symod.test.reload-stop-failure",
                SYMOD_RELOAD_STOP_FAILURE_CANDIDATE_PLUGIN_PATH),
            symod::PluginLifecycleError);

        REQUIRE(sink->events.size() == 2);
        CHECK(sink->events[0].operation == symod::LifecycleOperation::reload);
        CHECK(sink->events[0].outcome == symod::EventOutcome::started);
        CHECK(sink->events[0].plugin_id == "symod.test.reload-stop-failure");
        CHECK(sink->events[1].operation == symod::LifecycleOperation::reload);
        CHECK(sink->events[1].outcome == symod::EventOutcome::failed);
        CHECK(sink->events[1].plugin_id == "symod.test.reload-stop-failure");
        CHECK_FALSE(sink->events[1].message.empty());
    }

    SECTION("unload failure") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_VALID_PLUGIN_PATH);
        manager.start("symod.test.valid");
        sink->events.clear();

        REQUIRE_THROWS_AS(manager.unload("symod.test.valid"), symod::PluginLifecycleError);

        REQUIRE(sink->events.size() == 2);
        CHECK(sink->events[0].operation == symod::LifecycleOperation::unload);
        CHECK(sink->events[0].outcome == symod::EventOutcome::started);
        CHECK(sink->events[0].plugin_id == "symod.test.valid");
        CHECK(sink->events[1].operation == symod::LifecycleOperation::unload);
        CHECK(sink->events[1].outcome == symod::EventOutcome::failed);
        CHECK(sink->events[1].plugin_id == "symod.test.valid");
        CHECK_FALSE(sink->events[1].message.empty());
    }

    SECTION("shutdown failure") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_SHUTDOWN_FAILING_B_PLUGIN_PATH);
        manager.start("symod.test.shutdown.failing-b");
        sink->events.clear();

        REQUIRE_THROWS_AS(manager.shutdown(), symod::PluginManagerError);

        REQUIRE(sink->events.size() == 2);
        CHECK(sink->events[0].operation == symod::LifecycleOperation::shutdown);
        CHECK(sink->events[0].outcome == symod::EventOutcome::started);
        CHECK(sink->events[0].plugin_id == "symod.test.shutdown.failing-b");
        CHECK(sink->events[1].operation == symod::LifecycleOperation::shutdown);
        CHECK(sink->events[1].outcome == symod::EventOutcome::failed);
        CHECK(sink->events[1].plugin_id == "symod.test.shutdown.failing-b");
        CHECK_FALSE(sink->events[1].message.empty());
    }
}


TEST_CASE("lifecycle events carry correlation timing and structured failure context") {
    SECTION("successful operation correlates start and completion and reports duration") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);

        manager.load(SYMOD_VALID_PLUGIN_PATH);

        REQUIRE(sink->events.size() == 2);
        const auto& started = sink->events[0];
        const auto& succeeded = sink->events[1];

        CHECK(started.operation_id != 0);
        CHECK(succeeded.operation_id == started.operation_id);
        CHECK_FALSE(started.duration.has_value());
        REQUIRE(succeeded.duration.has_value());
        CHECK(*succeeded.duration >= std::chrono::nanoseconds::zero());
        CHECK_FALSE(started.failure.has_value());
        CHECK_FALSE(succeeded.failure.has_value());
    }

    SECTION("failed operation carries structured failure context") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_VALID_PLUGIN_PATH);
        sink->events.clear();

        REQUIRE_THROWS_AS(manager.load(SYMOD_VALID_PLUGIN_PATH), symod::PluginManagerError);

        REQUIRE(sink->events.size() == 2);
        const auto& started = sink->events[0];
        const auto& failed = sink->events[1];

        CHECK(started.operation_id != 0);
        CHECK(failed.operation_id == started.operation_id);
        CHECK_FALSE(started.duration.has_value());
        REQUIRE(failed.duration.has_value());
        CHECK(*failed.duration >= std::chrono::nanoseconds::zero());
        REQUIRE(failed.failure.has_value());
        CHECK_FALSE(failed.failure->category.empty());
        CHECK(failed.failure->detail == failed.message);
    }
}


TEST_CASE("state migration and live change execution emit structured observability events") {
    constexpr symod::PluginVersion version_1{1, 0, 0};
    constexpr symod::PluginVersion version_2{2, 0, 0};
    constexpr symod::StateSchemaVersion schema_1{1};
    constexpr symod::StateSchemaVersion schema_2{2};

    const auto convert_artifact = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) {
        destination.assign(source.begin(), source.end());
        destination.push_back(std::byte{0x22});
        return true;
    };
    const auto migrate_state = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) {
        destination.assign(source.begin(), source.end());
        destination.push_back(std::byte{0x33});
        return true;
    };

    const symod::StateEnvelope state{
        .schema = schema_1,
        .payload = {std::byte{0x11}},
    };
    const symod::StateMigrationPlan migration_plan{{
        symod::StateMigrationTransition{schema_1, schema_2, migrate_state},
    }};

    SECTION("state migration executor emits correlated start and completion events") {
        auto sink = std::make_shared<RecordingEventSink>();
        const symod::StateMigrationExecutor executor{sink};

        REQUIRE(executor.execute(state, migration_plan).has_value());

        REQUIRE(sink->events.size() == 2);
        const auto& started = sink->events[0];
        const auto& succeeded = sink->events[1];
        CHECK(started.kind == symod::EventKind::state_migration);
        REQUIRE(started.state_migration_operation.has_value());
        CHECK(*started.state_migration_operation == symod::StateMigrationOperation::execute);
        CHECK(started.outcome == symod::EventOutcome::started);
        CHECK(started.operation_id != 0);
        CHECK_FALSE(started.duration.has_value());
        CHECK(succeeded.kind == symod::EventKind::state_migration);
        REQUIRE(succeeded.state_migration_operation.has_value());
        CHECK(*succeeded.state_migration_operation == symod::StateMigrationOperation::execute);
        CHECK(succeeded.outcome == symod::EventOutcome::succeeded);
        CHECK(succeeded.operation_id == started.operation_id);
        REQUIRE(succeeded.duration.has_value());
    }

    SECTION("live change orchestrator emits correlated start and completion events") {
        auto sink = std::make_shared<RecordingEventSink>();
        const symod::LiveChangeSnapshot original{
            .version = version_1,
            .artifact = {std::byte{0x44}},
            .state = state,
        };
        symod::LiveChangeHost host{original};
        const std::array reload_transitions{
            symod::ArtifactMigrationTransition{version_1, version_2, convert_artifact},
        };
        const std::array state_transitions{
            symod::StateMigrationTransition{schema_1, schema_2, migrate_state},
        };
        const symod::LiveChangeOrchestrator orchestrator{sink};

        REQUIRE(orchestrator.apply(
            host,
            original,
            version_2,
            schema_2,
            reload_transitions,
            state_transitions));

        REQUIRE(sink->events.size() == 2);
        const auto& started = sink->events[0];
        const auto& succeeded = sink->events[1];
        CHECK(started.kind == symod::EventKind::live_change);
        REQUIRE(started.live_change_operation.has_value());
        CHECK(*started.live_change_operation == symod::LiveChangeOperation::apply);
        CHECK(started.outcome == symod::EventOutcome::started);
        CHECK(started.operation_id != 0);
        CHECK_FALSE(started.duration.has_value());
        CHECK(succeeded.kind == symod::EventKind::live_change);
        REQUIRE(succeeded.live_change_operation.has_value());
        CHECK(*succeeded.live_change_operation == symod::LiveChangeOperation::apply);
        CHECK(succeeded.outcome == symod::EventOutcome::succeeded);
        CHECK(succeeded.operation_id == started.operation_id);
        REQUIRE(succeeded.duration.has_value());
    }
}

TEST_CASE("state migration and live change failures emit structured failure context") {
    constexpr symod::PluginVersion version_1{1, 0, 0};
    constexpr symod::PluginVersion version_2{2, 0, 0};
    constexpr symod::StateSchemaVersion schema_1{1};
    constexpr symod::StateSchemaVersion schema_2{2};

    const auto fail_state = +[](std::span<const std::byte>, std::vector<std::byte>&) {
        return false;
    };
    const symod::StateEnvelope state{
        .schema = schema_1,
        .payload = {std::byte{0x11}},
    };

    SECTION("state migration failure") {
        auto sink = std::make_shared<RecordingEventSink>();
        const symod::StateMigrationPlan plan{{
            symod::StateMigrationTransition{schema_1, schema_2, fail_state},
        }};
        const symod::StateMigrationExecutor executor{sink};

        REQUIRE_FALSE(executor.execute(state, plan).has_value());
        REQUIRE(sink->events.size() == 2);
        const auto& failed = sink->events[1];
        CHECK(failed.outcome == symod::EventOutcome::failed);
        REQUIRE(failed.duration.has_value());
        REQUIRE(failed.failure.has_value());
        CHECK(failed.failure->category == "execution");
        CHECK(failed.failure->detail == failed.message);
    }

    SECTION("live change planning failure") {
        auto sink = std::make_shared<RecordingEventSink>();
        const symod::LiveChangeSnapshot original{
            .version = version_1,
            .artifact = {std::byte{0x44}},
            .state = state,
        };
        symod::LiveChangeHost host{original};
        const std::array<symod::ArtifactMigrationTransition, 0> no_reload_transitions{};
        const std::array<symod::StateMigrationTransition, 0> no_state_transitions{};
        const symod::LiveChangeOrchestrator orchestrator{sink};

        REQUIRE_FALSE(orchestrator.apply(
            host,
            original,
            version_2,
            schema_2,
            no_reload_transitions,
            no_state_transitions));
        REQUIRE(sink->events.size() == 2);
        const auto& failed = sink->events[1];
        CHECK(failed.outcome == symod::EventOutcome::failed);
        REQUIRE(failed.duration.has_value());
        REQUIRE(failed.failure.has_value());
        CHECK(failed.failure->category == "execution");
        CHECK(failed.failure->detail == failed.message);
    }
}

TEST_CASE("stateful reload emits correlated structured lifecycle observability events") {
    SECTION("success") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
        sink->events.clear();

        manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_V2_PLUGIN_PATH);

        REQUIRE(sink->events.size() == 2);
        const auto& started = sink->events[0];
        const auto& succeeded = sink->events[1];
        CHECK(started.kind == symod::EventKind::lifecycle);
        CHECK(started.operation == symod::LifecycleOperation::reload_stateful);
        CHECK(started.outcome == symod::EventOutcome::started);
        CHECK(started.plugin_id == "symod.test.stateful-reload");
        CHECK(started.operation_id != 0);
        CHECK_FALSE(started.duration.has_value());
        CHECK(succeeded.operation == symod::LifecycleOperation::reload_stateful);
        CHECK(succeeded.outcome == symod::EventOutcome::succeeded);
        CHECK(succeeded.plugin_id == started.plugin_id);
        CHECK(succeeded.operation_id == started.operation_id);
        REQUIRE(succeeded.duration.has_value());
        CHECK_FALSE(succeeded.failure.has_value());
    }

    SECTION("failure") {
        symod::PluginManager manager;
        auto sink = std::make_shared<RecordingEventSink>();
        manager.set_event_sink(sink);
        manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
        sink->events.clear();

        REQUIRE_THROWS_AS(
            manager.reload_stateful(
                "symod.test.stateful-reload",
                SYMOD_STATEFUL_RELOAD_NO_STATE_V2_PLUGIN_PATH),
            symod::PluginContractError);

        REQUIRE(sink->events.size() == 2);
        const auto& started = sink->events[0];
        const auto& failed = sink->events[1];
        CHECK(started.operation == symod::LifecycleOperation::reload_stateful);
        CHECK(started.outcome == symod::EventOutcome::started);
        CHECK(started.operation_id != 0);
        CHECK(failed.operation == symod::LifecycleOperation::reload_stateful);
        CHECK(failed.outcome == symod::EventOutcome::failed);
        CHECK(failed.plugin_id == "symod.test.stateful-reload");
        CHECK(failed.operation_id == started.operation_id);
        REQUIRE(failed.duration.has_value());
        REQUIRE(failed.failure.has_value());
        CHECK_FALSE(failed.failure->category.empty());
        CHECK(failed.failure->detail == failed.message);
    }
}


TEST_CASE("plugin manager snapshots the event sink for a complete lifecycle operation") {
    using namespace std::chrono_literals;

    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);

    auto first_sink = std::make_shared<ThreadSafeRecordingEventSink>();
    auto replacement_sink = std::make_shared<ThreadSafeRecordingEventSink>();
    manager.set_event_sink(first_sink);

    auto handle = manager.try_acquire_plugin("symod.test.valid");
    REQUIRE(handle.has_value());

    auto unload = std::async(std::launch::async, [&] {
        manager.unload("symod.test.valid");
    });

    REQUIRE(first_sink->wait_for(1));
    const auto started = first_sink->snapshot();
    REQUIRE(started.size() == 1);
    CHECK(started[0].operation == symod::LifecycleOperation::unload);
    CHECK(started[0].outcome == symod::EventOutcome::started);

    manager.set_event_sink(replacement_sink);
    handle.reset();

    REQUIRE(unload.wait_for(1s) == std::future_status::ready);
    CHECK_NOTHROW(unload.get());

    const auto original_events = first_sink->snapshot();
    const auto replacement_events = replacement_sink->snapshot();

    REQUIRE(original_events.size() == 2);
    CHECK(original_events[1].operation == symod::LifecycleOperation::unload);
    CHECK(original_events[1].outcome == symod::EventOutcome::succeeded);
    CHECK(original_events[1].operation_id == original_events[0].operation_id);
    CHECK(replacement_events.empty());
}
