# Subtree stateful reload

Run `scripts/demo-subtree-live-update.sh` on Linux. A loads B, and B
loads C. Each plugin owns its own context. All three migrate from schema 1
to schema 2, which adds a sum. A missing C converter rejects the update
before any original is stopped. A later update adds a third field, but
C's v3 startup fails. The original A, B and C contexts are restored.

`PluginManager::reload_subtree_stateful(root, targets)` requires one target
for every currently loaded member of the `load_child` subtree. Each member
must be running, support state export/import, and have a feasible release and
schema transition. Each target supplies its artifact, available releases and
state converters. The manager validates the final dependency requirements,
suspends calls, exports all states, migrates them, stops children first and
starts replacements in parent-first load order. Dependencies within the
subtree must follow that order.

On failure the manager restores and restarts the originals. If rollback
itself fails, calls remain suspended and the method reports a manager error.
Recovery then requires host intervention, such as shutdown and restoration
from an independently retained checkpoint. Plugin callbacks must honor
their lifecycle and state contracts. External side effects are not undone.

The ordinary single-plugin reload remains available. Use the subtree API
when descendants must migrate together. Dependency edges and `load_child`
relationships can differ. The subtree includes the latter only.

## Rollback checkpoints

Original snapshots are kept through the entire transaction. After a successful
commit or successful rollback the temporary snapshots are released. If rollback
fails, `rollback_checkpoints()` returns owned copies of the original states.
Calls to the affected plugins remain suspended, and lifecycle changes are
blocked. `retry_rollback()` retries restoration and reopens the gates only
after all members have been restored and restarted successfully.

The same retention applies to a failed single-plugin stateful rollback.
Checkpoints live in the manager's memory and are lost when it is destroyed
or the process exits. They can contain sensitive application data. The host
must arrange secure persistence separately if crash recovery is required.
