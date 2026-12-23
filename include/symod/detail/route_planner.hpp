#pragma once

#include <optional>
#include <ranges>
#include <span>
#include <type_traits>
#include <vector>

#include <symod/detail/planning_strategy.hpp>

namespace symod::detail {

template <typename Node, std::ranges::contiguous_range TransitionRange, typename Strategy>
    requires std::ranges::sized_range<TransitionRange>
[[nodiscard]] auto plan_route(
    Node current,
    Node target,
    const TransitionRange& available_transitions,
    const Strategy& strategy)
    -> std::optional<std::vector<std::remove_cv_t<std::ranges::range_value_t<TransitionRange>>>> {
    using Transition = std::remove_cv_t<std::ranges::range_value_t<TransitionRange>>;

    static_assert(PlanningStrategy<Strategy, Node, Transition>);

    if (current == target) {
        return std::vector<Transition>{};
    }

    const auto transitions = std::span<const Transition>{
        std::ranges::data(available_transitions),
        std::ranges::size(available_transitions)};

    return strategy.find_route(current, target, transitions);
}

} // namespace symod::detail
