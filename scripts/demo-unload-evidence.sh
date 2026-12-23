#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${SYMOD_DEMO_BUILD_DIR:-$root/build-live-demo}"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug -DSYMOD_BUILD_TESTS=OFF \
  -DSYMOD_BUILD_EXAMPLES=ON -DSYMOD_ENABLE_WORKERS_ISOLATION=OFF
cmake --build "$build" --parallel "${SYMOD_VERIFY_JOBS:-4}" --target symod_unload_evidence symod_unload_probe
exec "$build/examples/unload_evidence/symod_unload_evidence" "$build/examples/unload_evidence/symod_unload_probe.so"
