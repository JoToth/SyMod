#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"
source "$root/scripts/verify-common.sh"
build_root="${SYMOD_VERIFY_BUILD_ROOT:-$root}"
mkdir -p "$build_root"
build_root="$(cd "$build_root" && pwd)"
report_dir="$build_root/coverage-report"
command -v gcov >/dev/null || { echo "gcov is required" >&2; exit 2; }

rm -rf "$report_dir"
mkdir -p "$report_dir"

run_coverage_configuration() {
  local mode="$1" workers="$2" build_dir="$3"
  local mode_report="$report_dir/$mode"
  rm -rf "$build_dir"
  mkdir -p "$mode_report/gcov"
  cmake -S . -B "$build_dir" \
    "-DSYMOD_ENABLE_WORKERS_ISOLATION=$workers" \
    -DCMAKE_BUILD_TYPE=Debug \
    -DSYMOD_BUILD_TESTS=ON \
    -DSYMOD_ENABLE_COVERAGE=ON
  cmake --build "$build_dir" --parallel "$verify_jobs"
  ctest --test-dir "$build_dir" --output-on-failure --no-tests=error

  local -a gcno_files
  mapfile -t gcno_files < <(find "$build_dir" -type f \
    \( -path '*/CMakeFiles/symod*.dir/src/*.gcno' -o \
       -path '*/CMakeFiles/symod_wire_contract.dir/*.gcno' \) -print | sort)
  (( ${#gcno_files[@]} > 0 )) || { echo "Coverage gate FAILED: no SyMod production gcno files found." >&2; exit 3; }
  local index=0 gcno gcda
  for gcno in "${gcno_files[@]}"; do
    ((index+=1))
    gcda="${gcno%.gcno}.gcda"
    [[ -f "$gcda" ]] || { echo "Coverage gate FAILED: missing execution data: $gcda" >&2; exit 3; }
    mkdir -p "$mode_report/gcov/$index"
    (cd "$mode_report/gcov/$index" && gcov -b -c -p "$gcno") >> "$mode_report/gcov-summary.txt"
  done
  bash "$root/scripts/coverage-summary.sh" "$root" "$mode_report" "$mode_report/gcov" --report-only
}

run_coverage_configuration core OFF "$build_root/build-coverage"
if [[ "$verify_workers" == ON ]]; then
  run_coverage_configuration workers ON "$build_root/build-coverage-workers"
fi

# Count a source line once if executed in any measured configuration.
# Per-configuration reports retain the gaps for each build.
bash "$root/scripts/coverage-summary.sh" "$root" "$report_dir" "$report_dir"
