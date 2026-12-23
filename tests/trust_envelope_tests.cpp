#include <symod/trust_envelope.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

void append_u32_be(std::vector<std::byte>& out, std::uint32_t value) {
    out.push_back(static_cast<std::byte>((value >> 24U) & 0xffU));
    out.push_back(static_cast<std::byte>((value >> 16U) & 0xffU));
    out.push_back(static_cast<std::byte>((value >> 8U) & 0xffU));
    out.push_back(static_cast<std::byte>(value & 0xffU));
}

void append_section(
    std::vector<std::byte>& out,
    std::uint8_t type,
    std::size_t size,
    std::byte fill = std::byte{0x2a}) {
    out.push_back(static_cast<std::byte>(type));
    append_u32_be(out, static_cast<std::uint32_t>(size));
    out.insert(out.end(), size, fill);
}

std::vector<std::byte> valid_envelope() {
    std::vector<std::byte> bytes{
        std::byte{'S'}, std::byte{'Y'}, std::byte{'M'}, std::byte{'O'},
        std::byte{'D'}, std::byte{'T'}, std::byte{'R'}, std::byte{1},
    };
    append_section(bytes, 1, 4);
    append_section(bytes, 2, 4);
    append_section(bytes, 3, 4);
    return bytes;
}

} // namespace

TEST_CASE("detached trust envelope parser rejects ambiguous malformed or oversized hostile input") {
    auto valid = valid_envelope();
    const auto parsed = symod::parse_trust_envelope(valid);
    REQUIRE(parsed.has_value());
    CHECK(parsed->format_version == 1);
    CHECK(parsed->manifest.size() == 4);
    CHECK(parsed->certificate_chain.size() == 4);
    CHECK(parsed->signature.size() == 4);

    auto bad_magic = valid;
    bad_magic[0] = std::byte{'X'};
    CHECK_FALSE(symod::parse_trust_envelope(bad_magic).has_value());

    auto bad_version = valid;
    bad_version[7] = std::byte{2};
    CHECK_FALSE(symod::parse_trust_envelope(bad_version).has_value());

    auto duplicate = valid_envelope();
    append_section(duplicate, 1, 1);
    CHECK_FALSE(symod::parse_trust_envelope(duplicate).has_value());

    auto unknown = valid_envelope();
    append_section(unknown, 99, 1);
    CHECK_FALSE(symod::parse_trust_envelope(unknown).has_value());

    std::vector<std::byte> oversized_manifest{
        std::byte{'S'}, std::byte{'Y'}, std::byte{'M'}, std::byte{'O'},
        std::byte{'D'}, std::byte{'T'}, std::byte{'R'}, std::byte{1},
    };
    append_section(oversized_manifest, 1, symod::trust_manifest_max_bytes + 1U);
    append_section(oversized_manifest, 2, 1);
    append_section(oversized_manifest, 3, 1);
    CHECK_FALSE(symod::parse_trust_envelope(oversized_manifest).has_value());

    std::vector<std::byte> missing_signature{
        std::byte{'S'}, std::byte{'Y'}, std::byte{'M'}, std::byte{'O'},
        std::byte{'D'}, std::byte{'T'}, std::byte{'R'}, std::byte{1},
    };
    append_section(missing_signature, 1, 1);
    append_section(missing_signature, 2, 1);
    CHECK_FALSE(symod::parse_trust_envelope(missing_signature).has_value());

    auto truncated = valid_envelope();
    truncated.pop_back();
    CHECK_FALSE(symod::parse_trust_envelope(truncated).has_value());

    std::vector<std::byte> globally_oversized(
        symod::trust_envelope_max_bytes + 1U, std::byte{0});
    CHECK_FALSE(symod::parse_trust_envelope(globally_oversized).has_value());
}

TEST_CASE("trust envelope rejects a truncated section header") {
    auto bytes = valid_envelope();
    bytes.resize(9);
    CHECK_FALSE(symod::parse_trust_envelope(bytes).has_value());
}
