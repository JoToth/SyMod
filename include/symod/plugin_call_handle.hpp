#pragma once

#include <symod/active_call_gate.hpp>
#include <symod/plugin.hpp>

#include <utility>

namespace symod {

class PluginManager;

/** Holds a call lease until destruction.
 * Symbols obtained through find_symbol() must only be used while this handle
 * remains alive. Release the handle before waiting for a lifecycle operation
 * that needs to quiesce the plugin.
 */
class PluginCallHandle final {
public:
    PluginCallHandle(PluginCallHandle&&) noexcept = default;
    PluginCallHandle& operator=(PluginCallHandle&&) noexcept = default;
    PluginCallHandle(const PluginCallHandle&) = delete;
    PluginCallHandle& operator=(const PluginCallHandle&) = delete;
    ~PluginCallHandle() noexcept = default;

    [[nodiscard]] Plugin* get() const noexcept { return plugin_; }
    [[nodiscard]] Plugin& operator*() const noexcept { return *plugin_; }
    [[nodiscard]] Plugin* operator->() const noexcept { return plugin_; }
    // The returned symbol is valid only while this handle remains alive.
    [[nodiscard]] void* find_symbol(std::string_view name) const {
        return plugin_->shared_library.find_symbol(name);
    }
    [[nodiscard]] explicit operator bool() const noexcept { return plugin_ != nullptr; }

private:
    friend class PluginManager;

    PluginCallHandle(Plugin* plugin, ActiveCallGate::Lease lease) noexcept
        : plugin_{plugin}, lease_{std::move(lease)} {}

    Plugin* plugin_{};
    ActiveCallGate::Lease lease_;
};

} // namespace symod
