# Workers isolated trust verification

The optional adapter uses Workers 1.0.0 Process runtime and the OpenSSL
backend. It is disabled by default. 

## Build and installation

CppDeps builds and installs Workers 1.0.0 with
`WORKERS_ENABLE_PROCESS_RUNTIME=ON` in the build tree. Workers resolves
its SyError dependency. The verifier requires a static OpenSSL Crypto archive,
its static dependencies, pkg-config and a Linux toolchain supporting static
linking. The installed Workers launcher must remain beside the matching
Workers shared library.

~~~sh
cmake -S . -B build -DSYMOD_ENABLE_WORKERS_ISOLATION=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix /trusted/symod
~~~

Request `find_package(SyMod CONFIG REQUIRED COMPONENTS workers_isolation)`
and link `SyMod::workers_isolation`. Supply the absolute installed
`libexec/symod/symod_trust_verifier` path (adjust for GNUInstallDirs), a
host-controlled DER root, and an envelope resolver via
`WorkersAdmissionOptions`. Install the helper, Workers library and launcher
in directories protected from untrusted modification. The resolver returns
an absent envelope only for an intentionally unsigned artifact. Exceptions,
malformed envelopes and failed verification reject admission. A required
signature with no admission provider is rejected.

An installed SyMod SDK also requires the matching installed Workers package.
For downstream CMake builds, add the Workers prefix recorded in
`build/symod-workers-prefix.txt` to `CMAKE_PREFIX_PATH`, or deploy Workers to
a trusted installation prefix. Keep the launcher beside the Workers library.

## Trust and loading

The adapter requests private root, a network namespace, a seccomp filter
that denies ptrace, and explicit Unix socket FD 3. Optional memory/process
limits request delegated cgroup enforcement. Configure a delegated cgroup
root and limits where required. Failure to establish the requested profile
rejects the load. The filter denies one syscall and is not a comprehensive
system-call allowlist. Workers' documented host prerequisites, including
stable environment/credentials/FDs and exclusive child reaping, apply.

The host snapshots a regular file into a sealed memfd, capped at 256 MiB.
The helper receives bounded data over IPC, checks the certificate against
the host root, verifies an Ed25519 signature over the manifest and hashes
the snapshot bytes. The loader uses the same sealed memfd. After loading,
the plugin's reported ID and release version must match the authenticated
manifest before registration. Signed descendant requirements strengthen
the inherited policy. Reload paths apply the same admission checks and
preserve strengthened policy.

The helper currently accepts a single DER signer certificate directly
verifiable against the configured root, following the existing OpenSSL
backend. Certificate revocation and intermediate-chain support remain open.
The trust root and helper path must never be taken from the plugin.

Sealed snapshots may change dynamic-loader behavior for relative dependencies
and `$ORIGIN`. Verify plugin dependency deployment separately. The plugin
and its dependencies still execute in the host after admission.

## Signed manifest encoding

`encode_signed_manifest` and `parse_signed_manifest` use the canonical
binary format below. The detached signature covers the exact encoded bytes.

- Magic bytes `SYMM` and format byte 1.
- One-byte ID length, followed by 1–255 ASCII letters, digits, dot, underscore
  or hyphen.
- Three unsigned 32-bit big-endian release components.
- 32 raw SHA-256 digest bytes.
- One byte each for self and descendant trust levels, in enum order.

The existing `SYMODTR` version 1 envelope carries manifest, DER signer
certificate and signature as fields 1, 2 and 3. No trailing manifest bytes
are accepted.

## Verification limits

The focused automated integration test selects
`diagnostic_shared_root=true` to run in restricted CI environments. This
mode disables private-root and network namespace isolation and must never be
used for production. The production default is false. A real Linux host must
separately qualify private root, namespace, seccomp and any delegated cgroup
limits together. The standard verification gates use this diagnostic profile. Passing them
does not qualify strict isolation or delegated cgroup enforcement.

Build consumers against matching headers and libraries.

## Trust assumptions

The host controls the root certificate, verifier path, Workers launcher and
admission provider. Use a dedicated signing root and manage certificate
revocation outside SyMod. The backend does not perform online revocation
checks. The optional OpenSSL backend can also be called directly in the host;
use the Workers adapter when certificate parsing must be isolated.

A valid signature authenticates the plugin artifact bytes. It does not
authenticate ELF dependencies, constrain plugin behavior after loading, or
make the plugin safe to run in the host. Protect the loader search paths and
all deployed dependencies. Relative ELF dependencies and `$ORIGIN` may behave
differently with a sealed snapshot.
