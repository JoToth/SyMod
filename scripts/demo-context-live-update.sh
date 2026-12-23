#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${SYMOD_DEMO_BUILD_DIR:-$root/build-live-demo}"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug -DSYMOD_BUILD_TESTS=OFF \
  -DSYMOD_BUILD_EXAMPLES=ON -DSYMOD_ENABLE_WORKERS_ISOLATION=OFF
cmake --build "$build" --parallel "${SYMOD_VERIFY_JOBS:-$(nproc)}" --target \
  symod_context_live_update symod_context_v1 symod_context_v2 symod_context_v3
demo="$build/examples/context_live_update"
exec "$demo/symod_context_live_update" "$demo/symod_context_v1.so" "$demo/symod_context_v2.so" "$demo/symod_context_v3.so"
