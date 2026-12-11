#!/bin/bash
# Exercise real pair supervision with controlled workers: overlap, either worker
# failing, incomplete/reconciled results, and cancellation of both live workers.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P)
PAIR_HELPER="$ROOT/scripts/lib/identity-runs.sh"
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-identity-pair.XXXXXX")
trap 'rm -rf "$T"' EXIT
cat > "$T/runner.sh" <<'WORKER'
#!/bin/bash
set -eu
while [ $# -gt 0 ]; do
  case "$1" in --out) out=$2; shift 2 ;; *) shift ;; esac
done
name=${out##*/}; parent=${out%/*}
[ "${CMAKE_BUILD_PARALLEL_LEVEL:-}" = 1 ] || exit 8
mkdir -p "$out"
printf '%s\n' "$$" > "$parent/$name.pid"
: > "$parent/$name.started"
case "$IDENTITY_PAIR_TEST_CASE" in
  overlap)
    n=0
    while [ ! -f "$parent/a.started" ] || [ ! -f "$parent/b.started" ]; do
      n=$((n + 1)); [ "$n" -le 100 ] || exit 9
      sleep 0.01
    done ;;
  fail-a) [ "$name" != a ] || exit 1 ;;
  fail-b) [ "$name" != b ] || exit 2 ;;
  cancel) exec sleep 60 ;;
esac
if [ "$IDENTITY_PAIR_TEST_CASE" != missing-b ] || [ "$name" != b ]; then
  if [ "$IDENTITY_PAIR_TEST_CASE" = empty-b ] && [ "$name" = b ]; then
    : > "$out/run-identity.txt"
  else
    printf 'format=fixture\nworker=%s\n' "$name" > "$out/run-identity.txt"
  fi
fi
: > "$parent/$name.finished"
if [ "$IDENTITY_PAIR_TEST_CASE" = reconcile-b ] && [ "$name" = b ]; then echo 'RECONCILE E_MISSING fixture'; fi
WORKER
run_test() {
  local mode=$1 dir="$T/$1" rc=0
  mkdir -p "$dir"
  IDENTITY_PAIR_TEST_CASE=$mode /bin/bash "$PAIR_HELPER" "$T/runner.sh" fixture fixture "$dir" > "$dir/result" 2>&1 || rc=$?
  if [ "$mode" = overlap ]; then
    [ "$rc" = 0 ] && [ -f "$dir/a.finished" ] && [ -f "$dir/b.finished" ] || {
      cat "$dir/result"; echo 'CASE identity-pair.overlap FAIL'; return 1;
    }
    [ "$(cat "$dir/a/run-identity.txt")" != "$(cat "$dir/b/run-identity.txt")" ]
  else
    [ "$rc" = 1 ] && grep -q '^FAIL-REASON: identity.mini-run ' "$dir/result"
    # A failure must not leave the other worker unobserved or still running.
    [ -f "$dir/a.started" ] && [ -f "$dir/b.started" ]
    if [ "$mode" = fail-a ]; then [ -f "$dir/b.finished" ]; else [ -f "$dir/a.finished" ]; fi
  fi
  echo "CASE identity-pair.$mode ok"
}
run_test overlap
for mode in fail-a fail-b missing-b empty-b reconcile-b; do run_test "$mode"; done
mkdir -p "$T/cancel"
IDENTITY_PAIR_TEST_CASE=cancel /bin/bash "$PAIR_HELPER" "$T/runner.sh" fixture fixture "$T/cancel" > "$T/cancel/result" 2>&1 &
pair_pid=$!
n=0
while [ ! -s "$T/cancel/a.pid" ] || [ ! -s "$T/cancel/b.pid" ]; do
  n=$((n + 1)); [ "$n" -le 100 ] || { kill -TERM "$pair_pid"; exit 1; }
  sleep 0.01
done
kill -TERM "$pair_pid"
rc=0; { wait "$pair_pid"; } 2>/dev/null || rc=$?
[ "$rc" = 143 ]
for run in a b; do
  if kill -0 "$(cat "$T/cancel/$run.pid")" 2>/dev/null; then
    echo "CASE identity-pair.cancel FAIL worker $run survived"; exit 1
  fi
done
echo 'CASE identity-pair.cancel ok'

# Mini lanes deliberately have no CPU/vector logs; absent values must be emitted
# without launching a parser pipeline for each missing key.
IDENTITY_ROOT="$ROOT"
. "$ROOT/scripts/lib/identity.sh"
mkdir -p "$T/parser-bin"
cat > "$T/parser-bin/grep" <<'PARSER'
#!/bin/bash
: > "$IDENTITY_PARSE_MARK"
exec /usr/bin/grep "$@"
PARSER
chmod +x "$T/parser-bin/grep"
value=$(PATH="$T/parser-bin:$PATH" IDENTITY_PARSE_MARK="$T/parser-called" _identity_log_value "$T/absent.log" seed)
[ "$value" = missing ]
if [ -e "$T/parser-called" ]; then
  echo 'CASE identity-log.missing FAIL launched a parser for a missing log'; exit 1
fi
printf 'seed=first extra detail\nseed=second\n' > "$T/record.log"
[ "$(_identity_log_value "$T/record.log" seed)" = first ]
[ "$(_identity_log_value "$T/record.log" absent)" = missing ]
echo 'CASE identity-log.missing ok'
echo 'CASE identity-log.first-value ok'
