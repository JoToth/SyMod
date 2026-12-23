#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${SYMOD_DEMO_BUILD_DIR:-$root/build-live-demo}"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug -DSYMOD_BUILD_TESTS=OFF \
  -DSYMOD_BUILD_EXAMPLES=ON -DSYMOD_ENABLE_WORKERS_ISOLATION=OFF
targets=(symod_subtree_demo)
for version in 1 2 3; do for node in 1 2 3; do targets+=("symod_tree_${node}_v${version}"); done; done
for fault in CONFLICT_DEP MISSING_DEP FAIL_IMPORT FAIL_RESTORE; do targets+=("symod_tree_${fault}"); done
cmake --build "$build" --parallel "${SYMOD_VERIFY_JOBS:-$(nproc)}" --target "${targets[@]}"
demo="$build/examples/subtree_live_update"
args=()
for version in 1 2 3; do for node in 1 2 3; do args+=("$demo/symod_tree_${node}_v${version}.so"); done; done
for fault in CONFLICT_DEP MISSING_DEP FAIL_IMPORT FAIL_RESTORE; do args+=("$demo/symod_tree_${fault}.so"); done
exec "$demo/symod_subtree_demo" "${args[@]}"
