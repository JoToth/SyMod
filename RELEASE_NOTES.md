# SyMod 1.0.1

## Package configuration

- Separate core, OpenSSL and Workers CMake exports.
- Allow core consumers to configure without optional dependencies.
- Support explicit `core`, `openssl_trust_backend` and `workers_isolation` components.
- Add installed-consumer checks for missing optional dependencies.

Plugin ABI remains 1. See the historical 1.0.0 notes below.

---

# SyMod 1.0.0

SyMod 1.0.0 is the first public release of the Linux C++20 plugin framework.
It establishes plugin ABI 1 and the initial supported host and plugin contracts.

## Plugin lifecycle

- Load, start, stop and unload plugins with dependency and release-version checks.
- Coordinate concurrent calls with scoped handles and quiescence before lifecycle changes.
- Inspect owned snapshots of plugin states, dependencies and parent relationships.

## Live updates

- Reload plugins with explicit release compatibility and state-schema migration.
- Update a plugin subtree in one transaction and restore captured state on failure.
- Retain in-memory rollback checkpoints when recovery fails and retry recovery
  through the manager API.

## Trust and deployment

- Configure optional certificate-based admission with inherited requirements
  for child plugins.
- Use the optional Workers adapter to verify signed artifacts in an isolated
  helper before loading the sealed artifact.
- Install the core, optional OpenSSL backend and Workers adapter through CMake
  package targets.

Plugin code and its dynamic dependencies execute in the host after admission.
The signature covers the plugin artifact. See the [security boundaries](docs/workers-isolated-verifier.md)
for deployment requirements and limitations.

## Examples and documentation

Runnable examples cover state migration, failed updates and recovery, a
persistent TCP connection across an update, concurrent calls, a 40-node
subtree update and Linux unload evidence. Generate the HTML API reference
with `SYMOD_BUILD_DOCS=ON` and the `doxygen` build target.

## Verification

The reported release-host run passed all seven verification gates. The
coverage gate requires 100% executable production-line coverage. A separate
strict Workers trust demo and Doxygen generation also passed. See the
[qualification guide](docs/release-qualification.md) for scope and deployment
limits.

## Compatibility

The plugin ABI is 1. Optional state, attribute and release-compatibility
interfaces have their own ABI versions. The C++ host SDK requires a compatible
compiler and standard library. See the [ABI contract](docs/abi-contract.md).
