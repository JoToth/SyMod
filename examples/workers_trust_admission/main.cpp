#include <symod/workers_isolated_admission.hpp>
#include <symod/signed_manifest_codec.hpp>
#include <symod/plugin_manager.hpp>
#include <openssl/evp.h>
#include <openssl/x509v3.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string_view>
#define CHECK_DEMO(expr) do { if (!(expr)) throw std::runtime_error{#expr}; } while (false)
namespace {
using Bytes = std::vector<std::byte>;
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
Bytes file_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    CHECK_DEMO(in.good());
    std::vector<char> chars{std::istreambuf_iterator<char>{in}, {}};
    Bytes bytes;
    for (unsigned char c : chars) bytes.push_back(static_cast<std::byte>(c));
    return bytes;
}
Key key() {
    EVP_PKEY* value = EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519");
    CHECK_DEMO(value);
    return {value, EVP_PKEY_free};
}
Bytes certificate(EVP_PKEY* key) {
    std::unique_ptr<X509, decltype(&X509_free)> cert(X509_new(), X509_free);
    CHECK_DEMO(cert);
    CHECK_DEMO(X509_set_version(cert.get(), 2) == 1);
    CHECK_DEMO(ASN1_INTEGER_set(X509_get_serialNumber(cert.get()), 1) == 1);
    CHECK_DEMO(X509_gmtime_adj(X509_getm_notBefore(cert.get()), -60));
    CHECK_DEMO(X509_gmtime_adj(X509_getm_notAfter(cert.get()), 3600));
    CHECK_DEMO(X509_set_pubkey(cert.get(), key) == 1);
    auto* name = X509_get_subject_name(cert.get());
    CHECK_DEMO(X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
        reinterpret_cast<const unsigned char*>("SyMod demo root"), -1, -1, 0) == 1);
    CHECK_DEMO(X509_set_issuer_name(cert.get(), name) == 1);
    auto* ext = X509V3_EXT_conf_nid(nullptr, nullptr, NID_basic_constraints, "critical,CA:TRUE");
    CHECK_DEMO(ext);
    CHECK_DEMO(X509_add_ext(cert.get(), ext, -1) == 1);
    X509_EXTENSION_free(ext);
    CHECK_DEMO(X509_sign(cert.get(), key, nullptr) > 0);
    int size = i2d_X509(cert.get(), nullptr);
    CHECK_DEMO(size > 0);
    Bytes out(size); auto* ptr = reinterpret_cast<unsigned char*>(out.data());
    CHECK_DEMO(i2d_X509(cert.get(), &ptr) == size);
    return out;
}
symod::ArtifactDigest digest(const Bytes& data) {
    symod::ArtifactDigest out;
    unsigned n = 0;
    CHECK_DEMO(EVP_Digest(data.data(), data.size(), reinterpret_cast<unsigned char*>(out.value.data()),
                       &n, EVP_sha256(), nullptr) == 1);
    CHECK_DEMO(n == 32);
    return out;
}
Bytes envelope(EVP_PKEY* key, const Bytes& cert, const symod::AuthenticatedTrustManifest& manifest) {
    auto encoded = symod::encode_signed_manifest(manifest);
    CHECK_DEMO(encoded);
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    CHECK_DEMO(ctx);
    CHECK_DEMO(EVP_DigestSignInit(ctx.get(), nullptr, nullptr, nullptr, key) == 1);
    Bytes signature(64); std::size_t n = signature.size();
    CHECK_DEMO(EVP_DigestSign(ctx.get(), reinterpret_cast<unsigned char*>(signature.data()), &n,
        reinterpret_cast<const unsigned char*>(encoded->data()), encoded->size()) == 1);
    CHECK_DEMO(n == 64);
    Bytes out{std::byte{'S'}, std::byte{'Y'}, std::byte{'M'}, std::byte{'O'},
              std::byte{'D'}, std::byte{'T'}, std::byte{'R'}, std::byte{1}};
    auto field = [&](unsigned type, const Bytes& bytes) {
        out.push_back(static_cast<std::byte>(type));
        for (int shift : {24,16,8,0}) out.push_back(static_cast<std::byte>((bytes.size() >> shift) & 255));
        out.insert(out.end(), bytes.begin(), bytes.end());
    };
    field(1, *encoded); field(2, cert); field(3, signature);
    return out;
}
}
int main(int argc, char** argv) {
    if (argc != 3 && !(argc == 4 && std::string_view{argv[3]} == "--diagnostic-shared-root")) {
        std::cerr << "usage: workers-trust-demo plugin.so verifier [--diagnostic-shared-root]\n";
        return 2;
    }
    try {
        auto signing = key();
        auto root = certificate(signing.get());
        const auto plugin = std::filesystem::path{argv[1]};
        symod::AuthenticatedTrustManifest manifest{"demo.storage", {1,0,0}, digest(file_bytes(plugin)),
            {symod::TrustLevel::trusted_certificate, symod::TrustLevel::trusted_certificate}};
        auto signed_envelope = envelope(signing.get(), root, manifest);
        symod::WorkersAdmissionOptions options;
        options.verifier_executable = argv[2];
        options.trusted_root_der = root;
        options.diagnostic_shared_root = argc == 4;
        options.envelope_for = [&](const auto& path) -> std::optional<Bytes> {
            if (path != plugin) return std::nullopt;
            return signed_envelope;
        };
        std::cout << (options.diagnostic_shared_root ? "diagnostic shared root (no filesystem isolation)\n"
                                                    : "private root isolation requested\n");
        symod::PluginManager manager;
        manager.set_load_admission(std::make_shared<symod::WorkersIsolatedAdmission>(options));
        manager.load(plugin, {symod::TrustLevel::trusted_certificate, symod::TrustLevel::trusted_certificate});
        manager.start("demo.storage");
        std::cout << "signed artifact verified and loaded\n";
        manager.shutdown();
        signed_envelope.back() ^= std::byte{1};
        bool rejected = false;
        try { manager.load(plugin, {symod::TrustLevel::trusted_certificate, symod::TrustLevel::trusted_certificate}); }
        catch (const symod::PluginManagerError&) { rejected = true; }
        CHECK_DEMO(rejected);
        std::cout << "tampered signature rejected; WORKERS TRUST PASS\n";
    } catch (const std::exception& e) { std::cerr << "Workers trust demo failed: " << e.what() << '\n'; return 1; }
}
