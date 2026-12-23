#include <catch2/catch_test_macros.hpp>
#include <symod/plugin_artifact_watcher.hpp>

#include <filesystem>
#include <fstream>
#include <string>

namespace {

class TemporaryArtifact final {
public:
    TemporaryArtifact()
        : directory{std::filesystem::temp_directory_path() / "symod-live-change-red"},
          path{directory / "plugin.so"} {
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory);
        write("initial artifact");
    }

    ~TemporaryArtifact() {
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
    }

    void write(const std::string& contents) const {
        std::ofstream output{path, std::ios::binary | std::ios::trunc};
        output << contents;
    }

    std::filesystem::path directory;
    std::filesystem::path path;
};

} // namespace

TEST_CASE("plugin artifact watcher reports a change after the watched artifact is replaced") {
    TemporaryArtifact artifact;
    symod::PluginArtifactWatcher watcher{artifact.path};

    REQUIRE_FALSE(watcher.poll_changed());

    artifact.write("replacement artifact with a different size");

    REQUIRE(watcher.poll_changed());
}


TEST_CASE("plugin artifact watcher reports readiness only after a changed artifact remains stable across polls") {
    TemporaryArtifact artifact;
    symod::PluginArtifactWatcher watcher{artifact.path};

    REQUIRE_FALSE(watcher.poll_ready());

    artifact.write("first changed artifact");

    REQUIRE_FALSE(watcher.poll_ready());
    REQUIRE(watcher.poll_ready());
}
