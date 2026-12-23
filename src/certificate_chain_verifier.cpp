#include <symod/certificate_chain_verifier.hpp>

namespace symod {

TrustEvidence build_trust_evidence(
    CertificateChainVerifier& verifier,
    std::span<const std::byte> certificate_chain,
    bool signature_present,
    bool signature_valid) noexcept {
    const auto status = verifier.verify(certificate_chain);

    return TrustEvidence{
        .signature_present = signature_present,
        .signature_valid = signature_valid,
        .certificate_chain_trusted = status == CertificateChainStatus::trusted,
    };
}

} // namespace symod
