#pragma once

#include <memory>
#include <utility>

namespace symod {

class ManagerStateCoordinator final {
private:
    struct SharedState;

public:
    class ReadLease final {
    public:
        ReadLease(ReadLease&&) noexcept = default;
        ReadLease& operator=(ReadLease&&) noexcept = default;
        ReadLease(const ReadLease&) = delete;
        ReadLease& operator=(const ReadLease&) = delete;
        ~ReadLease() noexcept = default;

    private:
        friend class ManagerStateCoordinator;
        explicit ReadLease(std::shared_ptr<void> token) noexcept : token_{std::move(token)} {}

        std::shared_ptr<void> token_;
    };

    class WriteLease final {
    public:
        WriteLease(WriteLease&&) noexcept = default;
        WriteLease& operator=(WriteLease&&) noexcept = default;
        WriteLease(const WriteLease&) = delete;
        WriteLease& operator=(const WriteLease&) = delete;
        ~WriteLease() noexcept = default;

    private:
        friend class ManagerStateCoordinator;
        explicit WriteLease(std::shared_ptr<void> token) noexcept : token_{std::move(token)} {}

        std::shared_ptr<void> token_;
    };

    ManagerStateCoordinator();
    ~ManagerStateCoordinator() = default;

    ManagerStateCoordinator(const ManagerStateCoordinator&) = delete;
    ManagerStateCoordinator& operator=(const ManagerStateCoordinator&) = delete;
    ManagerStateCoordinator(ManagerStateCoordinator&&) = delete;
    ManagerStateCoordinator& operator=(ManagerStateCoordinator&&) = delete;

    [[nodiscard]] ReadLease acquire_read();
    [[nodiscard]] WriteLease acquire_write();

private:
    std::shared_ptr<SharedState> state_;
};

} // namespace symod
