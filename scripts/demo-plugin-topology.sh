#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${SYMOD_DEMO_BUILD_DIR:-$root/build-live-demo}"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug -DSYMOD_BUILD_TESTS=OFF \
  -DSYMOD_BUILD_EXAMPLES=ON -DSYMOD_ENABLE_WORKERS_ISOLATION=OFF
cmake --build "$build" --parallel "${SYMOD_VERIFY_JOBS:-$(nproc)}" --target \
  symod_plugin_topology symod_topology_plugin_1 symod_topology_plugin_2 symod_topology_plugin_3
demo="$build/examples/plugin_topology"
exec "$demo/symod_plugin_topology" "$demo/symod_topology_plugin_1.so" \
  "$demo/symod_topology_plugin_2.so" "$demo/symod_topology_plugin_3.so"
