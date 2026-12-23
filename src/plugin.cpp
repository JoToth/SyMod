#include <symod/plugin.hpp>
#include <symod/attribute.hpp>
#include <symod/plugin_abi.h>

#include <algorithm>
#include <utility>

namespace {
template <typename Callback>
int invoke_lifecycle_callback(Callback callback, const char* failure_message) {
    try {
        return callback();
    } catch (...) {
        throw symod::PluginLifecycleError{failure_message};
    }
}
} // namespace


namespace symod {

Plugin::Plugin(Plugin&& other) noexcept
    : opened_artifact{std::move(other.opened_artifact)},
      shared_library{std::move(other.shared_library)},
      plugin_metadata{std::move(other.plugin_metadata)},
      source_path{std::move(other.source_path)},
      start_callback{std::exchange(other.start_callback, nullptr)},
      stop_callback{std::exchange(other.stop_callback, nullptr)},
      compatibility_callback{std::exchange(other.compatibility_callback, nullptr)},
      current_state{std::exchange(other.current_state, PluginState::unloaded)} {}

Plugin::~Plugin() noexcept {
    if (current_state == PluginState::running) {
        try {
            (void)stop_callback();
        } catch (...) {
            // Destruction is best-effort and must never let plugin code
            // terminate the host by escaping this noexcept boundary.
        }
    }

    // Do not retain executable references into the DSO while member
    // destruction releases the SharedLibrary ownership.
    start_callback = nullptr;
    stop_callback = nullptr;
    compatibility_callback = nullptr;
}

Plugin& Plugin::operator=(Plugin&& other) noexcept {
    if (this == &other) {
        return *this;
    }

    // Invalidate executable references into the currently owned DSO before
    // SharedLibrary move-assignment releases that DSO.
    start_callback = nullptr;
    stop_callback = nullptr;
    compatibility_callback = nullptr;

    shared_library = std::move(other.shared_library);
    opened_artifact = std::move(other.opened_artifact);
    plugin_metadata = std::move(other.plugin_metadata);
    source_path = std::move(other.source_path);
    start_callback = std::exchange(other.start_callback, nullptr);
    stop_callback = std::exchange(other.stop_callback, nullptr);
    compatibility_callback = std::exchange(other.compatibility_callback, nullptr);
    current_state = std::exchange(other.current_state, PluginState::unloaded);

    return *this;
}


const symod_plugin_state_api* Plugin::state_api() const {
    void* symbol = shared_library.find_symbol("symod_plugin_state_entry");
    if (symbol == nullptr) {
        return nullptr;
    }

    const auto entry = reinterpret_cast<symod_plugin_state_entry_fn>(symbol);
    const auto* api = entry();
    if (api == nullptr || api->abi_version != SYMOD_PLUGIN_STATE_ABI_VERSION ||
        api->state_size == nullptr || api->export_state == nullptr || api->import_state == nullptr) {
        throw PluginContractError{"invalid SyMod plugin state API"};
    }
    return api;
}

Plugin Plugin::load(const std::filesystem::path& path) {
    return load_impl(SharedLibrary::load(path), path, std::nullopt);
}

Plugin Plugin::load(OpenedPluginArtifact artifact) {
    auto source_path = artifact.original_path();
    auto library = SharedLibrary::load(artifact.loader_path());
    return load_impl(
        std::move(library),
        std::move(source_path),
        std::optional<OpenedPluginArtifact>{std::move(artifact)});
}

Plugin Plugin::load_impl(
    SharedLibrary library,
    std::filesystem::path source_path,
    std::optional<OpenedPluginArtifact> opened_artifact) {
    void* symbol = library.find_symbol("symod_plugin_entry");
    if (symbol == nullptr) {
        throw PluginContractError{"missing symod_plugin_entry"};
    }

    const auto entry = reinterpret_cast<symod_plugin_entry_fn>(symbol);
    const symod_plugin_descriptor* descriptor = entry();
    if (descriptor == nullptr) {
        throw PluginContractError{"plugin descriptor is null"};
    }

    if (descriptor->abi_version != SYMOD_PLUGIN_ABI_VERSION) {
        throw PluginContractError{"unsupported SyMod plugin ABI version"};
    }

    if (descriptor->start == nullptr || descriptor->stop == nullptr) {
        throw PluginContractError{"plugin descriptor is missing a mandatory lifecycle callback"};
    }

    if (descriptor->id == nullptr || descriptor->id[0] == '\0') {
        throw PluginContractError{"plugin id is null or empty"};
    }
    if (descriptor->name == nullptr) {
        throw PluginContractError{"plugin name is null"};
    }

    if (descriptor->dependency_count > 0 && descriptor->dependencies == nullptr) {
        throw PluginContractError{"plugin dependency list is null"};
    }

    std::vector<PluginDependency> dependencies;
    dependencies.reserve(descriptor->dependency_count);
    for (std::size_t index = 0; index < descriptor->dependency_count; ++index) {
        const auto& dependency_descriptor = descriptor->dependencies[index];
        const char* dependency = dependency_descriptor.id;
        if (dependency == nullptr || dependency[0] == '\0') {
            throw PluginContractError{"plugin dependency id is null or empty"};
        }
        if (std::find_if(dependencies.cbegin(), dependencies.cend(), [dependency](const PluginDependency& existing) {
                return existing.id == dependency;
            }) != dependencies.cend()) {
            throw PluginContractError{"duplicate plugin dependency id"};
        }
        if (dependency_descriptor.requirements != nullptr &&
            !validate_attribute_pack(*dependency_descriptor.requirements)) {
            throw PluginContractError{"invalid plugin dependency requirement attribute pack"};
        }
        if ((dependency_descriptor.release_requirement.flags &
             ~SYMOD_PLUGIN_RELEASE_REQUIREMENT_KNOWN_FLAGS) != 0u) {
            throw PluginContractError{"invalid plugin dependency release requirement flags"};
        }
        dependencies.push_back(PluginDependency{dependency, dependency_descriptor.requirements,
                                                dependency_descriptor.release_requirement});
    }

    symod_plugin_can_transition_fn compatibility_callback = nullptr;
    if (void* compatibility_symbol = library.find_symbol("symod_plugin_compatibility_entry");
        compatibility_symbol != nullptr) {
        const auto compatibility_entry =
            reinterpret_cast<symod_plugin_compatibility_entry_fn>(compatibility_symbol);
        const auto* compatibility_api = compatibility_entry();
        if (compatibility_api == nullptr ||
            compatibility_api->abi_version != SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION ||
            compatibility_api->can_transition == nullptr) {
            throw PluginContractError{"invalid SyMod plugin compatibility API"};
        }
        compatibility_callback = compatibility_api->can_transition;
    }

    PluginMetadata metadata{descriptor->abi_version, descriptor->id, descriptor->name,
                            PluginVersion{descriptor->release_version.major,
                                          descriptor->release_version.minor,
                                          descriptor->release_version.patch},
                            descriptor->attributes, std::move(dependencies)};
    return Plugin{std::move(library), std::move(metadata), std::move(source_path), descriptor->start, descriptor->stop,
                  compatibility_callback, std::move(opened_artifact)};
}

} // namespace symod

// v0.3 GREEN #1: implement only the proven loaded -> running transition.
namespace symod {
void Plugin::start() {
    if (current_state != PluginState::loaded) {
        throw PluginLifecycleError{"plugin cannot be started from its current state"};
    }

    if (invoke_lifecycle_callback(start_callback, "plugin start callback threw an exception") != 0) {
        throw PluginLifecycleError{"plugin start callback failed"};
    }
    current_state = PluginState::running;
}

void Plugin::stop() {
    if (current_state != PluginState::running) {
        throw PluginLifecycleError{"plugin cannot be stopped from its current state"};
    }

    if (invoke_lifecycle_callback(stop_callback, "plugin stop callback threw an exception") != 0) {
        throw PluginLifecycleError{"plugin stop callback failed"};
    }
    current_state = PluginState::stopped;
}

void Plugin::restart_after_stop() {
    if (current_state != PluginState::stopped) { throw PluginLifecycleError{"plugin cannot be restarted from its current state"}; }

    if (invoke_lifecycle_callback(start_callback, "plugin start callback threw an exception") != 0) {
        current_state = PluginState::loaded;
        throw PluginLifecycleError{"plugin start callback failed"};
    }
    current_state = PluginState::running;
}
} // namespace symod

// v0.4 GREEN #1: release the owned DSO before reporting the plugin as unloaded.
namespace symod {
void Plugin::unload() {
    if (current_state == PluginState::running) {
        throw PluginLifecycleError{"a running plugin cannot be unloaded"};
    }

    start_callback = nullptr;
    stop_callback = nullptr;
    compatibility_callback = nullptr;
    shared_library.unload();
    opened_artifact.reset();
    current_state = PluginState::unloaded;
}
} // namespace symod

namespace symod {
bool Plugin::supports_release_transition(PluginVersion from, PluginVersion to) const {
    if (compatibility_callback == nullptr) {
        return false;
    }

    try {
        return compatibility_callback(
                   symod_plugin_version{from.major, from.minor, from.patch},
                   symod_plugin_version{to.major, to.minor, to.patch}) != 0;
    } catch (...) {
        throw PluginLifecycleError{"plugin release compatibility callback threw an exception"};
    }
}
} // namespace symod
