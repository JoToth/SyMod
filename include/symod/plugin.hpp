#pragma once

#include <symod/shared_library.hpp>
#include <symod/opened_plugin_artifact.hpp>
#include <symod/plugin_version.hpp>
#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>
#include <symod/state_abi.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace symod {

class PluginContractError final : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

enum class PluginState {
    loaded,
    running,
    stopped,
    unloaded,
};

class PluginLifecycleError final : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct PluginDependency final {
    std::string id;
    const symod_attribute_pack* requirements{};
    symod_plugin_release_requirement release_requirement{};
};

struct PluginMetadata final {
    std::uint32_t abi_version{};
    std::string id;
    std::string name;
    PluginVersion release_version{};
    const symod_attribute_pack* attributes{};
    std::vector<PluginDependency> dependencies;
};

class PluginManager;
class PluginCallHandle;

class Plugin final {
public:
    [[nodiscard]] static Plugin load(const std::filesystem::path& path);

    Plugin(Plugin&& other) noexcept;
    Plugin& operator=(Plugin&& other) noexcept;
    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;
    ~Plugin() noexcept;

    void start();
    void stop();
    void unload();

    [[nodiscard]] PluginState state() const noexcept { return current_state; }
    [[nodiscard]] const PluginMetadata& metadata() const noexcept { return plugin_metadata; }
    [[nodiscard]] const std::filesystem::path& artifact_path() const noexcept { return source_path; }
    [[nodiscard]] bool supports_release_transition(PluginVersion from, PluginVersion to) const;

private:
    friend class PluginManager;
    friend class PluginCallHandle;

    [[nodiscard]] static Plugin load(OpenedPluginArtifact artifact);
    [[nodiscard]] static Plugin load_impl(
        SharedLibrary library,
        std::filesystem::path source_path,
        std::optional<OpenedPluginArtifact> opened_artifact);

    void restart_after_stop();
    [[nodiscard]] const symod_plugin_state_api* state_api() const;

    Plugin(SharedLibrary library, PluginMetadata metadata, std::filesystem::path path,
           symod_plugin_start_fn start, symod_plugin_stop_fn stop,
           symod_plugin_can_transition_fn compatibility,
           std::optional<OpenedPluginArtifact> artifact = std::nullopt)
        : opened_artifact{std::move(artifact)},
          shared_library{std::move(library)},
          plugin_metadata{std::move(metadata)},
          source_path{std::move(path)},
          start_callback{start},
          stop_callback{stop},
          compatibility_callback{compatibility} {}

    std::optional<OpenedPluginArtifact> opened_artifact;
    SharedLibrary shared_library;
    PluginMetadata plugin_metadata;
    std::filesystem::path source_path;
    symod_plugin_start_fn start_callback{};
    symod_plugin_stop_fn stop_callback{};
    symod_plugin_can_transition_fn compatibility_callback{};
    PluginState current_state{PluginState::loaded};
};

} // namespace symod
