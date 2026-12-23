#pragma once

#include <cstddef>
#include <memory>
#include <optional>

namespace symod {

class ActiveCallGate final {
private:
    struct SharedState;

public:
    class Lease final {
    public:
        Lease(Lease&& other) noexcept = default;
        Lease& operator=(Lease&& other) noexcept = default;
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        ~Lease() noexcept = default;

    private:
        friend class ActiveCallGate;
        explicit Lease(std::shared_ptr<void> token) noexcept : token_{std::move(token)} {}

        std::shared_ptr<void> token_;
    };

    ActiveCallGate();
    ~ActiveCallGate() = default;

    ActiveCallGate(const ActiveCallGate&) = delete;
    ActiveCallGate& operator=(const ActiveCallGate&) = delete;
    ActiveCallGate(ActiveCallGate&&) = delete;
    ActiveCallGate& operator=(ActiveCallGate&&) = delete;

    [[nodiscard]] std::optional<Lease> try_acquire();
    void close_and_wait();

    [[nodiscard]] bool accepting_calls() const noexcept;
    [[nodiscard]] std::size_t active_calls() const noexcept;

private:
    std::shared_ptr<SharedState> state_;
};

} // namespace symod
