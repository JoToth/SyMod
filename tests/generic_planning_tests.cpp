#include <catch2/catch_test_macros.hpp>
#include <symod/detail/breadth_first_planning_strategy.hpp>
#include <symod/detail/route_planner.hpp>

#include <array>
#include <optional>
#include <span>
#include <vector>

namespace {

struct Transition final {
    int from{};
    int to{};
    int id{};

    friend bool operator==(const Transition&, const Transition&) = default;
};

struct RejectingStrategy final {
    mutable bool called{false};

    std::optional<std::vector<Transition>> find_route(
        int,
        int,
        std::span<const Transition>) const {
        called = true;
        return std::nullopt;
    }
};

struct DirectOnlyStrategy final {
    std::optional<std::vector<Transition>> find_route(
        int current,
        int target,
        std::span<const Transition> transitions) const {
        for (const auto& transition : transitions) {
            if (transition.from == current && transition.to == target) {
                return std::vector<Transition>{transition};
            }
        }
        return std::nullopt;
    }
};

} // namespace

TEST_CASE("generic route planner accepts a no-op route without invoking the strategy") {
    const std::array<Transition, 0> transitions{};
    RejectingStrategy strategy;

    const auto route = symod::detail::plan_route(7, 7, transitions, strategy);

    REQUIRE(route.has_value());
    REQUIRE(route->empty());
    REQUIRE_FALSE(strategy.called);
}

TEST_CASE("breadth-first planning strategy finds a shortest multi-hop route") {
    const std::array transitions{
        Transition{1, 2, 12},
        Transition{2, 3, 23},
        Transition{3, 5, 35},
        Transition{1, 4, 14},
        Transition{4, 5, 45},
    };

    const auto route = symod::detail::plan_route(
        1,
        5,
        transitions,
        symod::detail::BreadthFirstPlanningStrategy{});

    REQUIRE(route == std::optional<std::vector<Transition>>{
        std::vector<Transition>{Transition{1, 4, 14}, Transition{4, 5, 45}}});
}

TEST_CASE("breadth-first planning strategy reports an unreachable target") {
    const std::array transitions{
        Transition{1, 2, 12},
        Transition{2, 3, 23},
    };

    REQUIRE_FALSE(symod::detail::plan_route(
        1,
        9,
        transitions,
        symod::detail::BreadthFirstPlanningStrategy{}).has_value());
}

TEST_CASE("breadth-first planning strategy handles cycles without revisiting nodes") {
    const std::array transitions{
        Transition{1, 2, 12},
        Transition{2, 1, 21},
        Transition{2, 3, 23},
        Transition{3, 2, 32},
        Transition{3, 4, 34},
    };

    const auto route = symod::detail::plan_route(
        1,
        4,
        transitions,
        symod::detail::BreadthFirstPlanningStrategy{});

    REQUIRE(route == std::optional<std::vector<Transition>>{
        std::vector<Transition>{Transition{1, 2, 12}, Transition{2, 3, 23}, Transition{3, 4, 34}}});
}

TEST_CASE("generic route planner accepts a substitutable non-BFS planning strategy") {
    const std::array transitions{
        Transition{1, 2, 12},
        Transition{2, 3, 23},
        Transition{1, 3, 13},
    };

    const auto route = symod::detail::plan_route(1, 3, transitions, DirectOnlyStrategy{});

    REQUIRE(route == std::optional<std::vector<Transition>>{
        std::vector<Transition>{Transition{1, 3, 13}}});
}
