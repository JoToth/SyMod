#include <symod/trust_policy.hpp>

#include <catch2/catch_test_macros.hpp>

TEST_CASE("trust policy propagation can only preserve or strengthen inherited requirements") {
    using symod::TrustLevel;
    using symod::TrustRequirement;

    const auto effective = symod::resolve_trust_policy(
        TrustLevel::signed_artifact,
        TrustRequirement{
            .self_environment = TrustLevel::unsigned_artifact,
            .descendants = TrustLevel::trusted_certificate,
        },
        TrustRequirement{
            .self_environment = TrustLevel::trusted_certificate,
            .descendants = TrustLevel::unsigned_artifact,
        });

    CHECK(effective.required_for_current == TrustLevel::trusted_certificate);
    CHECK(effective.required_for_descendants == TrustLevel::trusted_certificate);

    const auto weaker_child = symod::resolve_trust_policy(
        TrustLevel::trusted_certificate,
        TrustRequirement{
            .self_environment = TrustLevel::unsigned_artifact,
            .descendants = TrustLevel::unsigned_artifact,
        },
        TrustRequirement{
            .self_environment = TrustLevel::unsigned_artifact,
            .descendants = TrustLevel::unsigned_artifact,
        });

    CHECK(weaker_child.required_for_current == TrustLevel::trusted_certificate);
    CHECK(weaker_child.required_for_descendants == TrustLevel::trusted_certificate);
}
