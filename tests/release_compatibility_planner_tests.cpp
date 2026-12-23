#include <catch2/catch_test_macros.hpp>
#include <symod/release_compatibility_planner.hpp>

#include <array>
#include <vector>

TEST_CASE("release compatibility planner finds directed multi-hop routes from plugin capabilities") {
    using symod::PluginVersion;
    using symod::ReleaseCompatibilityTransition;

    const auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    const symod::ReleaseCompatibilityPlanner planner;

    constexpr PluginVersion v2_1{2, 1, 0};
    constexpr PluginVersion v2_3{2, 3, 0};
    constexpr PluginVersion v2_4{2, 4, 0};
    constexpr PluginVersion v2_5{2, 5, 0};
    const std::array known_versions{v2_1, v2_3, v2_4, v2_5};

    SECTION("shortest upgrade route crosses a compatibility cycle safely") {
        const auto plan = planner.plan(plugin, v2_3, v2_5, known_versions);

        REQUIRE(plan.has_value());
        CHECK(plan->transitions == std::vector<ReleaseCompatibilityTransition>{
            {v2_3, v2_4},
            {v2_4, v2_5},
        });
    }

    SECTION("direct downgrade remains directional") {
        const auto plan = planner.plan(plugin, v2_4, v2_3, known_versions);

        REQUIRE(plan.has_value());
        CHECK(plan->transitions == std::vector<ReleaseCompatibilityTransition>{{v2_4, v2_3}});
    }

    SECTION("already-current target is a no-op") {
        const auto plan = planner.plan(plugin, v2_4, v2_4, known_versions);

        REQUIRE(plan.has_value());
        CHECK(plan->transitions.empty());
    }

    SECTION("unsupported reverse path is unreachable") {
        CHECK_FALSE(planner.plan(plugin, v2_5, v2_3, known_versions).has_value());
    }

    SECTION("unrelated old version remains unreachable") {
        CHECK_FALSE(planner.plan(plugin, v2_1, v2_5, known_versions).has_value());
    }
}
