#!/bin/bash
# scripts/tests/serial-golden.sh - proves `scripts/check.sh --workers 1` equals the pre-scheduler serial runner.
# NOT an inventory row: run it on demand before changing scripts/check.sh, scripts/lib/run-row.sh,
# scripts/lib/dag.awk or checks/dag.tsv (docs/checks.md "Scheduler controls").
#   serial-golden.sh capture [DIR]   run the scenarios against the UNCHANGED runner into DIR/before
#   serial-golden.sh compare [DIR]   run them with `--workers 1` into DIR/after and diff -r against DIR/before
# DIR defaults to build/evidence/261201-lqr/golden (git-ignored). Scenarios live at fixed paths under DIR/scn so
# absolute paths printed by rows are identical in both runs. Only run ids, the tree id, the worktree token and
# durations are normalised. Scratch inventories only; never the real inventory. NON-QUALIFYING.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
RUNNER="$ROOT/scripts/check.sh"
MODE=${1:-}
DIRARG=${2:-build/evidence/261201-lqr/golden}
case "$DIRARG" in /*) DIR=$DIRARG ;; *) DIR="$ROOT/$DIRARG" ;; esac
EXTRA=""
case "$MODE" in
  capture)
    git diff --quiet HEAD -- scripts/check.sh scripts/lib/run-row.sh ||
      { echo "REFUSED: scripts/check.sh or scripts/lib/run-row.sh differs from HEAD; capture needs the unchanged runner" >&2; exit 2; }
    [ ! -e "$DIR/before" ] || { echo "REFUSED: $DIR/before exists; remove it deliberately to recapture" >&2; exit 2; }
    DEST=$DIR/before ;;
  compare)
    [ -d "$DIR/before" ] || { echo "ENV: no $DIR/before; run capture first" >&2; exit 2; }
    EXTRA="--workers 1"
    DEST=$DIR/after ;;
  *) echo "usage: serial-golden.sh capture|compare [DIR]" >&2; exit 2 ;;
esac
SCN="$DIR/scn"
rm -rf "$DEST"; mkdir -p "$DEST" "$SCN" || exit 2
TAB=$(printf '\t')
SYNCTL="/bin/bash $SCN/syn-ctl.sh"
printf '#!/bin/bash\necho "FAIL-REASON: syn.broken some detail"\nexit 1\n' > "$SCN/syn-ctl.sh"
NOCTL="no-control: synthetic row"

D=""
begin() {  # NAME
  D="$SCN/$1"; rm -rf "$D"; mkdir -p "$D/checks"
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' id lane rung cmd timeout_s control_cmd control_reason why > "$D/inv.tsv"
}
add_row() {  # ID TMO CMD CONTROL CREASON [LANE]
  printf '%s\t%s\tL0\t%s\t%s\t%s\t%s\tgolden\n' "$1" "${6:-required}" "$3" "$2" "$4" "$5" >> "$D/inv.tsv"
}
script() { printf '#!/bin/bash\n%s\n' "$2" > "$D/checks/$1.sh"; }
cc() { echo "/bin/bash $D/checks/$1.sh"; }

norm_console() {
  sed -E \
    -e 's/[0-9]{8}T[0-9]{6}Z-[0-9]+/RUNID/g' \
    -e 's/tree=[0-9a-f]{16}/tree=TREE/' \
    -e 's/worktree=(clean|dirty)/worktree=WT/' \
    -e 's/^(PASS|FAIL) ([^ ]+) [0-9]+s/\1 \2 Ns/' \
    -e 's/^SLOWEST: .*/SLOWEST:/'
}
snapshot() {  # NAME EXITCODE : capture D/out/<run>/ into DEST/NAME
  local n=$1 rc=$2 run
  mkdir -p "$DEST/$n"
  norm_console < "$D/console.txt" > "$DEST/$n/console.txt"
  echo "$rc" > "$DEST/$n/exit.txt"
  run=$(ls -d "$D"/out/[0-9]*T*Z-* 2>/dev/null | head -n 1)
  if [ -n "$run" ] && [ -f "$run/results.tsv" ]; then
    sed -E 's/[0-9]{8}T[0-9]{6}Z-[0-9]+/RUNID/' "$run/results.tsv" |
      awk -F'\t' 'BEGIN { OFS = "\t" } /^RUN-COMPLETE/ { print; next } NF >= 7 { $6 = "N"; $7 = "N" } { print }' > "$DEST/$n/results.tsv"
    mkdir -p "$DEST/$n/logs"
    local f
    for f in "$run"/logs/*; do
      [ -f "$f" ] || continue
      sed -E 's/[0-9]{8}T[0-9]{6}Z-[0-9]+/RUNID/g' "$f" > "$DEST/$n/logs/${f##*/}"
    done
    [ -f "$run/timing.txt" ] && cut -f1 "$run/timing.txt" > "$DEST/$n/timing-ids.txt"
  else
    echo "no results.tsv" > "$DEST/$n/results.tsv"
  fi
}
run_plain() {  # NAME [LANE] : run the runner to completion
  local n=$1 lane=${2:-required} rc
  # shellcheck disable=SC2086
  "$RUNNER" $EXTRA --inventory "$D/inv.tsv" --checks-dir "$D/checks" --out "$D/out" --lane "$lane" > "$D/console.txt" 2>&1
  rc=$?
  snapshot "$n" "$rc"
}
run_signal() {  # NAME SIGNAL : start the runner in its own job, wait for the row's marker, signal, wait up to 3 s
  local n=$1 sig=$2 pid i late=0 rc
  # shellcheck disable=SC2086
  { set -m; "$RUNNER" $EXTRA --inventory "$D/inv.tsv" --checks-dir "$D/checks" --out "$D/out" --lane required > "$D/console.txt" 2>&1 &
    pid=$!; set +m; } 2>/dev/null
  i=0; while [ ! -f "$D/started" ] && [ "$i" -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
  kill -"$sig" "$pid" 2>/dev/null
  i=0; while kill -0 "$pid" 2>/dev/null && [ "$i" -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
  if kill -0 "$pid" 2>/dev/null; then late=1; kill -KILL "$pid" 2>/dev/null; fi
  { wait "$pid"; } 2>/dev/null
  rc=$?
  [ "$late" = 0 ] || rc=late
  snapshot "$n" "$rc"
}

# (a) mixed required lane covering every row outcome class
begin mixed
script ok 'echo ok'
script tailfail 'for i in 1 2 3 4 5 6 7 8; do echo "line $i"; done; echo "FAIL-REASON: syn.bad detail"; exit 1'
script envfail 'echo "ENV: install the thing first" >&2; exit 2'
script skip77 'exit 77'
script skipline 'echo SKIPPED; exit 0'
script crash 'exit 5'
script spawn "( trap '' TERM; exec sleep 30 ) & echo spawned; sleep 60"
script ctl0 'echo "FAIL-REASON: syn.broken"; exit 0'
script ctl2 'echo "FAIL-REASON: syn.broken"; exit 2'
script ctlw 'echo "FAIL-REASON: syn.other"; exit 1'
script stray 'exit 0'
script last 'echo last'
add_row pass-ctl 30 "$(cc ok)" "$SYNCTL" syn.broken
add_row fail-tail 30 "$(cc tailfail)" "$SYNCTL" syn.broken
add_row env-fail 30 "$(cc envfail)" "$SYNCTL" syn.broken
add_row skip-77 30 "$(cc skip77)" "$SYNCTL" syn.broken
add_row skip-line 30 "$(cc skipline)" "$SYNCTL" syn.broken
add_row crash-5 30 "$(cc crash)" "$SYNCTL" syn.broken
add_row timeout-desc 1 "$(cc spawn)" "$SYNCTL" syn.broken
add_row ctl-exit0 30 "$(cc ok)" "$(cc ctl0)" syn.broken
add_row ctl-exit2 30 "$(cc ok)" "$(cc ctl2)" syn.broken
add_row ctl-wrong 30 "$(cc ok)" "$(cc ctlw)" syn.broken
add_row no-control 30 "$(cc ok)" "$NOCTL" -
add_row gone-script 30 "$(cc gone)" "$SYNCTL" syn.broken
add_row dash-cmd 30 - "$SYNCTL" syn.broken
add_row sched-row 30 "$(cc ok)" "$NOCTL" - scheduled
add_row planned-row 30 - "$NOCTL" - planned
add_row retired-row 30 - "$NOCTL" - retired
add_row last-pass 30 "$(cc last)" "$SYNCTL" syn.broken
run_plain mixed

# (b) all pass
begin allpass
script ok 'echo ok'
script ok2 'exit 0'
add_row a 30 "$(cc ok)" "$SYNCTL" syn.broken
add_row b 30 "$(cc ok2)" "$SYNCTL" syn.broken
run_plain allpass

# (c) a row writes a stale-run-id record, another a ghost-id record
begin foreign-records
script st "printf 'OLD-RUN\\tstale\\tPASS\\t0\\t-\\t0\\t0\\tNONE\\n' >> \"\$CHECK_RESULTS\""
script gh "printf '%s\\tghost\\tPASS\\t0\\t-\\t0\\t0\\tNONE\\n' \"\$CHECK_RUN_ID\" >> \"\$CHECK_RESULTS\""
add_row stale 30 "$(cc st)" "$SYNCTL" syn.broken
add_row real 30 "$(cc gh)" "$SYNCTL" syn.broken
run_plain foreign-records

# (d) empty lane
begin empty-lane
add_row later 30 - "$NOCTL" - planned
run_plain empty-lane

# (e) scheduled lane with a no-control row
begin scheduled
script ok 'echo ok'
add_row s 30 "$(cc ok)" "$NOCTL" - scheduled
add_row r 30 "$(cc ok)" "$SYNCTL" syn.broken
run_plain scheduled scheduled

# (f) SIGTERM and (g) SIGINT while a row sleeps
begin sigterm
script slow ": > \"$D/started\"; sleep 10"
add_row slow 60 "$(cc slow)" "$SYNCTL" syn.broken
run_signal sigterm TERM
begin sigint
script slow ": > \"$D/started\"; sleep 10"
add_row slow 60 "$(cc slow)" "$SYNCTL" syn.broken
run_signal sigint INT

for n in mixed allpass foreign-records empty-lane scheduled sigterm sigint; do
  [ -s "$DEST/$n/console.txt" ] || { echo "FAIL: scenario $n produced no console output" >&2; exit 1; }
done

if [ "$MODE" = capture ]; then
  echo "serial-golden: captured $(ls "$DEST" | wc -l | tr -d ' ') scenarios into $DEST"
  exit 0
fi
if diff -r "$DIR/before" "$DIR/after"; then
  echo "serial-golden: --workers 1 is byte-identical to the captured serial runner (7 scenarios)"
  exit 0
fi
echo "FAIL-REASON: golden.differs --workers 1 output differs from the captured serial runner"
exit 1
