#pragma once

#include <concepts>
#include <optional>
#include <span>
#include <vector>

namespace symod::detail {

template <typename Strategy, typename Node, typename Transition>
concept PlanningStrategy = requires(
    const Strategy& strategy,
    Node current,
    Node target,
    std::span<const Transition> available_transitions) {
    {
        strategy.find_route(current, target, available_transitions)
    } -> std::same_as<std::optional<std::vector<Transition>>>;
};

} // namespace symod::detail
