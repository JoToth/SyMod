# SyMod

Linux / C++20 plugin framework using CMake, Catch2 and JoToth CppDeps.

## Stable release

SyMod 1.0.0 defines plugin ABI 1 for Linux and C++20. See the
[ABI contract](docs/abi-contract.md) and [security boundaries](docs/workers-isolated-verifier.md).

The framework supports hierarchical certificate-based trust, stateful
subtree updates, rollback checkpoints, plugin topology snapshots and
concurrent call coordination.

## Trust walkthrough example

The runnable `examples/trust_admission_walkthrough` demonstrates certificate-based trust with public test material only:

- DER root + signer certificate validation;
- signer public-key extraction;
- Ed25519 detached manifest-signature verification;
- `trusted_certificate` admission;
- parent → child policy propagation where the child cannot weaken the parent requirement.

No private signing key is shipped with the example.

When the OpenSSL backend is enabled, the example is built as:

```sh
symod_trust_admission_walkthrough <fixture-dir>
```


## Dependencies

When source dependencies are needed, CMake downloads the upstream CppDeps
standalone bootstrapper, verifies its SHA-256 and lets it fetch the pinned
CppDeps revision. CppDeps then resolves the dependencies in `deps.cmake`.
Git and network access are required for a clean online build.

For an offline CppDeps checkout, set
`CPPDEPS_BOOTSTRAP_SOURCE_DIR` to a trusted CppDeps 1.2.1 source tree.
The verified bootstrap script must still be available in the build tree
or downloadable during configuration.

## Installed CMake package

Core-only consumption:

```cmake
find_package(SyMod 1.0 CONFIG REQUIRED COMPONENTS core)
target_link_libraries(my_target PRIVATE SyMod::symod)
```

When built with `SYMOD_BUILD_OPENSSL_TRUST_BACKEND=ON`, the installed package additionally exports:

```cmake
find_package(SyMod 1.0 CONFIG REQUIRED COMPONENTS openssl_trust_backend)
target_link_libraries(my_target PRIVATE SyMod::openssl_trust_backend)
```

For the Workers adapter, request `COMPONENTS workers_isolation` and link
`SyMod::workers_isolation`. Optional components may be requested with
`OPTIONAL_COMPONENTS`. Without a component list, SyMod imports available
components when their dependencies can be found, preserving the 1.0 default
usage. Requesting only `core` skips optional dependency searches entirely.

The core `SyMod::symod` target has no OpenSSL link dependency. With the backend disabled, the concrete backend target and header are omitted from the installed SDK.

## Verification

```sh
./scripts/verify.sh package
./scripts/verify.sh coverage
./scripts/verify.sh asan-ubsan
./scripts/verify.sh tsan
./scripts/verify.sh stress
```

Release/packaging acceptance remains separate from the product CTest count.

## Engineering rules

Feature TDD uses runnable behavioral RED whenever practical. Unexpected GREEN requires STOP → Audit → Root Cause → Evidence. Coverage is a hard **100% executable production-line gate** for sources under `src/`. Concurrency changes additionally require TSan and the dedicated stress gate.

## Locking and lifetime model

- `LifecycleCoordinator` serializes mutating manager lifecycle transactions.
- `ManagerStateCoordinator` protects short container read/write critical sections.
- `ActiveCallGate` owns plugin-call quiescence and is never held as a manager state lock.
- Long waits, plugin callbacks and DSO lifecycle work are kept outside the manager state write lease.
- External callers retain `PluginCallHandle` while accessing a plugin.
- Trust admission opens the artifact before admission and retains that opened file object through the loaded DSO lifetime.

## Security limits

The Workers adapter can isolate the trust verifier. Plugins and their dynamic
dependencies still execute in the host after admission. Recursive ELF
dependency trust and online revocation checks remain outside scope.
Rollback checkpoints are in-memory and do not survive host termination.

## Release artifacts

The Git tag is the release identity. ZIP/TAR.GZ snapshots and SHA-256
checksums are convenience artifacts. Check existing tags before publishing.

## Workers integration

See [Workers isolated verifier](docs/workers-isolated-verifier.md) for the optional integration and its qualification limits.

Verification commands are described in [Workers verification](docs/verification-workers.md).

## Live update demo

Run `scripts/demo-live-update.sh` for a working service upgrade and rollback. See [the demo guide](examples/live_update_demo/README.md).

## Countdown live update

Run `scripts/demo-countdown.sh` for the one-second counter demo. See [the guide](examples/countdown_live_update/README.md).

## TCP live update

Run `scripts/demo-tcp-live-update.sh`. See [the TCP demo guide](examples/tcp_live_update/README.md).

## Context evolution live update

Run `scripts/demo-context-live-update.sh` to see schema expansion, a failed
v3 startup with rollback to v2, and a downgrade to v1. The example uses
explicit state converters. See [the guide](examples/context_live_update/README.md).

## Plugin topology

Run `scripts/demo-plugin-topology.sh`. See [the API guide](examples/plugin_topology/README.md).

## Subtree live update

Run `scripts/demo-subtree-live-update.sh`. See [the guide](examples/subtree_live_update/README.md) for transaction scope and rollback behavior.

## Release qualification demonstrations

The following examples exercise the runtime APIs with assertions and nonzero
exit status on failure.

```sh
./scripts/demo-concurrent-live-update.sh
./scripts/demo-rollback-checkpoint.sh
./scripts/demo-workers-trust.sh
```

The concurrent example runs four callers through a state-preserving upgrade
and a failed upgrade with rollback. The service uses an atomic counter and the
host verifies the total after the callers stop. The checkpoint example runs
the subtree scenario, including a failed rollback, a failed retry and a
successful retry. Checkpoints remain in memory until recovery succeeds.

The Workers example signs a plugin manifest with an ephemeral demonstration
key, verifies the sealed artifact in the verifier process and rejects a
modified signature. It requests the private-root profile by default. This
requires Linux isolation support and appropriate host permissions. For a
development host without those permissions, explicitly run

```sh
./scripts/demo-workers-trust.sh --diagnostic-shared-root
```

The diagnostic profile has no filesystem isolation. The verifier is isolated
when the requested profile is enforced. The admitted plugin itself runs in
the host. The generated key and certificate are for the demo only.

See [verification](docs/verification-workers.md) and [qualification](docs/release-qualification.md) for commands, results and limits.

## Mass plugin update

Run `./scripts/demo-mass-live-update.sh` for a 40-node ternary tree.
The v2 update commits, and a v3 startup failure at A/B/B/C rolls the
whole subtree back to v2. See [the demo guide](examples/mass_live_update/README.md).

## Linux unload evidence

Run `./scripts/demo-unload-evidence.sh` to check the ELF destructor,
dynamic-loader image list and kernel process mappings. See
[the unload guide](examples/unload_evidence/README.md) for the scope of
the evidence and loader reference-count behavior.

## API documentation

Doxygen is optional for building SyMod. To generate the HTML documentation,
install Doxygen and run

~~~sh
cmake -S . -B build-docs -DSYMOD_BUILD_DOCS=ON \
  -DSYMOD_BUILD_TESTS=OFF -DSYMOD_BUILD_EXAMPLES=OFF \
  -DSYMOD_BUILD_OPENSSL_TRUST_BACKEND=OFF
cmake --build build-docs --target doxygen
~~~

Open `build-docs/docs/doxygen/html/index.html`. The target includes the
public headers and the ABI and trust guides. Normal builds do not require
Doxygen.
