#include <symod/state_migration_executor.hpp>
#include "operation_id.hpp"

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace symod {
namespace {

using EventClock = std::chrono::steady_clock;

struct EventContext final {
    OperationId operation_id;
    EventClock::time_point started_at;
};

EventContext begin_event(const std::shared_ptr<EventSink>& sink) noexcept {
    const EventContext context{
        detail::next_operation_id(),
        EventClock::now(),
    };

    if (sink) {
        sink->emit(Event{
            EventKind::state_migration,
            LifecycleOperation::load,
            EventOutcome::started,
            {},
            {},
            context.operation_id,
            std::nullopt,
            std::nullopt,
            StateMigrationOperation::execute,
            std::nullopt,
        });
    }

    return context;
}

void finish_event(const std::shared_ptr<EventSink>& sink,
                  EventOutcome outcome,
                  const EventContext& context,
                  std::string_view message = {}) noexcept {
    if (!sink) return;

    std::optional<FailureContext> failure;
    if (outcome == EventOutcome::failed) {
        failure = FailureContext{"execution", std::string{message}};
    }

    sink->emit(Event{
        EventKind::state_migration,
        LifecycleOperation::load,
        outcome,
        {},
        std::string{message},
        context.operation_id,
        std::chrono::duration_cast<std::chrono::nanoseconds>(EventClock::now() - context.started_at),
        std::move(failure),
        StateMigrationOperation::execute,
        std::nullopt,
    });
}

} // namespace

std::optional<StateEnvelope> StateMigrationExecutor::execute(
    const StateEnvelope& state,
    const StateMigrationPlan& plan) const {
    const auto event_context = begin_event(event_sink_);
    StateEnvelope migrated = state;

    for (const auto& transition : plan.transitions) {
        std::vector<std::byte> destination;
        if (!transition.converter(migrated.payload, destination)) {
            finish_event(event_sink_, EventOutcome::failed, event_context, "state migration converter failed");
            return std::nullopt;
        }

        migrated.schema = transition.to;
        migrated.payload = std::move(destination);
    }

    finish_event(event_sink_, EventOutcome::succeeded, event_context);
    return migrated;
}

} // namespace symod
