#include <symod/trust_manifest.hpp>

#include <utility>

namespace symod {

std::optional<AuthenticatedTrustManifest> bind_authenticated_manifest(
    TrustManifestDraft draft) {
    if (draft.plugin_id.empty() ||
        !draft.plugin_version.has_value() ||
        !draft.artifact_digest.has_value() ||
        !draft.trust_requirement.has_value()) {
        return std::nullopt;
    }

    return AuthenticatedTrustManifest{
        std::move(draft.plugin_id),
        *draft.plugin_version,
        *draft.artifact_digest,
        *draft.trust_requirement,
    };
}

ArtifactBindingDecision evaluate_authenticated_manifest_binding(
    const AuthenticatedTrustManifest& manifest,
    const ArtifactBindingExpectation& expectation) noexcept {
    return manifest.plugin_id == expectation.plugin_id &&
            manifest.plugin_version == expectation.plugin_version &&
            manifest.artifact_digest == expectation.actual_digest
        ? ArtifactBindingDecision::accept
        : ArtifactBindingDecision::reject;
}

} // namespace symod
