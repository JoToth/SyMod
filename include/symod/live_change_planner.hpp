#pragma once

#include <optional>
#include <span>

#include <symod/artifact_migration_planner.hpp>
#include <symod/state_migration_planner.hpp>

namespace symod {

struct LiveChangePlan final {
    ArtifactMigrationPlan artifact_migration;
    StateMigrationPlan state_migration;
};

class LiveChangePlanner final {
public:
    [[nodiscard]] std::optional<LiveChangePlan> plan(
        PluginVersion current_version,
        PluginVersion target_version,
        const StateEnvelope& state,
        StateSchemaVersion target_schema,
        std::span<const ArtifactMigrationTransition> available_artifact_migrations,
        std::span<const StateMigrationTransition> available_state_transitions) const;
};

} // namespace symod
