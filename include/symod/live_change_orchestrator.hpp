#pragma once

#include <memory>
#include <span>
#include <utility>

#include <symod/event_sink.hpp>

#include <symod/live_change_host.hpp>
#include <symod/live_change_planner.hpp>

namespace symod {

class LiveChangeOrchestrator final {
public:
    explicit LiveChangeOrchestrator(std::shared_ptr<EventSink> event_sink = {})
        : event_sink_(std::move(event_sink)) {}

    [[nodiscard]] bool apply(
        LiveChangeHost& host,
        const LiveChangeSnapshot& expected,
        PluginVersion target_version,
        StateSchemaVersion target_schema,
        std::span<const ArtifactMigrationTransition> available_artifact_migrations,
        std::span<const StateMigrationTransition> available_state_transitions) const;

private:
    std::shared_ptr<EventSink> event_sink_;
};

} // namespace symod
