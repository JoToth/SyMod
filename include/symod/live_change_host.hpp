#pragma once

#include <symod/live_change_snapshot.hpp>

namespace symod {

class LiveChangeHost final {
public:
    explicit LiveChangeHost(LiveChangeSnapshot snapshot);

    [[nodiscard]] const LiveChangeSnapshot& snapshot() const noexcept;

    [[nodiscard]] bool commit(
        const LiveChangeSnapshot& expected,
        LiveChangeSnapshot changed);

private:
    LiveChangeSnapshot current_;
};

} // namespace symod
