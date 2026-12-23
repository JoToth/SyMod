#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${SYMOD_DEMO_BUILD_DIR:-$root/build-live-demo}"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug -DSYMOD_BUILD_TESTS=OFF \
  -DSYMOD_BUILD_EXAMPLES=ON -DSYMOD_ENABLE_WORKERS_ISOLATION=OFF
cmake --build "$build" --parallel "${SYMOD_VERIFY_JOBS:-4}" --target symod_mass_live_update
manifest="$build/examples/mass_live_update/plugins-Debug.tsv"
"$build/examples/mass_live_update/symod_mass_live_update" "$manifest"
python3 "$root/examples/mass_live_update/verify_evidence.py" "$manifest.evidence.tsv" "$manifest.starts.tsv"
