#include <symod/release_compatibility_planner.hpp>

#include <symod/detail/breadth_first_planning_strategy.hpp>
#include <symod/detail/route_planner.hpp>

#include <utility>
#include <vector>

namespace symod {

std::optional<ReleaseCompatibilityPlan> ReleaseCompatibilityPlanner::plan(
    const Plugin& capability_provider,
    PluginVersion current,
    PluginVersion target,
    std::span<const PluginVersion> available_versions) const {
    std::vector<ReleaseCompatibilityTransition> transitions;
    transitions.reserve(available_versions.size() * available_versions.size());

    for (const auto from : available_versions) {
        for (const auto to : available_versions) {
            if (from == to || !capability_provider.supports_release_transition(from, to)) {
                continue;
            }

            transitions.push_back(ReleaseCompatibilityTransition{from, to});
        }
    }

    auto route = detail::plan_route(
        current,
        target,
        transitions,
        detail::BreadthFirstPlanningStrategy{});

    if (!route.has_value()) {
        return std::nullopt;
    }

    return ReleaseCompatibilityPlan{std::move(*route)};
}

} // namespace symod
