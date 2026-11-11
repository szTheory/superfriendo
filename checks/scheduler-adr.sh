#!/bin/bash
# checks/scheduler-adr.sh - structural and sync-case lint for ADR 0002 and ADR 0003 (plan 02-05).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: scheduler-adr.sh [--control]" >&2; exit 2 ;;
esac

ADR2=docs/adr/0002-bus-contract.md
ADR3=docs/adr/0003-scheduler-and-stall-seam.md
EXPECTED=checks/core-tests.expected
# Cases on mixed P2/P3 sync rows that are owned by the S0 integration suite rather than the P2 list.
LATER_CASES='guest-event-order'

find_fail() {
  echo "FAIL-REASON: $1 $2"
  return 1
}

check_headings() {
  local file=$1 prefix=$2 list=$3 token=$4 label=$5
  local heading count line last=0
  local -a headings
  IFS='|' read -r -a headings <<< "$list"
  [ -f "$file" ] || { find_fail "$token" "$label is missing: $file"; return 1; }
  for heading in "${headings[@]}"; do
    count=$(grep -Fxc "$prefix $heading" "$file" 2>/dev/null || true)
    [ "$count" = 1 ] || { find_fail "$token" "$file must contain '$prefix $heading' exactly once"; return 1; }
    line=$(grep -Fnx "$prefix $heading" "$file" | cut -d: -f1)
    [ "$line" -gt "$last" ] || { find_fail "$token" "$file headings are out of order at '$prefix $heading'"; return 1; }
    last=$line
  done
}

check_status() {
  local file=$1 line
  line=$(awk '/^## Status$/ { found=1; next } found && /^## / { exit } found && NF { print; exit }' "$file")
  case "$line" in *Accepted*) ;; *) find_fail adr.status "$file Status must say Accepted"; return 1 ;; esac
  printf '%s\n' "$line" | grep -Eq '2026-[0-9]{2}-[0-9]{2}' || { find_fail adr.status "$file Status must include a 2026 date"; return 1; }
  case "$line" in *"Autonomous default"*) ;; *) find_fail adr.status "$file Status must say Autonomous default"; return 1 ;; esac
}

check_sync_table() {
  local file=$1 section id n bad
  section=$(awk '/^### Sync points$/ { active=1; next } active && /^### / { exit } active { print }' "$file")
  printf '%s\n' "$section" | grep -Fqx '| Id | Trigger | Needs | Phase | Phase 2 cases |' || {
    find_fail adr.sync-table "$file sync table header is missing"; return 1;
  }
  for n in $(seq 1 18); do
    id=$(printf 'S%02d' "$n")
    count=$(printf '%s\n' "$section" | awk -F'|' -v id="$id" 'function trim(s) { gsub(/^[ \t]+|[ \t]+$/, "", s); return s } /^\|/ && trim($2) == id { n++ } END { print n+0 }')
    [ "$count" = 1 ] || { find_fail adr.sync-table "$file must contain $id exactly once (found $count)"; return 1; }
  done
  bad=$(awk -F'|' -v expected="$EXPECTED" -v later="$LATER_CASES" '
    function trim(s) { gsub(/^[ \t]+|[ \t]+$/, "", s); return s }
    BEGIN {
      while ((getline line < expected) > 0) {
        if (line !~ /^#/ && line !~ /^[ \t]*$/) known[trim(line)] = 1
      }
      close(expected)
      count = split(later, names, ",")
      for (i=1; i<=count; i++) later_case[trim(names[i])] = 1
    }
    /^### Sync points$/ { active=1; next }
    active && /^### / { exit }
    active && /^\| S[0-9][0-9] \|/ {
      id=trim($2); phase=trim($5); cases=trim($6)
      if (phase ~ /P2/) {
        if (cases == "" || cases == "-") { print id " has no Phase 2 case"; exit }
        count=split(cases, names, ",")
        for (i=1; i<=count; i++) {
          name=trim(names[i])
          gsub(/`/, "", name)
          if (name == "" || (!(name in known) && !(name in later_case))) { print id " names unknown case " name; exit }
        }
      }
    }
  ' "$file")
  [ -z "$bad" ] || { find_fail adr.case-unknown "$bad"; return 1; }
}

validate() {
  local file2=$1 file3=$2 time_section
  check_headings "$file2" '##' 'Status|Criterion|Evidence summary|Decision|Rules|Deviations|Consequences' adr.section-missing 'ADR headings' || return 1
  check_headings "$file3" '##' 'Status|Criterion|Evidence summary|Decision|Rules|Deviations|Consequences' adr.section-missing 'ADR headings' || return 1
  check_status "$file2" || return 1
  check_status "$file3" || return 1
  check_headings "$file3" '###' 'Quantum and invariants|Component rule|Sync points|Per-access cost|Time and guard|Sync policies and test-only stepping|Hold and fixpoint|Interrupt sampling|Serialization|Provisional facade advance contract|Rejected alternatives and revisit triggers' adr.section-missing 'scheduler rules' || return 1
  time_section=$(awk '/^### Time and guard$/ { active=1; next } active && /^### / { exit } active { print }' "$file3")
  printf '%s\n' "$time_section" | grep -Fq 'EFFECT_OFFSET' || { find_fail adr.effect-offset "$file3 Time and guard must name EFFECT_OFFSET"; return 1; }
  check_sync_table "$file3" || return 1
}

validate "$ADR2" "$ADR3" || exit 1
[ "$CONTROL" = 1 ] || { echo 'scheduler-adr: both ADRs, ordered sections and all Phase 2 sync-point cases are valid'; exit 0; }

T=$(mktemp -d "${TMPDIR:-/tmp}/scheduler-adr.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
cp "$ADR2" "$T/adr2.md" && cp "$ADR3" "$T/adr3.md" || exit 2
sed '/^## Deviations$/d' "$T/adr2.md" > "$T/adr2-missing.md" || exit 2
sed '/^### Sync points$/d' "$T/adr3.md" > "$T/adr3-no-sync.md" || exit 2
sed '/^| S13 |/s/sched\.poll-sample/sched.not-a-case/' "$T/adr3.md" > "$T/adr3-unknown.md" || exit 2
sed 's/EFFECT_OFFSET/OFFSET_NAME/g' "$T/adr3.md" > "$T/adr3-no-offset.md" || exit 2

CONTROL_FAILURES=0
control_check() {
  local name=$1 file2=$2 file3=$3 expected_token=$4 out="$T/$1.out" token
  if validate "$file2" "$file3" > "$out" 2>&1; then
    echo "CONTROL $name undetected"
    CONTROL_FAILURES=$((CONTROL_FAILURES + 1))
  else
    token=$(sed -n 's/^FAIL-REASON: \([^ ]*\).*/\1/p' "$out" | head -n 1)
    if [ "$token" = "$expected_token" ]; then
      echo "CONTROL $name detected"
    else
      echo "CONTROL $name undetected"
      CONTROL_FAILURES=$((CONTROL_FAILURES + 1))
    fi
  fi
}
control_check missing-deviations "$T/adr2-missing.md" "$ADR3" adr.section-missing
control_check missing-sync-points "$ADR2" "$T/adr3-no-sync.md" adr.section-missing
control_check unknown-case "$ADR2" "$T/adr3-unknown.md" adr.case-unknown
control_check missing-effect-offset "$ADR2" "$T/adr3-no-offset.md" adr.effect-offset
[ "$CONTROL_FAILURES" = 0 ] || { echo 'FAIL-REASON: adr.plant-undetected one or more ADR plants escaped'; exit 1; }
echo 'FAIL-REASON: adr.section-missing control detected all planted ADR defects'
exit 1
