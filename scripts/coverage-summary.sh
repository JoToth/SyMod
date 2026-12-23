#!/usr/bin/env bash
set -euo pipefail
root="${1:?source root required}"
report_dir="${2:?report directory required}"
gcov_root="${3:-$report_dir/gcov}"
report_only="${4:-}"
mapfile -t reports < <(find "$gcov_root" -type f -name '*.gcov' -print | sort)
(( ${#reports[@]} > 0 )) || { echo "Coverage gate FAILED: gcov produced no reports." >&2; exit 3; }

# Count each production source line once across all compiled copies.
declare -A line_state line_source line_number line_code
for report in "${reports[@]}"; do
  source_path="$(awk 'index($0, ":Source:") {print substr($0, index($0, ":Source:") + 8); exit}' "$report")"
  if [[ "$source_path" == src/* ]]; then source_path="$root/$source_path"; fi
  [[ "$source_path" == "$root/src/"* ]] || continue
  while IFS=$'\t' read -r state line code; do
    line="${line//[[:space:]]/}"
    key="$source_path:$line"
    line_source["$key"]="$source_path"
    line_number["$key"]="$line"
    line_code["$key"]="$code"
    if [[ "$state" == covered || "${line_state[$key]:-}" == covered ]]; then
      line_state["$key"]=covered
    else
      line_state["$key"]=uncovered
    fi
  done < <(awk -F: '
    $1 ~ /^[[:space:]]*[0-9]+\*?[[:space:]]*$/ ||
    $1 ~ /^[[:space:]]*(#####|=====)[[:space:]]*$/ {
      code=$0; sub(/^[^:]*:[^:]*:/, "", code); sub(/^[[:space:]]*/, "", code);
      gsub(/\t/, " ", code);
      state=($1 ~ /^[[:space:]]*[0-9]+\*?[[:space:]]*$/ ? "covered" : "uncovered");
      print state "\t" $2 "\t" code
    }' "$report")
done
executable=${#line_state[@]}
(( executable > 0 )) || { echo "Coverage gate FAILED: no executable production lines found." >&2; exit 3; }
mkdir -p "$report_dir"
: > "$report_dir/uncovered-lines.tsv"
covered=0
for key in "${!line_state[@]}"; do
  if [[ "${line_state[$key]}" == covered ]]; then
    ((covered+=1))
  else
    printf '%s\t%s\t%s\n' "${line_source[$key]}" "${line_number[$key]}" "${line_code[$key]}" >> "$report_dir/uncovered-lines.tsv"
  fi
done
sort -o "$report_dir/uncovered-lines.tsv" "$report_dir/uncovered-lines.tsv"
uncovered=$((executable-covered))
percent=$(awk -v c="$covered" -v e="$executable" 'BEGIN { printf "%.2f", 100*c/e }')
{
  echo '# SyMod production source coverage'
  echo
  echo '| Metric | Result |'
  echo '|---|---:|'
  echo "| Executable lines | $executable |"
  echo "| Covered lines | $covered |"
  echo "| Uncovered lines | $uncovered |"
  echo "| Line coverage | ${percent}% |"
  echo
  echo 'The gate requires **100% executable-line coverage** for production sources under src/.'
  echo 'A source line is covered when any compiled copy executes it.'
  echo 'Raw gcov branch data is retained in gcov-summary.txt; branch coverage is not a hard gate.'
  echo
  echo '## Uncovered executable lines'
  if [[ -s "$report_dir/uncovered-lines.tsv" ]]; then
    echo '| Source | Line | Code |'; echo '|---|---:|---|'
    while IFS=$'\t' read -r source line code; do
      code=${code//|/\\|}; echo "| $source | $line | $code |"
    done < "$report_dir/uncovered-lines.tsv"
  else
    echo 'None.'
  fi
} > "$report_dir/COVERAGE.md"
if [[ "$report_only" == "--report-only" ]]; then
  echo "Coverage report: ${percent}% ($uncovered uncovered lines): $report_dir/COVERAGE.md"
  exit 0
fi
if (( uncovered != 0 )); then
  echo "Coverage gate FAILED: ${percent}% ($uncovered executable production lines uncovered)." >&2
  cat "$report_dir/uncovered-lines.tsv" >&2
  exit 1
fi
echo "Coverage gate PASSED: 100.00% of executable production lines."
echo "Report: $report_dir/COVERAGE.md"
