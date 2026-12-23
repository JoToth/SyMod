#pragma once

#include <cstddef>
#include <span>

#include <symod/trust_policy.hpp>

namespace symod {

enum class SignatureVerificationStatus {
    valid,
    invalid,
    malformed_signature,
    unsupported_algorithm,
    verifier_failure,
};

class SignatureVerifier {
public:
    virtual ~SignatureVerifier() = default;

    [[nodiscard]] virtual SignatureVerificationStatus verify(
        std::span<const std::byte> manifest,
        std::span<const std::byte> signature,
        std::span<const std::byte> signer_public_key) noexcept = 0;
};

[[nodiscard]] TrustEvidence build_signature_evidence(
    SignatureVerifier& verifier,
    std::span<const std::byte> manifest,
    std::span<const std::byte> signature,
    std::span<const std::byte> signer_public_key) noexcept;

} // namespace symod
