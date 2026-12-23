#include <symod/live_change_planner.hpp>

#include <utility>

namespace symod {

std::optional<LiveChangePlan> LiveChangePlanner::plan(
    PluginVersion current_version,
    PluginVersion target_version,
    const StateEnvelope& state,
    StateSchemaVersion target_schema,
    std::span<const ArtifactMigrationTransition> available_artifact_migrations,
    std::span<const StateMigrationTransition> available_state_transitions) const {
    const ArtifactMigrationPlanner artifact_migration_planner;
    const auto artifact_migration = artifact_migration_planner.plan(
        current_version,
        target_version,
        available_artifact_migrations);
    if (!artifact_migration) {
        return std::nullopt;
    }

    const StateMigrationPlanner state_migration_planner;
    const auto state_migration = state_migration_planner.plan(
        state,
        target_schema,
        available_state_transitions);
    if (!state_migration) {
        return std::nullopt;
    }

    return LiveChangePlan{
        .artifact_migration = std::move(*artifact_migration),
        .state_migration = std::move(*state_migration),
    };
}

} // namespace symod
