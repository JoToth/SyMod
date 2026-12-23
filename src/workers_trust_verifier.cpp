#include "isolation_wire.hpp"
#include <symod/openssl_trust_backend.hpp>
#include <symod/signed_manifest_codec.hpp>
#include <symod/trust_envelope.hpp>
#include <openssl/evp.h>
#include <algorithm>
#include <memory>
#include <string_view>

namespace {
bool verify() {
    using namespace symod;
    std::vector<std::byte> root, envelope;
    std::uint64_t level = 0, size = 0;
    if (!wire::receive_blob(3, root, wire::max_root) ||
        !wire::receive_blob(3, envelope, wire::max_envelope) ||
        !wire::number(3, level, false) || level > static_cast<unsigned>(TrustLevel::trusted_certificate) ||
        !wire::number(3, size, false) || size > wire::max_artifact) return false;
    auto parsed = parse_trust_envelope(envelope);
    if (!parsed) return false;
    auto manifest = parse_signed_manifest(parsed->manifest);
    if (!manifest) return false;
    OpenSslCertificateChainVerifier chain(root);
    if (chain.verify(parsed->certificate_chain) != CertificateChainStatus::trusted) return false;
    auto key = chain.extract_signer_public_key(parsed->certificate_chain);
    OpenSslSignatureVerifier signature;
    if (!key || signature.verify(parsed->manifest, parsed->signature, *key) != SignatureVerificationStatus::valid)
        return false;
    if (evaluate_trust_admission(std::max(static_cast<TrustLevel>(level), manifest->trust_requirement.self_environment),
                                 {true, true, true}) != TrustAdmission::allow) return false;
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!ctx || EVP_DigestInit_ex(ctx.get(), EVP_sha256(), nullptr) != 1) return false;
    std::array<unsigned char, 16384> buffer{};
    while (size) {
        auto n = static_cast<std::size_t>(std::min<std::uint64_t>(size, buffer.size()));
        if (!wire::transfer(3, buffer.data(), n, false) ||
            EVP_DigestUpdate(ctx.get(), buffer.data(), n) != 1) return false;
        size -= n;
    }
    ArtifactDigest digest;
    unsigned n = 0;
    if (EVP_DigestFinal_ex(ctx.get(), reinterpret_cast<unsigned char*>(digest.value.data()), &n) != 1 ||
        n != digest.value.size()) return false;
    return evaluate_authenticated_manifest_binding(*manifest,
        {manifest->plugin_id, manifest->plugin_version, digest}) == ArtifactBindingDecision::accept;
}
}
int main(int argc, char** argv) {
    if (argc != 2 || std::string_view(argv[1]) != "--ipc-fd=3") return 2;
    unsigned char ready = 'R';
    if (!symod::wire::transfer(3, &ready, 1, true)) return 3;
    bool ok = false;
    try { ok = verify(); } catch (...) {}
    unsigned char result = ok ? 'Y' : 'N';
    return symod::wire::transfer(3, &result, 1, true) ? 0 : 4;
}
