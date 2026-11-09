#!/bin/bash
# scripts/lib/run-row.sh - sourced by scripts/check.sh (a helper, not a check).
# Stock macOS has no timeout binary, so the row runs as a background child and a
# watchdog subshell enforces the limit. `wait $pid` (never a foreground child) lets a
# trapped TERM/INT fire promptly (research Pitfall 1). The watchdog touches a marker file
# BEFORE it sends TERM, so a timeout is told apart from a child failure (Pitfall 2).
#
# kill_tree PID          TERM a process and its descendants (children listed first,
#                        parent signalled first so it cannot spawn replacements).
# run_row SECS LOG CMD   run `/bin/bash -c CMD` with stdout+stderr to LOG, no stdin.
#                        Sets RC (exit status; 124 on timeout) and TIMEDOUT (0|1).
#                        Globals: MARK (marker path, set by the caller), CHILD, WD.

kill_tree() {
  local p=$1 kids k
  kids=$(pgrep -P "$p" 2>/dev/null)
  kill -TERM "$p" 2>/dev/null
  for k in $kids; do kill_tree "$k"; done
}

run_row() {
  local secs=$1 log=$2 cmd=$3
  rm -f "$MARK"
  TIMEDOUT=0
  /bin/bash -c "$cmd" </dev/null >"$log" 2>&1 &
  CHILD=$!
  ( sleep "$secs"; : >"$MARK"; kill_tree "$CHILD"; sleep 1; kill -KILL "$CHILD" ) >/dev/null 2>&1 &
  WD=$!
  { wait "$CHILD"; } 2>/dev/null
  RC=$?
  kill_tree "$WD"
  { wait "$WD"; } 2>/dev/null
  CHILD=""
  WD=""
  if [ -e "$MARK" ]; then
    rm -f "$MARK"
    RC=124
    TIMEDOUT=1
  fi
}
