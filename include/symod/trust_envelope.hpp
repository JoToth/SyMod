#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace symod {

inline constexpr std::size_t trust_envelope_max_bytes = 64U * 1024U;
inline constexpr std::size_t trust_manifest_max_bytes = 16U * 1024U;
inline constexpr std::size_t trust_certificate_chain_max_bytes = 32U * 1024U;
inline constexpr std::size_t trust_signature_max_bytes = 8U * 1024U;

struct ParsedTrustEnvelope final {
    std::uint8_t format_version{};
    std::vector<std::byte> manifest;
    std::vector<std::byte> certificate_chain;
    std::vector<std::byte> signature;
};

[[nodiscard]] std::optional<ParsedTrustEnvelope> parse_trust_envelope(
    std::span<const std::byte> input);

} // namespace symod
