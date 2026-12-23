#pragma once

#include <symod/plugin_version.hpp>
#include <symod/trust_policy.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace symod {

enum class ArtifactDigestAlgorithm {
    sha256,
};

struct ArtifactDigest final {
    ArtifactDigestAlgorithm algorithm{ArtifactDigestAlgorithm::sha256};
    std::array<std::byte, 32> value{};

    [[nodiscard]] bool operator==(const ArtifactDigest&) const = default;
};

struct TrustManifestDraft final {
    std::string plugin_id;
    std::optional<PluginVersion> plugin_version;
    std::optional<ArtifactDigest> artifact_digest;
    std::optional<TrustRequirement> trust_requirement;
};

struct AuthenticatedTrustManifest final {
    std::string plugin_id;
    PluginVersion plugin_version;
    ArtifactDigest artifact_digest;
    TrustRequirement trust_requirement;
};

struct ArtifactBindingExpectation final {
    std::string plugin_id;
    PluginVersion plugin_version;
    ArtifactDigest actual_digest;
};

enum class ArtifactBindingDecision {
    accept,
    reject,
};

[[nodiscard]] ArtifactBindingDecision evaluate_authenticated_manifest_binding(
    const AuthenticatedTrustManifest& manifest,
    const ArtifactBindingExpectation& expectation) noexcept;

[[nodiscard]] std::optional<AuthenticatedTrustManifest> bind_authenticated_manifest(
    TrustManifestDraft draft);

} // namespace symod
