#include <catch2/catch_test_macros.hpp>
#include <symod/release_state_compatibility_planner.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace {

bool migrate_schema_1_to_2(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

bool migrate_schema_2_to_3(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

} // namespace

TEST_CASE("release and state compatibility planning requires both routes to be feasible") {
    using symod::PluginVersion;
    using symod::ReleaseCompatibilityTransition;
    using symod::StateEnvelope;
    using symod::StateMigrationTransition;
    using symod::StateSchemaVersion;

    const auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    const symod::ReleaseStateCompatibilityPlanner planner;

    constexpr PluginVersion v2_1{2, 1, 0};
    constexpr PluginVersion v2_3{2, 3, 0};
    constexpr PluginVersion v2_4{2, 4, 0};
    constexpr PluginVersion v2_5{2, 5, 0};
    const std::array known_releases{v2_1, v2_3, v2_4, v2_5};

    constexpr StateSchemaVersion schema_1{1};
    constexpr StateSchemaVersion schema_2{2};
    constexpr StateSchemaVersion schema_3{3};
    const StateEnvelope state{
        .schema = schema_1,
        .payload = {std::byte{0x42}},
    };
    const std::array state_transitions{
        StateMigrationTransition{schema_1, schema_2, migrate_schema_1_to_2},
        StateMigrationTransition{schema_2, schema_3, migrate_schema_2_to_3},
    };

    SECTION("release and schema routes compose into one feasibility plan") {
        const auto plan = planner.plan(
            plugin,
            v2_3,
            v2_5,
            known_releases,
            state,
            schema_3,
            state_transitions);

        REQUIRE(plan.has_value());
        CHECK(plan->release.transitions == std::vector<ReleaseCompatibilityTransition>{
            {v2_3, v2_4},
            {v2_4, v2_5},
        });
        CHECK(plan->state.transitions == std::vector<StateMigrationTransition>{
            {schema_1, schema_2, migrate_schema_1_to_2},
            {schema_2, schema_3, migrate_schema_2_to_3},
        });
    }

    SECTION("missing release compatibility rejects an otherwise migratable state") {
        CHECK_FALSE(planner.plan(
            plugin,
            v2_1,
            v2_5,
            known_releases,
            state,
            schema_3,
            state_transitions).has_value());
    }

    SECTION("missing state-schema route rejects an otherwise compatible release") {
        const std::array only_first_schema_step{
            StateMigrationTransition{schema_1, schema_2, migrate_schema_1_to_2},
        };

        CHECK_FALSE(planner.plan(
            plugin,
            v2_3,
            v2_5,
            known_releases,
            state,
            schema_3,
            only_first_schema_step).has_value());
    }

    SECTION("already-current release and schema compose as an empty plan") {
        const StateEnvelope current_state{
            .schema = schema_3,
            .payload = {std::byte{0x42}},
        };

        const auto plan = planner.plan(
            plugin,
            v2_4,
            v2_4,
            known_releases,
            current_state,
            schema_3,
            state_transitions);

        REQUIRE(plan.has_value());
        CHECK(plan->release.transitions.empty());
        CHECK(plan->state.transitions.empty());
    }
}
