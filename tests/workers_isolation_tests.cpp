#include <symod/workers_isolated_admission.hpp>
#include <symod/signed_manifest_codec.hpp>
#include <symod/plugin_manager.hpp>
#include <catch2/catch_test_macros.hpp>
#include <openssl/evp.h>
#include <openssl/x509v3.h>
#include <algorithm>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <memory>
#include <unistd.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include "../src/isolation_wire.hpp"
#ifdef SYMOD_WORKERS_FAULTS
#include "workers_faults.hpp"
#endif

extern char** environ;

namespace {
using Bytes = std::vector<std::byte>;
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
Bytes file_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in.good());
    std::vector<char> chars{std::istreambuf_iterator<char>{in}, {}};
    Bytes bytes;
    for (unsigned char c : chars) bytes.push_back(static_cast<std::byte>(c));
    return bytes;
}
Key key() {
    EVP_PKEY* value = EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519");
    REQUIRE(value);
    return {value, EVP_PKEY_free};
}
Bytes certificate(EVP_PKEY* key) {
    std::unique_ptr<X509, decltype(&X509_free)> cert(X509_new(), X509_free);
    REQUIRE(cert);
    REQUIRE(X509_set_version(cert.get(), 2) == 1);
    REQUIRE(ASN1_INTEGER_set(X509_get_serialNumber(cert.get()), 1) == 1);
    REQUIRE(X509_gmtime_adj(X509_getm_notBefore(cert.get()), -60));
    REQUIRE(X509_gmtime_adj(X509_getm_notAfter(cert.get()), 3600));
    REQUIRE(X509_set_pubkey(cert.get(), key) == 1);
    auto* name = X509_get_subject_name(cert.get());
    REQUIRE(X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
        reinterpret_cast<const unsigned char*>("SyMod test root"), -1, -1, 0) == 1);
    REQUIRE(X509_set_issuer_name(cert.get(), name) == 1);
    auto* ext = X509V3_EXT_conf_nid(nullptr, nullptr, NID_basic_constraints, "critical,CA:TRUE");
    REQUIRE(ext);
    REQUIRE(X509_add_ext(cert.get(), ext, -1) == 1);
    X509_EXTENSION_free(ext);
    REQUIRE(X509_sign(cert.get(), key, nullptr) > 0);
    int size = i2d_X509(cert.get(), nullptr);
    REQUIRE(size > 0);
    Bytes out(size); auto* ptr = reinterpret_cast<unsigned char*>(out.data());
    REQUIRE(i2d_X509(cert.get(), &ptr) == size);
    return out;
}
symod::ArtifactDigest digest(const Bytes& data) {
    symod::ArtifactDigest out;
    unsigned n = 0;
    REQUIRE(EVP_Digest(data.data(), data.size(), reinterpret_cast<unsigned char*>(out.value.data()),
                       &n, EVP_sha256(), nullptr) == 1);
    REQUIRE(n == 32);
    return out;
}
Bytes envelope(EVP_PKEY* key, const Bytes& cert, const symod::AuthenticatedTrustManifest& manifest) {
    auto encoded = symod::encode_signed_manifest(manifest);
    REQUIRE(encoded);
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    REQUIRE(ctx);
    REQUIRE(EVP_DigestSignInit(ctx.get(), nullptr, nullptr, nullptr, key) == 1);
    Bytes signature(64); std::size_t n = signature.size();
    REQUIRE(EVP_DigestSign(ctx.get(), reinterpret_cast<unsigned char*>(signature.data()), &n,
        reinterpret_cast<const unsigned char*>(encoded->data()), encoded->size()) == 1);
    REQUIRE(n == 64);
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
TEST_CASE("Workers verifies signed sealed artifacts before plugin loading") {
    auto signing = key();
    auto root = certificate(signing.get());
    const auto plugin = std::filesystem::path{SYMOD_VALID_PLUGIN_PATH};
    auto bytes = file_bytes(plugin);
    symod::AuthenticatedTrustManifest manifest{"symod.test.valid", {2,4,0}, digest(bytes),
        {symod::TrustLevel::trusted_certificate, symod::TrustLevel::trusted_certificate}};
    auto signed_envelope = envelope(signing.get(), root, manifest);
    symod::WorkersAdmissionOptions options;
    options.verifier_executable = SYMOD_WORKERS_VERIFIER_PATH;
    options.trusted_root_der = root;
    options.diagnostic_shared_root = true; // CI may lack mount/user namespaces
    options.envelope_for = [&](const auto& path) -> std::optional<Bytes> {
        if (path != plugin) return std::nullopt;
        return signed_envelope;
    };
#ifdef SYMOD_WORKERS_FAULTS
    {
        auto artifact = symod::OpenedPluginArtifact::snapshot(plugin);
        symod::WorkersIsolatedAdmission probe(options);
        for (auto fault : {symod_test::WorkersFault::socket_pair, symod_test::WorkersFault::send_data,
                           symod_test::WorkersFault::read_artifact}) {
            symod_test::workers_fault = fault;
            auto decision = probe.admit(artifact);
            symod_test::workers_fault = symod_test::WorkersFault::none;
            CHECK(decision == symod::PluginLoadAdmissionDecision::reject);
        }
        auto invalid_root = options;
        invalid_root.delegated_cgroup_root = "/nonexistent/symod-cgroup";
        CHECK(symod::WorkersIsolatedAdmission(invalid_root).admit(artifact) ==
              symod::PluginLoadAdmissionDecision::reject);
    }
#endif
    auto admission = std::make_shared<symod::WorkersIsolatedAdmission>(options);
    symod::PluginManager manager;
    manager.set_load_admission(admission);
    REQUIRE_NOTHROW(manager.load(plugin, {symod::TrustLevel::trusted_certificate,
                                         symod::TrustLevel::unsigned_artifact}));
    CHECK_THROWS_AS(manager.load_child("symod.test.valid", SYMOD_DEPENDENT_PLUGIN_PATH, {}),
                    symod::PluginManagerError);
    REQUIRE_NOTHROW(manager.reload("symod.test.valid", plugin));
    manager.shutdown();

    manifest.artifact_digest.value[0] ^= std::byte{1};
    signed_envelope = envelope(signing.get(), root, manifest);
    CHECK_THROWS_AS(manager.load(plugin), symod::PluginManagerError);
    manifest.artifact_digest = digest(bytes);
    manifest.plugin_id = "other.plugin";
    signed_envelope = envelope(signing.get(), root, manifest);
    CHECK_THROWS_AS(manager.load(plugin), symod::PluginManagerError);
    signed_envelope.back() ^= std::byte{1};
    CHECK_THROWS_AS(manager.load(plugin), symod::PluginManagerError);
    auto other = key();
    options.trusted_root_der = certificate(other.get());
    manager.set_load_admission(std::make_shared<symod::WorkersIsolatedAdmission>(options));
    signed_envelope = envelope(signing.get(), root, manifest);
    CHECK_THROWS_AS(manager.load(plugin), symod::PluginManagerError);
}

TEST_CASE("Workers admission rejects invalid configuration and unavailable verifiers") {
    auto signing = key();
    auto root = certificate(signing.get());
    const auto plugin = std::filesystem::path{SYMOD_VALID_PLUGIN_PATH};
    auto bytes = file_bytes(plugin);
    auto artifact = symod::OpenedPluginArtifact::snapshot(plugin);
    symod::AuthenticatedTrustManifest manifest{"symod.test.valid", {2,4,0}, digest(bytes),
        {symod::TrustLevel::trusted_certificate, symod::TrustLevel::trusted_certificate}};
    auto signed_envelope = envelope(signing.get(), root, manifest);
    symod::WorkersAdmissionOptions options;
    symod::WorkersIsolatedAdmission unconfigured(options);
    CHECK(unconfigured.admit(artifact) == symod::PluginLoadAdmissionDecision::reject);
    options.verifier_executable = "/nonexistent/symod-verifier";
    options.trusted_root_der = root;
    options.diagnostic_shared_root = true;
    options.envelope_for = [&](const auto&) -> std::optional<Bytes> { return signed_envelope; };
    symod::WorkersIsolatedAdmission missing(options);
    CHECK(missing.admit(artifact) == symod::PluginLoadAdmissionDecision::reject);
    options.envelope_for = [](const auto&) -> std::optional<Bytes> { throw 1; };
    symod::WorkersIsolatedAdmission throwing(options);
    CHECK(throwing.admit(artifact) == symod::PluginLoadAdmissionDecision::reject);
    options.envelope_for = [](const auto&) -> std::optional<Bytes> { return std::nullopt; };
    symod::WorkersIsolatedAdmission unsigned_plugin(options);
    CHECK(unsigned_plugin.admit(artifact) == symod::PluginLoadAdmissionDecision::allow);
    CHECK(unsigned_plugin.inspect(artifact, symod::TrustLevel::trusted_certificate).decision ==
          symod::PluginLoadAdmissionDecision::reject);
}

TEST_CASE("isolated verifier exits after valid and invalid signed requests") {
    using namespace symod::wire;
    auto signing = key();
    auto root = certificate(signing.get());
    auto bytes = file_bytes(SYMOD_VALID_PLUGIN_PATH);
    symod::AuthenticatedTrustManifest manifest{"symod.test.valid", {2,4,0}, digest(bytes),
        {symod::TrustLevel::trusted_certificate, symod::TrustLevel::trusted_certificate}};
    auto signed_envelope = envelope(signing.get(), root, manifest);
    for (bool valid : {true, false}) {
        int pair[2];
        REQUIRE(::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) == 0);
        posix_spawn_file_actions_t actions;
        REQUIRE(posix_spawn_file_actions_init(&actions) == 0);
        REQUIRE(posix_spawn_file_actions_addclose(&actions, pair[0]) == 0);
        REQUIRE(posix_spawn_file_actions_adddup2(&actions, pair[1], 3) == 0);
        if (pair[1] != 3) REQUIRE(posix_spawn_file_actions_addclose(&actions, pair[1]) == 0);
        char executable[] = SYMOD_WORKERS_VERIFIER_PATH;
        char argument[] = "--ipc-fd=3";
        char* argv[] = {executable, argument, nullptr};
        pid_t pid{};
        int spawned = posix_spawn(&pid, executable, &actions, nullptr, argv, environ);
        posix_spawn_file_actions_destroy(&actions);
        REQUIRE(spawned == 0);
        ::close(pair[1]);
        const auto deadline = Clock::now() + std::chrono::seconds(10);
        unsigned char ready{};
        REQUIRE(transfer(pair[0], &ready, 1, false, deadline));
        REQUIRE(ready == 'R');
        auto send_blob = [&](Bytes& data) {
            std::uint64_t size = data.size();
            return number(pair[0], size, true, deadline) &&
                transfer(pair[0], data.data(), data.size(), true, deadline);
        };
        auto request = signed_envelope;
        if (!valid) request.back() ^= std::byte{1};
        REQUIRE(send_blob(root));
        REQUIRE(send_blob(request));
        std::uint64_t level = static_cast<unsigned>(symod::TrustLevel::trusted_certificate);
        std::uint64_t size = bytes.size();
        REQUIRE(number(pair[0], level, true, deadline));
        REQUIRE(number(pair[0], size, true, deadline));
        REQUIRE(transfer(pair[0], bytes.data(), bytes.size(), true, deadline));
        unsigned char result{};
        REQUIRE(transfer(pair[0], &result, 1, false, deadline));
        CHECK(result == (valid ? 'Y' : 'N'));
        ::close(pair[0]);
        int status{};
        REQUIRE(::waitpid(pid, &status, 0) == pid);
        CHECK(WIFEXITED(status));
        CHECK(WEXITSTATUS(status) == 0);
    }
}

