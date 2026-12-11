#!/bin/bash
# checks/checker-selftest.sh - who checks the checker (D-12, resolves edge E-03).
# For every failure class the canonical command promises to catch, build a synthetic
# inventory and checks dir under a mktemp root, drive the REAL scripts/check.sh entry point
# through --inventory/--checks-dir/--out (never the real inventory), and assert both the
# runner exit code and the reason token in its stdout. Synthetic rows use absolute script
# paths so they run from any cwd; the runner resolves E_MISSING against --checks-dir.
# `--control` runs the all-pass case with a deliberately wrong expected exit (1 for 0): the
# selftest must then exit 1 with `FAIL-REASON: selftest.case-mismatch`.
# Named residual (deferred per D-12): mutating a copy of the runner to prove this fails.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
RUNNER="$ROOT/scripts/check.sh"
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner
T=$(mktemp -d "${TMPDIR:-/tmp}/sf-selftest.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
trap 'exit 143' TERM
trap 'exit 130' INT
trap 'exit 129' HUP
BAD=0
D="" OUT_LAST="" RC_LAST=0

begin_case() {  # NAME -> fresh synthetic inventory + checks dir in $D
  D="$T/$1"
  mkdir -p "$D/checks"
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' id lane rung cmd timeout_s control_cmd control_reason why > "$D/inv.tsv"
}
add_row() {  # ID TMO CMD CONTROL_CMD CONTROL_REASON [LANE]
  printf '%s\t%s\tL0\t%s\t%s\t%s\t%s\tselftest\n' "$1" "${6:-required}" "$3" "$2" "$4" "$5" >> "$D/inv.tsv"
}
script() { printf '#!/bin/bash\n%s\n' "$2" > "$D/checks/$1.sh"; }  # NAME BODY
cc() { echo "/bin/bash $D/checks/$1.sh"; }                          # command for a synthetic script
NOCTL="no-control: synthetic row"   # only for rows in a lane that gates nothing (WR-04)
SYNCTL="/bin/bash $T/syn-ctl.sh"      # the real control every synthetic required row uses
printf '#!/bin/bash\necho "FAIL-REASON: syn.broken some detail"\nexit 1\n' > "$T/syn-ctl.sh"

run_runner() { OUT_LAST=$("$RUNNER" --workers 1 --inventory "$D/inv.tsv" --checks-dir "$D/checks" --out "$D/out" --lane required 2>&1); RC_LAST=$?; }
verdict() {  # NAME WANT_RC PATTERN [RC OUT]
  local rc=${4:-$RC_LAST} out=${5:-$OUT_LAST}
  if [ "$rc" = "$2" ] && printf '%s\n' "$out" | grep -Eq "$3"; then
    echo "CASE $1 ok"
  else
    echo "CASE $1 FAIL expected=$2 /$3/ got=$rc"
    printf '%s\n' "$out" | sed 's/^/    /'
    BAD=$((BAD + 1))
  fi
}
run_case() { run_runner; verdict "$1" "$2" "$3"; }  # NAME WANT_RC PATTERN
row_tok() { echo "^FAIL [^ ]+ [0-9]+s $1\$"; }       # reason token on a FAIL line
rec_tok() { echo "^RECONCILE $1 $2\$"; }             # reason token on a RECONCILE line

case_all_pass() {  # WANT: the exit code the case expects (0; 1 in --control mode)
  begin_case all-pass
  script ok 'echo ok'
  script ctl 'echo "FAIL-REASON: syn.broken some detail"; exit 1'
  add_row a 30 "$(cc ok)" "$(cc ctl)" syn.broken
  script ok2 'exit 0'
  add_row b 30 "$(cc ok2)" "$SYNCTL" syn.broken
  run_case all-pass "$1" '^CHECK RESULT: PASS \(2/2 required, 2 controls, lane=required\) run='
}

if [ "${1:-}" = "--control" ]; then
  case_all_pass 1   # deliberately wrong expectation: the case must NOT match
  [ "$BAD" -gt 0 ] || exit 0
  echo "FAIL-REASON: selftest.case-mismatch"
  exit 1
fi

case_all_pass 0
# The runner, not the checks, wrote the records and the sentinel last.
RES=$(cat "$D"/out/*/results.tsv 2>/dev/null)
verdict records 0 'RUN-COMPLETE required=2 passed=2$' 0 "$(printf '%s\n' "$RES" | tail -n 1)"
TAB=$(printf '\t')
verdict records-control-cols 0 "${TAB}a${TAB}PASS${TAB}0${TAB}-${TAB}[0-9]+${TAB}[0-9]+${TAB}PASS" 0 "$RES"

begin_case missing-script
add_row gone 30 "$(cc gone)" "$SYNCTL" syn.broken
run_case missing-script 3 "$(rec_tok E_MISSING gone)"

begin_case orphan
script ok 'exit 0'
script stray 'exit 0'
add_row a 30 "$(cc ok)" "$SYNCTL" syn.broken
run_case orphan 3 "$(rec_tok E_ORPHAN stray.sh)"

begin_case skip-77
script s 'exit 77'
add_row s 30 "$(cc s)" "$SYNCTL" syn.broken
run_case skip-77 1 "$(row_tok E_SKIPPED)"

begin_case skip-line
script s 'echo SKIPPED; exit 0'
add_row s 30 "$(cc s)" "$SYNCTL" syn.broken
run_case skip-line 1 "$(row_tok E_SKIPPED)"

begin_case sigterm
script slow ": > \"$D/started\"; sleep 10"
add_row slow 60 "$(cc slow)" "$SYNCTL" syn.broken
"$RUNNER" --workers 1 --inventory "$D/inv.tsv" --checks-dir "$D/checks" --out "$D/out" --lane required > "$D/stdout" 2>&1 &
PID=$!
i=0; while [ ! -f "$D/started" ] && [ "$i" -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
kill -TERM "$PID" 2>/dev/null
i=0; while kill -0 "$PID" 2>/dev/null && [ "$i" -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
LATE=0
if kill -0 "$PID" 2>/dev/null; then LATE=1; kill -KILL "$PID" 2>/dev/null; fi
{ wait "$PID"; } 2>/dev/null
SRC=$?
[ "$LATE" = 0 ] || SRC=late   # the runner did not stop within 3 s of the signal
verdict sigterm 143 '^INCOMPLETE run=' "$SRC" "$(cat "$D/stdout")"

begin_case timeout
script slow 'sleep 5'
add_row slow 1 "$(cc slow)" "$SYNCTL" syn.broken
run_case timeout 1 "$(row_tok E_TIMEOUT)"

# WR-06: a timed-out row takes its descendants with it, even one that ignores TERM (the row leads
# its own process group and the group gets KILL). The descendant writes its pid before the row hangs.
begin_case timeout-descendant
script spawn "( trap '' TERM; exec sleep 30 ) & echo \$! > \"$D/pid\"; sleep 60"
add_row slow 1 "$(cc spawn)" "$SYNCTL" syn.broken
run_case timeout-descendant 1 "$(row_tok E_TIMEOUT)"
DPID=$(cat "$D/pid" 2>/dev/null); ALIVE=gone
i=0; while [ -n "$DPID" ] && kill -0 "$DPID" 2>/dev/null && [ "$i" -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
if [ -z "$DPID" ]; then ALIVE=no-pid; elif kill -0 "$DPID" 2>/dev/null; then ALIVE=alive; kill -KILL "$DPID" 2>/dev/null; fi
verdict timeout-descendant-gone 0 '^gone$' 0 "$ALIVE"

begin_case duplicate-id
script ok 'exit 0'
add_row same 30 "$(cc ok)" "$SYNCTL" syn.broken
add_row same 30 "$(cc ok)" "$SYNCTL" syn.broken
run_case duplicate-id 3 "$(rec_tok E_DUPLICATE same)"

begin_case stale-record
script st "printf 'OLD-RUN\\tstale\\tPASS\\t0\\t-\\t0\\t0\\tNONE\\n' >> \"\$CHECK_RESULTS\""
add_row stale 30 "$(cc st)" "$SYNCTL" syn.broken
run_case stale-record 3 "$(rec_tok E_STALE stale)"

begin_case extra-record
script ex "printf '%s\\tghost\\tPASS\\t0\\t-\\t0\\t0\\tNONE\\n' \"\$CHECK_RUN_ID\" >> \"\$CHECK_RESULTS\""
add_row real 30 "$(cc ex)" "$SYNCTL" syn.broken
run_case extra-record 3 "$(rec_tok E_UNLISTED ghost)"

begin_case control-exit0
script ok 'exit 0'
script ctl 'echo "FAIL-REASON: syn.broken"; exit 0'
add_row c 30 "$(cc ok)" "$(cc ctl)" syn.broken
run_case control-exit0 1 "$(row_tok E_CONTROL_PASSED)"

begin_case control-exit2
script ok 'exit 0'
script ctl 'echo "FAIL-REASON: syn.broken"; exit 2'
add_row c 30 "$(cc ok)" "$(cc ctl)" syn.broken
run_case control-exit2 1 "$(row_tok E_CONTROL_WRONG_EXIT)"

begin_case control-wrong-reason
script ok 'exit 0'
script ctl 'echo "FAIL-REASON: syn.other"; exit 1'
add_row c 30 "$(cc ok)" "$(cc ctl)" syn.broken
run_case control-wrong-reason 1 "$(row_tok E_CONTROL_WRONG_REASON)"

begin_case env-failure
script e 'echo "ENV: install the thing first" >&2; exit 2'
add_row e 30 "$(cc e)" "$SYNCTL" syn.broken
run_case env-failure 2 "$(row_tok E_ENV)"

# `no-control:` with a blank reason is an inventory-lint error (Task 3); the runner still
# reports the row, as a failure, rather than passing a row that ran without a control.
begin_case no-control-blank
script ok 'exit 0'
add_row n 30 "$(cc ok)" "no-control:" -
run_case no-control-blank 1 "$(row_tok E_CONTROL_MISSING)"

# WR-04: a required row may not trade its negative control for a stated reason; a lane that
# gates nothing may, and then the row passes with the control column NONE.
begin_case no-control-required
script ok 'exit 0'
add_row n 30 "$(cc ok)" "$NOCTL" -
run_case no-control-required 1 "$(row_tok E_CONTROL_MISSING)"

begin_case no-control-scheduled
script ok 'exit 0'
add_row n 30 "$(cc ok)" "$NOCTL" - scheduled
OUT_LAST=$("$RUNNER" --workers 1 --inventory "$D/inv.tsv" --checks-dir "$D/checks" --out "$D/out" --lane scheduled 2>&1); RC_LAST=$?
verdict no-control-scheduled 0 '^CHECK RESULT: PASS \(1/1 required, 0 controls, lane=scheduled\)'

begin_case crash
script c 'exit 5'
add_row c 30 "$(cc c)" "$SYNCTL" syn.broken
run_case crash 1 "$(row_tok E_CRASH)"

begin_case fail-token
script f 'echo "FAIL-REASON: syn.bad detail"; exit 1'
add_row f 30 "$(cc f)" "$SYNCTL" syn.broken
run_case fail-token 1 "$(row_tok syn.bad)"

begin_case lane-not-run
script ok 'exit 0'
add_row a 30 "$(cc ok)" "$SYNCTL" syn.broken
add_row later 30 - "$NOCTL" - planned
run_case lane-not-run 0 '^NOT RUN BY THIS COMMAND \(lane=planned\): later \[selftest\]$'

begin_case empty-lane
add_row later 30 - "$NOCTL" - planned
run_case empty-lane 3 "$(rec_tok E_MISSING lane=required)"

# CR-01: --out wipes only a directory this command created (sentinel), an empty one, or standalone residue (only work/).
begin_case out-foreign-dir
script ok 'exit 0'
add_row a 30 "$(cc ok)" "$SYNCTL" syn.broken
mkdir -p "$D/out/sub"; echo precious > "$D/out/precious.txt"; echo nested > "$D/out/sub/n.txt"
run_case out-foreign-dir 2 '^ENV: refusing to wipe .*not empty and not created by scripts/check\.sh'
KEPT=missing
[ "$(cat "$D/out/precious.txt" 2>/dev/null)" = precious ] && [ -f "$D/out/sub/n.txt" ] && KEPT=intact
verdict out-foreign-dir-kept 0 '^intact$' 0 "$KEPT"
printf '%s\n' "$OUT_LAST" | grep -q '^check run=' && KEPT=ran   # the refusal must come before any row runs
verdict out-foreign-dir-no-run 0 '^intact$' 0 "$KEPT"

begin_case out-empty-dir
script ok 'exit 0'
add_row a 30 "$(cc ok)" "$SYNCTL" syn.broken
mkdir -p "$D/out"
run_case out-empty-dir 0 '^CHECK RESULT: PASS \(1/1 required'

begin_case out-standalone-residue
script ok 'exit 0'
add_row a 30 "$(cc ok)" "$SYNCTL" syn.broken
mkdir -p "$D/out/work"   # what a standalone check script leaves behind (no sentinel)
run_case out-standalone-residue 0 '^CHECK RESULT: PASS \(1/1 required'

begin_case out-rerun
script ok 'exit 0'
add_row a 30 "$(cc ok)" "$SYNCTL" syn.broken
run_case out-rerun-first 0 '^CHECK RESULT: PASS \(1/1 required'
echo stale > "$D/out/stale.txt"
run_case out-rerun-second 0 '^CHECK RESULT: PASS \(1/1 required'
verdict out-rerun-wiped 0 '^0$' 0 "$(ls "$D/out/stale.txt" 2>/dev/null | wc -l | tr -d ' ')"
verdict out-rerun-sentinel 0 '^\.superfriendo-check-out$' 0 "$(ls -A "$D/out" | grep '^\.')"

if ! /bin/bash "$ROOT/tests/checks/tree-hash.sh"; then
  echo "CASE tree-hash-contract FAIL"
  BAD=$((BAD + 1))
fi
if ! /bin/bash "$ROOT/tests/checks/identity-runs.sh"; then
  echo "CASE identity-pair-contract FAIL"
  BAD=$((BAD + 1))
fi
if ! /bin/bash "$ROOT/tests/checks/relocate-build-reuse.sh"; then
  echo "CASE relocate-reuse-contract FAIL"
  BAD=$((BAD + 1))
fi
[ "$BAD" = 0 ] && { echo "checker-selftest: all cases ok"; exit 0; }
echo "FAIL-REASON: selftest.case-mismatch"
exit 1
