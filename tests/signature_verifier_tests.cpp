#include <symod/signature_verifier.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <span>

namespace {

class StubSignatureVerifier final : public symod::SignatureVerifier {
public:
    explicit StubSignatureVerifier(symod::SignatureVerificationStatus result)
        : result_(result) {}

    symod::SignatureVerificationStatus verify(
        std::span<const std::byte>,
        std::span<const std::byte>,
        std::span<const std::byte>) noexcept override {
        ++calls;
        return result_;
    }

    int calls{0};

private:
    symod::SignatureVerificationStatus result_;
};

constexpr std::array<std::byte, 2> manifest{std::byte{0x10}, std::byte{0x11}};
constexpr std::array<std::byte, 2> signature{std::byte{0x20}, std::byte{0x21}};
constexpr std::array<std::byte, 2> public_key{std::byte{0x30}, std::byte{0x31}};

} // namespace

TEST_CASE("detached signature verification fails closed for every non-valid result") {
    using symod::SignatureVerificationStatus;

    const std::array statuses{
        SignatureVerificationStatus::valid,
        SignatureVerificationStatus::invalid,
        SignatureVerificationStatus::malformed_signature,
        SignatureVerificationStatus::unsupported_algorithm,
        SignatureVerificationStatus::verifier_failure,
    };

    for (const auto status : statuses) {
        StubSignatureVerifier verifier{status};
        const auto evidence = symod::build_signature_evidence(
            verifier, manifest, signature, public_key);

        CHECK(evidence.signature_present);
        CHECK(evidence.signature_valid == (status == SignatureVerificationStatus::valid));
        CHECK_FALSE(evidence.certificate_chain_trusted);
        CHECK(verifier.calls == 1);
    }
}

TEST_CASE("absent detached signature stays unsigned without invoking the verifier") {
    StubSignatureVerifier verifier{symod::SignatureVerificationStatus::valid};
    const std::span<const std::byte> no_signature{};

    const auto evidence = symod::build_signature_evidence(
        verifier, manifest, no_signature, public_key);

    CHECK_FALSE(evidence.signature_present);
    CHECK_FALSE(evidence.signature_valid);
    CHECK_FALSE(evidence.certificate_chain_trusted);
    CHECK(verifier.calls == 0);
}
