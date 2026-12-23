# ABI and compatibility contract

The stable plugin ABI version is `SYMOD_PLUGIN_ABI_VERSION = 1`.
The C declarations in `plugin_abi.h`, `attribute_abi.h`,
`state_abi.h` and `plugin_compatibility_abi.h` define the binary
in-process contract. Each optional interface has its own version.
Plugin release versions and state schema versions are independent.

Export `symod_plugin_entry` with C linkage and return a descriptor whose
storage remains valid while the library is loaded. Supply non-null start and
stop callbacks. The host rejects unsupported ABI versions. Optional state and
compatibility entry points are named `symod_plugin_state_entry` and
`symod_plugin_compatibility_entry` and return their respective API tables.
Callbacks must not let C++ exceptions cross the C boundary.

ABI 1 targets Linux with matching platform calling conventions, pointer size
and structure layout. Incompatible changes require a new ABI version.
The C++ host SDK requires compatible compiler, standard library and build
settings. Rebuild consumers when changing incompatible toolchains or linkage.

A successful unload releases SyMod's loader reference after calls quiesce.
The dynamic loader may retain mappings for other references or loader flags.
The unload example verifies actual unmapping for its controlled fixture.

Stateful updates capture host-owned state and restore it on failure.
Subtree rollback checkpoints remain available in memory if restoration fails.
External effects and recovery after process termination require application support.

CMake packages use same-major compatibility. Use `EXACT` when an exact
package version is required.
