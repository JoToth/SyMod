#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include <symod/certificate_chain_verifier.hpp>
#include <symod/signature_verifier.hpp>
#include <symod/trust_manifest.hpp>

namespace symod {

class OpenSslCertificateChainVerifier final : public CertificateChainVerifier {
public:
    explicit OpenSslCertificateChainVerifier(
        std::span<const std::byte> trusted_root_der);

    [[nodiscard]] CertificateChainStatus verify(
        std::span<const std::byte> certificate_chain) noexcept override;

    [[nodiscard]] std::optional<std::vector<std::byte>> extract_signer_public_key(
        std::span<const std::byte> certificate_chain) noexcept;

private:
    std::vector<std::byte> trusted_root_der_;
};

class OpenSslSignatureVerifier final : public SignatureVerifier {
public:
    [[nodiscard]] SignatureVerificationStatus verify(
        std::span<const std::byte> manifest,
        std::span<const std::byte> signature,
        std::span<const std::byte> signer_public_key) noexcept override;
};

} // namespace symod

namespace symod {

enum class ArtifactDigestVerificationStatus {
    match,
    mismatch,
    io_error,
    verifier_failure,
};

class OpenSslArtifactDigestVerifier final {
public:
    [[nodiscard]] ArtifactDigestVerificationStatus verify_file(
        const char* artifact_path,
        const ArtifactDigest& expected_digest) noexcept;
};

} // namespace symod
