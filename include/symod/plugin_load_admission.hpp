#pragma once

#include <symod/opened_plugin_artifact.hpp>
#include <symod/trust_policy.hpp>
#include <symod/trust_manifest.hpp>

namespace symod {

enum class PluginLoadAdmissionDecision {
    allow,
    reject,
};

struct PluginAdmissionResult {
    PluginLoadAdmissionDecision decision;
    // Present only after authenticating the manifest and binding its artifact digest.
    std::optional<AuthenticatedTrustManifest> manifest;
};

class PluginLoadAdmission {
public:
    virtual ~PluginLoadAdmission() = default;
    [[nodiscard]] virtual PluginAdmissionResult inspect(
        const OpenedPluginArtifact& artifact, TrustLevel required_level) noexcept {
        return {admit(artifact, required_level), std::nullopt};
    }

    [[nodiscard]] virtual PluginLoadAdmissionDecision admit(
        const OpenedPluginArtifact& artifact) noexcept = 0;

    [[nodiscard]] virtual PluginLoadAdmissionDecision admit(
        const OpenedPluginArtifact& artifact,
        TrustLevel required_level) noexcept {
        // Legacy admission implementations cannot attest a required signature.
        return required_level == TrustLevel::unsigned_artifact
            ? admit(artifact) : PluginLoadAdmissionDecision::reject;
    }
};

} // namespace symod
