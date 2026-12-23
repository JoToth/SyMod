#pragma once

#include <symod/event_sink.hpp>

#include <atomic>

namespace symod::detail {

inline OperationId next_operation_id() noexcept {
    static std::atomic<OperationId> next{1};
    return next.fetch_add(1, std::memory_order_relaxed);
}

} // namespace symod::detail
