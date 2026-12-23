#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${SYMOD_DEMO_BUILD_DIR:-$root/build-live-demo}"
jobs="${SYMOD_VERIFY_JOBS:-$(nproc)}"
tick=1000
seed=()
while (( $# )); do
  case "$1" in
    --tick-ms) (( $# >= 2 )) || { echo "Missing tick duration" >&2; exit 2; }; tick="$2"; shift 2 ;;
    --seed) (( $# >= 2 )) || { echo "Missing seed" >&2; exit 2; }; seed=("$2"); shift 2 ;;
    *) echo "Usage: $0 [--tick-ms N] [--seed N]" >&2; exit 2 ;;
  esac
done
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug \
  -DSYMOD_BUILD_TESTS=OFF -DSYMOD_BUILD_EXAMPLES=ON -DSYMOD_ENABLE_WORKERS_ISOLATION=OFF
cmake --build "$build" --parallel "$jobs" --target symod_counter_live_update \
  symod_counter_v1 symod_counter_v2 symod_counter_v3 symod_counter_v4
demo="$build/examples/countdown_live_update"
exec "$demo/symod_counter_live_update" "$demo/symod_counter_v1.so" "$demo/symod_counter_v2.so" \
  "$demo/symod_counter_v3.so" "$demo/symod_counter_v4.so" "$tick" "${seed[@]}"
