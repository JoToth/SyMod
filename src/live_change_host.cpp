#include <symod/live_change_host.hpp>

#include <utility>

namespace symod {

LiveChangeHost::LiveChangeHost(LiveChangeSnapshot snapshot)
    : current_(std::move(snapshot)) {}

const LiveChangeSnapshot& LiveChangeHost::snapshot() const noexcept {
    return current_;
}

bool LiveChangeHost::commit(
    const LiveChangeSnapshot& expected,
    LiveChangeSnapshot changed) {
    if (current_.version != expected.version ||
        current_.artifact != expected.artifact ||
        current_.state.schema != expected.state.schema ||
        current_.state.payload != expected.state.payload) {
        return false;
    }

    current_ = std::move(changed);
    return true;
}

} // namespace symod
