#include <symod/event_sink.hpp>
#include <symod/live_change_host.hpp>
#include <symod/live_change_orchestrator.hpp>
#include <symod/plugin_manager.hpp>
#include <symod/state_migration_executor.hpp>

#include <array>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace {

std::string_view lifecycle_operation_name(symod::LifecycleOperation operation) noexcept {
    switch (operation) {
    case symod::LifecycleOperation::load:
        return "load";
    case symod::LifecycleOperation::start:
        return "start";
    case symod::LifecycleOperation::reload:
        return "reload";
    case symod::LifecycleOperation::reload_stateful:
        return "reload_stateful";
    case symod::LifecycleOperation::unload:
        return "unload";
    case symod::LifecycleOperation::shutdown:
        return "shutdown";
    }
    return "unknown";
}

std::string_view outcome_name(symod::EventOutcome outcome) noexcept {
    switch (outcome) {
    case symod::EventOutcome::started:
        return "started";
    case symod::EventOutcome::succeeded:
        return "succeeded";
    case symod::EventOutcome::failed:
        return "failed";
    }
    return "unknown";
}

class TimelineSink final : public symod::EventSink {
public:
    void emit(const symod::Event& event) noexcept override {
        try {
            switch (event.kind) {
            case symod::EventKind::lifecycle:
                std::cout << "lifecycle " << lifecycle_operation_name(event.operation) << ' '
                          << outcome_name(event.outcome) << " plugin=" << event.plugin_id
                          << " operation_id=" << event.operation_id;
                break;
            case symod::EventKind::state_migration:
                std::cout << "state_migration execute " << outcome_name(event.outcome)
                          << " operation_id=" << event.operation_id;
                break;
            case symod::EventKind::live_change:
                std::cout << "live_change apply " << outcome_name(event.outcome)
                          << " operation_id=" << event.operation_id;
                break;
            }

            if (event.duration.has_value()) {
                std::cout << " duration_ns=" << event.duration->count();
            }
            std::cout << '\n';

            if (event.failure.has_value()) {
                std::cout << "failure category=" << event.failure->category
                          << " detail=" << event.failure->detail << '\n';
            }
        } catch (...) {
            // Observability must never interfere with the operation being observed.
        }
    }
};

bool migrate_state(std::span<const std::byte> source, std::vector<std::byte>& destination) {
    destination.assign(source.begin(), source.end());
    destination.push_back(std::byte{0x22});
    return true;
}

bool convert_artifact(std::span<const std::byte> source, std::vector<std::byte>& destination) {
    destination.assign(source.begin(), source.end());
    destination.push_back(std::byte{0x33});
    return true;
}

void demonstrate_healthy_lifecycle(const std::filesystem::path& plugin_path, const std::shared_ptr<symod::EventSink>& sink) {
    symod::PluginManager manager;
    manager.set_event_sink(sink);
    manager.load(plugin_path);
    manager.start("symod.example.healthy");
    manager.shutdown();
}

void demonstrate_failure_and_recovery(const std::filesystem::path& plugin_path, const std::shared_ptr<symod::EventSink>& sink) {
    symod::PluginManager manager;
    manager.set_event_sink(sink);
    manager.load(plugin_path);

    try {
        manager.start("symod.example.failing-start");
    } catch (const symod::PluginLifecycleError&) {
        manager.unload("symod.example.failing-start");
        std::cout << "recovery unload succeeded plugin=symod.example.failing-start\n";
    }
}

void demonstrate_state_migration(const std::shared_ptr<symod::EventSink>& sink) {
    constexpr symod::StateSchemaVersion schema_1{1};
    constexpr symod::StateSchemaVersion schema_2{2};

    const symod::StateEnvelope state{
        .schema = schema_1,
        .payload = {std::byte{0x11}},
    };
    const symod::StateMigrationPlan plan{{
        symod::StateMigrationTransition{schema_1, schema_2, migrate_state},
    }};

    const symod::StateMigrationExecutor executor{sink};
    if (!executor.execute(state, plan).has_value()) {
        throw std::runtime_error{"state migration example failed"};
    }
}

void demonstrate_live_change(const std::shared_ptr<symod::EventSink>& sink) {
    constexpr symod::PluginVersion version_1{1, 0, 0};
    constexpr symod::PluginVersion version_2{2, 0, 0};
    constexpr symod::StateSchemaVersion schema_1{1};
    constexpr symod::StateSchemaVersion schema_2{2};

    const symod::LiveChangeSnapshot original{
        .version = version_1,
        .artifact = {std::byte{0x44}},
        .state = {
            .schema = schema_1,
            .payload = {std::byte{0x55}},
        },
    };
    symod::LiveChangeHost host{original};

    const std::array reload_transitions{
        symod::ArtifactMigrationTransition{version_1, version_2, convert_artifact},
    };
    const std::array state_transitions{
        symod::StateMigrationTransition{schema_1, schema_2, migrate_state},
    };

    const symod::LiveChangeOrchestrator orchestrator{sink};
    if (!orchestrator.apply(
            host,
            original,
            version_2,
            schema_2,
            reload_transitions,
            state_transitions)) {
        throw std::runtime_error{"live change example failed"};
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: symod_observability_timeline <healthy-plugin> <failing-plugin>\n";
        return 2;
    }

    try {
        const auto sink = std::make_shared<TimelineSink>();
        demonstrate_healthy_lifecycle(std::filesystem::path{argv[1]}, sink);
        demonstrate_failure_and_recovery(std::filesystem::path{argv[2]}, sink);
        demonstrate_state_migration(sink);
        demonstrate_live_change(sink);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
