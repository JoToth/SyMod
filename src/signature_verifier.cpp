#include <symod/signature_verifier.hpp>

namespace symod {

TrustEvidence build_signature_evidence(
    SignatureVerifier& verifier,
    std::span<const std::byte> manifest,
    std::span<const std::byte> signature,
    std::span<const std::byte> signer_public_key) noexcept {
    if (signature.empty()) {
        return TrustEvidence{};
    }

    const auto status = verifier.verify(manifest, signature, signer_public_key);

    // RED #7 scaffold: any verifier response except an explicitly malformed
    // signature is intentionally (and incorrectly) treated as valid.
    return TrustEvidence{
        .signature_present = true,
        .signature_valid = status == SignatureVerificationStatus::valid,
        .certificate_chain_trusted = false,
    };
}

} // namespace symod
