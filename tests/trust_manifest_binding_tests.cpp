#include <symod/trust_manifest.hpp>

#include <catch2/catch_test_macros.hpp>

namespace {

symod::ArtifactDigest digest(std::byte first, std::byte last) {
    symod::ArtifactDigest value;
    value.value[0] = first;
    value.value[31] = last;
    return value;
}

symod::AuthenticatedTrustManifest manifest() {
    return {
        .plugin_id = "org.example.renderer",
        .plugin_version = symod::PluginVersion{2, 1, 4},
        .artifact_digest = digest(std::byte{0xA1}, std::byte{0x1A}),
        .trust_requirement = symod::TrustRequirement{
            .self_environment = symod::TrustLevel::signed_artifact,
            .descendants = symod::TrustLevel::signed_artifact,
        },
    };
}

} // namespace

TEST_CASE("authenticated manifest binding rejects identity version or artifact substitution") {
    using symod::ArtifactBindingDecision;
    using symod::ArtifactBindingExpectation;

    const auto signed_manifest = manifest();

    CHECK(symod::evaluate_authenticated_manifest_binding(
              signed_manifest,
              ArtifactBindingExpectation{
                  .plugin_id = "org.example.renderer",
                  .plugin_version = symod::PluginVersion{2, 1, 4},
                  .actual_digest = digest(std::byte{0xA1}, std::byte{0x1A}),
              }) == ArtifactBindingDecision::accept);

    CHECK(symod::evaluate_authenticated_manifest_binding(
              signed_manifest,
              ArtifactBindingExpectation{
                  .plugin_id = "org.example.database",
                  .plugin_version = symod::PluginVersion{2, 1, 4},
                  .actual_digest = digest(std::byte{0xA1}, std::byte{0x1A}),
              }) == ArtifactBindingDecision::reject);

    CHECK(symod::evaluate_authenticated_manifest_binding(
              signed_manifest,
              ArtifactBindingExpectation{
                  .plugin_id = "org.example.renderer",
                  .plugin_version = symod::PluginVersion{2, 1, 5},
                  .actual_digest = digest(std::byte{0xA1}, std::byte{0x1A}),
              }) == ArtifactBindingDecision::reject);

    CHECK(symod::evaluate_authenticated_manifest_binding(
              signed_manifest,
              ArtifactBindingExpectation{
                  .plugin_id = "org.example.renderer",
                  .plugin_version = symod::PluginVersion{2, 1, 4},
                  .actual_digest = digest(std::byte{0xB2}, std::byte{0x2B}),
              }) == ArtifactBindingDecision::reject);
}
