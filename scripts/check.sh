#!/bin/bash
# scripts/check.sh - the canonical local command (D-09, FND-01..03). Stock macOS bash 3.2.
# Runs exactly the inventoried rows of one lane through a worker-slot scheduler, runs each row's
# control, writes records itself (the parent is the only writer of results.tsv), reconciles
# inventory against records, and never skips quietly. `--workers 1` is the serial loop: file
# order, one row at a time (pinned byte-for-byte by scripts/tests/serial-golden.sh).
# Options: --workers N (default 4; 1 is the old serial loop) and --dag PATH (default checks/dag.tsv). With more
# than one worker a row starts only after every declared dependency has a recorded PASS and the running
# weight stays within the global cap of 8 build jobs; a dependent of a failed or blocked row is a counted
# failure `FAIL ID 0s E_BLOCKED:PRODUCER`. `--workers 1` reads no dag file and blocks nothing.
# `--shard i/N` (required lane, multi-worker only) runs the rows assigned to shard i in the dag `shard` column
# plus their transitive depends_on producers, even when a producer is assigned to another shard; the result
# line reports shard, assigned, run and passed counts so a producer re-run cannot hide behind a bare count.
# Exit: 0 pass, 1 check/control failed, 2 environment, 3 inventory/reconciliation or dag table,
# 130/143/129 cancelled. Details: docs/checks.md. No network, no installs, no language tools.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
# shellcheck source=lib/run-row.sh
. "$ROOT/scripts/lib/run-row.sh"

LANE=required INV=checks/inventory.tsv CHECKS_DIR=checks OUT=build/check REQUIRE_CLEAN=0
WORKERS=4 WORKERS_SET=0 DAGF=checks/dag.tsv DAG_SET=0 CAP=8
SHARD_SET=0 SHARD_I="" SHARD_N=""
usage() {
  echo "usage: scripts/check.sh [--lane NAME] [--inventory PATH] [--checks-dir DIR] [--out DIR] [--require-clean] [--workers N] [--dag PATH] [--shard i/N]" >&2
  echo "lanes: required scheduled measured owner-local tracer-rust (default required); --workers default 4, 1 = serial." >&2
  echo "relative paths are relative to the repository root; see docs/checks.md" >&2
  exit 2
}
while [ $# -gt 0 ]; do
  case "$1" in
    --lane) [ $# -ge 2 ] || usage; LANE=$2; shift 2 ;;
    --inventory) [ $# -ge 2 ] || usage; INV=$2; shift 2 ;;
    --checks-dir) [ $# -ge 2 ] || usage; CHECKS_DIR=$2; shift 2 ;;
    --out) [ $# -ge 2 ] || usage; OUT=$2; shift 2 ;;
    --require-clean) REQUIRE_CLEAN=1; shift ;;
    --workers)
      [ $# -ge 2 ] || usage
      case "$2" in ""|*[!0-9]*) usage ;; esac
      [ "$((10#$2))" -ge 1 ] || usage
      WORKERS=$((10#$2)); WORKERS_SET=1; shift 2 ;;
    --dag) [ $# -ge 2 ] || usage; DAGF=$2; DAG_SET=1; shift 2 ;;
    --shard)
      [ $# -ge 2 ] || usage
      case "$2" in */*) ;; *) usage ;; esac
      case "$2" in *[!0-9/]*|/*|*/) usage ;; esac
      SHARD_I=${2%%/*}; SHARD_N=${2#*/}
      case "$SHARD_I" in ''|*[!0-9]*|0|0[0-9]*) usage ;; esac
      case "$SHARD_N" in ''|*[!0-9]*|0|0[0-9]*) usage ;; esac
      [ "$SHARD_I" -le "$SHARD_N" ] || usage
      SHARD_SET=1; shift 2 ;;
    *) usage ;;
  esac
done
case "$LANE" in required|scheduled|measured|owner-local|tracer-rust) ;; *) usage ;; esac
[ -f "$INV" ] || { echo "ENV: inventory not found: $INV" >&2; exit 2; }
[ -d "$CHECKS_DIR" ] || { echo "ENV: checks dir not found: $CHECKS_DIR" >&2; exit 2; }

# DAG gating needs checks/dag.tsv, which describes checks/inventory.tsv only. A scratch inventory with no
# --dag (the selftests, the identity mini lanes) runs with one worker, or is refused if more were demanded.
if [ "$INV" != checks/inventory.tsv ] && [ "$DAG_SET" = 0 ] && [ "$WORKERS" -gt 1 ]; then
  if [ "$WORKERS_SET" = 1 ]; then
    echo "ENV: --workers $WORKERS needs a dag table for --inventory $INV: pass --dag PATH or --workers 1" >&2
    exit 2
  fi
  WORKERS=1
  echo "NOTE workers=1: --inventory is not the default and no --dag was given" >&2
fi
# Sharding needs the default inventory (the shard column describes checks/inventory.tsv), a dag table, and the
# multi-worker scheduler; the `--workers 1` serial loop is pinned byte-for-byte and is refused.
if [ "$SHARD_SET" = 1 ]; then
  [ "$INV" = checks/inventory.tsv ] || { echo "ENV: --shard needs the default inventory checks/inventory.tsv" >&2; exit 2; }
  [ -f "$DAGF" ] || { echo "ENV: dag table not found: $DAGF" >&2; exit 2; }
  [ "$WORKERS" -gt 1 ] || { echo "ENV: --shard needs more than one worker (--workers 1 is the serial loop)" >&2; exit 2; }
fi
# Preflight before the out-dir wipe: a bad dag table stops the run before anything is created or run.
PLAN=""
if [ "$WORKERS" -gt 1 ]; then
  [ -f "$DAGF" ] || { echo "ENV: dag table not found: $DAGF" >&2; exit 2; }
  if [ "$SHARD_SET" = 1 ]; then
    PLAN=$(awk -v mode=plan -v lane="$LANE" -v inv="$INV" -v shard="$SHARD_I" -v shards="$SHARD_N" -f scripts/lib/dag.awk "$DAGF")
  else
    PLAN=$(awk -v mode=plan -v lane="$LANE" -v inv="$INV" -f scripts/lib/dag.awk "$DAGF")
  fi
  case "$PLAN" in *"DAG E_"*)
    printf '%s\n' "$PLAN" | grep '^DAG ' >&2
    exit 3 ;;
  esac
fi

# Wipe the out dir only if it is empty or was created by this command (it carries the sentinel
# file written below); never one that contains the repository. Then record identity.
SENTINEL=.superfriendo-check-out
if [ -e "$OUT" ]; then
  OA=$(cd "$OUT" 2>/dev/null && pwd -P) || { echo "ENV: --out is not a directory: $OUT" >&2; exit 2; }
  case "$ROOT/" in "$OA"/*) echo "ENV: refusing to wipe $OA (contains the repository)" >&2; exit 2 ;; esac
  [ "$OA" != / ] || { echo "ENV: refusing to wipe /" >&2; exit 2; }
  if [ -n "$(ls -A "$OA")" ] && [ ! -f "$OA/$SENTINEL" ]; then
    # Residue of a standalone check script (it creates only work/) or of a pre-sentinel run (work/ plus
    # run-id dirs) is still ours; any other entry makes this not a directory the runner created.
    for e in "$OA"/* "$OA"/.[!.]* "$OA"/..?*; do
      [ -e "$e" ] || [ -L "$e" ] || continue
      case "${e##*/}" in
        work|[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]T[0-9][0-9][0-9][0-9][0-9][0-9]Z-*) ;;
        *) echo "ENV: refusing to wipe $OA: not empty and not created by scripts/check.sh (no $SENTINEL, has ${e##*/})" >&2; exit 2 ;;
      esac
    done
  fi
  rm -rf "$OA"
fi
RUN_ID="$(date -u +%Y%m%dT%H%M%SZ)-$$"
mkdir -p "$OUT/work" "$OUT/$RUN_ID/logs" || exit 2
: > "$OUT/$SENTINEL" || exit 2
OUT=$(cd "$OUT" && pwd -P)
RUND="$OUT/$RUN_ID"
LOGS="$RUND/logs"
RESULTS="$RUND/results.tsv"
STATE="$RUND/.state"
mkdir -p "$STATE" || exit 2
: > "$RESULTS"
TH=$(/bin/bash scripts/tree-hash.sh) || { echo "ENV: tree hash failed (needs git and a sha256 tool)" >&2; exit 2; }
CHECK_TREE_SHA256=${TH%% *}
WORKTREE=${TH##*worktree=}
if [ "$REQUIRE_CLEAN" = 1 ] && [ "$WORKTREE" != clean ]; then echo "REQUIRE-CLEAN: worktree dirty"; exit 2; fi
CHECK_BUILD_ID=$(printf '%s' "$CHECK_TREE_SHA256" | cut -c1-16)
CHECK_RUN_ID=$RUN_ID CHECK_LANE=$LANE CHECK_OUT="$OUT/work" CHECK_RESULTS=$RESULTS CHECK_INVENTORY=$INV
CHECK_WORKTREE=$WORKTREE CHECK_REQUIRE_CLEAN=$REQUIRE_CLEAN
export CHECK_RUN_ID CHECK_LANE CHECK_OUT CHECK_RESULTS CHECK_INVENTORY CHECK_TREE_SHA256 CHECK_BUILD_ID CHECK_WORKTREE CHECK_REQUIRE_CLEAN
echo "check run=$RUN_ID lane=$LANE tree=$CHECK_BUILD_ID worktree=$WORKTREE"

NROWS=0 CURSOR=0 CANCELLING=0 DONE=0 RUNNING=0 RUNW=0
N=0 P=0 M=0 EF=0 FF=0 A=0
RC=0 TIMEDOUT=0 OUTCOME="" REASON="" CTL="" FAILLOG="" CHILD="" WD="" REC_LAST=""

record() {  # id outcome exit reason start dur control -> results.tsv (the parent is the only writer)
  REC_LAST=$(printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s' "$RUN_ID" "$1" "$2" "$3" "$4" "$5" "$6" "$7")
  printf '%s\n' "$REC_LAST" >> "$RESULTS"
}
pid_alive() {  # a zombie awaiting wait(2) does not count as alive
  local s
  s=$(ps -o stat= -p "$1" 2>/dev/null) || return 1
  case "$s" in ""|*Z*) return 1 ;; esac
  return 0
}
abort_rows() {  # stop EVERY in-flight row (job, row group, watchdog) and sweep started rows' groups
  local i=0 pid g w left n
  [ "$NROWS" -gt 0 ] || return 0
  while [ "$i" -lt "$NROWS" ]; do
    [ "${R_STATE[i]}" = 1 ] && [ "${R_PID[i]}" -gt 0 ] && kill -TERM "${R_PID[i]}" 2>/dev/null
    i=$((i + 1))
  done
  n=0
  while [ "$n" -lt 30 ]; do
    left=0; i=0
    while [ "$i" -lt "$NROWS" ]; do
      [ "${R_STATE[i]}" = 1 ] && [ "${R_PID[i]}" -gt 0 ] && pid_alive "${R_PID[i]}" && left=1
      i=$((i + 1))
    done
    [ "$left" = 0 ] && break
    sleep 0.1; n=$((n + 1))
  done
  i=0
  while [ "$i" -lt "$NROWS" ]; do
    if [ "${R_STATE[i]}" = 1 ]; then
      pid=${R_PID[i]}
      if [ "$pid" -gt 0 ]; then
        pid_alive "$pid" && kill -KILL "$pid" 2>/dev/null
        { wait "$pid"; } 2>/dev/null
      fi
      if [ -f "$STATE/$i.pid" ]; then   # only an in-flight row's recorded group and watchdog; finished rows are never signalled (pid reuse)
        read -r g w < "$STATE/$i.pid"
        [ -z "${g:-}" ] || [ "$g" -le 0 ] 2>/dev/null || stop_row "$g"
        [ -z "${w:-}" ] || [ "$w" -le 0 ] 2>/dev/null || kill_tree "$w"
      fi
    fi
    i=$((i + 1))
  done
}
cancel() {  # signal handler: stop every row, print and record what was in flight, leave through on_exit
  local i d
  [ "$CANCELLING" = 0 ] || exit "$1"
  CANCELLING=1
  abort_rows
  i=$CURSOR
  while [ "$i" -lt "$NROWS" ]; do
    case "${R_STATE[i]}" in
      2) [ -f "$STATE/$i.con" ] && cat "$STATE/$i.con" ;;
      1) d=$((SECONDS - R_START[i]))
         record "${R_ID[i]}" FAIL "$1" E_CANCELLED "${R_START[i]}" "$d" -
         echo "FAIL ${R_ID[i]} ${d}s E_CANCELLED"
         R_STATE[i]=3 ;;
    esac
    i=$((i + 1))
  done
  exit "$1"
}
on_exit() {
  rc=$?
  abort_rows
  if [ "$DONE" != 1 ]; then
    echo "INCOMPLETE run=$RUN_ID"
    [ "$rc" -eq 0 ] && rc=1
  fi
  exit "$rc"
}
trap 'cancel 130' INT
trap 'cancel 143' TERM
trap 'cancel 129' HUP
trap on_exit EXIT

fail_token() { awk '/^FAIL-REASON: /{ split(substr($0, 14), a, " "); print a[1]; exit }' "$1"; }
row_script() {  # basename of the checks/NAME.sh token in a cmd, empty if none
  local tok
  set -f
  for tok in $1; do
    case "$tok" in */checks/*.sh|checks/*.sh) set +f; echo "${tok##*/}"; return ;; esac
  done
  set +f
}
classify() {  # RC TIMEDOUT + log $1 -> OUTCOME REASON (a skip is a failure, never a pass)
  OUTCOME=FAIL
  if [ "$TIMEDOUT" = 1 ]; then REASON=E_TIMEOUT
  elif [ "$RC" = 77 ] || grep -q '^SKIPPED$' "$1"; then REASON=E_SKIPPED
  elif [ "$RC" = 0 ]; then OUTCOME=PASS REASON=-
  elif [ "$RC" = 2 ]; then REASON=E_ENV
  elif [ "$RC" = 1 ]; then REASON=$(fail_token "$1"); [ -n "$REASON" ] || REASON=E_FAILED
  else REASON=E_CRASH; fi
}
run_control() {  # after a passing row: exit exactly 1 AND "FAIL-REASON: TOKEN" == control_reason (D-11)
  local r tok
  case "$ctl" in
    "no-control:"*)
      r=$(printf '%s' "${ctl#no-control:}" | tr -d ' \t')
      # a required row must carry a real control (WR-04); no-control is for lanes that gate nothing
      if [ -n "$r" ] && [ "$lane" != required ]; then CTL=NONE; else CTL=FAIL; REASON=E_CONTROL_MISSING; fi ;;
    ""|-) CTL=FAIL; REASON=E_CONTROL_MISSING ;;
    *)
      FAILLOG="$LOGS/$lid.control.log"
      run_row "$tmo" "$FAILLOG" "$ctl" "$ROWMARK" "$ROWPID"
      tok=$(fail_token "$FAILLOG")
      if [ "$RC" = 0 ]; then CTL=FAIL; REASON=E_CONTROL_PASSED
      elif [ "$RC" != 1 ]; then CTL=FAIL; REASON=E_CONTROL_WRONG_EXIT
      elif [ "$tok" != "$creason" ]; then CTL=FAIL; REASON=E_CONTROL_WRONG_REASON
      else CTL=PASS; fi ;;
  esac
}

# --- scheduler -------------------------------------------------------------------------------
# Each row runs in its own job subshell (own process group, own marker, pid file, watchdog and
# inventory timeout); the parent starts rows, reaps finished ones, appends their records, and
# prints console blocks strictly in inventory order. Per-row state lives in parallel arrays
# indexed by inventory position (no associative arrays, no `wait -n`: stock bash 3.2).
row_job() {  # I : runs in a background subshell; its last act is one atomic result file
  local i=$1 id lane cmd tmo ctl creason lid start dur ROWRC TAILLOG ROWMARK ROWPID
  trap - EXIT INT TERM HUP
  trap 'job_term' TERM INT HUP
  CHILD="" WD=""
  id=${R_ID[i]} lane=${R_LANE[i]} cmd=${R_CMD[i]} tmo=${R_TMO[i]} ctl=${R_CTL[i]}
  creason=${R_CREASON[i]} lid=${R_LID[i]} start=${R_START[i]}
  ROWMARK="$STATE/$i.mark" ROWPID="$STATE/$i.pid"
  CTL=-
  # more than one worker: the declared weight is the row's build parallelism for rows using the native default
  [ "$WORKERS" -le 1 ] || { CMAKE_BUILD_PARALLEL_LEVEL=${R_W[i]}; export CMAKE_BUILD_PARALLEL_LEVEL; }
  FAILLOG="$LOGS/$lid.log"
  run_row "$tmo" "$FAILLOG" "$cmd" "$ROWMARK" "$ROWPID"
  ROWRC=$RC
  classify "$FAILLOG"
  [ "$OUTCOME" = PASS ] && run_control
  [ "$CTL" = FAIL ] && OUTCOME=FAIL
  dur=$((SECONDS - start))
  TAILLOG=$FAILLOG
  printf '%s\n%s\n%s\n%s\n%s\n%s\n%s\n' "$OUTCOME" "$ROWRC" "$REASON" "$start" "$dur" "$CTL" "$TAILLOG" > "$STATE/$i.res.tmp"
  mv "$STATE/$i.res.tmp" "$STATE/$i.res"
}
job_term() {  # TERM on a row job: take the row group and its watchdog with it
  [ -z "$CHILD" ] || stop_row "$CHILD"
  [ -z "$WD" ] || kill_tree "$WD"
  exit 143
}
start_row() {  # I
  local i=$1
  R_START[i]=$SECONDS
  R_STATE[i]=1
  { set -m; ( row_job "$i" ) </dev/null >/dev/null 2>&1 &
    R_PID[i]=$!; set +m; } 2>/dev/null
  RUNNING=$((RUNNING + 1))
  RUNW=$((RUNW + R_W[i]))
}
finish_row() {  # I : the ONLY place that counts and appends a row's record
  local i=$1 o rr reason st du cl tl f="$STATE/$i.res"
  if [ -f "$f" ]; then
    { read -r o; read -r rr; read -r reason; read -r st; read -r du; read -r cl; read -r tl; } < "$f"
  else
    o=FAIL rr=1 reason=E_CRASH st=${R_START[i]} du=$((SECONDS - R_START[i])) cl=- tl="$LOGS/${R_LID[i]}.log"
  fi
  record "${R_ID[i]}" "$o" "$rr" "$reason" "$st" "$du" "$cl"
  R_REC[i]=$REC_LAST
  printf '%s\t%s\t%s\n' "${R_ID[i]}" "$st" "$du" >> "$RUND/timing.txt"
  if [ "$o" = PASS ]; then
    P=$((P + 1)); echo "PASS ${R_ID[i]} ${du}s" > "$STATE/$i.con"
  else
    FF=$((FF + 1)); [ "$reason" = E_ENV ] && EF=$((EF + 1))
    { echo "FAIL ${R_ID[i]} ${du}s $reason"; tail -n 5 "$tl" 2>/dev/null | sed 's/^/  | /'; } > "$STATE/$i.con"
  fi
  [ "$cl" = PASS ] && M=$((M + 1))
  R_OUT[i]=$o
  R_STATE[i]=2
  RUNNING=$((RUNNING - 1))
  RUNW=$((RUNW - R_W[i]))
}
block_row() {  # I PRODUCER : a dependent of a not-passed row is a counted failure, never skipped, never run
  local i=$1 why="E_BLOCKED:$2"
  record "${R_ID[i]}" FAIL 1 "$why" "$SECONDS" 0 -
  R_REC[i]=$REC_LAST
  FF=$((FF + 1))
  echo "FAIL ${R_ID[i]} 0s $why" > "$STATE/$i.con"
  R_OUT[i]=FAIL
  R_STATE[i]=2
}
dep_verdict() {  # I -> BLOCKER (id of the first finished dependency that did not pass), WAITING (1 if one is unfinished)
  local d
  BLOCKER="" WAITING=0
  for d in ${R_DEP[$1]}; do
    if [ "${R_STATE[d]}" = 2 ]; then
      if [ "${R_OUT[d]}" != PASS ]; then [ -n "$BLOCKER" ] || BLOCKER=${R_ID[d]}; fi
    else
      WAITING=1
    fi
  done
}
flush_console() {  # print finished entries strictly in inventory order
  while [ "$CURSOR" -lt "$NROWS" ] && [ "${R_STATE[CURSOR]}" = 2 ]; do
    [ -f "$STATE/$CURSOR.con" ] && cat "$STATE/$CURSOR.con"
    CURSOR=$((CURSOR + 1))
  done
}

# Rows are parsed by awk and joined with a non-whitespace separator, so empty fields survive.
ROWS="$RUND/.rows"
awk -F'\t' -v OFS='\037' '/^#/ || NF == 0 { next } $1 == "id" && $2 == "lane" { next }
  { print $1, $2, $3, $4, $5, $6, $7, $8 }' "$INV" > "$ROWS"
R_ID=() R_LANE=() R_CMD=() R_TMO=() R_CTL=() R_CREASON=() R_LID=() R_KIND=() R_STATE=() R_PID=() R_START=() R_REC=() R_OUT=() R_W=() R_DEP=()
# Parse the validated plan into arrays (3 fields without --shard, 5 with it). Stock bash 3.2: no
# associative arrays, so a plan lookup is a linear scan (57 rows at most).
PLAN_N=0
PLAN_ID=() PLAN_W=() PLAN_DEPS=() PLAN_SEL=() PLAN_ASG=()
if [ -n "$PLAN" ]; then
  while IFS=$'\037' read -r pid pw pdeps psel pasg; do
    [ -n "$pid" ] || continue
    PLAN_ID[PLAN_N]=$pid
    PLAN_W[PLAN_N]=$pw
    PLAN_DEPS[PLAN_N]=$pdeps
    PLAN_SEL[PLAN_N]=$psel
    PLAN_ASG[PLAN_N]=$pasg
    PLAN_N=$((PLAN_N + 1))
  done <<PLANEOF
$PLAN
PLANEOF
fi
plan_find() {  # ID -> PF = plan index (or -1)
  PF=-1
  local k=0
  while [ "$k" -lt "$PLAN_N" ]; do
    if [ "${PLAN_ID[k]}" = "$1" ]; then PF=$k; return 0; fi
    k=$((k + 1))
  done
  return 1
}
while IFS=$'\037' read -r id lane rung cmd tmo ctl creason why; do
  i=$NROWS; NROWS=$((NROWS + 1))
  R_ID[i]=$id R_LANE[i]=$lane R_CMD[i]=$cmd R_CTL[i]=$ctl R_CREASON[i]=$creason
  R_PID[i]=0 R_START[i]=0 R_REC[i]="" R_KIND[i]=L R_STATE[i]=0 R_OUT[i]="" R_W[i]=1 R_DEP[i]=""
  R_LID[i]=$(printf '%s' "$id" | tr -c 'A-Za-z0-9._-' '_')
  if [ "$lane" != "$LANE" ]; then
    [ "$lane" = retired ] || echo "NOT RUN BY THIS COMMAND (lane=$lane): $id [$why]" > "$STATE/$i.con"
    R_KIND[i]=O R_STATE[i]=2
    continue
  fi
  if [ "$SHARD_SET" = 1 ]; then
    # A lane row this shard's plan does not select is owned by another shard (or is a producer this
    # shard does not need): it is not run here, and it never counts as run. Defensive default: if the
    # plan somehow has no entry for a lane row, run it (dag coverage validation makes that unreachable).
    psel=1; pasg=1
    if plan_find "$id"; then psel=${PLAN_SEL[PF]}; pasg=${PLAN_ASG[PF]}; fi
    if [ "$psel" != 1 ]; then
      echo "NOT RUN BY THIS SHARD (shard=$SHARD_I/$SHARD_N): $id" > "$STATE/$i.con"
      R_KIND[i]=O R_STATE[i]=2
      continue
    fi
    if [ "$pasg" = 1 ]; then A=$((A + 1)); fi
  fi
  N=$((N + 1))
  script=$(row_script "$cmd")
  if [ "$cmd" = "-" ] || { [ -n "$script" ] && [ ! -f "$CHECKS_DIR/$script" ]; }; then
    # Not run, no record: reconciliation reports E_MISSING for the registered row (exit 3).
    echo "FAIL $id 0s E_MISSING" > "$STATE/$i.con"; FF=$((FF + 1))
    R_KIND[i]=X R_STATE[i]=2
    continue
  fi
  case "$tmo" in ""|*[!0-9]*|0) tmo=60 ;; esac   # inventory-lint is the gate for a bad timeout
  R_TMO[i]=$tmo
done < "$ROWS"

# Weights and dependencies from the validated plan (one line per declared row: ID, WEIGHT, DEP1,DEP2
# and, with --shard, SELECTED, ASSIGNED; the shard plan lists only selected producers).
if [ "$WORKERS" -gt 1 ] && [ -n "$PLAN" ]; then
  pk=0
  while [ "$pk" -lt "$PLAN_N" ]; do
    pid=${PLAN_ID[pk]} pw=${PLAN_W[pk]} pdeps=${PLAN_DEPS[pk]}
    i=0
    while [ "$i" -lt "$NROWS" ]; do
      if [ "${R_KIND[i]}" != O ] && [ "${R_ID[i]}" = "$pid" ]; then
        [ "$pw" -le "$CAP" ] || pw=$CAP
        R_W[i]=$pw
        if [ "$pdeps" != - ]; then
          for dname in $(printf '%s' "$pdeps" | tr ',' ' '); do
            j=0
            while [ "$j" -lt "$NROWS" ]; do
              if [ "${R_KIND[j]}" != O ] && [ "${R_ID[j]}" = "$dname" ]; then R_DEP[i]="${R_DEP[i]} $j"; break; fi
              j=$((j + 1))
            done
          done
        fi
        break
      fi
      i=$((i + 1))
    done
    pk=$((pk + 1))
  done
fi

POLL=0
while :; do
  # reap rows whose result file exists (or whose job vanished without one)
  i=0
  while [ "$i" -lt "$NROWS" ]; do
    if [ "${R_STATE[i]}" = 1 ]; then
      if [ -f "$STATE/$i.res" ]; then
        { wait "${R_PID[i]}"; } 2>/dev/null
        finish_row "$i"
      elif [ $((POLL % 10)) = 0 ] && ! pid_alive "${R_PID[i]}"; then
        { wait "${R_PID[i]}"; } 2>/dev/null   # job gone without a result file: finish_row records E_CRASH
        finish_row "$i"
      fi
    fi
    i=$((i + 1))
  done
  # block dependents of rows that did not pass (cascades until stable), then start every pending lane
  # row that fits, scanning in inventory order: worker slot free, all dependencies PASS, weight within the cap
  changed=1
  while [ "$changed" = 1 ]; do
    changed=0; i=0
    while [ "$i" -lt "$NROWS" ]; do
      if [ "${R_STATE[i]}" = 0 ] && [ "${R_KIND[i]}" = L ]; then
        dep_verdict "$i"
        if [ -n "$BLOCKER" ]; then block_row "$i" "$BLOCKER"; changed=1; fi
      fi
      i=$((i + 1))
    done
  done
  started=0; i=0
  while [ "$i" -lt "$NROWS" ] && [ "$RUNNING" -lt "$WORKERS" ]; do
    if [ "${R_STATE[i]}" = 0 ] && [ "${R_KIND[i]}" = L ]; then
      dep_verdict "$i"
      if [ "$WAITING" = 0 ] && [ $((RUNW + R_W[i])) -le "$CAP" ]; then start_row "$i"; started=1; fi
    fi
    i=$((i + 1))
  done
  if [ "$started" = 0 ] && [ "$RUNNING" = 0 ]; then
    # unreachable after preflight: a pending row whose dependency can never finish is a counted failure too
    i=0
    while [ "$i" -lt "$NROWS" ]; do
      if [ "${R_STATE[i]}" = 0 ] && [ "${R_KIND[i]}" = L ]; then
        BLOCKER=""
        for d in ${R_DEP[i]}; do
          if [ "${R_STATE[d]}" != 2 ]; then BLOCKER=${R_ID[d]}; break; fi
        done
        block_row "$i" "${BLOCKER:-${R_ID[i]}}"
        break
      fi
      i=$((i + 1))
    done
  fi
  flush_console
  [ "$CURSOR" -lt "$NROWS" ] || break
  if [ "$RUNNING" = 1 ]; then
    # exactly one row in flight: block on it (a trapped signal still interrupts wait)
    i=0
    while [ "$i" -lt "$NROWS" ] && [ "${R_STATE[i]}" != 1 ]; do i=$((i + 1)); done
    { wait "${R_PID[i]}"; } 2>/dev/null
  else
    sleep 0.1
  fi
  POLL=$((POLL + 1))
done

# With more than one worker, records were appended at completion: rewrite results.tsv in inventory
# order (runner records first, then any foreign lines a row wrote itself, in their original order).
# At one worker the file is already in inventory order and its bytes are left alone.
if [ "$WORKERS" -gt 1 ]; then
  RT="$RUND/.results.tmp"
  : > "$RT"
  i=0
  while [ "$i" -lt "$NROWS" ]; do
    [ -n "${R_REC[i]}" ] && printf '%s\n' "${R_REC[i]}" >> "$RT"
    i=$((i + 1))
  done
  USED=" "
  while IFS= read -r line || [ -n "$line" ]; do
    found=0; i=0
    while [ "$i" -lt "$NROWS" ]; do
      case "$USED" in *" $i "*) ;; *)
        if [ -n "${R_REC[i]}" ] && [ "$line" = "${R_REC[i]}" ]; then USED="$USED$i "; found=1; break; fi ;;
      esac
      i=$((i + 1))
    done
    [ "$found" = 1 ] || printf '%s\n' "$line" >> "$RT"
  done < "$RESULTS"
  mv "$RT" "$RESULTS"
fi

# Reconcile inventory against records; every violation is a visible line and exit 3.
CL="$RUND/.checks"
for f in "$CHECKS_DIR"/*.sh; do [ -f "$f" ] && echo "${f##*/}"; done > "$CL"
if [ "$SHARD_SET" = 1 ]; then
  # only the rows this shard selected are expected; a producer owned by another shard still has a record
  : > "$RUND/.selected"
  pk=0
  while [ "$pk" -lt "$PLAN_N" ]; do
    [ "${PLAN_SEL[pk]}" = 1 ] && printf '%s\n' "${PLAN_ID[pk]}" >> "$RUND/.selected"
    pk=$((pk + 1))
  done
  awk -v lane="$LANE" -v run_id="$RUN_ID" -v inv="$INV" -v res="$RESULTS" -v chk="$CL" -v selected="$RUND/.selected" \
    -f scripts/lib/reconcile.awk | sort -u > "$RUND/reconcile.txt"
else
  awk -v lane="$LANE" -v run_id="$RUN_ID" -v inv="$INV" -v res="$RESULTS" -v chk="$CL" \
    -f scripts/lib/reconcile.awk | sort -u > "$RUND/reconcile.txt"
fi
RECON=$(grep -c . "$RUND/reconcile.txt")
cat "$RUND/reconcile.txt"

[ -f "$RUND/timing.txt" ] && {
  printf 'SLOWEST: '
  sort -t "$(printf '\t')" -k3,3nr -k1,1 "$RUND/timing.txt" | head -n 5 |
    awk -F'\t' '{ printf "%s%s %ss", (NR > 1 ? ", " : ""), $1, $3 } END { print "" }'
}
if [ "$SHARD_SET" = 1 ]; then
  printf 'RUN-COMPLETE shard=%s/%s assigned=%s run=%s passed=%s\n' "$SHARD_I" "$SHARD_N" "$A" "$N" "$P" >> "$RESULTS"
else
  printf 'RUN-COMPLETE required=%s passed=%s\n' "$N" "$P" >> "$RESULTS"
fi
DONE=1
# D-42: each claim's rung and not-tested list, never a bare "works" line (written by claim-check only after it passed)
[ -f "$CHECK_OUT/claim-summary.txt" ] && cat "$CHECK_OUT/claim-summary.txt"

if [ "$RECON" -gt 0 ]; then CODE=3; elif [ "$EF" -gt 0 ]; then CODE=2; elif [ "$FF" -gt 0 ]; then CODE=1; else CODE=0; fi
if [ "$CODE" -eq 0 ]; then V=PASS; else V=FAIL; fi
if [ "$SHARD_SET" = 1 ]; then
  echo "CHECK RESULT: $V (shard=$SHARD_I/$SHARD_N assigned=$A run=$N passed=$P, $M controls, lane=$LANE) run=$RUN_ID"
else
  echo "CHECK RESULT: $V ($P/$N required, $M controls, lane=$LANE) run=$RUN_ID"
fi
exit "$CODE"
