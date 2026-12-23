#pragma once

#include <symod/active_call_gate.hpp>
#include <symod/event_sink.hpp>
#include <symod/lifecycle_coordinator.hpp>
#include <symod/manager_state_coordinator.hpp>
#include <symod/plugin.hpp>
#include <symod/plugin_call_handle.hpp>
#include <symod/plugin_load_admission.hpp>
#include <symod/state_migration_planner.hpp>
#include <symod/trust_policy.hpp>

#include <atomic>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace symod {

struct PluginReleaseArtifact final {
    PluginVersion version;
    std::filesystem::path path;
};

// Owned values remain valid after reload or unload. Dependency edges and
// load_child ownership edges are independent relationships.
struct PluginDependencySnapshot final {
    std::string id;
    symod_plugin_release_requirement release_requirement{};
};

struct PluginSnapshot final {
    std::string id;
    std::string name;
    PluginVersion release_version{};
    PluginState state{};
    std::optional<std::string> parent_id;
    std::vector<PluginDependencySnapshot> dependencies;
};

struct SubtreeReloadTarget final {
    std::string id;
    std::filesystem::path artifact;
    std::vector<PluginVersion> available_releases;
    std::vector<StateMigrationTransition> state_transitions;
};

struct RollbackCheckpoint final {
    std::string id;
    StateEnvelope state;
    bool was_running;
};

class PluginManagerError final : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/** Owns loaded plugins and coordinates their lifecycle and active calls.
 *
 * Use load_child() to establish parent relationships. Dependency requirements
 * are tracked separately. Configure admission before concurrent use.
 */
class PluginManager final {
public:
    PluginManager() = default;
    ~PluginManager() noexcept;

    PluginManager(const PluginManager&) = delete;
    PluginManager& operator=(const PluginManager&) = delete;

    PluginManager(PluginManager&& other) noexcept;
    PluginManager& operator=(PluginManager&& other) noexcept;

    /** Load a plugin without starting it. */
    void load(const std::filesystem::path& path);
    void load(const std::filesystem::path& path, TrustRequirement requirement);
    /** Load a child with trust requirements inherited from its parent. */
    void load_child(
        std::string_view parent_id,
        const std::filesystem::path& path,
        TrustRequirement child_requirement);
    // Configure before concurrent use. Changing the provider requires external synchronization.
    void set_load_admission(std::shared_ptr<PluginLoadAdmission> admission) noexcept {
        load_admission = std::move(admission);
    }
    void reload(std::string_view id, const std::filesystem::path& candidate_path);
    void reload_stateful(std::string_view id, const std::filesystem::path& candidate_path);
    void reload_stateful(
        std::string_view id,
        const std::filesystem::path& candidate_path,
        std::span<const PluginVersion> available_releases,
        std::span<const StateMigrationTransition> available_state_transitions);
    void reload_stateful(
        std::string_view id,
        PluginVersion target_release,
        std::span<const PluginReleaseArtifact> available_release_artifacts,
        std::span<const StateMigrationTransition> available_state_transitions);
    // Replace every running member of a load_child subtree in one transaction.
    // Each member needs an explicit target, including the root.
    /** Update a running subtree, restoring captured state on failure.
     * A failed rollback retains checkpoints for retry_rollback().
     */
    void reload_subtree_stateful(std::string_view root, std::span<const SubtreeReloadTarget> targets);
    // Checkpoints are retained in memory if rollback fails. Calls remain
    // suspended until retry_rollback succeeds.
    [[nodiscard]] std::vector<RollbackCheckpoint> rollback_checkpoints() const;
    void retry_rollback();
    void unload(std::string_view id);
    void start(std::string_view id);
    void shutdown();

    void set_event_sink(std::shared_ptr<EventSink> sink) noexcept {
        event_sink.store(std::move(sink), std::memory_order_release);
    }

    [[nodiscard]] std::optional<ActiveCallGate::Lease> try_acquire_call(std::string_view id);
    /** Acquire a call lease. Keep the handle alive while using plugin symbols. */
    [[nodiscard]] std::optional<PluginCallHandle> try_acquire_plugin(std::string_view id);
    /** Return an owned copy of the current topology and lifecycle states. */
    [[nodiscard]] std::vector<PluginSnapshot> snapshot() const;

private:
    void require_no_pending_rollback() const;
    [[nodiscard]] LifecycleCoordinator& lifecycle();
    [[nodiscard]] ManagerStateCoordinator& state();
    [[nodiscard]] std::shared_ptr<ActiveCallGate> call_gate_for(std::string_view id);
    [[nodiscard]] std::shared_ptr<EventSink> event_sink_snapshot() const noexcept;
    [[nodiscard]] OpenedPluginArtifact open_candidate(const std::filesystem::path& path) const;
    [[nodiscard]] std::optional<AuthenticatedTrustManifest> require_load_admission(
        const OpenedPluginArtifact& artifact,
        TrustLevel required_level = TrustLevel::unsigned_artifact) const;
    void load_with_policy(
        const std::filesystem::path& path,
        EffectiveTrustPolicy effective_policy,
        TrustLevel admission_requirement,
        std::optional<std::string> parent_id = {},
        TrustRequirement child_requirement = {});
    void validate_reload_candidate(std::string_view id, const Plugin& candidate) const;
    [[nodiscard]] const symod_plugin_state_api& require_state_api(const Plugin& plugin, std::string_view error_message) const;
    void validate_reverse_dependents(std::string_view id, const Plugin& original, const Plugin& candidate) const;
    void reload_stateful_impl(
        std::string_view id,
        const std::filesystem::path& candidate_path,
        std::span<const PluginVersion> available_releases,
        std::span<const StateMigrationTransition> available_state_transitions,
        bool compatibility_aware);
    [[nodiscard]] Plugin* find_unlocked(std::string_view id) noexcept;
    [[nodiscard]] const Plugin* find_unlocked(std::string_view id) const noexcept;

    std::vector<std::unique_ptr<Plugin>> plugins;
    std::unordered_map<std::string, std::shared_ptr<ActiveCallGate>> call_gates;
    std::shared_ptr<LifecycleCoordinator> lifecycle_coordinator{std::make_shared<LifecycleCoordinator>()};
    std::shared_ptr<ManagerStateCoordinator> state_coordinator{std::make_shared<ManagerStateCoordinator>()};
    std::atomic<std::shared_ptr<EventSink>> event_sink;
    std::shared_ptr<PluginLoadAdmission> load_admission;
    std::unordered_map<std::string, EffectiveTrustPolicy> trust_policies;
    std::unordered_map<std::string, std::string> parents;
    std::vector<RollbackCheckpoint> pending_rollback;
};

} // namespace symod
