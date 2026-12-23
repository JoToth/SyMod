#include <symod/trust_manifest.hpp>

#include <catch2/catch_test_macros.hpp>

namespace {

symod::ArtifactDigest sample_digest() {
    symod::ArtifactDigest digest;
    digest.value[0] = std::byte{0xA5};
    digest.value[31] = std::byte{0x5A};
    return digest;
}

symod::TrustManifestDraft complete_manifest() {
    return {
        .plugin_id = "org.example.renderer",
        .plugin_version = symod::PluginVersion{1, 4, 2},
        .artifact_digest = sample_digest(),
        .trust_requirement = symod::TrustRequirement{
            .self_environment = symod::TrustLevel::signed_artifact,
            .descendants = symod::TrustLevel::trusted_certificate,
        },
    };
}

} // namespace

TEST_CASE("authenticated trust manifest binds identity version digest and trust requirements together") {
    auto complete = complete_manifest();
    const auto bound = symod::bind_authenticated_manifest(complete);

    REQUIRE(bound.has_value());
    CHECK(bound->plugin_id == complete.plugin_id);
    CHECK(bound->plugin_version == *complete.plugin_version);
    CHECK(bound->artifact_digest == *complete.artifact_digest);
    CHECK(bound->trust_requirement.self_environment == symod::TrustLevel::signed_artifact);
    CHECK(bound->trust_requirement.descendants == symod::TrustLevel::trusted_certificate);

    auto missing_identity = complete_manifest();
    missing_identity.plugin_id.clear();
    CHECK_FALSE(symod::bind_authenticated_manifest(std::move(missing_identity)).has_value());

    auto missing_version = complete_manifest();
    missing_version.plugin_version.reset();
    CHECK_FALSE(symod::bind_authenticated_manifest(std::move(missing_version)).has_value());

    auto missing_digest = complete_manifest();
    missing_digest.artifact_digest.reset();
    CHECK_FALSE(symod::bind_authenticated_manifest(std::move(missing_digest)).has_value());

    auto missing_requirements = complete_manifest();
    missing_requirements.trust_requirement.reset();
    CHECK_FALSE(symod::bind_authenticated_manifest(std::move(missing_requirements)).has_value());
}
