#include <catch2/catch_test_macros.hpp>
#include <symod/live_change_orchestrator.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

TEST_CASE("live change orchestrator plans executes and commits atomically") {
    using symod::LiveChangeHost;
    using symod::LiveChangeOrchestrator;
    using symod::LiveChangeSnapshot;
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

    const auto convert_artifact = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) {
        destination.assign(source.begin(), source.end());
        destination.push_back(std::byte{0x22});
        return true;
    };
    const auto fail_artifact = +[](std::span<const std::byte>, std::vector<std::byte>&) {
        return false;
    };
    const auto migrate_state = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) {
        destination.assign(source.begin(), source.end());
        destination.push_back(std::byte{0x33});
        return true;
    };

    const LiveChangeSnapshot original{
        .version = version_1,
        .artifact = {std::byte{0x11}},
        .state = StateEnvelope{
            .schema = schema_1,
            .payload = {std::byte{0x44}},
        },
    };
    const std::array successful_reload{
        ArtifactMigrationTransition{version_1, version_2, convert_artifact},
    };
    const std::array successful_state{
        StateMigrationTransition{schema_1, schema_2, migrate_state},
    };

    const LiveChangeOrchestrator orchestrator;
    LiveChangeHost host{original};

    REQUIRE(orchestrator.apply(
        host,
        original,
        version_2,
        schema_2,
        successful_reload,
        successful_state));
    REQUIRE(host.snapshot().version == version_2);
    REQUIRE(host.snapshot().artifact == std::vector<std::byte>{std::byte{0x11}, std::byte{0x22}});
    REQUIRE(host.snapshot().state.schema == schema_2);
    REQUIRE(host.snapshot().state.payload == std::vector<std::byte>{std::byte{0x44}, std::byte{0x33}});

    const LiveChangeSnapshot committed = host.snapshot();
    const std::array incomplete_reload{
        ArtifactMigrationTransition{version_2, version_3, convert_artifact},
    };
    REQUIRE_FALSE(orchestrator.apply(
        host,
        committed,
        version_1,
        schema_2,
        incomplete_reload,
        successful_state));
    REQUIRE(host.snapshot().version == version_2);
    REQUIRE(host.snapshot().artifact == committed.artifact);
    REQUIRE(host.snapshot().state.schema == schema_2);
    REQUIRE(host.snapshot().state.payload == committed.state.payload);

    const std::array failing_reload{
        ArtifactMigrationTransition{version_2, version_3, fail_artifact},
    };
    const std::array state_2_to_3{
        StateMigrationTransition{schema_2, schema_3, migrate_state},
    };
    REQUIRE_FALSE(orchestrator.apply(
        host,
        committed,
        version_3,
        schema_3,
        failing_reload,
        state_2_to_3));
    REQUIRE(host.snapshot().version == version_2);
    REQUIRE(host.snapshot().artifact == committed.artifact);
    REQUIRE(host.snapshot().state.schema == schema_2);
    REQUIRE(host.snapshot().state.payload == committed.state.payload);

    LiveChangeHost advanced_host{original};
    REQUIRE(advanced_host.commit(original, committed));
    REQUIRE_FALSE(orchestrator.apply(
        advanced_host,
        original,
        version_2,
        schema_2,
        successful_reload,
        successful_state));
    REQUIRE(advanced_host.snapshot().version == version_2);
    REQUIRE(advanced_host.snapshot().artifact == committed.artifact);
    REQUIRE(advanced_host.snapshot().state.schema == schema_2);
    REQUIRE(advanced_host.snapshot().state.payload == committed.state.payload);
}
