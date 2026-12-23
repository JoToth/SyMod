#pragma once

#include <cstddef>
#include <vector>

#include <symod/reload_policy.hpp>
#include <symod/state_migration_planner.hpp>

namespace symod {

struct LiveChangeSnapshot final {
    PluginVersion version;
    std::vector<std::byte> artifact;
    StateEnvelope state;
};

} // namespace symod
