#include <catch2/catch_test_macros.hpp>
#include <symod/live_change_executor.hpp>

#include <cstddef>
#include <span>
#include <vector>

TEST_CASE("live change executor applies artifact and state plans atomically") {
    using symod::LiveChangeExecutor;
    using symod::LiveChangePlan;
    using symod::LiveChangeSnapshot;
    using symod::PluginVersion;
    using symod::ArtifactMigrationPlan;
    using symod::ArtifactMigrationTransition;
    using symod::StateEnvelope;
    using symod::StateMigrationPlan;
    using symod::StateMigrationTransition;
    using symod::StateSchemaVersion;

    constexpr PluginVersion version_1{1, 0, 0};
    constexpr PluginVersion version_2{2, 0, 0};
    constexpr StateSchemaVersion schema_1{1};
    constexpr StateSchemaVersion schema_2{2};

    const auto convert_artifact = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) {
        destination.assign(source.begin(), source.end());
        destination.push_back(std::byte{0x22});
        return true;
    };
    const auto migrate_state = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) {
        destination.assign(source.begin(), source.end());
        destination.push_back(std::byte{0x33});
        return true;
    };
    const auto fail_artifact = +[](std::span<const std::byte>, std::vector<std::byte>&) {
        return false;
    };
    const auto fail_state = +[](std::span<const std::byte>, std::vector<std::byte>&) {
        return false;
    };

    const LiveChangeSnapshot original{
        .version = version_1,
        .artifact = {std::byte{0x11}},
        .state = StateEnvelope{
            .schema = schema_1,
            .payload = {std::byte{0x44}},
        },
    };

    const LiveChangePlan successful_plan{
        .artifact_migration = ArtifactMigrationPlan{{ArtifactMigrationTransition{version_1, version_2, convert_artifact}}},
        .state_migration = StateMigrationPlan{{StateMigrationTransition{schema_1, schema_2, migrate_state}}},
    };

    const LiveChangeExecutor executor;
    const auto changed = executor.execute(original, successful_plan);

    REQUIRE(changed.has_value());
    REQUIRE(changed->version == version_2);
    REQUIRE(changed->artifact == std::vector<std::byte>{std::byte{0x11}, std::byte{0x22}});
    REQUIRE(changed->state.schema == schema_2);
    REQUIRE(changed->state.payload == std::vector<std::byte>{std::byte{0x44}, std::byte{0x33}});
    REQUIRE(original.version == version_1);
    REQUIRE(original.artifact == std::vector<std::byte>{std::byte{0x11}});
    REQUIRE(original.state.schema == schema_1);
    REQUIRE(original.state.payload == std::vector<std::byte>{std::byte{0x44}});

    const LiveChangePlan failing_artifact_plan{
        .artifact_migration = ArtifactMigrationPlan{{ArtifactMigrationTransition{version_1, version_2, fail_artifact}}},
        .state_migration = StateMigrationPlan{{StateMigrationTransition{schema_1, schema_2, migrate_state}}},
    };

    REQUIRE_FALSE(executor.execute(original, failing_artifact_plan).has_value());
    REQUIRE(original.version == version_1);
    REQUIRE(original.artifact == std::vector<std::byte>{std::byte{0x11}});
    REQUIRE(original.state.schema == schema_1);
    REQUIRE(original.state.payload == std::vector<std::byte>{std::byte{0x44}});

    const LiveChangePlan failing_plan{
        .artifact_migration = ArtifactMigrationPlan{{ArtifactMigrationTransition{version_1, version_2, convert_artifact}}},
        .state_migration = StateMigrationPlan{{StateMigrationTransition{schema_1, schema_2, fail_state}}},
    };

    REQUIRE_FALSE(executor.execute(original, failing_plan).has_value());
    REQUIRE(original.version == version_1);
    REQUIRE(original.artifact == std::vector<std::byte>{std::byte{0x11}});
    REQUIRE(original.state.schema == schema_1);
    REQUIRE(original.state.payload == std::vector<std::byte>{std::byte{0x44}});
}
