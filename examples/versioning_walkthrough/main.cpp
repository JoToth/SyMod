#include <symod/plugin_manager.hpp>
#include <symod/release_compatibility_planner.hpp>

#include <array>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
constexpr std::string_view plugin_id{"symod.example.versioning"};
constexpr symod::PluginVersion v23{2, 3, 0};
constexpr symod::PluginVersion v24{2, 4, 0};
constexpr symod::PluginVersion v25{2, 5, 0};

bool copy_state(std::span<const std::byte> source, std::vector<std::byte>& destination) {
    destination.assign(source.begin(), source.end());
    return true;
}

std::string version_text(symod::PluginVersion version) {
    return std::to_string(version.major) + "." + std::to_string(version.minor) + "." + std::to_string(version.patch);
}

symod::PluginVersion current_release(symod::PluginManager& manager) {
    auto handle = manager.try_acquire_plugin(plugin_id);
    if (!handle) {
        throw std::runtime_error{"versioning example could not acquire plugin"};
    }
    return (*handle)->metadata().release_version;
}
}

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "usage: symod_versioning_walkthrough <plugin-v2.3> <plugin-v2.4> <plugin-v2.5>\n";
        return 2;
    }

    try {
        const std::filesystem::path plugin_v23{argv[1]};
        const std::filesystem::path plugin_v24{argv[2]};
        const std::filesystem::path plugin_v25{argv[3]};
        const std::array upgrades{
            symod::StateMigrationTransition{{1}, {2}, &copy_state},
            symod::StateMigrationTransition{{2}, {3}, &copy_state},
        };
        const std::array downgrades{
            symod::StateMigrationTransition{{3}, {2}, &copy_state},
            symod::StateMigrationTransition{{2}, {1}, &copy_state},
        };

        symod::PluginManager manager;
        manager.load(plugin_v23);
        manager.start(plugin_id);
        std::cout << "loaded release=" << version_text(current_release(manager)) << " schema=1\n";

        const std::array direct_upgrade_artifacts{symod::PluginReleaseArtifact{v24, plugin_v24}};
        manager.reload_stateful(plugin_id, v24, direct_upgrade_artifacts, std::span{upgrades}.first<1>());
        std::cout << "direct upgrade committed route=2.3.0->2.4.0 schema=1->2\n";

        const std::array second_upgrade_artifacts{symod::PluginReleaseArtifact{v25, plugin_v25}};
        manager.reload_stateful(plugin_id, v25, second_upgrade_artifacts, std::span{upgrades}.last<1>());
        std::cout << "direct upgrade committed route=2.4.0->2.5.0 schema=2->3\n";

        const std::array downgrade_artifacts{
            symod::PluginReleaseArtifact{v24, plugin_v24},
            symod::PluginReleaseArtifact{v23, plugin_v23},
        };
        manager.reload_stateful(plugin_id, v23, downgrade_artifacts, downgrades);
        std::cout << "multi-hop downgrade committed route=2.5.0->2.4.0->2.3.0 schema=3->2->1\n";

        const std::array rejected_upgrade_artifacts{symod::PluginReleaseArtifact{v25, plugin_v25}};
        try {
            manager.reload_stateful(plugin_id, v25, rejected_upgrade_artifacts, upgrades);
            throw std::runtime_error{"versioning example expected directed transition rejection"};
        } catch (const symod::PluginManagerError&) {
            if (current_release(manager) != v23) {
                throw std::runtime_error{"rejected directed transition changed the loaded release"};
            }
            std::cout << "rejected directed transition route=2.3.0->2.5.0\n";
        }

        manager.shutdown();
        std::cout << "shutdown completed cleanly\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "versioning walkthrough failed: " << error.what() << '\n';
        return 1;
    }
}
