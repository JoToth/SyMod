#pragma once
#include <symod/trust_manifest.hpp>
#include <span>
#include <vector>

namespace symod {
// Canonical binary manifest signed as-is by the detached Ed25519 signature.
[[nodiscard]] std::optional<AuthenticatedTrustManifest> parse_signed_manifest(
    std::span<const std::byte> bytes);
[[nodiscard]] std::optional<std::vector<std::byte>> encode_signed_manifest(
    const AuthenticatedTrustManifest& manifest);
}
