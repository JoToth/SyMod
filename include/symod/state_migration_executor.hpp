#pragma once

#include <memory>
#include <optional>
#include <utility>

#include <symod/event_sink.hpp>

#include <symod/state_migration_planner.hpp>

namespace symod {

class StateMigrationExecutor final {
public:
    explicit StateMigrationExecutor(std::shared_ptr<EventSink> event_sink = {})
        : event_sink_(std::move(event_sink)) {}

    [[nodiscard]] std::optional<StateEnvelope> execute(
        const StateEnvelope& state,
        const StateMigrationPlan& plan) const;

private:
    std::shared_ptr<EventSink> event_sink_;
};

} // namespace symod
