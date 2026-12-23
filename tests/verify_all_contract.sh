#!/usr/bin/env bash
set -euo pipefail
trap 'echo "verify_all_contract failed at line $LINENO" >&2' ERR
trap 'status=$?; if (( status != 0 )); then
  echo "verify_all_contract exit $status; fixture: ${work:-unset}" >&2
  if [[ -f "${work:-}/failure-output" ]]; then cat "$work/failure-output" >&2; fi
  if [[ -f "${work:-}/success-output" ]]; then cat "$work/success-output" >&2; fi
  if [[ -d "${work:-}/logs" ]]; then
    find "$work/logs" -name summary.tsv -exec cat {} \; >&2
  fi
fi' EXIT
source_root="${1:?source root required}"
work="${2:?test directory required}"
rm -rf "$work"
mkdir -p "$work/project/scripts" "$work/bin"
cp "$source_root/scripts/verify.sh" "$source_root/scripts/verify-common.sh" "$work/project/scripts/"
cat > "$work/bin/cmake" <<'SCRIPT'
#!/usr/bin/env bash
printf 'cmake %s\n' "$*" >> "$CONTRACT_CALLS"
args=("$@")
for ((i=0; i<${#args[@]}; i++)); do
  if [[ "${args[i]}" == -B ]]; then
    mkdir -p "${args[i+1]}"; touch "${args[i+1]}/build-marker"
  fi
done
for arg in "$@"; do
  if [[ "${CONTRACT_FAIL:-}" == yes && "$arg" == -DSYMOD_ENABLE_TSAN=ON ]]; then exit 31; fi
done
SCRIPT
cat > "$work/bin/ctest" <<'SCRIPT'
#!/usr/bin/env bash
printf 'ctest %s\n' "$*" >> "$CONTRACT_CALLS"
for arg in "$@"; do
  if [[ "${CONTRACT_FAIL:-}" == yes && "${arg##*/}" == build-asan-ubsan ]]; then exit 32; fi
done
SCRIPT
cat > "$work/project/scripts/coverage.sh" <<'SCRIPT'
#!/usr/bin/env bash
echo 'coverage executed'
mkdir -p "$SYMOD_VERIFY_BUILD_ROOT/build-coverage" "$SYMOD_VERIFY_BUILD_ROOT/coverage-report"
if [[ "${SYMOD_VERIFY_WORKERS:-OFF}" == ON ]]; then
  mkdir -p "$SYMOD_VERIFY_BUILD_ROOT/build-coverage-workers"
fi
touch "$SYMOD_VERIFY_BUILD_ROOT/coverage-report/report-marker"
if [[ "${CONTRACT_FAIL:-}" == yes ]]; then exit 33; fi
SCRIPT
cat > "$work/project/scripts/verify-package.sh" <<'SCRIPT'
#!/usr/bin/env bash
echo 'package executed'
mkdir -p "$SYMOD_VERIFY_BUILD_ROOT/build-package"
if [[ "${CONTRACT_FAIL:-}" == yes ]]; then exit 34; fi
SCRIPT
chmod +x "$work/bin/"* "$work/project/scripts/"*
export PATH="$work/bin:$PATH" SYMOD_VERIFY_WORKERS=ON SYMOD_VERIFY_JOBS=2
export SYMOD_VERIFY_KEEP_BUILDS=OFF
export SYMOD_VERIFY_BUILD_ROOT="$work/build" SYMOD_VERIFY_LOG_ROOT="$work/logs"
export CONTRACT_CALLS="$work/calls"
: > "$CONTRACT_CALLS"
CONTRACT_FAIL=yes bash "$work/project/scripts/verify.sh" all > "$work/failure-output" 2>&1 && exit 1
summary="$(find "$work/logs" -name summary.tsv -print)"
[[ -f "$summary" ]]
for expected in $'verify\tPASS\t0' $'workers\tPASS\t0' $'coverage\tFAIL\t33' \
                $'tsan\tFAIL\t31' $'asan-ubsan\tFAIL\t32' $'stress\tPASS\t0' $'package\tFAIL\t34'; do
  grep -F "$expected"$'\t' "$summary" >/dev/null
done
[[ "$(wc -l < "$summary")" -eq 8 ]]
for gate in verify workers coverage tsan asan-ubsan stress package; do
  [[ -f "${summary%/*}/$gate.log" ]]
done
grep -F 'package executed' "${summary%/*}/package.log" >/dev/null
for dir in build-verify build-workers build-stress; do
  [[ ! -e "$SYMOD_VERIFY_BUILD_ROOT/$dir" ]]
done
for dir in build-tsan build-asan-ubsan build-coverage build-coverage-workers build-package; do
  [[ -d "$SYMOD_VERIFY_BUILD_ROOT/$dir" ]]
done
[[ -f "$SYMOD_VERIFY_BUILD_ROOT/coverage-report/report-marker" ]]
CONTRACT_FAIL=no SYMOD_VERIFY_WORKERS=OFF bash "$work/project/scripts/verify.sh" all > "$work/success-output" 2>&1
[[ "$(find "$work/logs" -name summary.tsv | wc -l)" -eq 2 ]]
grep -F 'SyMod verification PASSED.' "$work/success-output" >/dev/null
for dir in build-verify build-coverage build-tsan build-asan-ubsan build-stress build-package; do
  [[ ! -e "$SYMOD_VERIFY_BUILD_ROOT/$dir" ]]
done
[[ -d "$SYMOD_VERIFY_BUILD_ROOT/build-coverage-workers" ]]
CONTRACT_FAIL=no SYMOD_VERIFY_WORKERS=ON bash "$work/project/scripts/verify.sh" all > "$work/workers-output" 2>&1
[[ ! -e "$SYMOD_VERIFY_BUILD_ROOT/build-coverage-workers" ]]
CONTRACT_FAIL=no SYMOD_VERIFY_KEEP_BUILDS=ON SYMOD_VERIFY_WORKERS=OFF \
  bash "$work/project/scripts/verify.sh" all > "$work/keep-output" 2>&1
[[ -f "$SYMOD_VERIFY_BUILD_ROOT/build-verify/build-marker" ]]
[[ -f "$SYMOD_VERIFY_BUILD_ROOT/build-asan-ubsan/build-marker" ]]
CONTRACT_FAIL=no bash "$work/project/scripts/verify.sh" verify > "$work/individual-output" 2>&1
[[ -f "$SYMOD_VERIFY_BUILD_ROOT/build-verify/build-marker" ]]
