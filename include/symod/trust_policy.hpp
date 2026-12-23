#pragma once

namespace symod {

/** Minimum evidence required for admission, in increasing order. */
enum class TrustLevel {
    unsigned_artifact,
    signed_artifact,
    trusted_certificate,
};

/** Requirements for the current plugin and for its descendants. */
struct TrustRequirement {
    TrustLevel self_environment{TrustLevel::unsigned_artifact};
    TrustLevel descendants{TrustLevel::unsigned_artifact};
};

struct EffectiveTrustPolicy {
    TrustLevel required_for_current{TrustLevel::unsigned_artifact};
    TrustLevel required_for_descendants{TrustLevel::unsigned_artifact};
};


struct TrustEvidence {
    bool signature_present{false};
    bool signature_valid{false};
    bool certificate_chain_trusted{false};
};

enum class TrustAdmission {
    allow,
    reject,
};

[[nodiscard]] TrustAdmission evaluate_trust_admission(
    TrustLevel requirement,
    TrustEvidence evidence) noexcept;

/** Combine inherited, parent and child requirements without weakening them. */
[[nodiscard]] EffectiveTrustPolicy resolve_trust_policy(
    TrustLevel inherited_descendant_requirement,
    TrustRequirement parent_requirement,
    TrustRequirement child_requirement) noexcept;

} // namespace symod
