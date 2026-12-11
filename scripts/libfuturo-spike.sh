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
# scratch CMakeLists.txt that does find_package(superfriendo CONFIG REQUIRED NO_DEFAULT_PATH PATHS PREFIX), builds a
# tiny create/destroy probe linked to superfriendo::superfriendo and registers it with plain add_test (libfuturo's own
# add_required_consumer_test would add the probe to its required-test manifest and fail its manifest
# comparison, which is itself recorded).
# Plan 01-16 adds the two Rust routes (both only inside the scratch clone, both with the pinned repo-local
# toolchain from scripts/lib/rust-env.sh, cargo always --locked --offline with an absolute --target-dir outside rs/):
#   --impl rust --route imported   an add_custom_command runs cargo against this repo's rs/ workspace and an
#                                  IMPORTED STATIC target wraps the staticlib plus include/ (primary route)
#   --impl rust --route corrosion  FetchContent of Corrosion 0.6.1 pinned to a 40-hex commit, then
#                                  corrosion_import_crate for superfriendo-facade (an extra network fetch, recorded)
# `--impl c --route corrosion` is not defined (exit 2). A Rust route needs no relocated prefix.
#
# With --prefix omitted the script runs checks/gen-l0-repro.sh and checks/build-relocate.sh into a fresh temp
# CHECK_OUT (so it never depends on build/check, which every scripts/check.sh run wipes) and uses that run's
# prefix-moved.
#
# Output: build/spike/libfuturo-IMPL-ROUTE.txt (key=value, written on every path after the first fingerprint):
#   owner_head_before owner_status_sha256_before impl route measured=yes|no-network|no toolchain_required
#   toolchain_declined route_built hook_probe_ctest_exit cmake_lines_added cmake_lines_removed probe_c_lines
#   network_fetches_new hash_pin staticlib_sha256 rustc_version libfuturo_check_exit wall_s findings
#   machine_load_start machine_load_end
#   owner_head_after owner_status_sha256_after owner_checkout_unchanged=yes|no
# plus build/spike/libfuturo-IMPL-ROUTE.log (tail of libfuturo's own output). When the guard trips it also writes
# owner_head_moved, owner_status_changed and owner_commits_during_run as diagnosis. The guard cannot tell this
# script from another person or session working in the owner's checkout while a run takes minutes: a trip is never
# accepted as a pass, the run is repeated.
# `toolchain_required` lists every toolchain, component and target the route needs; `toolchain_declined` is yes when any
# listed item is absent from what docs/decisions/G1-toolchain.md accepted (declined or never accepted), no otherwise;
# both are written on every path. `route_built` is yes when the probe linked against the route's library was built.
# findings: none | gate2a-built-check-failed (the hook built, libfuturo's check failed) | gate2a-build-failed (the hook did
# not build) | gate2a-unmeasured (no network). A finding is a recorded fact, never a veto by itself (D-06).
# Exit: 0 measured (a failing libfuturo check is a recorded finding, not a script failure), 1 spike.owner-checkout-changed
# or spike.prefix, 2 environment, usage, or measured=no-network.
# Tokens: spike.owner-checkout-changed spike.prefix. Stock macOS bash 3.2.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

LF=${LF:-$HOME/projects/libfuturo}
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
if [ "$IMPL" = c ] && [ "$ROUTE" != imported ]; then
  echo "ENV: --impl c has only the imported route; the corrosion route exists for --impl rust" >&2
  exit 2
fi
[ -d "$LF" ] && git -C "$LF" rev-parse --git-dir >/dev/null 2>&1 || { echo "ENV: $LF is not a git checkout (use --libfuturo PATH)" >&2; exit 2; }
command -v cmake >/dev/null 2>&1 || { echo "ENV: cmake not found; install CMake 3.25 or newer" >&2; exit 2; }
if [ -x /sbin/sha256sum ]; then SHA=/sbin/sha256sum; elif command -v shasum >/dev/null 2>&1; then SHA="shasum -a 256"
else echo "ENV: no sha256 tool" >&2; exit 2; fi
if [ -n "$PREFIX" ]; then
  [ -f "$PREFIX/lib/cmake/superfriendo/superfriendoConfig.cmake" ] || { echo "ENV: --prefix $PREFIX holds no lib/cmake/superfriendo/superfriendoConfig.cmake" >&2; exit 2; }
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

TMPW=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-spike.XXXXXX") || exit 2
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
  case "$SCRATCH" in "${TMPDIR:-/tmp}"/superfriendo-spike.*/scratch) rm -rf "$SCRATCH" ;; esac
  case "$TMPW" in "${TMPDIR:-/tmp}"/superfriendo-spike.*) rm -rf "$TMPW" ;; esac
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

LOAD_START=$(load1)
CORROSION_COMMIT=1499b14e4906a2890f5cee1547c8848db261753d   # commit of the corrosion-rs/corrosion v0.6.1 tag, resolved once with git ls-remote
CORROSION_URL=https://github.com/corrosion-rs/corrosion.git

# ---- toolchain facts, written on every path, before anything can fail -----------------------------------------------
# toolchain_declined=yes when any item the route needs is absent from what the G1 record accepted.
G1=docs/decisions/G1-toolchain.md
g1_value() { awk -v k="$1=" 'index($0, k) == 1 { print substr($0, length(k) + 1); exit }' "$G1" 2>/dev/null; }
if [ "$IMPL" = c ]; then
  kv toolchain_required none
  kv toolchain_declined no
else
  RS_PIN=$(awk -F'"' '/^channel[[:space:]]*=/ { print $2; exit }' rs/rust-toolchain.toml 2>/dev/null)
  RS_REQ="rust-${RS_PIN:-unknown},cargo,rust-std-host"
  kv toolchain_required "$RS_REQ"
  G1_DECISION=$(g1_value decision)
  G1_CHANNEL=$(g1_value rust_channel)
  RS_DECLINED=yes
  if [ "$G1_DECISION" = accepted ] && [ -n "$G1_CHANNEL" ] && [ "$G1_CHANNEL" = "$RS_PIN" ]; then
    # the accepted shape (G1 record, Decision): minimal profile (rustc, cargo, rust-std host) plus clippy, rustfmt, wasm32v1-none
    RS_DECLINED=no
    for item in $(printf '%s' "$RS_REQ" | tr ',' ' '); do
      case "$item" in
        rust-"$G1_CHANNEL"|cargo|rust-std-host|clippy|rustfmt|rust-std-wasm32v1-none) ;;
        *) RS_DECLINED=yes ;;
      esac
    done
  fi
  kv toolchain_declined "$RS_DECLINED"
  if [ "$IMPL" = rust ] && [ "$ROUTE" = corrosion ]; then
    kv source_fetch "Corrosion v0.6.1 from $CORROSION_URL pinned to commit $CORROSION_COMMIT (a CMake module, not a toolchain)"
  fi
  if [ "$RS_DECLINED" = yes ]; then
    kv note "the route needs a toolchain the G1 record did not accept (decision=${G1_DECISION:-absent}); nothing was run"
    exit 2
  fi
  if [ ! -x .toolchain/cargo/bin/cargo ]; then
    kv note "the pinned Rust toolchain is not installed in .toolchain/; run /bin/bash scripts/bootstrap-rust.sh (the owner accepted G1); nothing was run"
    exit 2
  fi
  # The pinned toolchain only, absolute homes, no auto-install; every cargo run below also passes an absolute
  # --target-dir outside rs/, and CARGO_TARGET_DIR is absolute under the ignored build/spike for any tool that reads it.
  mkdir -p "$OUTD/cargo-target-$ROUTE" || exit 2
  CARGO_TARGET_DIR="$OUTD/cargo-target-$ROUTE"
  export CARGO_TARGET_DIR
  # shellcheck source=scripts/lib/rust-env.sh
  . "$ROOT/scripts/lib/rust-env.sh" || exit 2
  kv rustc_version "$(rustc --version 2>/dev/null)"
fi

# ---- the prefix the hook consumes (C only: a Rust route consumes the staticlib and header from this repo) ----------
if [ "$IMPL" = rust ]; then
  PLIB=""; LIBSHA=""
  kv prefix_source "none: the rust routes build rs/ with cargo in the scratch build directory and use this repo's include/"
elif [ -z "$PREFIX" ]; then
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
if [ "$IMPL" = c ]; then
  PLIB="$PREFIX/lib/libsuperfriendo.a"
  LIBSHA=$([ -f "$PLIB" ] && $SHA < "$PLIB" | cut -d' ' -f1)
fi

# ---- network: libfuturo's own first configure fetches its pinned sources -----------------------------------------
NESTURBATOR_URL=https://github.com/szTheory/nesturbator.git
NET_HOSTS="$NESTURBATOR_URL"
[ "$IMPL" = rust ] && [ "$ROUTE" = corrosion ] && NET_HOSTS="$NESTURBATOR_URL $CORROSION_URL"
NET_OK=yes
for u in $NET_HOSTS; do
  git -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=20 ls-remote "$u" HEAD > "$TMPW/net.log" 2>&1 || NET_OK=no
done
if [ "$NET_OK" = no ]; then
  MEASURED=no-network
  kv findings gate2a-unmeasured
  kv note "gate 2a $IMPL $ROUTE not measured: network unavailable"
  EXIT_RC=2
  exit 2
fi

# ---- scratch clone and hook ---------------------------------------------------------------------------------------
git clone --local --quiet "$LF" "$SCRATCH" > "$TMPW/clone.log" 2>&1 || { tail -n 5 "$TMPW/clone.log" >&2; echo "ENV: git clone --local failed" >&2; EXIT_RC=2; exit 2; }
case "$(git -C "$SCRATCH" rev-parse --show-toplevel 2>/dev/null)" in
  "$SCRATCH"|"$(cd "$SCRATCH" && pwd -P)") ;;
  *) echo "ENV: scratch clone is not where it should be" >&2; EXIT_RC=2; exit 2 ;;
esac
cat > "$SCRATCH/superfriendo_probe.c" <<'PROBE'
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <superfriendo/superfriendo.h>

static void *probe_alloc(void *ctx, uint32_t bytes) { (void)ctx; return malloc(bytes); }
static void probe_free(void *ctx, void *ptr, uint32_t bytes) { (void)ctx; (void)bytes; free(ptr); }

int main(void) {
  superfriendo_allocator alloc = {0, probe_alloc, probe_free};
  superfriendo_machine *machine = 0;
  const char *refusal = 0;
  if (superfriendo_create("diag-l0", &alloc, &machine, &refusal) != SUPERFRIENDO_OK) return 1;
  if (superfriendo_destroy(&machine) != SUPERFRIENDO_OK || machine != 0) return 2;
  puts("superfriendo_probe: create and destroy ok");
  return 0;
}
PROBE
if [ "$IMPL" = c ]; then
{
  echo ''
  echo '# gate 2a C17 baseline hook (scratch clone only)'
  echo "find_package(superfriendo CONFIG REQUIRED NO_DEFAULT_PATH PATHS \"$PREFIX\")"
  echo 'add_executable(superfriendo_probe superfriendo_probe.c)'
  echo 'target_link_libraries(superfriendo_probe PRIVATE superfriendo::superfriendo)'
  echo 'add_test(NAME superfriendo_build_probe COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target superfriendo_probe)'
  echo 'add_test(NAME superfriendo_probe COMMAND superfriendo_probe)'
  echo 'set_tests_properties(superfriendo_probe PROPERTIES DEPENDS superfriendo_build_probe)'
} >> "$SCRATCH/CMakeLists.txt"
elif [ "$ROUTE" = imported ]; then
# Rust route i: the staticlib is built by cargo from THIS repo's rs/ (read only, locked, offline, absolute --target-dir in the
# scratch binary dir) and wrapped with this repo's header as an IMPORTED STATIC target. Absolute paths are written in
# because libfuturo's ctest environment is not ours to rely on.
{
  echo ''
  echo '# gate 2a Rust imported hook (scratch clone only)'
  echo 'set(SUPERFRIENDO_RS_LIB ${CMAKE_BINARY_DIR}/cargo/release/libsuperfriendo_facade.a)'
  echo 'add_custom_command(OUTPUT ${SUPERFRIENDO_RS_LIB} VERBATIM'
  echo "  COMMAND \${CMAKE_COMMAND} -E env RUSTUP_HOME=$RUSTUP_HOME CARGO_HOME=$CARGO_HOME"
  echo "          RUSTUP_TOOLCHAIN=$RUSTUP_TOOLCHAIN RUSTUP_AUTO_INSTALL=0 $CARGO_HOME/bin/cargo build --locked --offline --release"
  echo "          -p superfriendo-facade --target-dir \${CMAKE_BINARY_DIR}/cargo --manifest-path $ROOT/rs/Cargo.toml)"
  echo 'add_custom_target(superfriendo_rust_lib DEPENDS ${SUPERFRIENDO_RS_LIB})'
  echo 'add_library(superfriendo_rs STATIC IMPORTED)'
  echo "set_target_properties(superfriendo_rs PROPERTIES IMPORTED_LOCATION \${SUPERFRIENDO_RS_LIB} INTERFACE_INCLUDE_DIRECTORIES $ROOT/include)"
  echo 'add_dependencies(superfriendo_rs superfriendo_rust_lib)'
  echo 'add_executable(superfriendo_probe superfriendo_probe.c)'
  echo 'target_link_libraries(superfriendo_probe PRIVATE superfriendo_rs)'
  echo 'add_test(NAME superfriendo_build_probe COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target superfriendo_probe)'
  echo 'add_test(NAME superfriendo_probe COMMAND superfriendo_probe)'
  echo 'set_tests_properties(superfriendo_probe PROPERTIES DEPENDS superfriendo_build_probe)'
} >> "$SCRATCH/CMakeLists.txt"
else
# Rust route ii: Corrosion v0.6.1 by 40-hex commit through FetchContent, then corrosion_import_crate for superfriendo-facade with
# --frozen (locked and offline). Corrosion's own target dir lives inside the scratch binary dir.
{
  echo ''
  echo '# gate 2a Rust corrosion hook (scratch clone only)'
  echo 'include(FetchContent)'
  echo "FetchContent_Declare(Corrosion GIT_REPOSITORY $CORROSION_URL GIT_TAG $CORROSION_COMMIT)"
  echo 'FetchContent_MakeAvailable(Corrosion)'
  echo "corrosion_import_crate(MANIFEST_PATH $ROOT/rs/Cargo.toml CRATES superfriendo-facade FROZEN)"
  echo 'add_executable(superfriendo_probe superfriendo_probe.c)'
  echo "target_include_directories(superfriendo_probe PRIVATE $ROOT/include)"
  echo 'target_link_libraries(superfriendo_probe PRIVATE superfriendo_facade)'
  echo 'add_test(NAME superfriendo_build_probe COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target superfriendo_probe)'
  echo 'add_test(NAME superfriendo_probe COMMAND superfriendo_probe)'
  echo 'set_tests_properties(superfriendo_probe PROPERTIES DEPENDS superfriendo_build_probe)'
} >> "$SCRATCH/CMakeLists.txt"
fi
# The hook's own lines, counted before libfuturo's command runs: added lines minus the blank separator.
NUMSTAT=$(git -C "$SCRATCH" diff --numstat)
ADDED=$(printf '%s\n' "$NUMSTAT" | awk -F'\t' '{ a += $1 } END { print a + 0 }')
REMOVED=$(printf '%s\n' "$NUMSTAT" | awk -F'\t' '{ r += $2 } END { print r + 0 }')
kv cmake_lines_added "$((ADDED - 1))"
kv cmake_lines_removed "$REMOVED"
kv probe_c_lines "$(wc -l < "$SCRATCH/superfriendo_probe.c" | tr -d ' ')"
if [ "$IMPL" = c ]; then
  kv network_fetches_new 0
  kv hash_pin "no new fetch on this route: the hook consumes the relocated prefix's libsuperfriendo.a (sha256 ${LIBSHA:-unknown}); libfuturo's own pinned nesturbator fetch (commit 2338608ab184f040620a30d17756f5e06a42d4e3) and its other pins are pre-existing and unchanged"
elif [ "$ROUTE" = imported ]; then
  kv network_fetches_new 0   # hash_pin is written after the build, from the produced staticlib
else
  kv network_fetches_new "corrosion@$CORROSION_COMMIT"
  kv hash_pin "Corrosion is fetched by FetchContent_Declare GIT_TAG $CORROSION_COMMIT, the 40-hex commit of the v0.6.1 tag (a git commit id is a content hash of the whole tree); no unpinned fetch is added; libfuturo's own pinned fetches are pre-existing and unchanged"
fi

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
  kv note "gate 2a $IMPL $ROUTE not measured: network unavailable"
  EXIT_RC=2
  exit 2
fi

MEASURED=yes
kv libfuturo_check_exit "$CRC"
# Exercise the hook itself whatever the canonical command concluded: its build step plus the probe run. route_built is
# decided after this, because libfuturo's own command may stop before it reaches the hook's tests.
PCTEST=absent
if [ -f "$SCRATCH/build/check/CMakeCache.txt" ]; then
  ctest --test-dir "$SCRATCH/build/check" -R '^superfriendo_' --no-tests=error > "$TMPW/probe-ctest.log" 2>&1
  PCTEST=$?
  tail -n 12 "$TMPW/probe-ctest.log" >> "$LOGF"
fi
PROBE_BIN=$(find "$SCRATCH/build" -name superfriendo_probe -type f 2>/dev/null | head -n 1)
if [ -n "$PROBE_BIN" ]; then BUILT=yes; else BUILT=no; fi
kv route_built "$BUILT"
kv hook_probe_ctest_exit "$PCTEST"
if [ "$IMPL" = rust ]; then
  RSLIB=$(find "$SCRATCH/build" -name libsuperfriendo_facade.a -type f 2>/dev/null | head -n 1)
  if [ -n "$RSLIB" ]; then
    RSSHA=$($SHA < "$RSLIB" | cut -d' ' -f1)
    RSBYTES=$(wc -c < "$RSLIB" | tr -d ' ')
    kv staticlib_sha256 "$RSSHA ($RSBYTES bytes, the cargo-built libsuperfriendo_facade.a the probe linked)"
    [ "$ROUTE" = imported ] && kv hash_pin "no new fetch; the hook builds rs/ (zero crates, Cargo.lock committed, cargo --locked --offline) and links the produced staticlib sha256 $RSSHA; libfuturo's own pinned fetches are pre-existing and unchanged"
  else
    kv staticlib_sha256 "none produced"
    [ "$ROUTE" = imported ] && kv hash_pin "no staticlib was produced, so there is nothing to pin"
  fi
fi
if [ "$CRC" != 0 ]; then
  if [ "$BUILT" = yes ]; then kv findings gate2a-built-check-failed
  else kv findings gate2a-build-failed; fi
else
  kv findings none
fi
kv machine_load_start "$LOAD_START"
kv machine_load_end "$(load1)"
echo "libfuturo-spike: libfuturo_check_exit=$CRC route_built=$BUILT hook_probe_ctest_exit=$PCTEST"
exit 0
