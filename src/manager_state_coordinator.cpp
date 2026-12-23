#include <symod/manager_state_coordinator.hpp>

#include <memory>
#include <mutex>
#include <shared_mutex>
#include <utility>

namespace symod {

struct ManagerStateCoordinator::SharedState final {
    std::shared_mutex mutex;
};

ManagerStateCoordinator::ManagerStateCoordinator() : state_{std::make_shared<SharedState>()} {}

ManagerStateCoordinator::ReadLease ManagerStateCoordinator::acquire_read() {
    auto token = std::make_shared<std::shared_lock<std::shared_mutex>>(state_->mutex);
    return ReadLease{std::move(token)};
}

ManagerStateCoordinator::WriteLease ManagerStateCoordinator::acquire_write() {
    auto token = std::make_shared<std::unique_lock<std::shared_mutex>>(state_->mutex);
    return WriteLease{std::move(token)};
}

} // namespace symod
