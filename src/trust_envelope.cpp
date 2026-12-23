#include <symod/trust_envelope.hpp>

#include <array>
#include <cstdint>

namespace symod {
namespace {

constexpr std::array<std::byte, 7> magic{
    std::byte{'S'}, std::byte{'Y'}, std::byte{'M'}, std::byte{'O'},
    std::byte{'D'}, std::byte{'T'}, std::byte{'R'},
};

constexpr std::uint8_t supported_version = 1;

std::uint32_t read_u32_be(std::span<const std::byte> bytes) noexcept {
    return (std::to_integer<std::uint32_t>(bytes[0]) << 24U) |
           (std::to_integer<std::uint32_t>(bytes[1]) << 16U) |
           (std::to_integer<std::uint32_t>(bytes[2]) << 8U) |
           std::to_integer<std::uint32_t>(bytes[3]);
}

} // namespace

std::optional<ParsedTrustEnvelope> parse_trust_envelope(
    std::span<const std::byte> input) {
    if (input.size() > trust_envelope_max_bytes ||
        input.size() < magic.size() + 1U) {
        return std::nullopt;
    }

    for (std::size_t i = 0; i < magic.size(); ++i) {
        if (input[i] != magic[i]) {
            return std::nullopt;
        }
    }

    const auto version = std::to_integer<std::uint8_t>(input[magic.size()]);
    if (version != supported_version) {
        return std::nullopt;
    }

    ParsedTrustEnvelope result{};
    result.format_version = version;

    bool manifest_seen = false;
    bool certificate_chain_seen = false;
    bool signature_seen = false;

    std::size_t cursor = magic.size() + 1U;
    while (cursor < input.size()) {
        if (input.size() - cursor < 5U) {
            return std::nullopt;
        }

        const auto type = std::to_integer<std::uint8_t>(input[cursor]);
        const auto length = read_u32_be(input.subspan(cursor + 1U, 4U));
        cursor += 5U;

        if (length > input.size() - cursor) {
            return std::nullopt;
        }

        std::vector<std::byte>* target = nullptr;
        std::size_t section_limit = 0;
        bool* seen = nullptr;
        switch (type) {
        case 1:
            target = &result.manifest;
            section_limit = trust_manifest_max_bytes;
            seen = &manifest_seen;
            break;
        case 2:
            target = &result.certificate_chain;
            section_limit = trust_certificate_chain_max_bytes;
            seen = &certificate_chain_seen;
            break;
        case 3:
            target = &result.signature;
            section_limit = trust_signature_max_bytes;
            seen = &signature_seen;
            break;
        default:
            return std::nullopt;
        }

        if (*seen || length == 0U || length > section_limit) {
            return std::nullopt;
        }
        *seen = true;

        const auto payload = input.subspan(cursor, length);
        cursor += length;
        target->assign(payload.begin(), payload.end());
    }

    if (result.manifest.empty() ||
        result.certificate_chain.empty() ||
        result.signature.empty()) {
        return std::nullopt;
    }

    return result;
}

} // namespace symod
