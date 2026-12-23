#pragma once

#include <symod/plugin_manager.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>

namespace symod::detail {

struct PluginManagerStateTestAccess final {
    static ManagerStateCoordinator::ReadLease acquire_read(PluginManager& manager) {
        return manager.state().acquire_read();
    }

    static ManagerStateCoordinator::WriteLease acquire_write(PluginManager& manager) {
        return manager.state().acquire_write();
    }

    static Plugin* find(PluginManager& manager, std::string_view id) noexcept {
        return manager.find_unlocked(id);
    }

    static const Plugin* find(const PluginManager& manager, std::string_view id) noexcept {
        return manager.find_unlocked(id);
    }

    static void erase_trust_policy_unchecked(PluginManager& manager, std::string_view id) {
        manager.trust_policies.erase(std::string{id});
    }

    static void erase_plugin_unchecked(PluginManager& manager, std::string_view id) {
        const auto it = std::find_if(manager.plugins.begin(), manager.plugins.end(), [id](const auto& plugin) {
            return plugin->metadata().id == id;
        });
        if (it != manager.plugins.end()) {
            manager.plugins.erase(it);
        }
        manager.call_gates.erase(std::string{id});
    }
};

} // namespace symod::detail
