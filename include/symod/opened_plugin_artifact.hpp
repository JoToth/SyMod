#pragma once

#include <filesystem>
#include <stdexcept>
#include <utility>

namespace symod {

class PluginArtifactOpenError final : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class OpenedPluginArtifact final {
public:
    [[nodiscard]] static OpenedPluginArtifact open(const std::filesystem::path& path);
    // Linux sealed, bounded copy used when admission must bind verification to loading.
    [[nodiscard]] static OpenedPluginArtifact snapshot(const std::filesystem::path& path);
    [[nodiscard]] bool sealed() const noexcept;

    OpenedPluginArtifact(OpenedPluginArtifact&& other) noexcept;
    OpenedPluginArtifact& operator=(OpenedPluginArtifact&& other) noexcept;
    OpenedPluginArtifact(const OpenedPluginArtifact&) = delete;
    OpenedPluginArtifact& operator=(const OpenedPluginArtifact&) = delete;
    ~OpenedPluginArtifact() noexcept;

    [[nodiscard]] const std::filesystem::path& original_path() const noexcept { return original_path_; }
    [[nodiscard]] std::filesystem::path loader_path() const;
    [[nodiscard]] int native_handle() const noexcept { return fd_; }

private:
    OpenedPluginArtifact(int fd, std::filesystem::path original_path) noexcept
        : fd_{fd}, original_path_{std::move(original_path)} {}

    int fd_{-1};
    std::filesystem::path original_path_;
};

} // namespace symod
