#pragma once

#include <optional>
#include <span>
#include <vector>

#include <symod/plugin.hpp>
#include <symod/plugin_version.hpp>

namespace symod {

struct ReleaseCompatibilityTransition final {
    PluginVersion from;
    PluginVersion to;

    [[nodiscard]] bool operator==(const ReleaseCompatibilityTransition&) const = default;
};

struct ReleaseCompatibilityPlan final {
    std::vector<ReleaseCompatibilityTransition> transitions;
};

class ReleaseCompatibilityPlanner final {
public:
    [[nodiscard]] std::optional<ReleaseCompatibilityPlan> plan(
        const Plugin& capability_provider,
        PluginVersion current,
        PluginVersion target,
        std::span<const PluginVersion> available_versions) const;
};

} // namespace symod
