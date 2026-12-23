#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${SYMOD_WORKERS_DEMO_BUILD_DIR:-$root/build-workers-demo}"
if (( $# > 1 )) || { (( $# == 1 )) && [[ "$1" != --diagnostic-shared-root ]]; }; then
  echo "Usage: $0 [--diagnostic-shared-root]" >&2; exit 2
fi
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug -DSYMOD_BUILD_TESTS=OFF -DSYMOD_BUILD_EXAMPLES=ON -DSYMOD_ENABLE_WORKERS_ISOLATION=ON
cmake --build "$build" --parallel "${SYMOD_VERIFY_JOBS:-4}" --target symod_workers_trust_demo
exec "$build/examples/workers_trust_admission/symod_workers_trust_demo" \
  "$build/examples/plugin_topology/symod_topology_plugin_1.so" "$build/symod_trust_verifier" "$@"
