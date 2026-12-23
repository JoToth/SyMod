# Plugin topology

Run `scripts/demo-plugin-topology.sh` on Linux. The service depends on
storage and loads a worker as its child. The demo prints a copied snapshot
and checks that unloading the service detaches the worker.

`PluginManager::snapshot() const` returns all loaded plugins, including
stopped and running plugins, in load order. Each entry contains an owned
ID, name, release version, lifecycle state, optional parent ID and
dependency IDs with release requirements. Filter on `PluginState::running`
for running plugins. The snapshot remains valid after reload or unload.

Dependency edges describe requirements. Parent IDs describe the relationship
created by `load_child`. Unloading a parent detaches its children; their
inherited trust requirements remain in effect. Snapshots omit attribute-pack
pointers and do not provide callable plugin handles.
