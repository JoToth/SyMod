#include <symod/signed_manifest_codec.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("signed manifest codec round trips canonical data") {
    symod::AuthenticatedTrustManifest manifest{"valid.ID_2-test", {257, 65536, 3}, {},
        {symod::TrustLevel::signed_artifact, symod::TrustLevel::trusted_certificate}};
    manifest.artifact_digest.value[31] = std::byte{0xab};
    auto encoded = symod::encode_signed_manifest(manifest);
    REQUIRE(encoded);
    auto decoded = symod::parse_signed_manifest(*encoded);
    REQUIRE(decoded);
    CHECK(decoded->plugin_id == manifest.plugin_id);
    CHECK(decoded->plugin_version == manifest.plugin_version);
    CHECK(decoded->artifact_digest == manifest.artifact_digest);
    CHECK(decoded->trust_requirement.self_environment == manifest.trust_requirement.self_environment);
    CHECK(decoded->trust_requirement.descendants == manifest.trust_requirement.descendants);
}

TEST_CASE("signed manifest codec rejects malformed and noncanonical input") {
    symod::AuthenticatedTrustManifest manifest{"valid.id", {1, 2, 3}, {},
        {symod::TrustLevel::signed_artifact, symod::TrustLevel::trusted_certificate}};
    auto encoded = symod::encode_signed_manifest(manifest);
    REQUIRE(encoded);
    CHECK_FALSE(symod::parse_signed_manifest({}));
    auto bytes = *encoded;
    bytes[0] = std::byte{0};
    CHECK_FALSE(symod::parse_signed_manifest(bytes));
    bytes = *encoded;
    bytes.pop_back();
    CHECK_FALSE(symod::parse_signed_manifest(bytes));
    bytes = *encoded;
    bytes.push_back(std::byte{0});
    CHECK_FALSE(symod::parse_signed_manifest(bytes));
    bytes = *encoded;
    bytes[6] = std::byte{'/'};
    CHECK_FALSE(symod::parse_signed_manifest(bytes));
    bytes = *encoded;
    bytes[bytes.size() - 2] = std::byte{255};
    CHECK_FALSE(symod::parse_signed_manifest(bytes));
    bytes = *encoded;
    bytes.back() = std::byte{255};
    CHECK_FALSE(symod::parse_signed_manifest(bytes));

    manifest.plugin_id.clear();
    CHECK_FALSE(symod::encode_signed_manifest(manifest));
    manifest.plugin_id.assign(256, 'a');
    CHECK_FALSE(symod::encode_signed_manifest(manifest));
    manifest.plugin_id = "../invalid/id";
    CHECK_FALSE(symod::encode_signed_manifest(manifest));
    manifest.plugin_id = "valid.id";
    manifest.artifact_digest.algorithm = static_cast<symod::ArtifactDigestAlgorithm>(99);
    CHECK_FALSE(symod::encode_signed_manifest(manifest));
    manifest.artifact_digest.algorithm = symod::ArtifactDigestAlgorithm::sha256;
    manifest.trust_requirement.self_environment = static_cast<symod::TrustLevel>(99);
    CHECK_FALSE(symod::encode_signed_manifest(manifest));
    manifest.trust_requirement.self_environment = symod::TrustLevel::unsigned_artifact;
    manifest.trust_requirement.descendants = static_cast<symod::TrustLevel>(99);
    CHECK_FALSE(symod::encode_signed_manifest(manifest));
}
