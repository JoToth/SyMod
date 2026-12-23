#pragma once

#include <cstddef>
#include <span>

#include <symod/trust_policy.hpp>

namespace symod {

enum class CertificateChainStatus {
    trusted,
    untrusted_root,
    malformed,
    not_yet_valid,
    expired,
    verifier_failure,
};

class CertificateChainVerifier {
public:
    virtual ~CertificateChainVerifier() = default;

    [[nodiscard]] virtual CertificateChainStatus verify(
        std::span<const std::byte> certificate_chain) noexcept = 0;
};

[[nodiscard]] TrustEvidence build_trust_evidence(
    CertificateChainVerifier& verifier,
    std::span<const std::byte> certificate_chain,
    bool signature_present,
    bool signature_valid) noexcept;

} // namespace symod
