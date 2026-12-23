#include <catch2/catch_test_macros.hpp>

#include <symod/openssl_trust_backend.hpp>

#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

std::array<std::byte, 32> digest(std::initializer_list<unsigned int> bytes) {
    std::array<std::byte, 32> value{};
    std::size_t index = 0;
    for (const auto byte : bytes) value[index++] = static_cast<std::byte>(byte);
    return value;
}

} // namespace

TEST_CASE("artifact digest verification binds the authenticated manifest to the complete file bytes") {
    const auto path = std::filesystem::temp_directory_path() / "symod-red9-artifact.bin";
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        REQUIRE(output.good());
        output << "SyMod artifact\n";
    }

    symod::OpenSslArtifactDigestVerifier verifier;

    // SHA-256("SyMod artifact\\n")
    const symod::ArtifactDigest expected{
        .algorithm = symod::ArtifactDigestAlgorithm::sha256,
        .value = digest({
            0xe3,0x9a,0x5e,0xc6,0x78,0x60,0xd3,0xf7,
            0xf8,0x22,0xee,0x83,0x86,0x7e,0x8b,0x57,
            0x4f,0x5b,0x9f,0x55,0xeb,0x34,0xd2,0xa8,
            0x49,0x02,0xad,0xd7,0xae,0xe5,0x0c,0xd5,
        }),
    };

    REQUIRE(verifier.verify_file(path.c_str(), expected) ==
            symod::ArtifactDigestVerificationStatus::match);

    auto wrong = expected;
    wrong.value[0] ^= std::byte{0xff};
    REQUIRE(verifier.verify_file(path.c_str(), wrong) ==
            symod::ArtifactDigestVerificationStatus::mismatch);

    REQUIRE(verifier.verify_file("/definitely/not/a/symod/plugin.so", expected) ==
            symod::ArtifactDigestVerificationStatus::io_error);

    const auto directory = std::filesystem::temp_directory_path() / "symod-red9-artifact-dir";
    std::filesystem::create_directories(directory);
    REQUIRE(verifier.verify_file(directory.c_str(), expected) ==
            symod::ArtifactDigestVerificationStatus::io_error);

    std::error_code ignored;
    std::filesystem::remove(directory, ignored);
    std::filesystem::remove(path, ignored);
}
