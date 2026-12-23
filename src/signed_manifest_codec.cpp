#include <symod/signed_manifest_codec.hpp>
#include <algorithm>
#include <cstdint>

namespace symod {
namespace {
constexpr std::byte magic[]{std::byte{'S'}, std::byte{'Y'}, std::byte{'M'}, std::byte{'M'}, std::byte{1}};
bool valid_level(unsigned n) { return n <= static_cast<unsigned>(TrustLevel::trusted_certificate); }
bool valid_id(const std::string& id) {
    return !id.empty() && id.size() <= 255 && std::all_of(id.begin(), id.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
    });
}
}
std::optional<std::vector<std::byte>> encode_signed_manifest(const AuthenticatedTrustManifest& m) {
    if (!valid_id(m.plugin_id) || m.artifact_digest.algorithm != ArtifactDigestAlgorithm::sha256 ||
        !valid_level(static_cast<unsigned>(m.trust_requirement.self_environment)) ||
        !valid_level(static_cast<unsigned>(m.trust_requirement.descendants))) return std::nullopt;
    std::vector<std::byte> out(std::begin(magic), std::end(magic));
    out.push_back(static_cast<std::byte>(m.plugin_id.size()));
    for (unsigned char c : m.plugin_id) out.push_back(static_cast<std::byte>(c));
    for (auto v : {m.plugin_version.major, m.plugin_version.minor, m.plugin_version.patch})
        for (int shift : {24, 16, 8, 0}) out.push_back(static_cast<std::byte>((v >> shift) & 255));
    out.insert(out.end(), m.artifact_digest.value.begin(), m.artifact_digest.value.end());
    out.push_back(static_cast<std::byte>(m.trust_requirement.self_environment));
    out.push_back(static_cast<std::byte>(m.trust_requirement.descendants));
    return out;
}
std::optional<AuthenticatedTrustManifest> parse_signed_manifest(std::span<const std::byte> b) {
    if (b.size() < sizeof(magic) + 1 || !std::equal(std::begin(magic), std::end(magic), b.begin()))
        return std::nullopt;
    const auto n = std::to_integer<unsigned>(b[sizeof(magic)]);
    if (b.size() != sizeof(magic) + 1 + n + 12 + 32 + 2) return std::nullopt;
    std::size_t p = sizeof(magic) + 1;
    std::string id;
    for (unsigned i = 0; i < n; ++i) id.push_back(static_cast<char>(std::to_integer<unsigned>(b[p++])));
    if (!valid_id(id)) return std::nullopt;
    auto read = [&]() {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v = (v << 8) | std::to_integer<unsigned>(b[p++]);
        return v;
    };
    PluginVersion version{read(), read(), read()};
    ArtifactDigest digest;
    std::copy_n(b.begin() + static_cast<std::ptrdiff_t>(p), 32, digest.value.begin()); p += 32;
    auto self = std::to_integer<unsigned>(b[p++]), descendants = std::to_integer<unsigned>(b[p]);
    if (!valid_level(self) || !valid_level(descendants)) return std::nullopt;
    return AuthenticatedTrustManifest{std::move(id), version, digest,
        {static_cast<TrustLevel>(self), static_cast<TrustLevel>(descendants)}};
}
}
