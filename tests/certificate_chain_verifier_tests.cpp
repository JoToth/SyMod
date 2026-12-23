#include <symod/certificate_chain_verifier.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>

namespace {

class StubCertificateChainVerifier final : public symod::CertificateChainVerifier {
public:
    explicit StubCertificateChainVerifier(symod::CertificateChainStatus status) noexcept
        : status_(status) {}

    symod::CertificateChainStatus verify(
        std::span<const std::byte>) noexcept override {
        return status_;
    }

private:
    symod::CertificateChainStatus status_;
};

symod::TrustEvidence evidence_for(symod::CertificateChainStatus status) {
    StubCertificateChainVerifier verifier{status};
    constexpr std::array<std::byte, 1> chain{std::byte{0x30}};
    return symod::build_trust_evidence(verifier, chain, true, true);
}

} // namespace

TEST_CASE("certificate chain verification fails closed for every non-trusted result") {
    using symod::CertificateChainStatus;

    CHECK(evidence_for(CertificateChainStatus::trusted).certificate_chain_trusted);
    CHECK_FALSE(evidence_for(CertificateChainStatus::untrusted_root).certificate_chain_trusted);
    CHECK_FALSE(evidence_for(CertificateChainStatus::malformed).certificate_chain_trusted);
    CHECK_FALSE(evidence_for(CertificateChainStatus::not_yet_valid).certificate_chain_trusted);
    CHECK_FALSE(evidence_for(CertificateChainStatus::expired).certificate_chain_trusted);
    CHECK_FALSE(evidence_for(CertificateChainStatus::verifier_failure).certificate_chain_trusted);
}

TEST_CASE("certificate verification does not rewrite signature evidence") {
    StubCertificateChainVerifier verifier{symod::CertificateChainStatus::trusted};
    constexpr std::array<std::byte, 1> chain{std::byte{0x30}};

    const auto evidence = symod::build_trust_evidence(verifier, chain, true, false);
    CHECK(evidence.signature_present);
    CHECK_FALSE(evidence.signature_valid);
    CHECK(evidence.certificate_chain_trusted);
}
