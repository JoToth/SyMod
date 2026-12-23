# Release qualification

The Linux verification workflow is

~~~sh
SYMOD_VERIFY_WORKERS=ON SYMOD_VERIFY_JOBS=4 scripts/verify.sh all
~~~

The workflow runs the core and Workers tests, coverage, TSan, ASan/UBSan,
stress and installed-package acceptance. Logs and coverage reports are
retained after successful build cleanup.

## Target verification

The maintainer reported a successful target run with all seven gates passing:

| Gate | Result |
| --- | --- |
| Verify | PASS |
| Workers | PASS |
| Coverage | PASS |
| TSan | PASS |
| ASan/UBSan | PASS |
| Stress | PASS |
| Package | PASS |

The reported run is identified by `run-20261223T182136Z-TgN5k1`.
Its individual logs and summary are on the target host. The summary alone
does not establish the sanitizer environment settings or whether CppDeps
was fetched over the network. Preserve the logs and settings with the release
evidence.

The Doxygen build target also passed on the target host.

The standard coverage gate requires 100% executable production-line coverage.
The Workers tests use the diagnostic shared-root profile. The separate
strict demo was reported to pass with

~~~text
private root isolation requested
signed artifact verified and loaded
tampered signature rejected; WORKERS TRUST PASS
~~~

## Deployment qualification

The strict demo does not configure delegated cgroup limits. Qualify any
required memory and process limits together with the strict profile on the
deployment host. See [security boundaries](workers-isolated-verifier.md).

## Bootstrap verification

The CppDeps integration uses the upstream standalone bootstrapper and pins
the CppDeps 1.2.1 commit. The integration was configured with local Git mirrors
and the Workers adapter was built. A corrupted bootstrap script was rejected.
The fresh HTTPS download path still requires a network-enabled host check.
Run the full gates again after this integration change before tagging.
