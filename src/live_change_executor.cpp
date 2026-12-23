#include <symod/live_change_executor.hpp>

#include <symod/state_migration_executor.hpp>

#include <utility>

namespace symod {

std::optional<LiveChangeSnapshot> LiveChangeExecutor::execute(
    const LiveChangeSnapshot& snapshot,
    const LiveChangePlan& plan) const {
    LiveChangeSnapshot changed = snapshot;

    for (const auto& transition : plan.artifact_migration.transitions) {
        std::vector<std::byte> destination;
        if (!transition.converter(changed.artifact, destination)) {
            return std::nullopt;
        }

        changed.version = transition.to;
        changed.artifact = std::move(destination);
    }

    const StateMigrationExecutor state_executor;
    const auto migrated_state = state_executor.execute(changed.state, plan.state_migration);
    if (!migrated_state) {
        return std::nullopt;
    }

    changed.state = std::move(*migrated_state);
    return changed;
}

} // namespace symod
