#pragma once

#include <algorithm>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace symod::detail {

class BreadthFirstPlanningStrategy final {
public:
    template <typename Node, typename Transition>
    [[nodiscard]] std::optional<std::vector<Transition>> find_route(
        Node current,
        Node target,
        std::span<const Transition> available_transitions) const {
        struct RouteCandidate final {
            Node node;
            std::vector<Transition> transitions;
        };

        std::vector<RouteCandidate> frontier{{current, {}}};
        std::vector<Node> visited{current};

        for (std::size_t next_candidate = 0; next_candidate < frontier.size(); ++next_candidate) {
            const auto candidate = frontier[next_candidate];

            for (const auto& transition : available_transitions) {
                const auto already_visited = std::ranges::find(visited, transition.to) != visited.end();
                if (transition.from != candidate.node || already_visited) {
                    continue;
                }

                auto route = candidate.transitions;
                route.push_back(transition);

                if (transition.to == target) {
                    return route;
                }

                visited.push_back(transition.to);
                frontier.push_back(RouteCandidate{transition.to, std::move(route)});
            }
        }

        return std::nullopt;
    }
};

} // namespace symod::detail
