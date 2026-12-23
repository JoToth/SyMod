#pragma once

#include <symod/plugin_version.hpp>

namespace symod {

struct UpgradeOnly final {};
struct DowngradeOnly final {};
struct AllowSameVersionChange final {};

struct ExactVersion final {
    PluginVersion version;
};

enum class ReloadDecision {
    reload,
    ignore,
    reject,
};

class ReloadPolicy final {
public:
    explicit ReloadPolicy(UpgradeOnly) noexcept;
    ReloadPolicy(UpgradeOnly, AllowSameVersionChange) noexcept;
    explicit ReloadPolicy(DowngradeOnly) noexcept;
    ReloadPolicy(DowngradeOnly, AllowSameVersionChange) noexcept;
    explicit ReloadPolicy(ExactVersion target) noexcept;

    [[nodiscard]] ReloadDecision decide(PluginVersion current, PluginVersion candidate) const noexcept;

private:
    enum class Direction {
        upgrade,
        downgrade,
        exact,
    };

    Direction direction{Direction::upgrade};
    bool allow_same_version_change{};
    PluginVersion exact_target{};
};

} // namespace symod
