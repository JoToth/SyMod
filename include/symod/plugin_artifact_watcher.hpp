#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>

namespace symod {

class PluginArtifactWatcher final {
public:
    explicit PluginArtifactWatcher(std::filesystem::path artifact_path);

    [[nodiscard]] bool poll_changed();
    [[nodiscard]] bool poll_ready();

private:
    struct ArtifactSnapshot final {
        std::uintmax_t size;
        std::filesystem::file_time_type write_time;

        [[nodiscard]] bool operator==(const ArtifactSnapshot&) const = default;
    };

    [[nodiscard]] ArtifactSnapshot snapshot() const;

    std::filesystem::path artifact_path;
    ArtifactSnapshot baseline;
    std::optional<ArtifactSnapshot> pending_snapshot;
};

} // namespace symod
