#include <symod/plugin_manager.hpp>
#include "operation_id.hpp"
#include <symod/attribute.hpp>
#include <symod/release_state_compatibility_planner.hpp>
#include <symod/state_migration_executor.hpp>

#include <algorithm>
#include <chrono>
#include <array>
#include <cstddef>
#include <cinttypes>
#include <cstdio>
#include <memory>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

namespace symod {

namespace {

const symod_attribute* attribute_records(const symod_attribute_pack& pack) noexcept {
    const auto* bytes = reinterpret_cast<const unsigned char*>(&pack);
    return reinterpret_cast<const symod_attribute*>(bytes + sizeof(symod_attribute_pack));
}

const symod_attribute* find_attribute(const symod_attribute_pack* pack, std::string_view key) noexcept {
    if (pack == nullptr || !validate_attribute_pack(*pack)) return nullptr;
    const auto* attributes = attribute_records(*pack);
    const auto count = attribute_count(*pack);
    for (std::size_t index = 0; index < count; ++index) {
        if (attributes[index].key != nullptr && key == attributes[index].key) return &attributes[index];
    }
    return nullptr;
}

std::optional<std::array<std::uint64_t, 3>> parse_version(const char* text) noexcept {
    std::array<std::uint64_t, 3> version{};
    char trailing{};
    if (text == nullptr || std::sscanf(text, "%" SCNu64 ".%" SCNu64 ".%" SCNu64 "%c",
                                      &version[0], &version[1], &version[2], &trailing) != 3) return std::nullopt;
    return version;
}

bool version_requirements_satisfied(const Plugin& provider,
                                    const symod_attribute_pack* requirements,
                                    std::string_view provided_key,
                                    std::string_view minimum_key,
                                    std::string_view exact_key) noexcept {
    const auto* minimum = find_attribute(requirements, minimum_key);
    const auto* exact = exact_key.empty() ? nullptr : find_attribute(requirements, exact_key);
    if (minimum == nullptr && exact == nullptr) return true;
    if ((minimum != nullptr && minimum->type != SYMOD_ATTRIBUTE_STRING) ||
        (exact != nullptr && exact->type != SYMOD_ATTRIBUTE_STRING)) return false;

    const auto* provided = find_attribute(provider.metadata().attributes, provided_key);
    if (provided == nullptr || provided->type != SYMOD_ATTRIBUTE_STRING) return false;

    const auto provided_version = parse_version(provided->value.string_value);
    if (!provided_version.has_value()) return false;

    if (minimum != nullptr) {
        const auto required_version = parse_version(minimum->value.string_value);
        if (!required_version.has_value() || *provided_version < *required_version) return false;
    }

    if (exact != nullptr) {
        const auto required_version = parse_version(exact->value.string_value);
        if (!required_version.has_value() || *provided_version != *required_version) return false;
    }

    return true;
}

bool release_requirement_satisfied(const Plugin& provider,
                                   const symod_plugin_release_requirement& requirement) noexcept {
    const auto provided = provider.metadata().release_version;
    if ((requirement.flags & SYMOD_PLUGIN_RELEASE_REQUIREMENT_MINIMUM) != 0u) {
        const PluginVersion minimum{requirement.minimum.major, requirement.minimum.minor, requirement.minimum.patch};
        if (provided < minimum) return false;
    }
    if ((requirement.flags & SYMOD_PLUGIN_RELEASE_REQUIREMENT_EXACT) != 0u) {
        const PluginVersion exact{requirement.exact.major, requirement.exact.minor, requirement.exact.patch};
        if (provided != exact) return false;
    }
    return true;
}

bool dependency_version_requirements_satisfied(const Plugin& provider,
                                               const PluginDependency& dependency) noexcept {
    return release_requirement_satisfied(provider, dependency.release_requirement) &&
           version_requirements_satisfied(provider,
                                          dependency.requirements,
                                          "symod.contract.version",
                                          "symod.dependency.contract_version.minimum",
                                          "symod.dependency.contract_version.exact");
}

using LifecycleClock = std::chrono::steady_clock;

struct LifecycleEventContext final {
    OperationId operation_id;
    LifecycleClock::time_point started_at;
};

LifecycleEventContext begin_lifecycle_event(const std::shared_ptr<EventSink>& sink,
                                            LifecycleOperation operation,
                                            std::string_view plugin_id) noexcept {
    const auto context = LifecycleEventContext{
        detail::next_operation_id(),
        LifecycleClock::now(),
    };

    if (sink) {
        sink->emit(Event{EventKind::lifecycle,
                         operation,
                         EventOutcome::started,
                         std::string{plugin_id},
                         {},
                         context.operation_id,
                         std::nullopt,
                         std::nullopt,
                         std::nullopt,
                         std::nullopt});
    }
    return context;
}

void finish_lifecycle_event(const std::shared_ptr<EventSink>& sink,
                            LifecycleOperation operation,
                            EventOutcome outcome,
                            std::string_view plugin_id,
                            const LifecycleEventContext& context,
                            std::string_view message = {}) noexcept {
    if (!sink) return;

    std::optional<FailureContext> failure;
    if (outcome == EventOutcome::failed) {
        failure = FailureContext{"exception", std::string{message}};
    }

    sink->emit(Event{EventKind::lifecycle,
                     operation,
                     outcome,
                     std::string{plugin_id},
                     std::string{message},
                     context.operation_id,
                     std::chrono::duration_cast<std::chrono::nanoseconds>(LifecycleClock::now() - context.started_at),
                     std::move(failure),
                     std::nullopt,
                     std::nullopt});
}

StateEnvelope export_plugin_state(
    const symod_plugin_state_api& state_api,
    std::string_view export_failure_message,
    std::string_view size_mismatch_message) {
    const std::size_t snapshot_size = state_api.state_size();
    std::vector<std::byte> snapshot(snapshot_size);
    std::size_t bytes_written{};
    std::uint32_t state_version{};
    if (state_api.export_state(snapshot.data(), snapshot.size(), &bytes_written, &state_version) != 0) {
        throw PluginLifecycleError{std::string{export_failure_message}};
    }
    if (bytes_written != snapshot_size) {
        throw PluginContractError{std::string{size_mismatch_message}};
    }
    return StateEnvelope{StateSchemaVersion{state_version}, std::move(snapshot)};
}


} // namespace

PluginManager::~PluginManager() noexcept {
    auto target_state = state_coordinator;

    std::optional<ManagerStateCoordinator::ReadLease> state_read_lease;
    if (target_state) {
        state_read_lease.emplace(target_state->acquire_read());
    }

    std::vector<std::shared_ptr<ActiveCallGate>> target_gates;
    target_gates.reserve(call_gates.size());
    for (const auto& [id, gate] : call_gates) {
        (void)id;
        target_gates.push_back(gate);
    }
    state_read_lease.reset();

    for (const auto& gate : target_gates) {
        gate->close_and_wait();
    }

    std::optional<ManagerStateCoordinator::WriteLease> state_write_lease;
    if (target_state) {
        state_write_lease.emplace(target_state->acquire_write());
    }

    call_gates.clear();
    while (!plugins.empty()) {
        plugins.pop_back();
    }
}

PluginManager::PluginManager(PluginManager&& other) noexcept {
    auto source_state = other.state_coordinator;
    std::optional<ManagerStateCoordinator::WriteLease> state_write_lease;
    if (source_state) {
        state_write_lease.emplace(source_state->acquire_write());
    }

    plugins = std::move(other.plugins);
    call_gates = std::move(other.call_gates);
    lifecycle_coordinator = std::move(other.lifecycle_coordinator);
    state_coordinator = std::move(other.state_coordinator);
    load_admission = std::move(other.load_admission);
    trust_policies = std::move(other.trust_policies);
    parents = std::move(other.parents);
    pending_rollback = std::move(other.pending_rollback);
    event_sink.store(other.event_sink.exchange({}, std::memory_order_acq_rel),
                     std::memory_order_release);
}

PluginManager& PluginManager::operator=(PluginManager&& other) noexcept {
    if (this == &other) {
        return *this;
    }

    auto target_lifecycle = lifecycle_coordinator;
    std::optional<LifecycleCoordinator::Lease> lifecycle_lease;
    if (target_lifecycle) {
        lifecycle_lease.emplace(target_lifecycle->acquire());
    }

    std::vector<std::shared_ptr<ActiveCallGate>> target_gates;
    if (state_coordinator) {
        auto target_state = state_coordinator;
        const auto state_lease = target_state->acquire_read();
        target_gates.reserve(call_gates.size());
        for (const auto& [id, gate] : call_gates) {
            (void)id;
            target_gates.push_back(gate);
        }
    }

    for (const auto& gate : target_gates) {
        gate->close_and_wait();
    }

    auto target_state = state_coordinator;
    std::optional<ManagerStateCoordinator::WriteLease> state_write_lease;
    if (target_state) {
        state_write_lease.emplace(target_state->acquire_write());
    }

    plugins = std::move(other.plugins);
    call_gates = std::move(other.call_gates);
    lifecycle_coordinator = std::move(other.lifecycle_coordinator);
    state_coordinator = std::move(other.state_coordinator);
    load_admission = std::move(other.load_admission);
    trust_policies = std::move(other.trust_policies);
    parents = std::move(other.parents);
    pending_rollback = std::move(other.pending_rollback);
    event_sink.store(other.event_sink.exchange({}, std::memory_order_acq_rel),
                     std::memory_order_release);
    return *this;
}

LifecycleCoordinator& PluginManager::lifecycle() {
    if (!lifecycle_coordinator) {
        lifecycle_coordinator = std::make_shared<LifecycleCoordinator>();
    }
    return *lifecycle_coordinator;
}

ManagerStateCoordinator& PluginManager::state() {
    if (!state_coordinator) {
        state_coordinator = std::make_shared<ManagerStateCoordinator>();
    }
    return *state_coordinator;
}

std::shared_ptr<ActiveCallGate> PluginManager::call_gate_for(std::string_view id) {
    const auto state_lease = state().acquire_read();
    return call_gates.at(std::string{id});
}

std::shared_ptr<EventSink> PluginManager::event_sink_snapshot() const noexcept {
    return event_sink.load(std::memory_order_acquire);
}

OpenedPluginArtifact PluginManager::open_candidate(const std::filesystem::path& path) const {
    return load_admission != nullptr
        ? OpenedPluginArtifact::snapshot(path) : OpenedPluginArtifact::open(path);
}

std::optional<AuthenticatedTrustManifest> PluginManager::require_load_admission(
    const OpenedPluginArtifact& artifact, TrustLevel required_level) const {
    if (!load_admission) {
        if (required_level != TrustLevel::unsigned_artifact)
            throw PluginManagerError{"plugin trust admission is required"};
        return std::nullopt;
    }
    const auto result = load_admission->inspect(artifact, required_level);
    if (result.decision != PluginLoadAdmissionDecision::allow)
        throw PluginManagerError{"plugin trust admission rejected the artifact"};
    return result.manifest;
}

namespace {
void check_manifest_metadata(const std::optional<AuthenticatedTrustManifest>& manifest,
                             const Plugin& plugin) {
    if (manifest && (manifest->plugin_id != plugin.metadata().id ||
                     manifest->plugin_version != plugin.metadata().release_version))
        throw PluginManagerError{"authenticated manifest does not match plugin metadata"};
}
void strengthen_policy(EffectiveTrustPolicy& policy,
                       const std::optional<AuthenticatedTrustManifest>& manifest) {
    if (!manifest) return;
    policy.required_for_current = std::max(policy.required_for_current, manifest->trust_requirement.self_environment);
    policy.required_for_descendants = std::max(policy.required_for_descendants, manifest->trust_requirement.descendants);
}
} // namespace

void PluginManager::load(const std::filesystem::path& path) {
    load(path, TrustRequirement{});
}

void PluginManager::load(const std::filesystem::path& path, TrustRequirement requirement) {
    const auto effective = resolve_trust_policy(
        TrustLevel::unsigned_artifact, TrustRequirement{}, requirement);
    load_with_policy(path, effective, effective.required_for_current);
}

void PluginManager::load_child(
    std::string_view parent_id,
    const std::filesystem::path& path,
    TrustRequirement child_requirement) {
    load_with_policy(path, {}, TrustLevel::unsigned_artifact, std::string{parent_id}, child_requirement);
}

void PluginManager::load_with_policy(
    const std::filesystem::path& path,
    EffectiveTrustPolicy effective_policy,
    TrustLevel admission_requirement,
    std::optional<std::string> parent_id,
    TrustRequirement child_requirement) {
    const auto lifecycle_lease = lifecycle().acquire();
    require_no_pending_rollback();

    if (parent_id) {
        const auto parent_it = trust_policies.find(*parent_id);
        if (parent_it == trust_policies.end())
            throw PluginManagerError{"parent plugin trust policy is not available"};
        effective_policy = resolve_trust_policy(
            parent_it->second.required_for_descendants, TrustRequirement{}, child_requirement);
        admission_requirement = effective_policy.required_for_current;
    }

    auto artifact = open_candidate(path);
    const auto manifest = require_load_admission(artifact, admission_requirement);
    strengthen_policy(effective_policy, manifest);
    auto candidate = Plugin::load(std::move(artifact));
    check_manifest_metadata(manifest, candidate);
    const auto id = candidate.metadata().id;

    const auto event_sink = event_sink_snapshot();
    const auto event_context = begin_lifecycle_event(event_sink, LifecycleOperation::load, id);

    try {
        const auto state_lease = state().acquire_write();

        if (find_unlocked(id) != nullptr) {
            throw PluginManagerError{"a plugin with the same id is already loaded"};
        }

        for (const auto& dependency : candidate.metadata().dependencies) {
            const auto* provider = find_unlocked(dependency.id);
            if (provider == nullptr) {
                throw PluginManagerError{"a plugin dependency is not loaded"};
            }
            if (!dependency_version_requirements_satisfied(*provider, dependency)) {
                throw PluginManagerError{"a plugin dependency version requirement is not satisfied"};
            }
        }

        plugins.push_back(std::make_unique<Plugin>(std::move(candidate)));
        try {
            call_gates.emplace(std::string{id}, std::make_shared<ActiveCallGate>());
            trust_policies.emplace(std::string{id}, effective_policy);
            if (parent_id) parents.emplace(id, *parent_id);
        } catch (...) {
            call_gates.erase(std::string{id});
            trust_policies.erase(std::string{id});
            parents.erase(id);
            plugins.pop_back();
            throw;
        }
    } catch (const std::exception& error) {
        finish_lifecycle_event(event_sink, LifecycleOperation::load, EventOutcome::failed, id, event_context, error.what());
        throw;
    }

    finish_lifecycle_event(event_sink, LifecycleOperation::load, EventOutcome::succeeded, id, event_context);
}

void PluginManager::reload(std::string_view id, const std::filesystem::path& candidate_path) {
    const auto lifecycle_lease = lifecycle().acquire();
    require_no_pending_rollback();
    const auto it = std::find_if(plugins.begin(), plugins.end(), [id](const auto& plugin) {
        return plugin->metadata().id == id;
    });

    if (it == plugins.end()) {
        return;
    }

    const auto event_sink = event_sink_snapshot();
    const auto event_context = begin_lifecycle_event(event_sink, LifecycleOperation::reload, id);

    try {
        auto updated_policy = trust_policies.at(std::string{id});
        auto artifact = open_candidate(candidate_path);
        const auto manifest = require_load_admission(artifact, updated_policy.required_for_current);
        strengthen_policy(updated_policy, manifest);
        auto candidate = Plugin::load(std::move(artifact));
        check_manifest_metadata(manifest, candidate);
        if (candidate.metadata().id != id) {
            throw PluginManagerError{"replacement plugin id does not match the reloaded plugin"};
        }

        for (const auto& dependency : candidate.metadata().dependencies) {
            const auto* provider = find_unlocked(dependency.id);
            if (provider == nullptr) {
                throw PluginManagerError{"a plugin dependency is not loaded"};
            }
            if (!dependency_version_requirements_satisfied(*provider, dependency)) {
                throw PluginManagerError{"a plugin dependency version requirement is not satisfied"};
            }
        }

        for (const auto& loaded_plugin : plugins) {
            if (loaded_plugin.get() == it->get()) {
                continue;
            }

            for (const auto& dependency : loaded_plugin->metadata().dependencies) {
                if (dependency.id == id &&
                    !dependency_version_requirements_satisfied(candidate, dependency)) {
                    throw PluginManagerError{"replacement plugin would violate a loaded dependent version requirement"};
                }
            }
        }

        const auto gate_key = std::string{id};
        auto gate = call_gate_for(gate_key);
        auto next_gate = std::make_shared<ActiveCallGate>();
        gate->close_and_wait();

        try {
            const auto state_lease = state().acquire_write();

            const bool restart = (*it)->state() == PluginState::running;
            if (restart) {
                (*it)->stop();
            }

            auto original = std::move(**it);
            if (restart) {
                try {
                    candidate.start();
                } catch (const PluginLifecycleError&) {
                    **it = std::move(original);
                    try {
                        (*it)->restart_after_stop();
                    } catch (const PluginLifecycleError&) {
                        throw PluginManagerError{"reload failed and the original plugin could not be restarted"};
                    }
                    throw;
                }
            }

            original.unload();
            **it = std::move(candidate);
            call_gates[gate_key] = std::move(next_gate);
            trust_policies.at(gate_key) = updated_policy;
        } catch (...) {
            const auto state_lease = state().acquire_write();
            call_gates[gate_key] = std::move(next_gate);
            throw;
        }
    } catch (const std::exception& error) {
        finish_lifecycle_event(event_sink, LifecycleOperation::reload, EventOutcome::failed, id, event_context, error.what());
        throw;
    }

    finish_lifecycle_event(event_sink, LifecycleOperation::reload, EventOutcome::succeeded, id, event_context);
}

const symod_plugin_state_api& PluginManager::require_state_api(
    const Plugin& plugin,
    std::string_view error_message) const {
    const auto* state_api = plugin.state_api();
    if (state_api == nullptr) {
        throw PluginContractError{std::string{error_message}};
    }
    return *state_api;
}

void PluginManager::validate_reload_candidate(
    std::string_view id,
    const Plugin& candidate) const {
    if (candidate.metadata().id != id) {
        throw PluginManagerError{"replacement plugin id does not match the reloaded plugin"};
    }
    for (const auto& dependency : candidate.metadata().dependencies) {
        const auto* provider = find_unlocked(dependency.id);
        if (provider == nullptr) {
            throw PluginManagerError{"a plugin dependency is not loaded"};
        }
        if (!dependency_version_requirements_satisfied(*provider, dependency)) {
            throw PluginManagerError{"a plugin dependency version requirement is not satisfied"};
        }
    }
}

void PluginManager::validate_reverse_dependents(
    std::string_view id,
    const Plugin& original,
    const Plugin& candidate) const {
    for (const auto& loaded_plugin : plugins) {
        if (loaded_plugin.get() == &original) {
            continue;
        }
        for (const auto& dependency : loaded_plugin->metadata().dependencies) {
            if (dependency.id == id &&
                !dependency_version_requirements_satisfied(candidate, dependency)) {
                throw PluginManagerError{"replacement plugin would violate a loaded dependent version requirement"};
            }
        }
    }
}

void PluginManager::reload_stateful(std::string_view id, const std::filesystem::path& candidate_path) {
    reload_stateful_impl(id, candidate_path, {}, {}, false);
}

void PluginManager::reload_stateful(
    std::string_view id,
    const std::filesystem::path& candidate_path,
    std::span<const PluginVersion> available_releases,
    std::span<const StateMigrationTransition> available_state_transitions) {
    reload_stateful_impl(id, candidate_path, available_releases, available_state_transitions, true);
}

void PluginManager::require_no_pending_rollback() const {
    if (!pending_rollback.empty())
        throw PluginManagerError{"rollback is pending; retry recovery before changing the manager"};
}

std::vector<RollbackCheckpoint> PluginManager::rollback_checkpoints() const {
    if (!state_coordinator) return {};
    const auto lease = state_coordinator->acquire_read();
    return pending_rollback;
}

void PluginManager::retry_rollback() {
    const auto lifecycle_lease = lifecycle().acquire();
    if (pending_rollback.empty()) return;
    std::vector<std::shared_ptr<ActiveCallGate>> gates;
    for (std::size_t i = 0; i < pending_rollback.size(); ++i)
        gates.push_back(std::make_shared<ActiveCallGate>());
    const auto state_lease = state().acquire_write();
    try {
        for (auto it = pending_rollback.rbegin(); it != pending_rollback.rend(); ++it) {
            auto* plugin = find_unlocked(it->id);
            if (!plugin) throw PluginManagerError{"rollback plugin is unavailable"};
            if (plugin->state() == PluginState::running) plugin->stop();
        }
        for (const auto& checkpoint : pending_rollback) {
            auto* plugin = find_unlocked(checkpoint.id);
            const auto& api = require_state_api(*plugin, "missing rollback state");
            if (api.import_state(checkpoint.state.payload.data(), checkpoint.state.payload.size(),
                                 checkpoint.state.schema.value) != 0)
                throw PluginManagerError{"rollback state import failed"};
        }
        for (const auto& checkpoint : pending_rollback) {
            auto* plugin = find_unlocked(checkpoint.id);
            if (checkpoint.was_running) {
                if (plugin->state() == PluginState::stopped) plugin->restart_after_stop();
                else plugin->start();
            }
        }
    } catch (...) {
        throw PluginManagerError{"rollback retry failed; checkpoints retained and calls suspended"};
    }
    for (std::size_t i = 0; i < pending_rollback.size(); ++i)
        call_gates.at(pending_rollback[i].id) = std::move(gates[i]);
    pending_rollback.clear();
}

void PluginManager::reload_subtree_stateful(
    std::string_view root, std::span<const SubtreeReloadTarget> targets) {
    const auto lifecycle_lease = lifecycle().acquire();
    require_no_pending_rollback();
    if (!find_unlocked(root)) throw PluginManagerError{"subtree root is not loaded"};

    // Load order places parents before children and providers before dependents.
    std::vector<std::string> ids{std::string{root}};
    for (std::size_t i = 0; i < ids.size(); ++i)
        for (const auto& [child, parent] : parents)
            if (parent == ids[i]) ids.push_back(child);
    if (targets.size() != ids.size()) throw PluginManagerError{"subtree targets must cover every member"};
    std::vector<std::string> ordered;
    for (const auto& plugin : plugins)
        if (std::find(ids.begin(), ids.end(), plugin->metadata().id) != ids.end())
            ordered.push_back(plugin->metadata().id);
    ids = std::move(ordered);

    struct Member {
        std::string id;
        Plugin* original;
        std::unique_ptr<Plugin> candidate;
        EffectiveTrustPolicy policy;
        StateMigrationPlan migration;
        std::optional<StateEnvelope> snapshot;
        std::shared_ptr<ActiveCallGate> gate;
        std::shared_ptr<ActiveCallGate> next_gate;
        bool stop_attempted = false;
        bool started = false;
    };
    std::vector<Member> members;
    members.reserve(ids.size());
    for (const auto& id : ids) {
        const auto target = std::find_if(targets.begin(), targets.end(), [&](const auto& t) { return t.id == id; });
        if (target == targets.end()) throw PluginManagerError{"missing subtree target"};
        auto* original = find_unlocked(id);
        if (!original || original->state() != PluginState::running)
            throw PluginManagerError{"subtree reload requires running members"};
        auto policy = trust_policies.at(id);
        // A distinct sealed image also prevents loader aliases for repeated
        // opens of the same inode from outliving their descriptor paths.
        auto artifact = OpenedPluginArtifact::snapshot(target->artifact);
        const auto manifest = require_load_admission(artifact, policy.required_for_current);
        strengthen_policy(policy, manifest);
        auto candidate = std::make_unique<Plugin>(Plugin::load(std::move(artifact)));
        check_manifest_metadata(manifest, *candidate);
        if (candidate->metadata().id != id) throw PluginManagerError{"subtree target id mismatch"};
        if (candidate->metadata().release_version == original->metadata().release_version)
            throw PluginManagerError{"subtree target must have a different release version: " + id};
        const auto& from = require_state_api(*original, "subtree source requires state support");
        const auto& to = require_state_api(*candidate, "subtree target requires state support");
        const ReleaseStateCompatibilityPlanner planner;
        const auto plan = planner.plan(
            *original, original->metadata().release_version, candidate->metadata().release_version,
            target->available_releases, StateEnvelope{StateSchemaVersion{from.state_version}, {}},
            StateSchemaVersion{to.state_version}, target->state_transitions);
        if (!plan) throw PluginManagerError{"no feasible subtree state migration"};
        members.push_back(Member{id, original, std::move(candidate), policy, plan->state, {},
            call_gate_for(id), std::make_shared<ActiveCallGate>()});
    }

    // Validate the final dependency graph against the candidates and unchanged
    // plugins. Require providers to precede dependents in the activation order.
    auto replacement = [&](std::string_view id) -> const Plugin* {
        const auto it = std::find_if(members.begin(), members.end(), [&](const auto& m) { return m.id == id; });
        return it == members.end() ? find_unlocked(id) : it->candidate.get();
    };
    for (const auto& plugin : plugins) {
        const auto* final = replacement(plugin->metadata().id);
        for (const auto& dep : final->metadata().dependencies) {
            const auto* provider = replacement(dep.id);
            if (!provider || !dependency_version_requirements_satisfied(*provider, dep))
                throw PluginManagerError{"subtree target violates a dependency requirement"};
        }
    }
    for (std::size_t i = 0; i < members.size(); ++i) {
        for (const auto& dep : members[i].candidate->metadata().dependencies) {
            for (std::size_t j = i; j < members.size(); ++j)
                if (members[j].id == dep.id)
                    throw PluginManagerError{"subtree dependencies conflict with parent activation order"};
        }
    }

    for (auto& m : members) m.gate->close_and_wait();
    bool rollback_failed = false;
    std::vector<RollbackCheckpoint> checkpoints;
    try {
        const auto state_lease = state().acquire_write();
        try {
            // Export all originals before importing or stopping any member.
            for (auto& m : members) {
                m.snapshot = export_plugin_state(require_state_api(*m.original, "missing source state"),
                    "subtree state export failed", "subtree state size mismatch");
            }
            checkpoints.reserve(members.size());
            for (const auto& m : members) checkpoints.push_back({m.id, *m.snapshot, true});
            for (auto& m : members) {
                const auto migrated = StateMigrationExecutor{}.execute(*m.snapshot, m.migration);
                if (!migrated) throw PluginLifecycleError{"subtree state migration failed"};
                const auto& api = require_state_api(*m.candidate, "missing target state");
                if (api.import_state(migrated->payload.data(), migrated->payload.size(), migrated->schema.value) != 0)
                    throw PluginLifecycleError{"subtree state import failed"};
            }
            for (auto it = members.rbegin(); it != members.rend(); ++it) {
                it->stop_attempted = true;
                it->original->stop();
            }
            for (auto& m : members) {
                m.candidate->start();
                m.started = true;
            }
        } catch (...) {
            const auto failure = std::current_exception();
            bool restored = true;
            for (auto it = members.rbegin(); it != members.rend(); ++it) {
                if (it->started) {
                    try { it->candidate->stop(); } catch (...) { restored = false; }
                }
            }
            for (auto& m : members) {
                if (!m.stop_attempted) continue;
                try {
                    const auto& api = require_state_api(*m.original, "missing rollback state");
                    if (api.import_state(m.snapshot->payload.data(), m.snapshot->payload.size(),
                                         m.snapshot->schema.value) != 0)
                        throw PluginLifecycleError{"subtree state restore failed"};
                    if (m.original->state() == PluginState::stopped)
                        m.original->restart_after_stop();
                } catch (...) { restored = false; }
            }
            if (!restored) {
                rollback_failed = true;
                pending_rollback = std::move(checkpoints);
                throw PluginManagerError{"subtree rollback failed; calls remain suspended"};
            }
            std::rethrow_exception(failure);
        }
        // All starts succeeded. Publish the replacements together under the
        // write lease. Original plugins are stopped and can now be released.
        for (auto& m : members) {
            *m.original = std::move(*m.candidate);
            trust_policies.at(m.id) = m.policy;
        }
    } catch (...) {
        if (!rollback_failed) {
            const auto state_lease = state().acquire_write();
            for (auto& m : members) call_gates.at(m.id) = std::move(m.next_gate);
        }
        throw;
    }
    const auto state_lease = state().acquire_write();
    for (auto& m : members) call_gates.at(m.id) = std::move(m.next_gate);
}

void PluginManager::reload_stateful(
    std::string_view id,
    PluginVersion target_release,
    std::span<const PluginReleaseArtifact> available_release_artifacts,
    std::span<const StateMigrationTransition> available_state_transitions) {
    const auto lifecycle_lease = lifecycle().acquire();
    require_no_pending_rollback();
    const auto it = std::find_if(plugins.begin(), plugins.end(), [id](const auto& plugin) {
        return plugin->metadata().id == id;
    });

    if (it == plugins.end()) {
        return;
    }

    const auto event_sink = event_sink_snapshot();
    const auto event_context = begin_lifecycle_event(event_sink, LifecycleOperation::reload_stateful, id);

    try {
        std::vector<PluginVersion> available_releases;
        available_releases.reserve(available_release_artifacts.size() + 1);
        available_releases.push_back((*it)->metadata().release_version);
        std::map<PluginVersion, std::filesystem::path> artifact_paths;
        for (const auto& artifact : available_release_artifacts) {
            artifact_paths.insert_or_assign(artifact.version, artifact.path);
            if (std::find(available_releases.begin(), available_releases.end(), artifact.version) ==
                available_releases.end()) {
                available_releases.push_back(artifact.version);
            }
        }

        const ReleaseCompatibilityPlanner release_planner;
        const auto release_plan = release_planner.plan(
            **it,
            (*it)->metadata().release_version,
            target_release,
            available_releases);
        if (!release_plan.has_value()) {
            throw PluginManagerError{"no feasible plugin release compatibility plan"};
        }

        auto updated_policy = trust_policies.at(std::string{id});
        std::vector<Plugin> hop_candidates;
        hop_candidates.reserve(release_plan->transitions.size());
        for (const auto& transition : release_plan->transitions) {
            const auto& candidate_path = artifact_paths.at(transition.to);
            auto artifact = open_candidate(candidate_path);
            const auto manifest = require_load_admission(artifact, updated_policy.required_for_current);
            strengthen_policy(updated_policy, manifest);
            auto candidate = Plugin::load(std::move(artifact));
            check_manifest_metadata(manifest, candidate);
            validate_reload_candidate(id, candidate);
            if (candidate.metadata().release_version != transition.to) {
                throw PluginManagerError{"replacement plugin release version does not match its planned release hop"};
            }
            (void)require_state_api(candidate, "stateful reload requires state support from every release hop");
            hop_candidates.push_back(std::move(candidate));
        }

        if (hop_candidates.empty()) {
            finish_lifecycle_event(
                event_sink, LifecycleOperation::reload_stateful, EventOutcome::succeeded, id, event_context);
            return;
        }

        validate_reverse_dependents(id, **it, hop_candidates.back());

        const auto& original_state_api =
            require_state_api(**it, "stateful reload requires state support from both plugins");

        const auto gate_key = std::string{id};
        auto gate = call_gate_for(gate_key);
        auto next_gate = std::make_shared<ActiveCallGate>();
        gate->close_and_wait();

        try {
            const auto state_lease = state().acquire_write();

            const auto original_snapshot = export_plugin_state(
                original_state_api,
                "plugin state export failed",
                "plugin state export size does not match its declared state size");

            std::vector<std::byte> current_state = original_snapshot.payload;
            std::uint32_t current_state_version = original_snapshot.schema.value;

            for (std::size_t hop_index = 0; hop_index < hop_candidates.size(); ++hop_index) {
                auto& candidate = hop_candidates[hop_index];
                const auto* candidate_state_api = candidate.state_api();
                const StateMigrationPlanner migration_planner;
                const auto migration_plan = migration_planner.plan(
                    StateEnvelope{StateSchemaVersion{current_state_version}, current_state},
                    StateSchemaVersion{candidate_state_api->state_version},
                    available_state_transitions);
                if (!migration_plan.has_value()) {
                    throw PluginManagerError{"no feasible state migration plan for a planned release hop"};
                }

                const StateMigrationExecutor executor;
                const auto migrated = executor.execute(
                    StateEnvelope{StateSchemaVersion{current_state_version}, current_state},
                    *migration_plan);
                if (!migrated.has_value()) {
                    throw PluginLifecycleError{"plugin state migration failed"};
                }

                if (candidate_state_api->import_state(
                        migrated->payload.data(),
                        migrated->payload.size(),
                        migrated->schema.value) != 0) {
                    throw PluginLifecycleError{"replacement plugin state import failed"};
                }

                current_state = migrated->payload;
                current_state_version = migrated->schema.value;

                if (hop_index + 1 < hop_candidates.size()) {
                    auto hop_snapshot = export_plugin_state(
                        *candidate_state_api,
                        "intermediate plugin state export failed",
                        "intermediate plugin state export size does not match its declared state size");
                    current_state = std::move(hop_snapshot.payload);
                    current_state_version = hop_snapshot.schema.value;
                }
            }

            const bool restart = (*it)->state() == PluginState::running;
            std::vector<RollbackCheckpoint> checkpoint{{gate_key, original_snapshot, restart}};
            auto final_candidate = std::move(hop_candidates.back());
            if (restart) {
                try {
                    (*it)->stop();
                    final_candidate.start();
                } catch (...) {
                    const auto failure = std::current_exception();
                    try {
                        if (original_state_api.import_state(original_snapshot.payload.data(),
                                original_snapshot.payload.size(), original_snapshot.schema.value) != 0)
                            throw PluginLifecycleError{"original state restore failed"};
                        if ((*it)->state() == PluginState::stopped) (*it)->restart_after_stop();
                    } catch (...) {
                        pending_rollback = std::move(checkpoint);
                        throw PluginManagerError{"stateful rollback failed; calls remain suspended"};
                    }
                    std::rethrow_exception(failure);
                }
            }

            **it = std::move(final_candidate);
            trust_policies.at(gate_key) = updated_policy;
        } catch (...) {
            const auto state_lease = state().acquire_write();
            if (pending_rollback.empty()) call_gates[gate_key] = std::move(next_gate);
            throw;
        }

        {
            const auto state_lease = state().acquire_write();
            call_gates[gate_key] = std::move(next_gate);
        }
    } catch (const std::exception& error) {
        finish_lifecycle_event(
            event_sink, LifecycleOperation::reload_stateful, EventOutcome::failed, id, event_context, error.what());
        throw;
    }

    finish_lifecycle_event(
        event_sink, LifecycleOperation::reload_stateful, EventOutcome::succeeded, id, event_context);
}

void PluginManager::reload_stateful_impl(
    std::string_view id,
    const std::filesystem::path& candidate_path,
    std::span<const PluginVersion> available_releases,
    std::span<const StateMigrationTransition> available_state_transitions,
    bool compatibility_aware) {
    const auto lifecycle_lease = lifecycle().acquire();
    require_no_pending_rollback();
    const auto it = std::find_if(plugins.begin(), plugins.end(), [id](const auto& plugin) {
        return plugin->metadata().id == id;
    });

    if (it == plugins.end()) {
        return;
    }

    const auto event_sink = event_sink_snapshot();
    const auto event_context = begin_lifecycle_event(event_sink, LifecycleOperation::reload_stateful, id);

    try {
        auto updated_policy = trust_policies.at(std::string{id});
        auto artifact = open_candidate(candidate_path);
        const auto manifest = require_load_admission(artifact, updated_policy.required_for_current);
        strengthen_policy(updated_policy, manifest);
        auto candidate = Plugin::load(std::move(artifact));
        check_manifest_metadata(manifest, candidate);
        validate_reload_candidate(id, candidate);
        validate_reverse_dependents(id, **it, candidate);

        const auto& original_state_api =
            require_state_api(**it, "stateful reload requires state support from both plugins");
        const auto& candidate_state_api =
            require_state_api(candidate, "stateful reload requires state support from both plugins");

        std::optional<ReleaseStateCompatibilityPlan> compatibility_plan;
        if (compatibility_aware) {
            const ReleaseStateCompatibilityPlanner planner;
            compatibility_plan = planner.plan(
                **it,
                (*it)->metadata().release_version,
                candidate.metadata().release_version,
                available_releases,
                StateEnvelope{StateSchemaVersion{original_state_api.state_version}, {}},
                StateSchemaVersion{candidate_state_api.state_version},
                available_state_transitions);
            if (!compatibility_plan.has_value()) {
                throw PluginManagerError{"no feasible plugin release and state migration compatibility plan"};
            }
        }

        const auto gate_key = std::string{id};
        auto gate = call_gate_for(gate_key);
        auto next_gate = std::make_shared<ActiveCallGate>();
        gate->close_and_wait();

        try {
            const auto state_lease = state().acquire_write();

            auto snapshot = export_plugin_state(
                original_state_api,
                "plugin state export failed",
                "plugin state export size does not match its declared state size");

            std::vector<std::byte> candidate_state = snapshot.payload;
            std::uint32_t candidate_state_version = snapshot.schema.value;
            if (compatibility_plan.has_value()) {
                const StateMigrationExecutor executor;
                const auto migrated = executor.execute(
                    StateEnvelope{snapshot.schema, snapshot.payload},
                    compatibility_plan->state);
                if (!migrated.has_value()) {
                    throw PluginLifecycleError{"plugin state migration failed"};
                }
                candidate_state = migrated->payload;
                candidate_state_version = migrated->schema.value;
            } else if (candidate_state_api.state_version != snapshot.schema.value) {
                throw PluginContractError{"replacement plugin state schema version is incompatible"};
            }

            if (candidate_state_api.import_state(
                    candidate_state.data(),
                    candidate_state.size(),
                    candidate_state_version) != 0) {
                throw PluginLifecycleError{"replacement plugin state import failed"};
            }

            const bool restart = (*it)->state() == PluginState::running;
            std::vector<RollbackCheckpoint> checkpoint{{gate_key, snapshot, restart}};
            if (restart) {
                try {
                    (*it)->stop();
                    candidate.start();
                } catch (...) {
                    const auto failure = std::current_exception();
                    try {
                        if (original_state_api.import_state(snapshot.payload.data(), snapshot.payload.size(),
                                                            snapshot.schema.value) != 0)
                            throw PluginLifecycleError{"original state restore failed"};
                        if ((*it)->state() == PluginState::stopped) (*it)->restart_after_stop();
                    } catch (...) {
                        pending_rollback = std::move(checkpoint);
                        throw PluginManagerError{"stateful rollback failed; calls remain suspended"};
                    }
                    std::rethrow_exception(failure);
                }
            }

            **it = std::move(candidate);
            trust_policies.at(gate_key) = updated_policy;
        } catch (...) {
            const auto state_lease = state().acquire_write();
            if (pending_rollback.empty()) call_gates[gate_key] = std::move(next_gate);
            throw;
        }

        {
            const auto state_lease = state().acquire_write();
            call_gates[gate_key] = std::move(next_gate);
        }
    } catch (const std::exception& error) {
        finish_lifecycle_event(event_sink, LifecycleOperation::reload_stateful, EventOutcome::failed, id, event_context, error.what());
        throw;
    }

    finish_lifecycle_event(event_sink, LifecycleOperation::reload_stateful, EventOutcome::succeeded, id, event_context);
}

void PluginManager::start(std::string_view id) {
    const auto lifecycle_lease = lifecycle().acquire();
    require_no_pending_rollback();
    auto* plugin = find_unlocked(id);
    if (plugin == nullptr) {
        return;
    }

    const auto event_sink = event_sink_snapshot();
    const auto event_context = begin_lifecycle_event(event_sink, LifecycleOperation::start, id);

    try {
        const auto state_lease = state().acquire_write();
        const auto start_with_dependencies = [this](auto&& self, Plugin& current) -> void {
            for (const auto& dependency_metadata : current.metadata().dependencies) {
                auto* dependency = find_unlocked(dependency_metadata.id);
                if (dependency == nullptr) {
                    throw PluginManagerError{"a plugin dependency is not loaded"};
                }

                if (dependency->state() != PluginState::running) {
                    self(self, *dependency);
                }
            }

            current.start();
        };

        start_with_dependencies(start_with_dependencies, *plugin);
    } catch (const std::exception& error) {
        finish_lifecycle_event(event_sink, LifecycleOperation::start, EventOutcome::failed, id, event_context, error.what());
        throw;
    }

    finish_lifecycle_event(event_sink, LifecycleOperation::start, EventOutcome::succeeded, id, event_context);
}

void PluginManager::unload(std::string_view id) {
    const auto lifecycle_lease = lifecycle().acquire();
    require_no_pending_rollback();
    const auto it = std::find_if(plugins.begin(), plugins.end(), [id](const auto& plugin) {
        return plugin->metadata().id == id;
    });

    if (it == plugins.end()) {
        return;
    }

    const auto event_sink = event_sink_snapshot();
    const auto event_context = begin_lifecycle_event(event_sink, LifecycleOperation::unload, id);

    try {
        for (const auto& plugin : plugins) {
            const auto& dependencies = plugin->metadata().dependencies;
            if (std::find_if(dependencies.begin(), dependencies.end(), [id](const PluginDependency& dependency) {
                    return dependency.id == id;
                }) != dependencies.end()) {
                throw PluginManagerError{"plugin is still required by another loaded plugin"};
            }
        }

        const auto gate_key = std::string{id};
        auto gate = call_gate_for(gate_key);
        auto recovery_gate = std::make_shared<ActiveCallGate>();
        gate->close_and_wait();

        try {
            const auto state_lease = state().acquire_write();
            (*it)->unload();
            call_gates.erase(gate_key);
            trust_policies.erase(gate_key);
            parents.erase(gate_key);
            std::erase_if(parents, [&](const auto& entry) { return entry.second == gate_key; });
            plugins.erase(it);
        } catch (...) {
            const auto state_lease = state().acquire_write();
            call_gates[gate_key] = std::move(recovery_gate);
            throw;
        }
    } catch (const std::exception& error) {
        finish_lifecycle_event(event_sink, LifecycleOperation::unload, EventOutcome::failed, id, event_context, error.what());
        throw;
    }

    finish_lifecycle_event(event_sink, LifecycleOperation::unload, EventOutcome::succeeded, id, event_context);
}

void PluginManager::shutdown() {
    const auto lifecycle_lease = lifecycle().acquire();
    require_no_pending_rollback();
    bool shutdown_failed = false;

    for (std::size_t index = plugins.size(); index > 0; --index) {
        auto& plugin = *plugins[index - 1];

        const std::string id{plugin.metadata().id};
        const auto event_sink = event_sink_snapshot();
        const auto event_context = begin_lifecycle_event(event_sink, LifecycleOperation::shutdown, id);
        auto gate = call_gate_for(id);
        auto recovery_gate = std::make_shared<ActiveCallGate>();
        gate->close_and_wait();

        try {
            {
                const auto state_lease = state().acquire_write();

                if (plugin.state() == PluginState::running) {
                    plugin.stop();
                }

                plugin.unload();
                call_gates.erase(id);
                trust_policies.erase(id);
                parents.erase(id);
                std::erase_if(parents, [&](const auto& entry) { return entry.second == id; });
                plugins.erase(plugins.begin() + static_cast<std::ptrdiff_t>(index - 1));
            }
            finish_lifecycle_event(event_sink, LifecycleOperation::shutdown, EventOutcome::succeeded, id, event_context);
        } catch (const PluginLifecycleError& error) {
            const auto state_lease = state().acquire_write();
            call_gates[id] = std::move(recovery_gate);
            shutdown_failed = true;
            finish_lifecycle_event(event_sink, LifecycleOperation::shutdown, EventOutcome::failed, id, event_context, error.what());
        }
    }

    if (shutdown_failed) {
        throw PluginManagerError{"one or more plugins failed to shut down"};
    }
}

std::optional<ActiveCallGate::Lease> PluginManager::try_acquire_call(std::string_view id) {
    const auto state_lease = state().acquire_read();
    const auto gate = call_gates.find(std::string{id});
    if (gate == call_gates.end()) {
        return std::nullopt;
    }
    return gate->second->try_acquire();
}

std::vector<PluginSnapshot> PluginManager::snapshot() const {
    if (!state_coordinator) return {};
    const auto state_lease = state_coordinator->acquire_read();
    std::vector<PluginSnapshot> result;
    result.reserve(plugins.size());
    for (const auto& plugin : plugins) {
        const auto& metadata = plugin->metadata();
        PluginSnapshot item{metadata.id, metadata.name, metadata.release_version, plugin->state(), {}, {}};
        if (const auto parent = parents.find(metadata.id); parent != parents.end())
            item.parent_id = parent->second;
        item.dependencies.reserve(metadata.dependencies.size());
        for (const auto& dependency : metadata.dependencies)
            item.dependencies.push_back({dependency.id, dependency.release_requirement});
        result.push_back(std::move(item));
    }
    return result;
}

std::optional<PluginCallHandle> PluginManager::try_acquire_plugin(std::string_view id) {
    const auto state_lease = state().acquire_read();

    const auto plugin = std::find_if(plugins.begin(), plugins.end(), [id](const auto& candidate) {
        return candidate->metadata().id == id;
    });
    if (plugin == plugins.end()) {
        return std::nullopt;
    }

    auto call_lease = call_gates.at(std::string{id})->try_acquire();
    return call_lease.has_value()
        ? std::optional<PluginCallHandle>{PluginCallHandle{plugin->get(), std::move(*call_lease)}}
        : std::nullopt;
}

Plugin* PluginManager::find_unlocked(std::string_view id) noexcept {
    const auto it = std::find_if(plugins.begin(), plugins.end(), [id](const auto& plugin) {
        return plugin->metadata().id == id;
    });
    return it == plugins.end() ? nullptr : it->get();
}

const Plugin* PluginManager::find_unlocked(std::string_view id) const noexcept {
    const auto it = std::find_if(plugins.cbegin(), plugins.cend(), [id](const auto& plugin) {
        return plugin->metadata().id == id;
    });
    return it == plugins.cend() ? nullptr : it->get();
}

} // namespace symod
