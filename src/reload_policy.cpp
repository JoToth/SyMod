#include <symod/reload_policy.hpp>

namespace symod {

ReloadPolicy::ReloadPolicy(UpgradeOnly) noexcept {}

ReloadPolicy::ReloadPolicy(UpgradeOnly, AllowSameVersionChange) noexcept
    : allow_same_version_change{true} {}

ReloadPolicy::ReloadPolicy(DowngradeOnly) noexcept
    : direction{Direction::downgrade} {}

ReloadPolicy::ReloadPolicy(DowngradeOnly, AllowSameVersionChange) noexcept
    : direction{Direction::downgrade}, allow_same_version_change{true} {}

ReloadPolicy::ReloadPolicy(ExactVersion target) noexcept
    : direction{Direction::exact}, exact_target{target.version} {}

ReloadDecision ReloadPolicy::decide(PluginVersion current, PluginVersion candidate) const noexcept {
    if (direction == Direction::upgrade) {
        if (candidate > current) {
            return ReloadDecision::reload;
        }
        if (candidate < current) {
            return ReloadDecision::reject;
        }
        return allow_same_version_change ? ReloadDecision::reload : ReloadDecision::ignore;
    }

    if (direction == Direction::downgrade) {
        if (candidate < current) {
            return ReloadDecision::reload;
        }
        if (candidate > current) {
            return ReloadDecision::reject;
        }
        return allow_same_version_change ? ReloadDecision::reload : ReloadDecision::ignore;
    }

    if (candidate != exact_target) {
        return ReloadDecision::reject;
    }
    return current == exact_target ? ReloadDecision::ignore : ReloadDecision::reload;
}

} // namespace symod
