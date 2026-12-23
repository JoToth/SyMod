#include <symod/plugin_artifact_watcher.hpp>

#include <utility>

namespace symod {

PluginArtifactWatcher::PluginArtifactWatcher(std::filesystem::path artifact_path)
    : artifact_path{std::move(artifact_path)}, baseline{snapshot()} {}

bool PluginArtifactWatcher::poll_ready() {
    const auto current = snapshot();
    if (current == baseline) {
        pending_snapshot.reset();
        return false;
    }

    if (!pending_snapshot || current != *pending_snapshot) {
        pending_snapshot = current;
        return false;
    }

    baseline = current;
    pending_snapshot.reset();
    return true;
}

bool PluginArtifactWatcher::poll_changed() {
    const auto current = snapshot();
    if (current == baseline) {
        return false;
    }

    baseline = current;
    return true;
}

PluginArtifactWatcher::ArtifactSnapshot PluginArtifactWatcher::snapshot() const {
    return ArtifactSnapshot{
        .size = std::filesystem::file_size(artifact_path),
        .write_time = std::filesystem::last_write_time(artifact_path),
    };
}

} // namespace symod
