# Live update demo

Run from the repository root

```sh
scripts/demo-live-update.sh
```

The script builds a Linux host and three service plugins. A background
thread sends requests while the host upgrades v1 to v2. The service changes
its output from 14 to 21 for input 7 and carries its request counter through
the stateful reload. A v3 candidate deliberately fails to start. The host
checks that v2 resumes and that the counter never goes backwards.

Example output

```text
v1 serving requests output=14 state=10
v2 committed state preserved output=21 state=20
v3 start failed; rollback to v2 verified state=30
live update demo PASS; shutdown complete
```

Counts may vary with scheduling. Set `SYMOD_DEMO_BUILD_DIR` to change the
build directory and `SYMOD_VERIFY_JOBS` to limit build parallelism.

The example uses a small service ABI defined in `service.hpp`. The host
resolves the already loaded symbol while holding a SyMod call handle and
releases the library reference before releasing the handle. One worker
serializes service calls. The manager drains handles before migrating state.
The service ABI and symbol lookup are demonstration code, not a general
SyMod service interface. The demo uses unsigned local plugins and does
not enable Workers isolation.
