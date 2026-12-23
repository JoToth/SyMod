#include <symod/event_sink.hpp>
#include <symod/live_change_host.hpp>
#include <symod/live_change_orchestrator.hpp>
#include <symod/state_migration_executor.hpp>

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace {

class RecordingSink final : public symod::EventSink {
public:
    void emit(const symod::Event& event) noexcept override { events.push_back(event); }
    std::vector<symod::Event> events;
};

bool copy_bytes(std::span<const std::byte> source, std::vector<std::byte>& destination) {
    destination.assign(source.begin(), source.end());
    return true;
}

} // namespace

int main() {
    constexpr symod::PluginVersion version_1{1, 0, 0};
    constexpr symod::PluginVersion version_2{2, 0, 0};
    constexpr symod::StateSchemaVersion schema_1{1};
    constexpr symod::StateSchemaVersion schema_2{2};

    auto sink = std::make_shared<RecordingSink>();

    const symod::StateEnvelope state{schema_1, {std::byte{0x11}}};
    const symod::StateMigrationPlan migration_plan{{
        symod::StateMigrationTransition{schema_1, schema_2, copy_bytes},
    }};
    const symod::StateMigrationExecutor migration_executor{sink};
    if (!migration_executor.execute(state, migration_plan).has_value()) return 2;

    const symod::LiveChangeSnapshot original{version_1, {std::byte{0x44}}, state};
    symod::LiveChangeHost host{original};
    const std::array reload_transitions{
        symod::ArtifactMigrationTransition{version_1, version_2, copy_bytes},
    };
    const std::array state_transitions{
        symod::StateMigrationTransition{schema_1, schema_2, copy_bytes},
    };
    const symod::LiveChangeOrchestrator orchestrator{sink};
    if (!orchestrator.apply(host, original, version_2, schema_2, reload_transitions, state_transitions)) return 3;

    if (sink->events.size() != 4) return 4;
    const auto migration_id = sink->events[0].operation_id;
    const auto live_change_id = sink->events[2].operation_id;
    if (migration_id == 0 || live_change_id == 0) return 5;
    if (migration_id == live_change_id) return 1;
    return 0;
}
