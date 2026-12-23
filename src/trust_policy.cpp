#include <symod/trust_policy.hpp>

#include <algorithm>

namespace symod {

EffectiveTrustPolicy resolve_trust_policy(
    TrustLevel inherited_descendant_requirement,
    TrustRequirement parent_requirement,
    TrustRequirement child_requirement) noexcept {
    const auto inherited_or_parent = std::max(
        inherited_descendant_requirement,
        parent_requirement.descendants);

    return {
        std::max(inherited_or_parent, child_requirement.self_environment),
        std::max(inherited_or_parent, child_requirement.descendants),
    };
}


TrustAdmission evaluate_trust_admission(
    TrustLevel requirement,
    TrustEvidence evidence) noexcept {
    if (evidence.signature_present && !evidence.signature_valid) {
        return TrustAdmission::reject;
    }

    if (requirement == TrustLevel::unsigned_artifact) {
        return TrustAdmission::allow;
    }

    if (!evidence.signature_present || !evidence.signature_valid) {
        return TrustAdmission::reject;
    }

    if (requirement == TrustLevel::signed_artifact) {
        return TrustAdmission::allow;
    }

    return evidence.certificate_chain_trusted
        ? TrustAdmission::allow
        : TrustAdmission::reject;
}

} // namespace symod
