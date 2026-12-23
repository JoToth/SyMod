#include <catch2/catch_test_macros.hpp>
#include <symod/live_change_host.hpp>

#include <cstddef>
#include <vector>

TEST_CASE("live change host commits a prepared snapshot only from the expected runtime state") {
    using symod::LiveChangeHost;
    using symod::LiveChangeSnapshot;
    using symod::PluginVersion;
    using symod::StateEnvelope;
    using symod::StateSchemaVersion;

    constexpr PluginVersion version_1{1, 0, 0};
    constexpr PluginVersion version_2{2, 0, 0};
    constexpr PluginVersion version_3{3, 0, 0};
    constexpr StateSchemaVersion schema_1{1};
    constexpr StateSchemaVersion schema_2{2};
    constexpr StateSchemaVersion schema_3{3};

    const LiveChangeSnapshot original{
        .version = version_1,
        .artifact = {std::byte{0x11}},
        .state = StateEnvelope{
            .schema = schema_1,
            .payload = {std::byte{0x44}},
        },
    };
    const LiveChangeSnapshot changed{
        .version = version_2,
        .artifact = {std::byte{0x11}, std::byte{0x22}},
        .state = StateEnvelope{
            .schema = schema_2,
            .payload = {std::byte{0x44}, std::byte{0x33}},
        },
    };

    LiveChangeHost host{original};
    REQUIRE(host.snapshot().version == version_1);
    REQUIRE(host.snapshot().artifact == std::vector<std::byte>{std::byte{0x11}});
    REQUIRE(host.snapshot().state.schema == schema_1);
    REQUIRE(host.snapshot().state.payload == std::vector<std::byte>{std::byte{0x44}});

    REQUIRE(host.commit(original, changed));
    REQUIRE(host.snapshot().version == version_2);
    REQUIRE(host.snapshot().artifact == std::vector<std::byte>{std::byte{0x11}, std::byte{0x22}});
    REQUIRE(host.snapshot().state.schema == schema_2);
    REQUIRE(host.snapshot().state.payload == std::vector<std::byte>{std::byte{0x44}, std::byte{0x33}});

    const LiveChangeSnapshot stale_replacement{
        .version = version_3,
        .artifact = {std::byte{0x55}},
        .state = StateEnvelope{
            .schema = schema_3,
            .payload = {std::byte{0x66}},
        },
    };

    REQUIRE_FALSE(host.commit(original, stale_replacement));
    REQUIRE(host.snapshot().version == version_2);
    REQUIRE(host.snapshot().artifact == std::vector<std::byte>{std::byte{0x11}, std::byte{0x22}});
    REQUIRE(host.snapshot().state.schema == schema_2);
    REQUIRE(host.snapshot().state.payload == std::vector<std::byte>{std::byte{0x44}, std::byte{0x33}});
}
