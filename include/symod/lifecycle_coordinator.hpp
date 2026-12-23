#pragma once

#include <memory>

namespace symod {

class LifecycleCoordinator final {
private:
    struct SharedState;

public:
    class Lease final {
    public:
        Lease(Lease&&) noexcept = default;
        Lease& operator=(Lease&&) noexcept = default;
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        ~Lease() noexcept = default;

    private:
        friend class LifecycleCoordinator;
        explicit Lease(std::shared_ptr<void> token) noexcept : token_{std::move(token)} {}

        std::shared_ptr<void> token_;
    };

    LifecycleCoordinator();
    ~LifecycleCoordinator() = default;

    LifecycleCoordinator(const LifecycleCoordinator&) = delete;
    LifecycleCoordinator& operator=(const LifecycleCoordinator&) = delete;
    LifecycleCoordinator(LifecycleCoordinator&&) = delete;
    LifecycleCoordinator& operator=(LifecycleCoordinator&&) = delete;

    [[nodiscard]] Lease acquire();

private:
    std::shared_ptr<SharedState> state_;
};

} // namespace symod
