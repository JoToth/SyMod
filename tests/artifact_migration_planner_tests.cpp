#include <catch2/catch_test_macros.hpp>
#include <symod/artifact_migration_planner.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace {

bool convert_1_0_to_1_5(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

bool convert_1_5_to_2_0(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

bool convert_2_0_to_3_0(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

} // namespace

TEST_CASE("reload planner finds a route through converter-backed intermediate transitions") {
    using symod::PluginVersion;
    using symod::ArtifactMigrationTransition;

    constexpr PluginVersion v1_0{1, 0, 0};
    constexpr PluginVersion v1_5{1, 5, 0};
    constexpr PluginVersion v2_0{2, 0, 0};
    constexpr PluginVersion v3_0{3, 0, 0};

    const std::array available_transitions{
        ArtifactMigrationTransition{v1_0, v1_5, convert_1_0_to_1_5},
        ArtifactMigrationTransition{v1_5, v2_0, convert_1_5_to_2_0},
        ArtifactMigrationTransition{v2_0, v3_0, convert_2_0_to_3_0},
    };

    const symod::ArtifactMigrationPlanner planner;
    const auto plan = planner.plan(v1_0, v3_0, available_transitions);

    REQUIRE(plan.has_value());
    REQUIRE(plan->transitions == std::vector<ArtifactMigrationTransition>{
        ArtifactMigrationTransition{v1_0, v1_5, convert_1_0_to_1_5},
        ArtifactMigrationTransition{v1_5, v2_0, convert_1_5_to_2_0},
        ArtifactMigrationTransition{v2_0, v3_0, convert_2_0_to_3_0},
    });
}

TEST_CASE("reload planner reports no plan when the target is unreachable") {
    using symod::PluginVersion;
    using symod::ArtifactMigrationTransition;

    constexpr PluginVersion v1_0{1, 0, 0};
    constexpr PluginVersion v1_5{1, 5, 0};
    constexpr PluginVersion v2_0{2, 0, 0};
    constexpr PluginVersion v3_0{3, 0, 0};

    const std::array available_transitions{
        ArtifactMigrationTransition{v1_0, v1_5, convert_1_0_to_1_5},
        ArtifactMigrationTransition{v1_5, v2_0, convert_1_5_to_2_0},
    };

    const symod::ArtifactMigrationPlanner planner;

    REQUIRE_FALSE(planner.plan(v1_0, v3_0, available_transitions).has_value());
}

TEST_CASE("reload planner accepts an already-current target as an empty plan") {
    using symod::PluginVersion;
    using symod::ArtifactMigrationTransition;

    constexpr PluginVersion current{2, 0, 0};
    const std::array<ArtifactMigrationTransition, 0> no_transitions{};

    const symod::ArtifactMigrationPlanner planner;
    const auto plan = planner.plan(current, current, no_transitions);

    REQUIRE(plan.has_value());
    REQUIRE(plan->transitions.empty());
}
