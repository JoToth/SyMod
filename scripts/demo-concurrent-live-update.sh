#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${SYMOD_DEMO_BUILD_DIR:-$root/build-live-demo}"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug -DSYMOD_BUILD_TESTS=OFF -DSYMOD_BUILD_EXAMPLES=ON -DSYMOD_ENABLE_WORKERS_ISOLATION=OFF
cmake --build "$build" --parallel "${SYMOD_VERIFY_JOBS:-4}" --target symod_concurrent_live_update symod_live_demo_v1 symod_live_demo_v2 symod_live_demo_v3
exec "$build/examples/concurrent_live_update/symod_concurrent_live_update" "$build/examples/live_update_demo/symod_live_demo_v1.so" "$build/examples/live_update_demo/symod_live_demo_v2.so" "$build/examples/live_update_demo/symod_live_demo_v3.so"
