#include <symod/openssl_trust_backend.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace {

std::vector<std::byte> read_fixture(const char* name) {
    const auto path = std::filesystem::path{SYMOD_TRUST_FIXTURE_DIR} / name;
    std::ifstream input(path, std::ios::binary);
    REQUIRE(input.good());

    const std::vector<char> bytes{
        std::istreambuf_iterator<char>{input},
        std::istreambuf_iterator<char>{}};

    std::vector<std::byte> result;
    result.reserve(bytes.size());
    for (const auto value : bytes) {
        result.push_back(static_cast<std::byte>(static_cast<unsigned char>(value)));
    }
    return result;
}

} // namespace

TEST_CASE("OpenSSL backend validates a trusted signer and its detached manifest signature") {
    const auto root = read_fixture("root.der");
    const auto other_root = read_fixture("other-root.der");
    const auto leaf = read_fixture("leaf.der");
    const auto manifest = read_fixture("manifest.bin");
    const auto signature = read_fixture("signature.bin");
    const auto tampered = read_fixture("tampered.bin");
    const auto rsa_public_key = read_fixture("rsa-public.der");

    symod::OpenSslCertificateChainVerifier trusted_chain{root};
    CHECK(trusted_chain.verify(leaf) == symod::CertificateChainStatus::trusted);

    symod::OpenSslCertificateChainVerifier untrusted_chain{other_root};
    CHECK(untrusted_chain.verify(leaf) == symod::CertificateChainStatus::untrusted_root);

    const std::vector<std::byte> malformed_certificate{
        std::byte{0x30}, std::byte{0x01}, std::byte{0xff}};
    CHECK(trusted_chain.verify(malformed_certificate) == symod::CertificateChainStatus::malformed);

    symod::OpenSslCertificateChainVerifier malformed_root{malformed_certificate};
    CHECK(malformed_root.verify(leaf) == symod::CertificateChainStatus::verifier_failure);
    CHECK_FALSE(trusted_chain.extract_signer_public_key(malformed_certificate).has_value());

    const auto signer_public_key = trusted_chain.extract_signer_public_key(leaf);
    REQUIRE(signer_public_key.has_value());
    REQUIRE_FALSE(signer_public_key->empty());

    symod::OpenSslSignatureVerifier signature_verifier;
    CHECK(signature_verifier.verify(manifest, signature, *signer_public_key) ==
          symod::SignatureVerificationStatus::valid);
    CHECK(signature_verifier.verify(tampered, signature, *signer_public_key) ==
          symod::SignatureVerificationStatus::invalid);
    CHECK(signature_verifier.verify(manifest, signature, malformed_certificate) ==
          symod::SignatureVerificationStatus::verifier_failure);
    CHECK(signature_verifier.verify(manifest, signature, rsa_public_key) ==
          symod::SignatureVerificationStatus::unsupported_algorithm);
}
