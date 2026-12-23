#include <symod/opened_plugin_artifact.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace {
struct TemporaryArtifact {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("symod-artifact-test-" + std::to_string(::getpid()));
    ~TemporaryArtifact() { std::error_code error; std::filesystem::remove(path, error); }
};
}

TEST_CASE("sealed snapshots remain unchanged after source overwrite") {
    TemporaryArtifact file;
    const std::string original(40000, 'a');
    { std::ofstream out(file.path, std::ios::binary); out << original; REQUIRE(out.good()); }
    auto snapshot = symod::OpenedPluginArtifact::snapshot(file.path);
    REQUIRE(snapshot.sealed());
    { std::ofstream out(file.path); out << "changed"; }
    std::string data(original.size(), char{});
    CHECK(::pread(snapshot.native_handle(), data.data(), data.size(), 0) == static_cast<ssize_t>(data.size()));
    CHECK(data == original);
    CHECK(::pwrite(snapshot.native_handle(), "X", 1, 0) == -1);
}

TEST_CASE("sealed snapshots reject missing files directories and oversized artifacts") {
    TemporaryArtifact file;
    std::error_code error;
    std::filesystem::remove(file.path, error);
    CHECK_THROWS_AS(symod::OpenedPluginArtifact::snapshot(file.path), symod::PluginArtifactOpenError);
    CHECK_THROWS_AS(symod::OpenedPluginArtifact::snapshot(file.path.parent_path()), symod::PluginArtifactOpenError);
    { std::ofstream out(file.path); REQUIRE(out.good()); }
    REQUIRE(::truncate(file.path.c_str(), 256LL * 1024 * 1024 + 1) == 0);
    CHECK_THROWS_AS(symod::OpenedPluginArtifact::snapshot(file.path), symod::PluginArtifactOpenError);
}
