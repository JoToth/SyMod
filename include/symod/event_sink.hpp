#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace symod {

enum class EventKind {
    lifecycle,
    state_migration,
    live_change,
};

enum class LifecycleOperation {
    load,
    start,
    reload,
    reload_stateful,
    unload,
    shutdown,
};

enum class StateMigrationOperation {
    execute,
};

enum class LiveChangeOperation {
    apply,
};

enum class EventOutcome {
    started,
    succeeded,
    failed,
};

using OperationId = std::uint64_t;

struct FailureContext final {
    std::string category;
    std::string detail;
};

struct Event final {
    EventKind kind{EventKind::lifecycle};
    LifecycleOperation operation{LifecycleOperation::load};
    EventOutcome outcome{EventOutcome::started};
    std::string plugin_id;
    std::string message;
    OperationId operation_id{0};
    std::optional<std::chrono::nanoseconds> duration;
    std::optional<FailureContext> failure;
    std::optional<StateMigrationOperation> state_migration_operation;
    std::optional<LiveChangeOperation> live_change_operation;
};

class EventSink {
public:
    virtual ~EventSink() = default;
    virtual void emit(const Event& event) noexcept = 0;
};

} // namespace symod
