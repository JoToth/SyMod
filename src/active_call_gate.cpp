#include <symod/active_call_gate.hpp>

#include <condition_variable>
#include <mutex>
#include <utility>

namespace symod {

struct ActiveCallGate::SharedState final {
    mutable std::mutex mutex;
    std::condition_variable quiesced;
    bool accepting{true};
    std::size_t active{0};
};

ActiveCallGate::ActiveCallGate() : state_{std::make_shared<SharedState>()} {}

std::optional<ActiveCallGate::Lease> ActiveCallGate::try_acquire() {
    std::lock_guard lock{state_->mutex};
    if (!state_->accepting) {
        return std::nullopt;
    }

    ++state_->active;
    auto token = std::shared_ptr<void>{state_.get(), [state = state_](void*) noexcept {
        std::lock_guard release_lock{state->mutex};
        --state->active;
        if (state->active == 0) {
            state->quiesced.notify_all();
        }
    }};
    return Lease{std::move(token)};
}

void ActiveCallGate::close_and_wait() {
    std::unique_lock lock{state_->mutex};
    state_->accepting = false;
    state_->quiesced.wait(lock, [this] { return state_->active == 0; });
}

bool ActiveCallGate::accepting_calls() const noexcept {
    std::lock_guard lock{state_->mutex};
    return state_->accepting;
}

std::size_t ActiveCallGate::active_calls() const noexcept {
    std::lock_guard lock{state_->mutex};
    return state_->active;
}

} // namespace symod
