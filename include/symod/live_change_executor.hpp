#pragma once

#include <optional>

#include <symod/live_change_planner.hpp>
#include <symod/live_change_snapshot.hpp>

namespace symod {

class LiveChangeExecutor final {
public:
    [[nodiscard]] std::optional<LiveChangeSnapshot> execute(
        const LiveChangeSnapshot& snapshot,
        const LiveChangePlan& plan) const;
};

} // namespace symod
