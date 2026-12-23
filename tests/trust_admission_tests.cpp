#include <symod/trust_policy.hpp>

#include <catch2/catch_test_macros.hpp>

TEST_CASE("trust admission compares evidence against the required trust level") {
    using symod::TrustAdmission;
    using symod::TrustEvidence;
    using symod::TrustLevel;

    CHECK(symod::evaluate_trust_admission(
              TrustLevel::unsigned_artifact,
              TrustEvidence{}) == TrustAdmission::allow);

    CHECK(symod::evaluate_trust_admission(
              TrustLevel::signed_artifact,
              TrustEvidence{}) == TrustAdmission::reject);

    CHECK(symod::evaluate_trust_admission(
              TrustLevel::signed_artifact,
              TrustEvidence{
                  .signature_present = true,
                  .signature_valid = true,
                  .certificate_chain_trusted = false,
              }) == TrustAdmission::allow);

    CHECK(symod::evaluate_trust_admission(
              TrustLevel::trusted_certificate,
              TrustEvidence{
                  .signature_present = true,
                  .signature_valid = true,
                  .certificate_chain_trusted = false,
              }) == TrustAdmission::reject);

    CHECK(symod::evaluate_trust_admission(
              TrustLevel::trusted_certificate,
              TrustEvidence{
                  .signature_present = true,
                  .signature_valid = true,
                  .certificate_chain_trusted = true,
              }) == TrustAdmission::allow);
}

TEST_CASE("a present but invalid signature is always rejected") {
    using symod::TrustAdmission;
    using symod::TrustEvidence;
    using symod::TrustLevel;

    const TrustEvidence invalid_signature{
        .signature_present = true,
        .signature_valid = false,
        .certificate_chain_trusted = false,
    };

    CHECK(symod::evaluate_trust_admission(
              TrustLevel::unsigned_artifact,
              invalid_signature) == TrustAdmission::reject);

    CHECK(symod::evaluate_trust_admission(
              TrustLevel::signed_artifact,
              invalid_signature) == TrustAdmission::reject);

    CHECK(symod::evaluate_trust_admission(
              TrustLevel::trusted_certificate,
              invalid_signature) == TrustAdmission::reject);
}
