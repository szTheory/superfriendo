#!/bin/bash
# scripts/lane-budget.sh - a plan-level budget gate, not a check row (H8 made enforceable; checker W7).
# Usage: scripts/lane-budget.sh --plan ID [--mode idle|loaded] [--ceiling-s N] [--from-log FILE] [--uptime-from FILE]
# Runs `/usr/bin/time -p scripts/check.sh --lane required`, copies its output and the time output to
# build/lane-budget/ID.log (git-ignored, so the tree hash does not change) and to stdout, and compares the
# measured `real` seconds with the ceiling of plan ID in checks/lane-budget.tsv: the idle ceiling when the
# 1-minute load average is below half of hw.ncpu, else the loaded ceiling (`--mode` forces one).
# Prints the uptime line, then
#   BUDGET plan=ID real=S load1=L ncpu=N mode=idle|loaded ceiling=S verdict=ok|over
# Exit: 0 verdict ok and the lane printed a line starting `CHECK RESULT: PASS`; 1 the lane did not pass or the
# verdict is over; 2 usage, a plan id with no budget row, or a value that did not parse. Parsing is strict and
# fails closed: when `real`, the 1-minute load or hw.ncpu does not parse, the script prints
# `BUDGET-ERROR: real unparsed` (or `load1 unparsed`, `ncpu unparsed`), prints no BUDGET line and exits 2, so an
# unparsed value is never `verdict=ok`.
# Self-test options, used only by the acceptance criteria of plan 02-01 and never by a plan's lane gate:
#   --ceiling-s N      replace the table ceiling with N seconds (the plan row must still exist)
#   --from-log FILE    parse FILE (a log of an earlier run) instead of running the lane; ID.log is not rewritten
#   --uptime-from FILE read the uptime text from FILE instead of running `uptime`
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

usage() {
  echo "usage: lane-budget.sh --plan ID [--mode idle|loaded] [--ceiling-s N] [--from-log FILE] [--uptime-from FILE]" >&2
  exit 2
}

PLAN="" MODE="" CEIL="" FROMLOG="" UPFROM=""
while [ $# -gt 0 ]; do
  case "$1" in
    --plan) [ $# -ge 2 ] || usage; PLAN=$2; shift 2 ;;
    --mode) [ $# -ge 2 ] || usage; MODE=$2; shift 2 ;;
    --ceiling-s) [ $# -ge 2 ] || usage; CEIL=$2; shift 2 ;;
    --from-log) [ $# -ge 2 ] || usage; FROMLOG=$2; shift 2 ;;
    --uptime-from) [ $# -ge 2 ] || usage; UPFROM=$2; shift 2 ;;
    *) usage ;;
  esac
done
[ -n "$PLAN" ] || usage
case "$MODE" in ""|idle|loaded) ;; *) usage ;; esac
if [ -n "$CEIL" ]; then
  printf '%s' "$CEIL" | grep -Eq '^[0-9]+(\.[0-9]+)?$' || usage
fi

TABLE=checks/lane-budget.tsv
[ -f "$TABLE" ] || { echo "ENV: $TABLE is missing" >&2; exit 2; }
ROW=$(awk -F'\t' -v p="$PLAN" '/^#/ || NF == 0 { next } $1 == "plan" { next } $1 == p { print $2 "\t" $3; exit }' "$TABLE")
if [ -z "$ROW" ]; then
  echo "lane-budget: plan $PLAN has no row in $TABLE" >&2
  exit 2
fi
IDLE_S=${ROW%%	*}
LOADED_S=${ROW#*	}

# uptime text: from the option file or the machine
if [ -n "$UPFROM" ]; then
  [ -f "$UPFROM" ] || { echo "ENV: $UPFROM is missing" >&2; exit 2; }
  UP=$(cat "$UPFROM")
else
  UP=$(uptime 2>/dev/null)
fi
echo "uptime: $UP"

LOG=build/lane-budget/$PLAN.log
if [ -n "$FROMLOG" ]; then
  [ -f "$FROMLOG" ] || { echo "ENV: $FROMLOG is missing" >&2; exit 2; }
  LOG=$FROMLOG
else
  mkdir -p build/lane-budget || exit 2
  /usr/bin/time -p /bin/bash scripts/check.sh --lane required > "$LOG" 2>&1
  cat "$LOG"
fi

# strict parsing; every failure is exit 2 with no BUDGET line
REAL=$(awk '/^real [0-9]+([.][0-9]+)?$/ { print $2; exit }' "$LOG")
if [ -z "$REAL" ]; then echo "BUDGET-ERROR: real unparsed"; exit 2; fi
LOAD1=$(printf '%s\n' "$UP" | awk '{
  i = index($0, "load average")
  if (i == 0) exit
  r = substr($0, i)
  sub(/^load averages?:? */, "", r)
  split(r, a, /[ ,]+/)
  print a[1]
  exit
}')
if ! printf '%s' "$LOAD1" | grep -Eq '^[0-9]+(\.[0-9]+)?$'; then echo "BUDGET-ERROR: load1 unparsed"; exit 2; fi
NCPU=$(sysctl -n hw.ncpu 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null)
if ! printf '%s' "$NCPU" | grep -Eq '^[1-9][0-9]*$'; then echo "BUDGET-ERROR: ncpu unparsed"; exit 2; fi

if [ -z "$MODE" ]; then
  if awk -v l="$LOAD1" -v n="$NCPU" 'BEGIN { exit !(l < n / 2) }'; then MODE=idle; else MODE=loaded; fi
fi
if [ -z "$CEIL" ]; then
  if [ "$MODE" = idle ]; then CEIL=$IDLE_S; else CEIL=$LOADED_S; fi
fi
if awk -v r="$REAL" -v c="$CEIL" 'BEGIN { exit !(r <= c) }'; then VERDICT=ok; else VERDICT=over; fi

PASSLINE=$(grep -E '^CHECK RESULT: PASS' "$LOG" | head -n 1)
SLOW=$(grep -E '^SLOWEST:' "$LOG" | head -n 1)
[ -n "$SLOW" ] && echo "$SLOW"
echo "BUDGET plan=$PLAN real=$REAL load1=$LOAD1 ncpu=$NCPU mode=$MODE ceiling=$CEIL verdict=$VERDICT"
if [ -z "$PASSLINE" ]; then
  echo "lane-budget: the required lane did not print a line starting 'CHECK RESULT: PASS' (see the lane output above)" >&2
  exit 1
fi
[ "$VERDICT" = ok ] || exit 1
exit 0
