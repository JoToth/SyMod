#include <symod/state_migration_planner.hpp>

#include <symod/detail/breadth_first_planning_strategy.hpp>
#include <symod/detail/route_planner.hpp>

#include <utility>

namespace symod {

std::optional<StateMigrationPlan> StateMigrationPlanner::plan(
    const StateEnvelope& state,
    StateSchemaVersion target_schema,
    std::span<const StateMigrationTransition> available_transitions) const {
    auto route = detail::plan_route(
        state.schema,
        target_schema,
        available_transitions,
        detail::BreadthFirstPlanningStrategy{});

    if (!route.has_value()) {
        return std::nullopt;
    }

    return StateMigrationPlan{std::move(*route)};
}

} // namespace symod
