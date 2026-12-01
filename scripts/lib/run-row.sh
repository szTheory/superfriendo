#!/bin/bash
# scripts/lib/run-row.sh - sourced by scripts/check.sh (a helper, not a check).
# Stock macOS has no timeout binary, so the row runs as a background child and a
# watchdog subshell enforces the limit. `wait $pid` (never a foreground child) lets a
# trapped TERM/INT fire promptly (research Pitfall 1). The watchdog touches a marker file
# BEFORE it sends TERM, so a timeout is told apart from a child failure (Pitfall 2).
#
# kill_tree PID          TERM a process and its descendants (children listed first,
#                        parent signalled first so it cannot spawn replacements).
# stop_row PID           TERM the group, wait up to 1 s, KILL it (cancel and exit handlers).
# kill_group PID SIG     signal the row's process group (each row leads its own group, so
#                        PID is the group id), then TERM the tree as a fallback (WR-06).
# run_row SECS LOG CMD [MARKFILE [PIDFILE]]
#                        run `/bin/bash -c CMD` with stdout+stderr to LOG, no stdin.
#                        Sets RC (exit status; 124 on timeout) and TIMEDOUT (0|1).
#                        MARKFILE is this call's timeout marker (default: the global MARK, which
#                        scripts/phase4-runtime.sh sets). PIDFILE, when given, receives the row's
#                        group id at once and "GROUP WATCHDOG" when the watchdog is known, so a
#                        parent can still find the row after its job subshell is gone.
#                        Globals: CHILD, WD (variables of the calling shell, cleared on return).

kill_tree() {
  local p=$1 kids k
  kids=$(pgrep -P "$p" 2>/dev/null)
  kill -TERM "$p" 2>/dev/null
  for k in $kids; do kill_tree "$k"; done
}

kill_group() {
  kill -"$2" -- "-$1" 2>/dev/null
  [ "$2" != TERM ] || kill_tree "$1"
}

stop_row() {  # PID : TERM the row's group, give it up to 1 s to leave, then KILL what is left
  local i=0
  kill_group "$1" TERM
  while kill -0 -- "-$1" 2>/dev/null && [ "$i" -lt 10 ]; do sleep 0.1; i=$((i + 1)); done
  kill_group "$1" KILL
}

run_row() {
  local secs=$1 log=$2 cmd=$3 mark=${4:-${MARK:-}} pidf=${5:-}
  rm -f "$mark"
  TIMEDOUT=0
  # Job control gives each background job its own process group (pgid = its pid); the row is
  # signalled as a group so a descendant that ignores TERM, or one forked after a pgrep snapshot,
  # cannot outlive it. The watchdog gets a group of its own too, so the row's kill never hits it.
  # bash can print a harmless "child setpgid" race notice on its own stderr; the braces drop it
  # (the group is then set by the other side of the fork, and kill_group falls back to the tree).
  set -m
  { /bin/bash -c "$cmd" </dev/null >"$log" 2>&1 & } 2>/dev/null
  CHILD=$!
  [ -z "$pidf" ] || echo "$CHILD" > "$pidf"
  { ( sleep "$secs"; : >"$mark"; kill_group "$CHILD" TERM; sleep 1; kill_group "$CHILD" KILL; kill -KILL "$CHILD" ) >/dev/null 2>&1 & } 2>/dev/null
  WD=$!
  [ -z "$pidf" ] || echo "$CHILD $WD" > "$pidf"
  set +m
  { wait "$CHILD"; } 2>/dev/null
  RC=$?
  # The direct child may have died on TERM while a descendant ignored it: the group gets KILL
  # at once on a timeout, before the watchdog is stopped, so no survivor races the next row.
  [ ! -e "$mark" ] || kill_group "$CHILD" KILL
  kill_tree "$WD"
  { wait "$WD"; } 2>/dev/null
  CHILD=""
  WD=""
  if [ -e "$mark" ]; then
    rm -f "$mark"
    RC=124
    TIMEDOUT=1
  fi
}
