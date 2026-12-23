#include <symod/openssl_trust_backend.hpp>
#include <symod/trust_policy.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

std::vector<std::byte> read_bytes(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error{"cannot open fixture: " + path.string()};
    }

    const std::vector<char> raw{
        std::istreambuf_iterator<char>{input},
        std::istreambuf_iterator<char>{}};

    std::vector<std::byte> bytes;
    bytes.reserve(raw.size());
    for (const char value : raw) {
        bytes.push_back(static_cast<std::byte>(static_cast<unsigned char>(value)));
    }
    return bytes;
}

std::string_view trust_name(symod::TrustLevel level) {
    switch (level) {
    case symod::TrustLevel::unsigned_artifact:
        return "unsigned_artifact";
    case symod::TrustLevel::signed_artifact:
        return "signed_artifact";
    case symod::TrustLevel::trusted_certificate:
        return "trusted_certificate";
    }
    return "unknown";
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: symod_trust_admission_walkthrough <fixture-dir>\n";
        return 2;
    }

    try {
        const std::filesystem::path fixtures{argv[1]};
        const auto root = read_bytes(fixtures / "root.der");
        const auto leaf = read_bytes(fixtures / "leaf.der");
        const auto manifest = read_bytes(fixtures / "manifest.bin");
        const auto signature = read_bytes(fixtures / "signature.bin");

        symod::OpenSslCertificateChainVerifier chain_verifier{root};
        const auto chain_status = chain_verifier.verify(leaf);
        if (chain_status != symod::CertificateChainStatus::trusted) {
            throw std::runtime_error{"signer certificate is not trusted"};
        }

        const auto public_key = chain_verifier.extract_signer_public_key(leaf);
        if (!public_key) {
            throw std::runtime_error{"cannot extract signer public key"};
        }

        symod::OpenSslSignatureVerifier signature_verifier;
        const auto signature_status =
            signature_verifier.verify(manifest, signature, *public_key);
        if (signature_status != symod::SignatureVerificationStatus::valid) {
            throw std::runtime_error{"detached manifest signature is invalid"};
        }

        const symod::TrustEvidence evidence{
            .signature_present = true,
            .signature_valid = true,
            .certificate_chain_trusted = true,
        };
        if (symod::evaluate_trust_admission(
                symod::TrustLevel::trusted_certificate,
                evidence) != symod::TrustAdmission::allow) {
            throw std::runtime_error{"trusted certificate evidence was rejected"};
        }

        const symod::TrustRequirement parent{
            .self_environment = symod::TrustLevel::unsigned_artifact,
            .descendants = symod::TrustLevel::trusted_certificate,
        };
        const symod::TrustRequirement child{
            .self_environment = symod::TrustLevel::unsigned_artifact,
            .descendants = symod::TrustLevel::unsigned_artifact,
        };
        const auto effective = symod::resolve_trust_policy(
            symod::TrustLevel::unsigned_artifact,
            parent,
            child);

        if (effective.required_for_current != symod::TrustLevel::trusted_certificate ||
            effective.required_for_descendants != symod::TrustLevel::trusted_certificate) {
            throw std::runtime_error{"child weakened inherited trust policy"};
        }

        std::cout << "certificate chain: trusted\n";
        std::cout << "detached manifest signature: valid\n";
        std::cout << "admission at trusted_certificate: allow\n";
        std::cout << "child effective current: "
                  << trust_name(effective.required_for_current) << '\n';
        std::cout << "child effective descendants: "
                  << trust_name(effective.required_for_descendants) << '\n';
        std::cout << "hierarchical trust cannot be weakened\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "trust admission walkthrough failed: " << error.what() << '\n';
        return 1;
    }
}
