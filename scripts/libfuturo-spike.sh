#!/bin/bash
# scripts/libfuturo-spike.sh --impl c|rust --route imported|corrosion [--prefix MOVED_PREFIX]
#                            [--libfuturo PATH] [--timeout-s N]
# Gate 2a (D-06): does a language's build hook fit libfuturo's own canonical command? The hook is added
# ONLY inside a scratch `git clone --local` of libfuturo under a temp dir; the owner's libfuturo checkout is
# never edited, nothing is committed there and nothing is pushed anywhere (G6 stays closed, T-01-30). The
# owner's checkout is fingerprinted at run start (HEAD plus the sha256 of `git status --porcelain`) and again
# on EVERY exit path by an EXIT trap; a change is `FAIL-REASON: spike.owner-checkout-changed`, exit 1.
# This is not a check row: libfuturo's first configure fetches its own pinned sources over the network, and
# D-09 forbids network inside the canonical check.
#
# Plan 01-13 implements `--impl c --route imported`: the C17 baseline. The hook is a block appended to the
# scratch CMakeLists.txt that does find_package(xkq CONFIG REQUIRED NO_DEFAULT_PATH PATHS PREFIX), builds a
# tiny create/destroy probe linked to xkq::xkq and registers it with plain add_test (libfuturo's own
# add_required_consumer_test would add the probe to its required-test manifest and fail its manifest
# comparison, which is itself recorded). The Rust routes arrive with plan 01-16 (exit 2 here).
#
# With --prefix omitted the script runs checks/gen-l0-repro.sh and checks/build-relocate.sh into a fresh temp
# CHECK_OUT (so it never depends on build/check, which every scripts/check.sh run wipes) and uses that run's
# prefix-moved.
#
# Output: build/spike/libfuturo-IMPL-ROUTE.txt (key=value, written on every path after the first fingerprint):
#   owner_head_before owner_status_sha256_before impl route measured=yes|no-network|no toolchain_required
#   toolchain_declined route_built hook_probe_ctest_exit cmake_lines_added cmake_lines_removed probe_c_lines
#   network_fetches_new hash_pin libfuturo_check_exit wall_s findings machine_load_start machine_load_end
#   owner_head_after owner_status_sha256_after owner_checkout_unchanged=yes|no
# plus build/spike/libfuturo-IMPL-ROUTE.log (tail of libfuturo's own output). When the guard trips it also writes
# owner_head_moved, owner_status_changed and owner_commits_during_run as diagnosis. The guard cannot tell this
# script from another person or session working in the owner's checkout while a run takes minutes: a trip is never
# accepted as a pass, the run is repeated.
# Exit: 0 measured (a failing libfuturo check is a recorded finding, not a script failure), 1 spike.owner-checkout-changed
# or spike.prefix, 2 environment, usage, or measured=no-network.
# Tokens: spike.owner-checkout-changed spike.prefix. Stock macOS bash 3.2.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

LF=/Users/jon/projects/libfuturo
IMPL="" ROUTE="" PREFIX="" TMO=2400
usage() {
  echo "usage: libfuturo-spike.sh --impl c|rust --route imported|corrosion [--prefix MOVED_PREFIX] [--libfuturo PATH] [--timeout-s N]" >&2
  exit 2
}
while [ $# -gt 0 ]; do
  [ $# -ge 2 ] || usage
  case "$1" in
    --impl) IMPL=$2 ;;
    --route) ROUTE=$2 ;;
    --prefix) PREFIX=$2 ;;
    --libfuturo) LF=$2 ;;
    --timeout-s) TMO=$2 ;;
    *) usage ;;
  esac
  shift 2
done
case "$IMPL" in c|rust) ;; *) usage ;; esac
case "$ROUTE" in imported|corrosion) ;; *) usage ;; esac
case "$TMO" in ""|*[!0-9]*) usage ;; esac
if [ "$IMPL" != c ] || [ "$ROUTE" != imported ]; then
  echo "ENV: only --impl c --route imported is implemented by plan 01-13; the Rust routes arrive with plan 01-16" >&2
  exit 2
fi
[ -d "$LF" ] && git -C "$LF" rev-parse --git-dir >/dev/null 2>&1 || { echo "ENV: $LF is not a git checkout (use --libfuturo PATH)" >&2; exit 2; }
command -v cmake >/dev/null 2>&1 || { echo "ENV: cmake not found; install CMake 3.25 or newer" >&2; exit 2; }
if [ -x /sbin/sha256sum ]; then SHA=/sbin/sha256sum; elif command -v shasum >/dev/null 2>&1; then SHA="shasum -a 256"
else echo "ENV: no sha256 tool" >&2; exit 2; fi
if [ -n "$PREFIX" ]; then
  [ -f "$PREFIX/lib/cmake/xkq/xkqConfig.cmake" ] || { echo "ENV: --prefix $PREFIX holds no lib/cmake/xkq/xkqConfig.cmake" >&2; exit 2; }
  PREFIX=$(cd "$PREFIX" && pwd -P) || exit 2
fi

now_ns() {
  local t
  t=$(/bin/date +%s%N 2>/dev/null)
  case "$t" in
    ''|*[!0-9]*) t=$(perl -MTime::HiRes=time -e 'printf "%.0f\n", time() * 1e9' 2>/dev/null) ;;
  esac
  printf '%s\n' "$t"
}
load1() { sysctl -n vm.loadavg 2>/dev/null | awk '{ print $2 }'; }
kill_tree() {
  local p=$1 kids k
  kids=$(pgrep -P "$p" 2>/dev/null)
  kill -TERM "$p" 2>/dev/null
  for k in $kids; do kill_tree "$k"; done
}

# Read-only fingerprint of the owner's checkout. --no-optional-locks keeps `git status` from refreshing the
# index of a repository this script does not own.
fp_head() { git -C "$LF" rev-parse HEAD 2>/dev/null; }
fp_status() { git -C "$LF" --no-optional-locks status --porcelain 2>/dev/null | $SHA | cut -d' ' -f1; }

HEAD_BEFORE=$(fp_head)
STATUS_BEFORE=$(fp_status)
[ -n "$HEAD_BEFORE" ] && [ -n "$STATUS_BEFORE" ] || { echo "ENV: cannot fingerprint $LF" >&2; exit 2; }

TMPW=$(mktemp -d "${TMPDIR:-/tmp}/xkq-spike.XXXXXX") || exit 2
SCRATCH="$TMPW/scratch"
KVF="$TMPW/kv.txt"
: > "$KVF"
OUTD="$ROOT/build/spike"
OUTF="$OUTD/libfuturo-$IMPL-$ROUTE.txt"
LOGF="$OUTD/libfuturo-$IMPL-$ROUTE.log"
MEASURED=no
EXIT_RC=0
WATCHDOG=""
kv() { printf '%s=%s\n' "$1" "$(printf '%s' "$2" | tr '\t\n' '  ')" >> "$KVF"; }

finalize() {  # every exit path: re-fingerprint the owner's checkout, write the output file, delete the scratch
  local rc=$? head_after status_after unchanged=yes
  [ -n "$WATCHDOG" ] && kill_tree "$WATCHDOG" 2>/dev/null
  [ "$rc" -ne 0 ] && EXIT_RC=$rc
  head_after=$(fp_head)
  status_after=$(fp_status)
  [ "$head_after" = "$HEAD_BEFORE" ] && [ "$status_after" = "$STATUS_BEFORE" ] || unchanged=no
  mkdir -p "$OUTD"
  {
    printf 'owner_head_before=%s\n' "$HEAD_BEFORE"
    printf 'owner_status_sha256_before=%s\n' "$STATUS_BEFORE"
    printf 'impl=%s\n' "$IMPL"
    printf 'route=%s\n' "$ROUTE"
    printf 'measured=%s\n' "$MEASURED"
    cat "$KVF"
    printf 'owner_head_after=%s\n' "$head_after"
    printf 'owner_status_sha256_after=%s\n' "$status_after"
    printf 'owner_checkout_unchanged=%s\n' "$unchanged"
    if [ "$unchanged" = no ]; then
      # Diagnosis only, never a pass: this script runs no git command that writes to the owner's checkout, so a
      # difference means somebody else changed it during the run. The commit count shows whether HEAD moved.
      printf 'owner_head_moved=%s\n' "$([ "$head_after" = "$HEAD_BEFORE" ] && echo no || echo yes)"
      printf 'owner_status_changed=%s\n' "$([ "$status_after" = "$STATUS_BEFORE" ] && echo no || echo yes)"
      printf 'owner_commits_during_run=%s\n' "$(git -C "$LF" rev-list --count "$HEAD_BEFORE..$head_after" 2>/dev/null || echo unknown)"
    fi
  } | grep -v '^$' > "$OUTF"
  case "$SCRATCH" in "${TMPDIR:-/tmp}"/xkq-spike.*/scratch) rm -rf "$SCRATCH" ;; esac
  case "$TMPW" in "${TMPDIR:-/tmp}"/xkq-spike.*) rm -rf "$TMPW" ;; esac
  if [ "$unchanged" = no ]; then
    echo "FAIL-REASON: spike.owner-checkout-changed the owner's libfuturo checkout HEAD or status differs from the start of the run"
    exit 1
  fi
  exit "$EXIT_RC"
}
trap finalize EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

kv toolchain_required none
kv toolchain_declined no
LOAD_START=$(load1)

# ---- the prefix the hook consumes ---------------------------------------------------------------------------
if [ -z "$PREFIX" ]; then
  REL="$TMPW/relocate"
  mkdir -p "$REL" || exit 2
  echo "libfuturo-spike: building the relocated prefix with checks/build-relocate.sh into a fresh temp CHECK_OUT"
  if ! CHECK_OUT="$REL" /bin/bash checks/gen-l0-repro.sh > "$TMPW/gen.log" 2>&1 ||
     ! CHECK_OUT="$REL" /bin/bash checks/build-relocate.sh > "$TMPW/relocate.log" 2>&1; then
    tail -n 12 "$TMPW/gen.log" "$TMPW/relocate.log" 2>/dev/null | sed 's/^/  | /'
    kv findings prefix-build-failed
    echo "FAIL-REASON: spike.prefix the relocated prefix could not be built"
    EXIT_RC=1
    exit 1
  fi
  PREFIX="$REL/prefix-moved"
  kv prefix_source "built by checks/build-relocate.sh into a fresh temp CHECK_OUT (prefix-moved)"
else
  kv prefix_source "given by --prefix"
fi
PLIB="$PREFIX/lib/libxkq.a"
LIBSHA=$([ -f "$PLIB" ] && $SHA < "$PLIB" | cut -d' ' -f1)

# ---- network: libfuturo's own first configure fetches its pinned sources -----------------------------------------
NESTURBATOR_URL=https://github.com/szTheory/nesturbator.git
if ! git -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=20 ls-remote "$NESTURBATOR_URL" HEAD > "$TMPW/net.log" 2>&1; then
  MEASURED=no-network
  kv findings gate2a-unmeasured
  kv note "gate 2a C17 baseline not measured: network unavailable"
  EXIT_RC=2
  exit 2
fi

# ---- scratch clone and hook ---------------------------------------------------------------------------------------
git clone --local --quiet "$LF" "$SCRATCH" > "$TMPW/clone.log" 2>&1 || { tail -n 5 "$TMPW/clone.log" >&2; echo "ENV: git clone --local failed" >&2; EXIT_RC=2; exit 2; }
case "$(git -C "$SCRATCH" rev-parse --show-toplevel 2>/dev/null)" in
  "$SCRATCH"|"$(cd "$SCRATCH" && pwd -P)") ;;
  *) echo "ENV: scratch clone is not where it should be" >&2; EXIT_RC=2; exit 2 ;;
esac
cat > "$SCRATCH/xkq_probe.c" <<'PROBE'
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <xkq/xkq.h>

static void *probe_alloc(void *ctx, uint32_t bytes) { (void)ctx; return malloc(bytes); }
static void probe_free(void *ctx, void *ptr, uint32_t bytes) { (void)ctx; (void)bytes; free(ptr); }

int main(void) {
  xkq_allocator alloc = {0, probe_alloc, probe_free};
  xkq_machine *machine = 0;
  const char *refusal = 0;
  if (xkq_create("diag-l0", &alloc, &machine, &refusal) != XKQ_OK) return 1;
  if (xkq_destroy(&machine) != XKQ_OK || machine != 0) return 2;
  puts("xkq_probe: create and destroy ok");
  return 0;
}
PROBE
{
  echo ''
  echo '# gate 2a C17 baseline hook (scratch clone only)'
  echo "find_package(xkq CONFIG REQUIRED NO_DEFAULT_PATH PATHS \"$PREFIX\")"
  echo 'add_executable(xkq_probe xkq_probe.c)'
  echo 'target_link_libraries(xkq_probe PRIVATE xkq::xkq)'
  echo 'add_test(NAME xkq_build_probe COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target xkq_probe)'
  echo 'add_test(NAME xkq_probe COMMAND xkq_probe)'
  echo 'set_tests_properties(xkq_probe PROPERTIES DEPENDS xkq_build_probe)'
} >> "$SCRATCH/CMakeLists.txt"
# The hook's own lines, counted before libfuturo's command runs: added lines minus the blank separator.
NUMSTAT=$(git -C "$SCRATCH" diff --numstat)
ADDED=$(printf '%s\n' "$NUMSTAT" | awk -F'\t' '{ a += $1 } END { print a + 0 }')
REMOVED=$(printf '%s\n' "$NUMSTAT" | awk -F'\t' '{ r += $2 } END { print r + 0 }')
kv cmake_lines_added "$((ADDED - 1))"
kv cmake_lines_removed "$REMOVED"
kv probe_c_lines "$(wc -l < "$SCRATCH/xkq_probe.c" | tr -d ' ')"
kv network_fetches_new 0
kv hash_pin "no new fetch on this route: the hook consumes the relocated prefix's libxkq.a (sha256 ${LIBSHA:-unknown}); libfuturo's own pinned nesturbator fetch (commit 2338608ab184f040620a30d17756f5e06a42d4e3) and its other pins are pre-existing and unchanged"

# ---- libfuturo's canonical command in the scratch clone, bounded ---------------------------------------------------
MARK="$TMPW/timeout-mark"
CLOG="$TMPW/libfuturo-check.log"
echo "libfuturo-spike: running libfuturo scripts/check.sh in the scratch clone (timeout ${TMO}s)"
S=$(now_ns)
( cd "$SCRATCH" && exec /bin/bash ./scripts/check.sh ) < /dev/null > "$CLOG" 2>&1 &
CHILD=$!
( sleep "$TMO"; : > "$MARK"; kill_tree "$CHILD"; sleep 2; kill -KILL "$CHILD" ) > /dev/null 2>&1 &
WATCHDOG=$!
{ wait "$CHILD"; } 2>/dev/null
CRC=$?
kill_tree "$WATCHDOG" 2>/dev/null
{ wait "$WATCHDOG"; } 2>/dev/null
WATCHDOG=""
E=$(now_ns)
[ -e "$MARK" ] && CRC=124
kv wall_s "$(awk -v ms="$(( (E - S) / 1000000 ))" 'BEGIN { printf "%.1f", ms / 1000 }')"
mkdir -p "$OUTD"
tail -n 200 "$CLOG" > "$LOGF"

# configure failed for lack of network: the documented no-network outcome, not a finding about the hook
if [ "$CRC" != 0 ] && ! grep -q 'Running required CMake build' "$CLOG" &&
   grep -q -i -E 'could not resolve host|unable to access|failed to connect|network is unreachable|connection timed out|operation timed out|temporary failure in name resolution|connection refused|ssl connect error' "$CLOG"; then
  MEASURED=no-network
  kv findings gate2a-unmeasured
  kv note "gate 2a C17 baseline not measured: network unavailable"
  EXIT_RC=2
  exit 2
fi

MEASURED=yes
kv libfuturo_check_exit "$CRC"
PROBE_BIN=$(find "$SCRATCH/build" -name xkq_probe -type f 2>/dev/null | head -n 1)
if [ -n "$PROBE_BIN" ]; then kv route_built yes; else kv route_built no; fi
# Exercise the hook itself whatever the canonical command concluded: its build step plus the probe run.
PCTEST=absent
if [ -f "$SCRATCH/build/check/CMakeCache.txt" ]; then
  ctest --test-dir "$SCRATCH/build/check" -R '^xkq_' --no-tests=error > "$TMPW/probe-ctest.log" 2>&1
  PCTEST=$?
  tail -n 12 "$TMPW/probe-ctest.log" >> "$LOGF"
fi
kv hook_probe_ctest_exit "$PCTEST"
if [ "$CRC" != 0 ]; then
  if [ -f "$SCRATCH/build/check/ctest-output.log" ]; then kv findings gate2a-built-check-failed
  else kv findings gate2a-build-failed; fi
else
  kv findings none
fi
kv machine_load_start "$LOAD_START"
kv machine_load_end "$(load1)"
echo "libfuturo-spike: libfuturo_check_exit=$CRC route_built=$([ -n "$PROBE_BIN" ] && echo yes || echo no) hook_probe_ctest_exit=$PCTEST"
exit 0
