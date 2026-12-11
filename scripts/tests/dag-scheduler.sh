#!/bin/bash
# scripts/tests/dag-scheduler.sh - negative controls for the worker-pool DAG scheduler in scripts/check.sh.
# NOT an inventory row: run it on demand before changing scripts/check.sh, scripts/lib/run-row.sh,
# scripts/lib/dag.awk or checks/dag.tsv (docs/checks.md "Scheduler controls"). Scratch inventories only;
# every run is NON-QUALIFYING and never touches the real inventory or the real out dir.
#   dag-scheduler.sh [CASE...]   no argument runs every fast case; `real-rows` and `sim-report` run only when named
#   dag-scheduler.sh --control   runs the `blocked` case with a deliberately wrong expectation: must exit 1
# Prints `CASE NAME ok` or `CASE NAME FAIL ...`; exits 0 only when every selected case passes.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
RUNNER="$ROOT/scripts/check.sh"
T=$(mktemp -d "${TMPDIR:-/tmp}/sf-dagtest.XXXXXX") || exit 2
cleanup() { pkill -f "$T/" 2>/dev/null; rm -rf "$T"; }
trap cleanup EXIT
trap 'exit 143' TERM
trap 'exit 130' INT
trap 'exit 129' HUP
BAD=0
D="" EV="" RC_LAST=0 STDOUT="" STDERR=""
SYNCTL="/bin/bash $T/syn-ctl.sh"
printf '#!/bin/bash\necho "FAIL-REASON: syn.broken some detail"\nexit 1\n' > "$T/syn-ctl.sh"

pass() { echo "CASE $1 ok"; }
fail() { echo "CASE $1 FAIL $2"; BAD=$((BAD + 1)); }
expect() {  # NAME CONDITION-DESCRIPTION STATUS(0=true)
  if [ "$3" = 0 ]; then return 0; fi
  fail "$1" "$2"
  return 1
}

begin() {  # NAME : fresh scratch inventory, checks dir, dag table and event log in $D
  D="$T/$1"; rm -rf "$D"; mkdir -p "$D/checks"; EV="$D/events"; : > "$EV"
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' id lane rung cmd timeout_s control_cmd control_reason why > "$D/inv.tsv"
  printf '# scratch dag\nid\tweight\tdepends_on\tevidence\n' > "$D/dag.tsv"
}
mkrow() {  # NAME BODY : a checks script that logs S/E events around BODY
  printf '#!/bin/bash\necho "S %s" >> "%s"\n%s\nrc=$?\necho "E %s" >> "%s"\nexit $rc\n' "$1" "$EV" "$2" "$1" "$EV" > "$D/checks/$1.sh"
}
row() {  # ID BODY [TMO] [LANE] : inventory row plus script
  mkrow "$1" "$2"
  printf '%s\t%s\tL0\t/bin/bash %s/checks/%s.sh\t%s\t%s\tsyn.broken\tdagtest\n' "$1" "${4:-required}" "$D" "$1" "${3:-30}" "$SYNCTL" >> "$D/inv.tsv"
}
dag() { printf '%s\t%s\t%s\tdagtest\n' "$1" "$2" "$3" >> "$D/dag.tsv"; }   # ID WEIGHT DEPS
run() {  # [runner args] : run the runner on the scratch lane; stdout, stderr and status are kept
  /bin/bash "$RUNNER" "$@" --inventory "$D/inv.tsv" --checks-dir "$D/checks" --out "$D/out" --lane required > "$D/stdout" 2> "$D/stderr"
  RC_LAST=$?
  STDOUT=$(cat "$D/stdout"); STDERR=$(cat "$D/stderr")
}
has() { printf '%s\n' "$1" | grep -Eq -- "$2"; }
results() { cat "$D"/out/[0-9]*T*Z-*/results.tsv 2>/dev/null; }
# peak SECTION : from the S/E event order and a weights file, print "maxrows maxweight"
peak() {  # WEIGHTS-FILE : lines "id weight"
  awk -v wf="$1" 'BEGIN { while ((getline l < wf) > 0) { split(l, a, " "); w[a[1]] = a[2] } }
    $1 == "S" { r++; sw += (($2 in w) ? w[$2] : 1); if (r > mr) mr = r; if (sw > mw) mw = sw }
    $1 == "E" { r--; sw -= (($2 in w) ? w[$2] : 1) }
    END { print mr + 0, mw + 0 }' "$EV"
}
overlap() {  # A B : 1 when rows A and B were ever in flight together
  awk -v a="$1" -v b="$2" '$1 == "S" { run[$2] = 1; if (run[a] && run[b]) hit = 1 } $1 == "E" { run[$2] = 0 } END { print hit + 0 }' "$EV"
}

case_cycle() {
  begin cycle; row a 'exit 0'; row b 'exit 0'; dag a 1 b; dag b 1 a
  run --workers 3 --dag "$D/dag.tsv"
  expect cycle "exit 3 (got $RC_LAST)" "$([ "$RC_LAST" = 3 ]; echo $?)" || return
  has "$STDERR" '^DAG E_CYCLE a,b$' || { fail cycle "no DAG E_CYCLE a,b line: $STDERR"; return; }
  [ ! -e "$D/out" ] && [ ! -s "$EV" ] || { fail cycle "the out dir was created or a row ran"; return; }
  pass cycle
}
case_decl() {
  local n tok
  begin decl-missing; row a 'exit 0'; row b 'exit 0'; dag a 1 -
  run --workers 3 --dag "$D/dag.tsv"
  if [ "$RC_LAST" != 3 ] || ! has "$STDERR" '^DAG E_NO_DECL b$' || [ -e "$D/out" ]; then fail decl "missing declaration: rc=$RC_LAST $STDERR"; return; fi
  for tok in 0 5 abc; do
    begin decl-weight; row a 'exit 0'; dag a "$tok" -
    run --workers 3 --dag "$D/dag.tsv"
    if [ "$RC_LAST" != 3 ] || ! has "$STDERR" '^DAG E_BAD_WEIGHT a '; then fail decl "weight $tok: rc=$RC_LAST $STDERR"; return; fi
  done
  for tok in nope a other; do
    begin decl-edge; row a 'exit 0'; row other 'exit 0' 30 scheduled; dag a 1 "$tok"; dag other 1 -
    run --workers 3 --dag "$D/dag.tsv"
    if [ "$RC_LAST" != 3 ] || ! has "$STDERR" '^DAG E_BAD_EDGE a -> '; then fail decl "edge $tok: rc=$RC_LAST $STDERR"; return; fi
  done
  n=$(grep -c . "$D/events"); [ "$n" = 0 ] || { fail decl "a row ran"; return; }
  pass decl
}
case_blocked() {  # WANT-EXIT (1 normally; the harness control passes 0 to prove the harness can fail)
  local want=${1:-1}
  begin blocked
  row p 'echo "FAIL-REASON: syn.bad detail"; exit 1'
  row d1 'exit 0'; row d2 'exit 0'; row u 'exit 0'
  dag p 1 -; dag d1 1 p; dag d2 1 d1; dag u 1 -
  run --workers 3 --dag "$D/dag.tsv"
  [ "$RC_LAST" = "$want" ] || { fail blocked "exit $RC_LAST, wanted $want"; return; }
  has "$STDOUT" '^FAIL p [0-9]+s syn.bad$' || { fail blocked "p line: $STDOUT"; return; }
  has "$STDOUT" '^FAIL d1 0s E_BLOCKED:p$' || { fail blocked "d1 not blocked by p: $STDOUT"; return; }
  has "$STDOUT" '^FAIL d2 0s E_BLOCKED:d1$' || { fail blocked "d2 not blocked by d1: $STDOUT"; return; }
  has "$STDOUT" '^PASS u [0-9]+s$' || { fail blocked "u did not run: $STDOUT"; return; }
  has "$STDOUT" '^CHECK RESULT: FAIL \(1/4 required, 1 controls, lane=required\)' || { fail blocked "summary: $STDOUT"; return; }
  grep -q '^S d1$\|^S d2$' "$EV" && { fail blocked "a blocked row ran"; return; }
  [ "$(results | awk -F'\t' '$2 == "d1" || $2 == "d2" { if ($3 == "FAIL" && $4 == 1 && $5 ~ /^E_BLOCKED:/) n++ } END { print n + 0 }')" = 2 ] ||
    { fail blocked "records for the blocked rows: $(results)"; return; }
  pass blocked
}
case_order() {
  local ids
  begin order
  row slow 'sleep 2'; row f1 'exit 0'; row f2 'exit 0'; row f3 'exit 0'
  dag slow 1 -; dag f1 1 -; dag f2 1 -; dag f3 1 -
  run --workers 3 --dag "$D/dag.tsv"
  [ "$RC_LAST" = 0 ] || { fail order "exit $RC_LAST: $STDOUT"; return; }
  ids=$(printf '%s\n' "$STDOUT" | awk '/^(PASS|FAIL) /{ printf "%s ", $2 }')
  [ "$ids" = "slow f1 f2 f3 " ] || { fail order "console order: $ids"; return; }
  ids=$(results | awk -F'\t' '$1 !~ /^RUN-COMPLETE/ { printf "%s ", $2 }')
  [ "$ids" = "slow f1 f2 f3 " ] || { fail order "results order: $ids"; return; }
  [ "$(results | grep -c '^RUN-COMPLETE')" = 1 ] && [ "$(results | tail -n 1 | cut -c1-12)" = RUN-COMPLETE ] || { fail order "RUN-COMPLETE"; return; }
  pass order
}
case_producer_visible() {
  begin producer
  row prod 'sleep 1; exit 0'
  row dep 'awk -F"\t" -v run="$CHECK_RUN_ID" '"'"'$1 == run && $2 == "prod" && $3 == "PASS" && $4 == 0 && $8 == "PASS" { f = 1 } END { exit !f }'"'"' "$CHECK_RESULTS"'
  dag prod 1 -; dag dep 1 prod
  run --workers 3 --dag "$D/dag.tsv"
  [ "$RC_LAST" = 0 ] && has "$STDOUT" '^PASS dep ' || { fail producer "dependent did not see the producer record: rc=$RC_LAST $STDOUT"; return; }
  pass producer
}
case_caps() {
  local p w1
  begin caps-workers
  w1="$D/w.txt"
  row r1 'sleep 1'; row r2 'sleep 1'; row r3 'sleep 1'; row r4 'sleep 1'; row r5 'sleep 1'
  for p in r1 r2 r3 r4 r5; do dag $p 1 -; done
  run --workers 3 --dag "$D/dag.tsv"
  : > "$w1"
  [ "$(peak "$w1")" = "3 3" ] || { fail caps "worker cap: $(peak "$w1")"; return; }
  begin caps-weight8
  row b1 'sleep 1'; row b2 'sleep 1'; row b3 'sleep 1'
  dag b1 4 -; dag b2 4 -; dag b3 4 -
  printf 'b1 4\nb2 4\nb3 4\n' > "$w1"
  run --workers 4 --dag "$D/dag.tsv"
  [ "$RC_LAST" = 0 ] || { fail caps "weight-4 run exit $RC_LAST"; return; }
  [ "$(overlap b1 b2)" = 1 ] || { fail caps "two weight-4 rows did not overlap at cap 8"; return; }
  [ "$(peak "$w1")" = "2 8" ] || { fail caps "three weight-4 rows: peak $(peak "$w1"), wanted 2 8"; return; }
  begin caps-mixed
  row b1 'sleep 1'; row b2 'sleep 1'; row x 'sleep 1'; row y 'sleep 1'; row z 'sleep 1'
  dag b1 4 -; dag b2 4 -; dag x 3 -; dag y 2 -; dag z 1 -
  printf 'b1 4\nb2 4\nx 3\ny 2\nz 1\n' > "$w1"
  run --workers 4 --dag "$D/dag.tsv"
  [ "$RC_LAST" = 0 ] || { fail caps "mixed run exit $RC_LAST"; return; }
  [ "$(overlap b1 b2)" = 1 ] || { fail caps "weights 4 and 4 did not overlap"; return; }
  set -- $(peak "$w1")
  [ "$2" -le 8 ] || { fail caps "weight total reached $2"; return; }
  begin caps-pair
  row x 'sleep 1'; row y 'sleep 1'
  dag x 3 -; dag y 2 -
  run --workers 4 --dag "$D/dag.tsv"
  [ "$RC_LAST" = 0 ] && [ "$(overlap x y)" = 1 ] || { fail caps "weights 3 and 2 did not overlap at cap 8"; return; }
  pass caps
}
case_nested_fallback() {
  begin nested; row a 'exit 0'; row b 'exit 0'
  run
  [ "$RC_LAST" = 0 ] && has "$STDERR" '^NOTE workers=1: ' && ! has "$STDOUT" 'NOTE' || { fail nested "no-flag run: rc=$RC_LAST err=$STDERR"; return; }
  rm -rf "$D/out"
  run --workers 3
  [ "$RC_LAST" = 2 ] && has "$STDERR" '^ENV: ' || { fail nested "explicit --workers 3 without --dag: rc=$RC_LAST err=$STDERR"; return; }
  [ ! -e "$D/out" ] || { fail nested "out dir created before refusal"; return; }
  run --workers 1
  [ "$RC_LAST" = 0 ] || { fail nested "--workers 1: rc=$RC_LAST"; return; }
  pass nested
}
case_export() {
  begin export
  row w3 'echo "${CMAKE_BUILD_PARALLEL_LEVEL:-unset}" > "'"$D"'/level.w3"'
  dag w3 3 -
  run --workers 3 --dag "$D/dag.tsv"
  [ "$(cat "$D/level.w3" 2>/dev/null)" = 3 ] || { fail export "workers 3: level $(cat "$D/level.w3" 2>/dev/null)"; return; }
  rm -f "$D/level.w3"
  env -u CMAKE_BUILD_PARALLEL_LEVEL /bin/bash "$RUNNER" --workers 1 --inventory "$D/inv.tsv" --checks-dir "$D/checks" --out "$D/out" --lane required > /dev/null 2>&1
  [ "$(cat "$D/level.w3" 2>/dev/null)" = unset ] || { fail export "workers 1: level $(cat "$D/level.w3" 2>/dev/null)"; return; }
  pass export
}
case_default_and_serial() {
  begin default
  row a 'sleep 1'; row b 'sleep 1'; row c 'sleep 1'; row d 'sleep 1'; row e 'sleep 1'; row f 'sleep 1'
  dag a 1 -; dag b 1 -; dag c 1 -; dag d 1 -; dag e 1 -; dag f 1 -
  run --dag "$D/dag.tsv"
  [ "$RC_LAST" = 0 ] && [ "$(peak /dev/null | cut -d' ' -f1)" = 4 ] || { fail default "default worker count did not peak at exactly 4 rows: $(peak /dev/null)"; return; }
  begin serial
  row a 'sleep 1'; row b 'exit 0'
  run --workers 1 --dag "$D/does-not-exist.tsv"
  [ "$RC_LAST" = 0 ] && [ "$(peak /dev/null | cut -d' ' -f1)" = 1 ] || { fail default "--workers 1 read a dag file or overlapped: rc=$RC_LAST $STDERR"; return; }
  pass default-and-serial
}

pid_gone() {  # PID [SECONDS] : wait up to N seconds for a process to leave; 0 when gone
  local pid=$1 n=$(( ${2:-3} * 10 ))
  [ -n "$pid" ] || return 1
  while kill -0 "$pid" 2>/dev/null && [ "$n" -gt 0 ]; do sleep 0.1; n=$((n - 1)); done
  ! kill -0 "$pid" 2>/dev/null
}
case_timeout_workers3() {
  local t0 pid
  begin timeout3
  row a '( trap "" TERM; exec sleep 30 ) & echo $! > "'"$D"'/pid.a"; sleep 30' 1
  row b 'sleep 3; exit 0' 20
  row c 'exit 0'
  dag a 1 -; dag b 1 -; dag c 1 -
  t0=$SECONDS
  run --workers 3 --dag "$D/dag.tsv"
  [ "$RC_LAST" = 1 ] || { fail timeout3 "exit $RC_LAST: $STDOUT"; return; }
  [ $((SECONDS - t0)) -lt 15 ] || { fail timeout3 "run took $((SECONDS - t0))s: the timeout did not end row a"; return; }
  has "$STDOUT" '^FAIL a [0-9]+s E_TIMEOUT$' || { fail timeout3 "a is not E_TIMEOUT: $STDOUT"; return; }
  has "$STDOUT" '^PASS b [0-9]+s$' && has "$STDOUT" '^PASS c [0-9]+s$' || { fail timeout3 "b or c did not pass under a's timeout: $STDOUT"; return; }
  pid=$(cat "$D/pid.a" 2>/dev/null)
  pid_gone "$pid" 3 || { kill -KILL "$pid" 2>/dev/null; fail timeout3 "a's TERM-ignoring descendant $pid survived"; return; }
  pass timeout3
}
cancel_case() {  # NAME SIGNAL EXITCODE
  local name=$1 sig=$2 want=$3 pid i n late=0 f
  begin "$name"
  for n in r1 r2 r3; do
    row $n '( trap "" TERM; exec sleep 60 ) & echo $! > "'"$D"'/pid.'$n'.d"; echo $$ > "'"$D"'/pid.'$n'.r"; sleep 60' 120
    dag $n 1 -
  done
  row r4 'exit 0'; dag r4 1 r1
  { set -m; /bin/bash "$RUNNER" --workers 3 --dag "$D/dag.tsv" --inventory "$D/inv.tsv" --checks-dir "$D/checks" --out "$D/out" --lane required > "$D/stdout" 2> "$D/stderr" &
    pid=$!; set +m; } 2>/dev/null
  i=0; while [ "$(grep -c '^S ' "$EV")" -lt 3 ] && [ "$i" -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
  [ "$(grep -c '^S ' "$EV")" = 3 ] || { kill -KILL "$pid" 2>/dev/null; fail "$name" "the three rows did not all start"; return; }
  sleep 0.3
  kill -"$sig" "$pid" 2>/dev/null
  i=0; while kill -0 "$pid" 2>/dev/null && [ "$i" -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
  if kill -0 "$pid" 2>/dev/null; then late=1; kill -KILL "$pid" 2>/dev/null; fi
  { wait "$pid"; } 2>/dev/null
  RC_LAST=$?
  STDOUT=$(cat "$D/stdout")
  [ "$late" = 0 ] || { fail "$name" "the runner did not stop within 5s"; return; }
  [ "$RC_LAST" = "$want" ] || { fail "$name" "exit $RC_LAST, wanted $want"; return; }
  for n in r1 r2 r3; do
    has "$STDOUT" "^FAIL $n [0-9]+s E_CANCELLED\$" || { fail "$name" "no E_CANCELLED console line for $n: $STDOUT"; return; }
    [ "$(results | awk -F'\t' -v id=$n -v want=$want '$2 == id && $3 == "FAIL" && $4 == want && $5 == "E_CANCELLED" && $8 == "-" { c++ } END { print c + 0 }')" = 1 ] ||
      { fail "$name" "no E_CANCELLED record for $n: $(results)"; return; }
  done
  has "$STDOUT" '^FAIL r4 ' && { fail "$name" "never-started r4 printed a line"; return; }
  [ "$(results | awk -F'\t' '$2 == "r4" { c++ } END { print c + 0 }')" = 0 ] || { fail "$name" "never-started r4 has a record"; return; }
  has "$STDOUT" '^INCOMPLETE run=' || { fail "$name" "no INCOMPLETE line"; return; }
  for f in "$D"/pid.*; do
    pid=$(cat "$f")
    pid_gone "$pid" 5 || { kill -KILL "$pid" 2>/dev/null; fail "$name" "process $pid from ${f##*/} survived the cancel"; return; }
  done
  pass "$name"
}
case_cancel_term() { cancel_case cancel-term TERM 143; }
case_cancel_int() { cancel_case cancel-int INT 130; }
case_workers_arg() {
  local a
  begin workers-arg; row a 'exit 0'
  for a in 0 abc ""; do
    if [ -n "$a" ]; then run --workers "$a"; else /bin/bash "$RUNNER" --inventory "$D/inv.tsv" --checks-dir "$D/checks" --out "$D/out" --workers > "$D/stdout" 2> "$D/stderr"; RC_LAST=$?; STDERR=$(cat "$D/stderr"); fi
    [ "$RC_LAST" = 2 ] && has "$STDERR" '^usage: scripts/check.sh' || { fail workers-arg "--workers '$a': rc=$RC_LAST err=$STDERR"; return; }
  done
  pass workers-arg
}
case_real_rows() {  # opt-in: real rows through a scratch inventory at --workers 1 then 4; NON-QUALIFYING
  local SET W INV2 DAG2 CD WALL1 WALL4 id s r1 r4 p run st
  SET=" gen-l0-repro s0-source s0-profile build-relocate core-tests core-mutants power-on-golden cpu-mini-vectors cpu-vectors-controls cpu-vectors-sample seed-sweep scheduler-adr sha256-vectors l0-replay l0-controls seed-determinism consumer-ctest check-names poison-differential refusal-twin alloc-injection s0-replay runner-output audio-observer checker-selftest claim-check identity-validate "
  W="$ROOT/build/evidence/261201-lqr/real-rows-nonqualifying"
  INV2="$W/inv.tsv" DAG2="$W/dag.tsv" CD="$W/checks"
  case "$INV2" in */checks/inventory.tsv) fail real-rows "refusing the real inventory"; return ;; esac
  rm -rf "$W"; mkdir -p "$CD" || return
  awk -F'\t' -v set="$SET" '/^# s0-replay/ { print; next } /^#/ { next } NF == 0 { next } $1 == "id" && $2 == "lane" { print; next }
    index(set, " " $1 " ") { print }' checks/inventory.tsv > "$INV2"
  awk -F'\t' -v set="$SET" '/^#/ { print; next } $1 == "id" { print; next } index(set, " " $1 " ") { print }' checks/dag.tsv > "$DAG2"
  # closed set: every dependency of a kept row is kept
  awk -F'\t' -v set="$SET" '!/^#/ && $1 != "id" && $3 != "*" && $3 != "-" { n = split($3, d, ","); for (i = 1; i <= n; i++) if (!index(set, " " d[i] " ")) { print $1 " depends on " d[i]; bad = 1 } } END { exit bad }' "$DAG2" ||
    { fail real-rows "the scratch set is not closed under the dag"; return; }
  grep -o 'checks/[a-z0-9-]*\.sh' "$INV2" | sort -u | while read -r s; do ln -s "$ROOT/$s" "$CD/${s##*/}"; done
  : > "$W/NON-QUALIFYING.txt"
  printf 'NON-QUALIFYING: scratch inventory (27 real rows), dirty tree allowed, not lane evidence, no window consumed.\nGenerated by scripts/tests/dag-scheduler.sh real-rows.\n' > "$W/NON-QUALIFYING.txt"
  for s in 1 4; do
    st=$SECONDS
    /bin/bash "$RUNNER" --workers $s --inventory "$INV2" --dag "$DAG2" --checks-dir "$CD" --out "$W/w$s" --lane required > "$W/w$s.console" 2>&1
    eval "RC$s=$?"
    eval "WALL$s=$((SECONDS - st))"
    echo "real-rows: --workers $s finished in $((SECONDS - st))s (NON-QUALIFYING)"
  done
  [ "$RC1" = 0 ] || { fail real-rows "--workers 1 exit $RC1 (a row or subset problem, not the scheduler): $(grep -E '^(FAIL|RECONCILE)' "$W/w1.console" | head -5)"; return; }
  [ "$RC4" = 0 ] || { fail real-rows "--workers 4 exit $RC4 (while --workers 1 passed: a missing edge or shared write): $(grep -E '^(FAIL|RECONCILE)' "$W/w4.console" | head -8)"; return; }
  grep -q '^RECONCILE ' "$W/w1.console" "$W/w4.console" && { fail real-rows "RECONCILE line present"; return; }
  grep -q 'E_BLOCKED' "$W/w4.console" && { fail real-rows "E_BLOCKED in the workers-4 run"; return; }
  r1=$(awk -F'\t' '!/^RUN-COMPLETE/ { print $2, $3, $4, $5, $8 }' "$W"/w1/[0-9]*T*Z-*/results.tsv)
  r4=$(awk -F'\t' '!/^RUN-COMPLETE/ { print $2, $3, $4, $5, $8 }' "$W"/w4/[0-9]*T*Z-*/results.tsv)
  [ "$r1" = "$r4" ] || { fail real-rows "results differ between --workers 1 and 4: $(diff <(echo "$r1") <(echo "$r4") | head -6)"; return; }
  [ "$(printf '%s\n' "$r4" | awk '{ printf "%s ", $1 }')" = "$(awk -F'\t' '/^#/ || $1 == "id" || NF == 0 { next } { printf "%s ", $1 }' "$INV2")" ] ||
    { fail real-rows "results.tsv ids are not in inventory order"; return; }
  # fallback guard: no producer ran again inside the workers-3 run
  run=$(ls -d "$W"/w4/[0-9]*T*Z-* | head -n 1)
  for p in "gen-l0-repro fixtures/diag-l0.bin" "build-relocate .superfriendo-relocate-receipt"; do
    set -- $p
    local ep end mt
    ep=$(date -u -j -f '%Y%m%dT%H%M%SZ' "$(basename "$run" | sed 's/-[0-9]*$//')" +%s 2>/dev/null)
    end=$(awk -F'\t' -v id="$1" '$2 == id { print $6 + $7 }' "$run/results.tsv")
    mt=$(stat -f %m "$W/w4/work/$2" 2>/dev/null)
    [ -n "$ep" ] && [ -n "$end" ] && [ -n "$mt" ] || { fail real-rows "fallback guard inputs missing for $1"; return; }
    [ "$mt" -le $((ep + end + 1)) ] || { fail real-rows "$2 was rewritten after $1 completed: a fallback producer re-run fired"; return; }
  done
  grep -rq 'reusing installed package' "$W/w4/work/runner-output" || { fail real-rows "runner-output did not reuse the installed package in the workers-4 run"; return; }
  echo "real-rows: wall --workers 1 ${WALL1}s, --workers 4 ${WALL4}s (NON-QUALIFYING; nothing asserted about speed)"
  pass real-rows
}

case_sim_report() {  # informational: simulated lane time from checks/dag.tsv weights and edges; asserts nothing
  local log=build/evidence/phase4-runtime-9038d34eca83/required.log n
  command -v python3 >/dev/null 2>&1 || { echo "CASE sim-report skipped: python3 missing"; return; }
  [ -f "$log" ] || { echo "CASE sim-report skipped: $log absent"; return; }
  awk -F'\t' '!/^#/ && !/^id\t/ && NF >= 3 { print $1 "\t" $3 "\t" $4 }' checks/dag.tsv > "$T/edges.tsv"
  for n in 1 2 3 4 6; do
    python3 -I scripts/tests/dag-sim.py --workers "$n" --cap 8 --log "$log" --edges "$T/edges.tsv" --weights checks/dag.tsv | sed -n 2p |
      sed 's/ critical_path=.*//' | sed "s/^/sim-report (SIMULATION, not a measurement): /"
  done
}

if [ "${1:-}" = "--control" ]; then
  case_blocked 0   # deliberately wrong expectation: the blocked case must NOT match
  [ "$BAD" -gt 0 ] || exit 0
  echo "FAIL-REASON: dagtest.case-mismatch"
  exit 1
fi

CASES="cycle decl blocked order producer_visible caps nested_fallback export default_and_serial timeout3 cancel-term cancel-int workers-arg"
[ $# -gt 0 ] && CASES="$*"
for c in $CASES; do
  case "$c" in
    cycle) case_cycle ;; decl) case_decl ;; blocked) case_blocked ;; order) case_order ;;
    producer_visible|producer) case_producer_visible ;; caps) case_caps ;;
    nested_fallback|nested) case_nested_fallback ;; export) case_export ;;
    default_and_serial|default) case_default_and_serial ;;
    sim-report) case_sim_report ;;
    timeout-workers3|timeout3) case_timeout_workers3 ;; cancel-term) case_cancel_term ;; cancel-int) case_cancel_int ;;
    workers-arg) case_workers_arg ;; real-rows) case_real_rows ;;
    *) echo "unknown case $c" >&2; BAD=$((BAD + 1)) ;;
  esac
done
[ "$BAD" = 0 ] && { echo "dag-scheduler: all cases ok"; exit 0; }
echo "FAIL-REASON: dagtest.case-mismatch"
exit 1
