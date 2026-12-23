#include <catch2/catch_test_macros.hpp>
#include <symod/reload_policy.hpp>

TEST_CASE("reload policy describes upgrade same-version and downgrade decisions") {
    using symod::PluginVersion;
    using symod::ReloadDecision;

    const symod::ReloadPolicy upgrade_with_hotfix{
        symod::UpgradeOnly{},
        symod::AllowSameVersionChange{},
    };

    REQUIRE(upgrade_with_hotfix.decide(PluginVersion{1, 2, 0}, PluginVersion{1, 3, 0}) ==
            ReloadDecision::reload);
    REQUIRE(upgrade_with_hotfix.decide(PluginVersion{1, 2, 0}, PluginVersion{1, 2, 0}) ==
            ReloadDecision::reload);
    REQUIRE(upgrade_with_hotfix.decide(PluginVersion{1, 2, 0}, PluginVersion{1, 1, 9}) ==
            ReloadDecision::reject);

    const symod::ReloadPolicy upgrade_only{symod::UpgradeOnly{}};
    REQUIRE(upgrade_only.decide(PluginVersion{1, 2, 0}, PluginVersion{1, 2, 0}) ==
            ReloadDecision::ignore);
}

TEST_CASE("reload policy describes downgrade and exact-version decisions") {
    using symod::PluginVersion;
    using symod::ReloadDecision;

    const symod::ReloadPolicy downgrade_only{symod::DowngradeOnly{}};
    REQUIRE(downgrade_only.decide(PluginVersion{3, 0, 0}, PluginVersion{2, 9, 0}) ==
            ReloadDecision::reload);
    REQUIRE(downgrade_only.decide(PluginVersion{3, 0, 0}, PluginVersion{3, 1, 0}) ==
            ReloadDecision::reject);
    REQUIRE(downgrade_only.decide(PluginVersion{3, 0, 0}, PluginVersion{3, 0, 0}) ==
            ReloadDecision::ignore);

    const symod::ReloadPolicy downgrade_with_hotfix{
        symod::DowngradeOnly{},
        symod::AllowSameVersionChange{},
    };
    REQUIRE(downgrade_with_hotfix.decide(PluginVersion{3, 0, 0}, PluginVersion{3, 0, 0}) ==
            ReloadDecision::reload);

    const symod::ReloadPolicy exact{symod::ExactVersion{PluginVersion{2, 4, 0}}};
    REQUIRE(exact.decide(PluginVersion{2, 0, 0}, PluginVersion{2, 4, 0}) == ReloadDecision::reload);
    REQUIRE(exact.decide(PluginVersion{2, 0, 0}, PluginVersion{2, 5, 0}) == ReloadDecision::reject);
    REQUIRE(exact.decide(PluginVersion{2, 4, 0}, PluginVersion{2, 4, 0}) == ReloadDecision::ignore);
}
