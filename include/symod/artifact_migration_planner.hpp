#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include <symod/reload_policy.hpp>

namespace symod {

using ArtifactMigrationConverter = bool (*)(std::span<const std::byte> source, std::vector<std::byte>& destination);

struct ArtifactMigrationTransition final {
    PluginVersion from;
    PluginVersion to;
    ArtifactMigrationConverter converter;

    [[nodiscard]] bool operator==(const ArtifactMigrationTransition&) const = default;
};

struct ArtifactMigrationPlan final {
    std::vector<ArtifactMigrationTransition> transitions;
};

class ArtifactMigrationPlanner final {
public:
    [[nodiscard]] std::optional<ArtifactMigrationPlan> plan(
        PluginVersion current,
        PluginVersion target,
        std::span<const ArtifactMigrationTransition> available_transitions) const;
};

} // namespace symod
