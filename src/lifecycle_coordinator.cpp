#include <symod/lifecycle_coordinator.hpp>

#include <memory>
#include <mutex>
#include <utility>

namespace symod {

struct LifecycleCoordinator::SharedState final {
    std::mutex mutex;
};

LifecycleCoordinator::LifecycleCoordinator() : state_{std::make_shared<SharedState>()} {}

LifecycleCoordinator::Lease LifecycleCoordinator::acquire() {
    auto lock = std::make_shared<std::unique_lock<std::mutex>>(state_->mutex);
    return Lease{std::move(lock)};
}

} // namespace symod
