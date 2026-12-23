# Verification with Workers

The existing verification modes continue to default to the core configuration.
Set `SYMOD_VERIFY_WORKERS=ON` to include the optional Workers adapter in every
build. CppDeps fetches Workers v1.0.0 and builds and installs it into a
private prefix inside each build tree. Workers resolves its SyError dependency.
Git access to the pinned repositories, a Linux toolchain, pkg-config and the
OpenSSL 3 static development libraries are required. No prior Workers
installation or Workers-specific `CMAKE_PREFIX_PATH` is needed.

~~~sh
# Dedicated integration gate (always enables Workers)
scripts/verify.sh workers

# Full workflow with Workers enabled
export SYMOD_VERIFY_WORKERS=ON
scripts/verify.sh all

# Individual gates
scripts/verify.sh verify
scripts/verify.sh coverage
scripts/verify.sh asan-ubsan
scripts/verify.sh tsan
scripts/verify.sh stress
scripts/verify.sh package
~~~

For unattended verification, run:

~~~sh
SYMOD_VERIFY_WORKERS=ON scripts/verify.sh all
~~~

The gates run sequentially. A failed gate does not prevent later gates
from running. Output is streamed to the terminal and saved per gate.
The final summary lists each exit code and log path. The command exits
with status 1 if any gate or log write fails.

Logs are stored under `$SYMOD_VERIFY_BUILD_ROOT/verification-logs` by
default, or under the source tree when the build root is unset. Set
`SYMOD_VERIFY_LOG_ROOT` to choose another directory. Each run gets a
separate directory containing `summary.tsv` and the gate logs.
`scripts/verify.sh clean` preserves these logs.

`SYMOD_VERIFY_JOBS` controls build parallelism. `SYMOD_VERIFY_BUILD_ROOT`
selects the directory containing disposable build trees and coverage reports.
Use an absolute path. Each gate removes its own previous build directory.

In `all` mode, successful gates also remove their build directories after
the gate and log capture finish. Failed gate builds remain for inspection.
Logs and coverage reports are retained. Individual gate invocations retain
their builds. Set `SYMOD_VERIFY_KEEP_BUILDS=ON` to retain successful builds
in `all` mode as well. Keep the log root outside disposable build directories
and `coverage-report`.

The Workers gate checks signed admission, sealed snapshots and manifest
parsing. The package gate additionally builds and runs a consumer of the
installed Workers adapter and checks the installed verifier. Stress repeats
the signed admission test when Workers is enabled.

The integration tests use the explicit diagnostic shared-root profile.
Private-root, network namespace and delegated cgroup enforcement require
additional qualification on a capable Linux host. The helper is statically
linked and is not ASan/UBSan/TSan-instrumented; sanitizer gates instrument
the SyMod host and adapter. Workers itself must be qualified separately.

The coverage gate builds the core configuration with Workers disabled. With
`SYMOD_VERIFY_WORKERS=ON`, it also builds and tests the Workers configuration.
Each build must produce execution data for every measured production object.
The final gate requires 100% executable production line coverage across the
union of the measured configurations. A source line counts once when any
compiled copy executes it. Branch coverage is recorded in raw gcov output
and is not a hard gate.

The reports under `coverage-report/core/` and `coverage-report/workers/`
show the gaps for each configuration. The Workers report is produced only
when enabled. The combined result is in `coverage-report/COVERAGE.md` and
its remaining gaps are in `coverage-report/uncovered-lines.tsv`. The
per-configuration reports are informational, so a combined pass does not
imply that each configuration independently reached 100%.
