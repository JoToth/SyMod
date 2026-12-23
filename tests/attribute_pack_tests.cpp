#include <catch2/catch_test_macros.hpp>
#include <symod/attribute.hpp>

#include <cstdint>

TEST_CASE("attribute pack derives trailing record count from its authoritative byte size") {
    const symod::StaticAttributePack<2> pack{
        {
            .abi_version = SYMOD_ATTRIBUTE_ABI_VERSION,
            .byte_size = sizeof(symod::StaticAttributePack<2>),
        },
        {
            {
                .key = "symod.plugin.version.major",
                .type = SYMOD_ATTRIBUTE_UINT64,
                .reserved = 0,
                .value = {.uint64_value = 2},
            },
            {
                .key = "renderer.hdr",
                .type = SYMOD_ATTRIBUTE_BOOL,
                .reserved = 0,
                .value = {.bool_value = 1},
            },
        },
    };

    STATIC_REQUIRE(sizeof(pack) == sizeof(symod_attribute_pack) + 2 * sizeof(symod_attribute));
    REQUIRE(pack.header.byte_size == sizeof(pack));
    CHECK(symod::attribute_count(pack.header) == 2);
}

TEST_CASE("attribute pack rejects a byte size smaller than its fixed header") {
    const symod_attribute_pack pack{
        .abi_version = SYMOD_ATTRIBUTE_ABI_VERSION,
        .byte_size = sizeof(symod_attribute_pack) - 1,
    };

    CHECK(symod::attribute_count(pack) == 0);
}

TEST_CASE("attribute pack rejects a byte size with a partial trailing record") {
    const symod_attribute_pack pack{
        .abi_version = SYMOD_ATTRIBUTE_ABI_VERSION,
        .byte_size = sizeof(symod_attribute_pack) + sizeof(symod_attribute) + 1,
    };

    CHECK(symod::attribute_count(pack) == 0);
}
