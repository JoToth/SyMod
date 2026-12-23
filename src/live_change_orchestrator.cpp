#include <symod/live_change_orchestrator.hpp>
#include "operation_id.hpp"

#include <symod/live_change_executor.hpp>
#include <symod/live_change_planner.hpp>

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
            EventKind::live_change,
            LifecycleOperation::load,
            EventOutcome::started,
            {},
            {},
            context.operation_id,
            std::nullopt,
            std::nullopt,
            std::nullopt,
            LiveChangeOperation::apply,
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
        EventKind::live_change,
        LifecycleOperation::load,
        outcome,
        {},
        std::string{message},
        context.operation_id,
        std::chrono::duration_cast<std::chrono::nanoseconds>(EventClock::now() - context.started_at),
        std::move(failure),
        std::nullopt,
        LiveChangeOperation::apply,
    });
}

} // namespace

bool LiveChangeOrchestrator::apply(
    LiveChangeHost& host,
    const LiveChangeSnapshot& expected,
    PluginVersion target_version,
    StateSchemaVersion target_schema,
    std::span<const ArtifactMigrationTransition> available_artifact_migrations,
    std::span<const StateMigrationTransition> available_state_transitions) const {
    const auto event_context = begin_event(event_sink_);
    const LiveChangePlanner planner;
    const auto plan = planner.plan(
        expected.version,
        target_version,
        expected.state,
        target_schema,
        available_artifact_migrations,
        available_state_transitions);
    if (!plan) {
        finish_event(event_sink_, EventOutcome::failed, event_context, "live change planning failed");
        return false;
    }

    const LiveChangeExecutor executor;
    auto changed = executor.execute(expected, *plan);
    if (!changed) {
        finish_event(event_sink_, EventOutcome::failed, event_context, "live change execution failed");
        return false;
    }

    if (!host.commit(expected, std::move(*changed))) {
        finish_event(event_sink_, EventOutcome::failed, event_context, "live change commit failed");
        return false;
    }

    finish_event(event_sink_, EventOutcome::succeeded, event_context);
    return true;
}

} // namespace symod
