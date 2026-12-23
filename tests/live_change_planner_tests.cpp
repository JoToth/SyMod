#include <catch2/catch_test_macros.hpp>
#include <symod/live_change_planner.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace {

bool convert_artifact_1_to_2(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

bool convert_artifact_2_to_3(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

bool migrate_state_1_to_2(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

bool migrate_state_2_to_3(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

} // namespace

TEST_CASE("live change planner composes artifact and state migration routes") {
    using symod::PluginVersion;
    using symod::ArtifactMigrationTransition;
    using symod::StateEnvelope;
    using symod::StateMigrationTransition;
    using symod::StateSchemaVersion;

    constexpr PluginVersion version_1{1, 0, 0};
    constexpr PluginVersion version_2{2, 0, 0};
    constexpr PluginVersion version_3{3, 0, 0};
    constexpr StateSchemaVersion schema_1{1};
    constexpr StateSchemaVersion schema_2{2};
    constexpr StateSchemaVersion schema_3{3};

    const StateEnvelope state{
        .schema = schema_1,
        .payload = {std::byte{0x11}},
    };

    const std::array reload_transitions{
        ArtifactMigrationTransition{version_1, version_2, convert_artifact_1_to_2},
        ArtifactMigrationTransition{version_2, version_3, convert_artifact_2_to_3},
    };
    const std::array state_transitions{
        StateMigrationTransition{schema_1, schema_2, migrate_state_1_to_2},
        StateMigrationTransition{schema_2, schema_3, migrate_state_2_to_3},
    };

    const symod::LiveChangePlanner planner;
    const auto plan = planner.plan(
        version_1,
        version_3,
        state,
        schema_3,
        reload_transitions,
        state_transitions);

    REQUIRE(plan.has_value());
    REQUIRE(plan->artifact_migration.transitions == std::vector<ArtifactMigrationTransition>{
        ArtifactMigrationTransition{version_1, version_2, convert_artifact_1_to_2},
        ArtifactMigrationTransition{version_2, version_3, convert_artifact_2_to_3},
    });
    REQUIRE(plan->state_migration.transitions == std::vector<StateMigrationTransition>{
        StateMigrationTransition{schema_1, schema_2, migrate_state_1_to_2},
        StateMigrationTransition{schema_2, schema_3, migrate_state_2_to_3},
    });
}

TEST_CASE("live change planner rejects a live change without an artifact route") {
    using symod::PluginVersion;
    using symod::ArtifactMigrationTransition;
    using symod::StateEnvelope;
    using symod::StateMigrationTransition;
    using symod::StateSchemaVersion;

    constexpr PluginVersion version_1{1, 0, 0};
    constexpr PluginVersion version_2{2, 0, 0};
    constexpr PluginVersion version_3{3, 0, 0};
    constexpr StateSchemaVersion schema_1{1};
    constexpr StateSchemaVersion schema_2{2};

    const StateEnvelope state{
        .schema = schema_1,
        .payload = {std::byte{0x11}},
    };

    const std::array reload_transitions{
        ArtifactMigrationTransition{version_1, version_2, convert_artifact_1_to_2},
    };
    const std::array state_transitions{
        StateMigrationTransition{schema_1, schema_2, migrate_state_1_to_2},
    };

    const symod::LiveChangePlanner planner;
    REQUIRE_FALSE(planner.plan(
        version_1,
        version_3,
        state,
        schema_2,
        reload_transitions,
        state_transitions).has_value());
}

TEST_CASE("live change planner rejects a live change without a state migration route") {
    using symod::PluginVersion;
    using symod::ArtifactMigrationTransition;
    using symod::StateEnvelope;
    using symod::StateMigrationTransition;
    using symod::StateSchemaVersion;

    constexpr PluginVersion version_1{1, 0, 0};
    constexpr PluginVersion version_2{2, 0, 0};
    constexpr StateSchemaVersion schema_1{1};
    constexpr StateSchemaVersion schema_2{2};
    constexpr StateSchemaVersion schema_3{3};

    const StateEnvelope state{
        .schema = schema_1,
        .payload = {std::byte{0x11}},
    };

    const std::array reload_transitions{
        ArtifactMigrationTransition{version_1, version_2, convert_artifact_1_to_2},
    };
    const std::array state_transitions{
        StateMigrationTransition{schema_1, schema_2, migrate_state_1_to_2},
    };

    const symod::LiveChangePlanner planner;
    REQUIRE_FALSE(planner.plan(
        version_1,
        version_2,
        state,
        schema_3,
        reload_transitions,
        state_transitions).has_value());
}
