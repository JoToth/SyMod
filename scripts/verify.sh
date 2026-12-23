#!/usr/bin/env bash
set -euo pipefail

mode="${1:-verify}"
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"
source "$root/scripts/verify-common.sh"
build_root="${SYMOD_VERIFY_BUILD_ROOT:-$root}"

configure_build() {
  local dir="$1"; shift
  cmake -S . -B "$dir" -DSYMOD_BUILD_TESTS=ON \
    "${workers_cmake_args[@]}" "$@"
  cmake --build "$dir" --parallel "$verify_jobs"
}

run_tests() {
  local dir="$build_root/build-verify"
  rm -rf "$dir"
  configure_build "$dir" -DCMAKE_BUILD_TYPE=Release -DSYMOD_ENABLE_COVERAGE=OFF
  ctest --test-dir "$dir" --output-on-failure --no-tests=error
}

run_workers() {
  # This gate always enables the adapter, independently of the default mode.
  export SYMOD_VERIFY_WORKERS=ON
  source "$root/scripts/verify-common.sh"
  local dir="$build_root/build-workers"
  rm -rf "$dir"
  configure_build "$dir" -DCMAKE_BUILD_TYPE=Release -DSYMOD_ENABLE_COVERAGE=OFF
  for test in 'Workers verifies signed sealed' 'sealed snapshots' 'signed manifest codec'; do
    ctest --test-dir "$dir" --output-on-failure --no-tests=error -R "$test"
  done
  echo "SyMod Workers integration gate PASSED (diagnostic isolation profile)."
}

run_tsan() {
  local dir="$build_root/build-tsan"
  rm -rf "$dir"
  configure_build "$dir" -DCMAKE_BUILD_TYPE=Debug -DSYMOD_ENABLE_COVERAGE=OFF \
    -DSYMOD_ENABLE_TSAN=ON
  TSAN_OPTIONS="${TSAN_OPTIONS:-halt_on_error=1:abort_on_error=1}" \
    ctest --test-dir "$dir" --output-on-failure --no-tests=error
}

run_stress() {
  local dir="$build_root/build-stress"
  rm -rf "$dir"
  configure_build "$dir" -DCMAKE_BUILD_TYPE=Release -DSYMOD_ENABLE_COVERAGE=OFF
  ctest --test-dir "$dir" --output-on-failure --no-tests=error \
    --repeat until-fail:20 \
    -R "plugin manager survives repeated call-handle and unload-load races"
  if [[ "$verify_workers" == ON ]]; then
    ctest --test-dir "$dir" --output-on-failure --no-tests=error \
      --repeat until-fail:20 -R 'Workers verifies signed sealed'
  fi
}

run_asan_ubsan() {
  local dir="$build_root/build-asan-ubsan"
  rm -rf "$dir"
  configure_build "$dir" -DCMAKE_BUILD_TYPE=Debug -DSYMOD_ENABLE_COVERAGE=OFF \
    -DSYMOD_ENABLE_TSAN=OFF -DSYMOD_ENABLE_ASAN=ON -DSYMOD_ENABLE_UBSAN=ON
  ASAN_OPTIONS="${ASAN_OPTIONS:-halt_on_error=1:abort_on_error=1}" \
  UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1:print_stacktrace=1}" \
    ctest --test-dir "$dir" --output-on-failure --no-tests=error
}

run_package() { ./scripts/verify-package.sh; }

cleanup_successful_gate() {
  local gate="$1"
  local -a dirs=()
  case "$gate" in
    verify) dirs=(build-verify) ;;
    workers) dirs=(build-workers) ;;
    coverage)
      dirs=(build-coverage)
      if [[ "$verify_workers" == ON ]]; then dirs+=(build-coverage-workers); fi
      ;;
    tsan) dirs=(build-tsan) ;;
    asan-ubsan) dirs=(build-asan-ubsan) ;;
    stress) dirs=(build-stress) ;;
    package) dirs=(build-package) ;;
  esac
  local dir
  for dir in "${dirs[@]}"; do
    if [[ -e "$build_root/$dir" || -L "$build_root/$dir" ]]; then
      echo "Removing successful $gate build: $build_root/$dir"
      rm -rf -- "$build_root/$dir" || return 1
    fi
  done
}

run_all() {
  mkdir -p "$build_root"
  build_root="$(cd "$build_root" && pwd)"
  local log_root="${SYMOD_VERIFY_LOG_ROOT:-$build_root/verification-logs}"
  mkdir -p "$log_root"
  log_root="$(cd "$log_root" && pwd)"
  local build_dir
  for build_dir in build-verify build-workers build-coverage build-coverage-workers \
      build-tsan build-asan-ubsan build-stress build-package coverage-report; do
    if [[ "$log_root/" == "$build_root/$build_dir/"* ]]; then
      echo "Log root must be outside disposable build directories: $log_root" >&2
      return 2
    fi
  done
  local run_dir
  run_dir="$(mktemp -d "$log_root/run-$(date -u +%Y%m%dT%H%M%SZ)-XXXXXX")"
  local summary="$run_dir/summary.tsv" failed=0 gate result status
  local -a gates=(verify) pipeline_status
  if [[ "$verify_workers" == ON ]]; then gates+=(workers); fi
  gates+=(coverage tsan asan-ubsan stress package)
  printf 'gate\tstatus\texit_code\tlog\n' > "$summary"
  echo "Verification logs: $run_dir"
  for gate in "${gates[@]}"; do
    echo
    echo "========== $gate =========="
    # Run each gate in its own shell so its errexit setting remains effective.
    if bash "$root/scripts/verify.sh" "$gate" 2>&1 | tee "$run_dir/$gate.log"; then
      pipeline_status=("${PIPESTATUS[@]}")
    else
      pipeline_status=("${PIPESTATUS[@]}")
    fi
    status=${pipeline_status[0]}
    if (( pipeline_status[1] != 0 )); then
      echo "Log write failed for $gate (tee exit ${pipeline_status[1]})." >&2
      if (( status == 0 )); then status=${pipeline_status[1]}; fi
    fi
    if (( status == 0 )) && [[ "$verify_keep_builds" == OFF ]]; then
      if ! cleanup_successful_gate "$gate"; then
        echo "Build cleanup failed for $gate." >&2
        status=1
      fi
    fi
    if (( status == 0 )); then result=PASS; else result=FAIL; failed=1; fi
    printf '%s\t%s\t%s\t%s\n' "$gate" "$result" "$status" "$run_dir/$gate.log" >> "$summary"
    echo "========== $gate: $result (exit $status) =========="
  done
  echo
  echo "========== Verification summary =========="
  cat "$summary"
  echo "Summary: $summary"
  if (( failed )); then
    echo "SyMod verification FAILED. See the failed gate logs." >&2
    return 1
  fi
  echo "SyMod verification PASSED."
}

clean_builds() {
  rm -rf "$build_root"/{build-verify,build-workers,build-coverage,build-coverage-workers,build-tsan,build-asan-ubsan,build-stress,build-package,coverage-report}
}

case "$mode" in
  verify|test) run_tests ;;
  workers) run_workers ;;
  coverage) ./scripts/coverage.sh ;;
  tsan) run_tsan ;;
  asan-ubsan) run_asan_ubsan ;;
  stress) run_stress ;;
  package) run_package ;;
  all) run_all ;;
  clean) clean_builds ;;
  *) echo "usage: $0 [verify|test|workers|coverage|tsan|asan-ubsan|stress|package|all|clean]" >&2; exit 2 ;;
esac
