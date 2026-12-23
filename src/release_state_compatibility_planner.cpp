#include <symod/release_state_compatibility_planner.hpp>

#include <utility>

namespace symod {

std::optional<ReleaseStateCompatibilityPlan> ReleaseStateCompatibilityPlanner::plan(
    const Plugin& capability_provider,
    PluginVersion current_release,
    PluginVersion target_release,
    std::span<const PluginVersion> available_releases,
    const StateEnvelope& state,
    StateSchemaVersion target_schema,
    std::span<const StateMigrationTransition> available_state_transitions) const {
    const ReleaseCompatibilityPlanner release_planner;
    auto release_plan = release_planner.plan(
        capability_provider,
        current_release,
        target_release,
        available_releases);
    if (!release_plan.has_value()) {
        return std::nullopt;
    }

    const StateMigrationPlanner state_planner;
    auto state_plan = state_planner.plan(
        state,
        target_schema,
        available_state_transitions);
    if (!state_plan.has_value()) {
        return std::nullopt;
    }

    return ReleaseStateCompatibilityPlan{
        .release = std::move(*release_plan),
        .state = std::move(*state_plan),
    };
}

} // namespace symod
