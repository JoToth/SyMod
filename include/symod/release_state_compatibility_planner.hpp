#pragma once

#include <optional>
#include <span>

#include <symod/plugin.hpp>
#include <symod/plugin_version.hpp>
#include <symod/release_compatibility_planner.hpp>
#include <symod/state_migration_planner.hpp>

namespace symod {

struct ReleaseStateCompatibilityPlan final {
    ReleaseCompatibilityPlan release;
    StateMigrationPlan state;
};

class ReleaseStateCompatibilityPlanner final {
public:
    [[nodiscard]] std::optional<ReleaseStateCompatibilityPlan> plan(
        const Plugin& capability_provider,
        PluginVersion current_release,
        PluginVersion target_release,
        std::span<const PluginVersion> available_releases,
        const StateEnvelope& state,
        StateSchemaVersion target_schema,
        std::span<const StateMigrationTransition> available_state_transitions) const;
};

} // namespace symod
