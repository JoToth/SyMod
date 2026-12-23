#include <symod/openssl_trust_backend.hpp>

#include <openssl/evp.h>
#include <openssl/x509.h>
#include <openssl/x509_vfy.h>

#include <array>
#include <fstream>
#include <memory>

namespace symod {
namespace {

struct X509Deleter {
    void operator()(X509* value) const noexcept { X509_free(value); }
};

struct X509StoreDeleter {
    void operator()(X509_STORE* value) const noexcept { X509_STORE_free(value); }
};

struct X509StoreCtxDeleter {
    void operator()(X509_STORE_CTX* value) const noexcept { X509_STORE_CTX_free(value); }
};

struct EvpPkeyDeleter {
    void operator()(EVP_PKEY* value) const noexcept { EVP_PKEY_free(value); }
};

struct EvpMdCtxDeleter {
    void operator()(EVP_MD_CTX* value) const noexcept { EVP_MD_CTX_free(value); }
};

using X509Ptr = std::unique_ptr<X509, X509Deleter>;
using X509StorePtr = std::unique_ptr<X509_STORE, X509StoreDeleter>;
using X509StoreCtxPtr = std::unique_ptr<X509_STORE_CTX, X509StoreCtxDeleter>;
using EvpPkeyPtr = std::unique_ptr<EVP_PKEY, EvpPkeyDeleter>;
using EvpMdCtxPtr = std::unique_ptr<EVP_MD_CTX, EvpMdCtxDeleter>;

X509Ptr parse_der_certificate(std::span<const std::byte> der) noexcept {
    const auto* cursor = reinterpret_cast<const unsigned char*>(der.data());
    return X509Ptr{d2i_X509(nullptr, &cursor, static_cast<long>(der.size()))};
}

EvpPkeyPtr parse_der_public_key(std::span<const std::byte> der) noexcept {
    const auto* cursor = reinterpret_cast<const unsigned char*>(der.data());
    return EvpPkeyPtr{d2i_PUBKEY(nullptr, &cursor, static_cast<long>(der.size()))};
}

} // namespace

OpenSslCertificateChainVerifier::OpenSslCertificateChainVerifier(
    std::span<const std::byte> trusted_root_der)
    : trusted_root_der_(trusted_root_der.begin(), trusted_root_der.end()) {}

CertificateChainStatus OpenSslCertificateChainVerifier::verify(
    std::span<const std::byte> certificate_chain) noexcept {
    const auto root = parse_der_certificate(trusted_root_der_);
    const auto leaf = parse_der_certificate(certificate_chain);
    if (!leaf) return CertificateChainStatus::malformed;

    X509StorePtr store{X509_STORE_new()};
    X509StoreCtxPtr context{X509_STORE_CTX_new()};
    if (!root || !store || !context || X509_STORE_add_cert(store.get(), root.get()) != 1 || X509_STORE_CTX_init(context.get(), store.get(), leaf.get(), nullptr) != 1) return CertificateChainStatus::verifier_failure;

    if (X509_verify_cert(context.get()) == 1) {
        return CertificateChainStatus::trusted;
    }

    const auto error = X509_STORE_CTX_get_error(context.get());
    return error == X509_V_ERR_CERT_NOT_YET_VALID ? CertificateChainStatus::not_yet_valid : error == X509_V_ERR_CERT_HAS_EXPIRED ? CertificateChainStatus::expired : CertificateChainStatus::untrusted_root;
}

std::optional<std::vector<std::byte>>
OpenSslCertificateChainVerifier::extract_signer_public_key(
    std::span<const std::byte> certificate_chain) noexcept {
    const auto leaf = parse_der_certificate(certificate_chain);
    EvpPkeyPtr public_key{leaf ? X509_get_pubkey(leaf.get()) : nullptr};
    if (!leaf || !public_key) return std::nullopt;

    const auto encoded_size = i2d_PUBKEY(public_key.get(), nullptr);
    if (encoded_size <= 0) return std::nullopt;

    std::vector<std::byte> encoded(static_cast<std::size_t>(encoded_size));
    auto* cursor = reinterpret_cast<unsigned char*>(encoded.data());
    return i2d_PUBKEY(public_key.get(), &cursor) == encoded_size ? std::optional<std::vector<std::byte>>{std::move(encoded)} : std::nullopt;
}

SignatureVerificationStatus OpenSslSignatureVerifier::verify(
    std::span<const std::byte> manifest,
    std::span<const std::byte> signature,
    std::span<const std::byte> signer_public_key) noexcept {
    const auto public_key = parse_der_public_key(signer_public_key);
    if (!public_key) return SignatureVerificationStatus::verifier_failure;
    if (EVP_PKEY_base_id(public_key.get()) != EVP_PKEY_ED25519) return SignatureVerificationStatus::unsupported_algorithm;

    EvpMdCtxPtr context{EVP_MD_CTX_new()};
    if (!context || EVP_DigestVerifyInit(context.get(), nullptr, nullptr, nullptr, public_key.get()) != 1) return SignatureVerificationStatus::verifier_failure;

    const auto result = EVP_DigestVerify(
        context.get(),
        reinterpret_cast<const unsigned char*>(signature.data()),
        signature.size(),
        reinterpret_cast<const unsigned char*>(manifest.data()),
        manifest.size());

    return result == 1 ? SignatureVerificationStatus::valid : result == 0 ? SignatureVerificationStatus::invalid : SignatureVerificationStatus::verifier_failure;
}

ArtifactDigestVerificationStatus OpenSslArtifactDigestVerifier::verify_file(
    const char* artifact_path,
    const ArtifactDigest& expected_digest) noexcept {
    std::ifstream input(artifact_path, std::ios::binary);
    if (!input) return ArtifactDigestVerificationStatus::io_error;

    EvpMdCtxPtr context{EVP_MD_CTX_new()};
    if (!context || EVP_DigestInit_ex(context.get(), EVP_sha256(), nullptr) != 1) return ArtifactDigestVerificationStatus::verifier_failure;

    std::array<char, 16 * 1024> buffer{};
    while (input.read(buffer.data(), static_cast<std::streamsize>(buffer.size())) || input.gcount() > 0) {
        if (EVP_DigestUpdate(context.get(), buffer.data(), static_cast<std::size_t>(input.gcount())) != 1) return ArtifactDigestVerificationStatus::verifier_failure;
    }

    if (!input.eof()) return ArtifactDigestVerificationStatus::io_error;

    std::array<std::byte, 32> measured{};
    unsigned int measured_size = 0;
    if (EVP_DigestFinal_ex(context.get(), reinterpret_cast<unsigned char*>(measured.data()), &measured_size) != 1 || measured_size != measured.size()) return ArtifactDigestVerificationStatus::verifier_failure;

    return measured == expected_digest.value
        ? ArtifactDigestVerificationStatus::match
        : ArtifactDigestVerificationStatus::mismatch;
}

} // namespace symod
