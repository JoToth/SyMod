#include <symod/artifact_migration_planner.hpp>

#include <symod/detail/breadth_first_planning_strategy.hpp>
#include <symod/detail/route_planner.hpp>

#include <utility>

namespace symod {

std::optional<ArtifactMigrationPlan> ArtifactMigrationPlanner::plan(
    PluginVersion current,
    PluginVersion target,
    std::span<const ArtifactMigrationTransition> available_transitions) const {
    auto route = detail::plan_route(
        current,
        target,
        available_transitions,
        detail::BreadthFirstPlanningStrategy{});

    if (!route.has_value()) {
        return std::nullopt;
    }

    return ArtifactMigrationPlan{std::move(*route)};
}

} // namespace symod
