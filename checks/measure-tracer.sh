#!/bin/bash
# checks/measure-tracer.sh --impl c|rust - the measured-lane collector for ONE implementation column of
# the language decision record (FND-08; D-02, D-03, D-05, D-23). Writes CHECK_OUT/measure-IMPL.tsv:
#   source_tree_sha256 HASH hex scripts/tree-hash.sh at measurement start      (binding row 1)
#   worktree clean|dirty - scripts/tree-hash.sh                                  (binding row 2)
#   core_impl c|rust - nm of the measured plain libsuperfriendo.a                         (binding row 3)
#   metric value unit method                                                     (one row per (c) metric)
# The measured lane wipes build/check at its start and runs no identity-validate, so the rows above bind the
# numbers to the tree they were taken on: the script recomputes the tree hash at the end and fails with
# `FAIL-REASON: measure.tree-changed` when it moved. Facts only: no verdict is computed here; the
# pre-registered thresholds in the record judge them. It never installs anything and never uses the network.
# Prints `MEASURE required_lane_wall_s=N` for the full required-lane run it performs (record that measured
# number when sizing later timeouts and CI budgets).
#
# Method (the same for both columns):
#   skeleton LOC        non-blank lines that are not only comments in c/core and c/facade (c) or
#                       rs/core/src and rs/facade/src (rust); `//` and `/* */` are stripped, string literals
#                       that contain comment markers are not special-cased
#   clean build s       fresh build dir, configure plus build of the plain library, median of 3
#   incremental build s touch one core source, rebuild, median of 3
#   check.sh wall s     one full `scripts/check.sh --lane required --out TMP`, timed
#   timing              /bin/date +%s%N, falling back to perl Time::HiRes; the machine load average is
#                       recorded with every timed number because a loaded machine makes one sample noise
# --impl rust sets CARGO_TARGET_DIR to the absolute CHECK_OUT/cargo-target and sources scripts/lib/rust-env.sh
# (plan 01-14) before any configure, build or nested run; exit 2 naming scripts/bootstrap-rust.sh when the helper
# or the pinned toolchain is absent. No cargo run it causes writes under rs/.
# Both impls export SUPERFRIENDO_CORE_IMPL=IMPL before every configure, build and nested check.sh run, so neither column
# can silently measure the default core; the detected core must match (`measure.impl-mismatch`).
# Tokens: measure.tree-changed measure.impl-mismatch measure.step-failed. Exit 2: environment.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

IMPL=""
while [ $# -gt 0 ]; do
  case "$1" in
    --impl) [ $# -ge 2 ] || { echo "usage: measure-tracer.sh --impl c|rust" >&2; exit 2; }
            IMPL=$2; shift ;;
    *) echo "usage: measure-tracer.sh --impl c|rust" >&2; exit 2 ;;
  esac
  shift
done
case "$IMPL" in c|rust) ;; *) echo "usage: measure-tracer.sh --impl c|rust" >&2; exit 2 ;; esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
OUTF="$CHECK_OUT/measure-$IMPL.tsv"
rm -f "$OUTF"                      # never leave a stale measurement next to a failed run

command -v cmake >/dev/null 2>&1 || { echo "ENV: cmake not found; install CMake 3.25 or newer" >&2; exit 2; }
command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
[ -x /usr/bin/nm ] || { echo "ENV: /usr/bin/nm not found; install the Xcode command line tools" >&2; exit 2; }

if [ "$IMPL" = rust ]; then
  if [ ! -f scripts/lib/rust-env.sh ]; then
    echo "ENV: scripts/lib/rust-env.sh is absent; the Rust toolchain helper arrives with plan 01-14. Run /bin/bash scripts/bootstrap-rust.sh first" >&2
    exit 2
  fi
  CARGO_TARGET_DIR="$CHECK_OUT/cargo-target"
  export CARGO_TARGET_DIR
  # shellcheck source=scripts/lib/rust-env.sh
  . "$ROOT/scripts/lib/rust-env.sh" || { echo "ENV: scripts/lib/rust-env.sh failed; run /bin/bash scripts/bootstrap-rust.sh" >&2; exit 2; }
  command -v cargo >/dev/null 2>&1 || { echo "ENV: cargo is not on PATH after rust-env.sh; run /bin/bash scripts/bootstrap-rust.sh" >&2; exit 2; }
fi
SUPERFRIENDO_CORE_IMPL=$IMPL
export SUPERFRIENDO_CORE_IMPL
ZERO_AR_DATE=1; export ZERO_AR_DATE

TH0=$(/bin/bash scripts/tree-hash.sh) || { echo "ENV: tree hash failed" >&2; exit 2; }
H0=${TH0%% *}
WT0=${TH0##*worktree=}

W=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-measure.XXXXXX") || exit 2
cleanup() { rm -rf "$W"; }
trap cleanup EXIT
METRICS="$W/metrics.tsv"
: > "$METRICS"

metric() {  # NAME VALUE UNIT METHOD : one row; tabs and newlines in the text become spaces and `; `
  local v m
  v=$(printf '%s' "$2" | tr '\t\n' ' ;')
  m=$(printf '%s' "$4" | tr '\t\n' ' ;')
  printf '%s\t%s\t%s\t%s\n' "$1" "$v" "$3" "$m" >> "$METRICS"
}
fail_step() {  # DETAIL
  echo "FAIL-REASON: measure.step-failed $1"
  exit 1
}
now_ns() {
  local t
  t=$(/bin/date +%s%N 2>/dev/null)
  case "$t" in
    ''|*[!0-9]*) t=$(perl -MTime::HiRes=time -e 'printf "%.0f\n", time() * 1e9' 2>/dev/null) ;;
  esac
  printf '%s\n' "$t"
}
load1() { sysctl -n vm.loadavg 2>/dev/null | awk '{ print $2 }'; }
ms_to_s() { awk -v ms="$1" 'BEGIN { printf "%.2f", ms / 1000 }'; }
median3() { printf '%s\n' "$@" | sort -n | sed -n 2p; }  # three integer samples
loc() {  # FILE... : non-blank, non-comment-only lines
  cat "$@" | awk '
    { line = $0; out = ""
      while (length(line) > 0) {
        if (inblock) {
          i = index(line, "*/")
          if (i == 0) line = ""; else { line = substr(line, i + 2); inblock = 0 }
        } else {
          a = index(line, "/*"); b = index(line, "//")
          if (b > 0 && (a == 0 || b < a)) { out = out substr(line, 1, b - 1); line = "" }
          else if (a > 0) { out = out substr(line, 1, a - 1); line = substr(line, a + 2); inblock = 1 }
          else { out = out line; line = "" }
        }
      }
      if (out ~ /[^ \t\r]/) n++
    }
    END { print n + 0 }'
}

LOAD_START=$(load1)
CPUS=$(sysctl -n hw.ncpu 2>/dev/null)

# ---- skeleton LOC -----------------------------------------------------------------------------------
if [ "$IMPL" = c ]; then
  SRCS=$(find c/core c/facade -type f \( -name '*.c' -o -name '*.h' \) 2>/dev/null | sort)
  LOC_DIRS="c/core and c/facade (.c and .h)"
  TOUCH=c/core/l0_core.c
else
  SRCS=$(find rs/core/src rs/facade/src -type f -name '*.rs' 2>/dev/null | sort)
  LOC_DIRS="rs/core/src and rs/facade/src (.rs)"
  TOUCH=rs/core/src/lib.rs
fi
if [ -z "$SRCS" ]; then
  metric skeleton_loc absent LOC "no source files found in $LOC_DIRS"
else
  N=$(printf '%s\n' "$SRCS" | tr '\n' ' ' | xargs cat | wc -l | tr -d ' ')
  # shellcheck disable=SC2086
  L=$(loc $SRCS)
  metric skeleton_loc "$L" LOC "non-blank non-comment-only lines in $LOC_DIRS, $(printf '%s\n' "$SRCS" | wc -l | tr -d ' ') files, $N raw lines; strips // and /* */ comments"
fi

# ---- clean and incremental build of the plain library -------------------------------------------------
CMAKE_IMPL=""
grep -q 'SUPERFRIENDO_CORE_IMPL' CMakeLists.txt && CMAKE_IMPL="-DSUPERFRIENDO_CORE_IMPL=$IMPL"
PMF="-ffile-prefix-map=$W=check-out"
lib_build() {  # DIR : configure plus build of the plain library (the identity artifact's flags)
  # shellcheck disable=SC2086
  cmake -S "$ROOT" -B "$1" $CMAKE_IMPL -DCMAKE_C_FLAGS="$PMF" -DSUPERFRIENDO_POISON_PROBE=OFF > "$W/lib-build.log" 2>&1 &&
    cmake --build "$1" >> "$W/lib-build.log" 2>&1
}
dump_log() { sed 's/^/  | /' "$W/lib-build.log" | tail -n 15; }
LB="$W/lib"
SAMPLES=""; MSS=""; LB0=$(load1)
i=0
while [ "$i" -lt 3 ]; do
  rm -rf "$LB"
  s=$(now_ns)
  lib_build "$LB" || { dump_log; fail_step "clean library build $((i + 1)) failed"; }
  e=$(now_ns)
  ms=$(( (e - s) / 1000000 ))
  MSS="$MSS $ms"
  SAMPLES="$SAMPLES$(ms_to_s "$ms") "
  i=$((i + 1))
done
# shellcheck disable=SC2086
MED=$(median3 $MSS)
metric clean_build_s "$(ms_to_s "$MED")" s "median of 3 fresh configure plus build of the plain library; samples ${SAMPLES}s; load1 before $LB0 after $(load1); cpus $CPUS"

LIB=$(find "$LB" -name libsuperfriendo.a 2>/dev/null | head -n 1)
[ -n "$LIB" ] || fail_step "no libsuperfriendo.a under the measured build dir"

# The detected core must be the requested one: nm of the plain library, never the flag that was passed.
SYMS="$W/syms.txt"
/usr/bin/nm --no-llvm-bc -g -U "$LIB" 2>/dev/null | awk 'NF == 3 && $2 ~ /^[A-Za-z]$/ { print $3 }' | sort -u > "$SYMS"
if grep -qx '_superfriendo_core_l0_init' "$SYMS"; then DETECT=c
elif grep -qx '_superfriendo_create' "$SYMS"; then DETECT=rust
else DETECT=unknown; fi
if [ "$DETECT" != "$IMPL" ]; then
  echo "FAIL-REASON: measure.impl-mismatch requested --impl $IMPL but the measured libsuperfriendo.a is the $DETECT core"
  exit 1
fi

# Incremental: touch one core source, rebuild.
MSS=""; SAMPLES=""; LB0=$(load1)
i=0
while [ "$i" -lt 3 ]; do
  touch "$TOUCH"
  s=$(now_ns)
  { cmake --build "$LB" > "$W/lib-build.log" 2>&1; } || { dump_log; fail_step "incremental library build $((i + 1)) failed"; }
  e=$(now_ns)
  ms=$(( (e - s) / 1000000 ))
  MSS="$MSS $ms"
  SAMPLES="$SAMPLES$(ms_to_s "$ms") "
  i=$((i + 1))
done
# shellcheck disable=SC2086
MED=$(median3 $MSS)
metric incremental_build_s "$(ms_to_s "$MED")" s "median of 3 rebuilds after touching $TOUCH; samples ${SAMPLES}s; load1 before $LB0 after $(load1); cpus $CPUS"

# Staticlib facts from the plain library of the last (incremental) build; same flags as the identity artifact.
BYTES=$(wc -c < "$LIB" | tr -d ' ')
metric staticlib_bytes "$BYTES" bytes "wc -c of the measured plain libsuperfriendo.a built with ZERO_AR_DATE=1 and the identity prefix maps"
NONPFX=$(grep -v -E '^_?superfriendo_' "$SYMS")
NNP=$(printf '%s' "$NONPFX" | grep -c . )
if [ "$NNP" = 0 ]; then LISTED="none"; else LISTED=$(printf '%s\n' "$NONPFX" | tr '\n' ' '); fi
metric nonprefixed_global_symbols "$NNP" symbols "nm --no-llvm-bc -g -U of the plain libsuperfriendo.a (the flag matters: without it Apple nm cannot read the rustc LLVM 23 members of a Rust archive and lists only the rest), names not starting with superfriendo_ (Mach-O adds one underscore); names: $LISTED"

# ---- the full required lane, timed -----------------------------------------------------------------------
LB0=$(load1)
s=$(now_ns)
/bin/bash scripts/check.sh --lane required --out "$W/req" > "$W/req.log" 2>&1
RRC=$?
e=$(now_ns)
RMS=$(( (e - s) / 1000000 ))
RWALL=$(ms_to_s "$RMS")
RLINE=$(grep '^CHECK RESULT:' "$W/req.log" | tail -n 1 | sed 's/ run=.*//')
if [ "$RRC" != 0 ] || ! grep -q '^CHECK RESULT: PASS' "$W/req.log"; then
  tail -n 12 "$W/req.log" | sed 's/^/  | /'
  # A lane that did not pass has no wall time to transcribe. The Rust column is allowed to report that fact (the lane
  # still ran every row to its CHECK RESULT line) instead of aborting; the C column stays a hard failure, as before.
  if [ "$IMPL" = rust ] && [ -n "$RLINE" ]; then
    FAILED=$(grep -E '^(  \| )?FAIL ' "$W/req.log" | awk '{ if ($1 == "|") print $3; else print $2 }' | sort -u | tr '\n' ',' | sed 's/,$//')
    metric check_required_wall_s "not measured: the required lane did not pass under SUPERFRIENDO_CORE_IMPL=$IMPL (failed rows: ${FAILED:-unknown}); the run took $RWALL s, one sample, load1 before $LB0 after $(load1); cpus $CPUS; $RLINE" s "one full scripts/check.sh --lane required (SUPERFRIENDO_CORE_IMPL=$IMPL); a wall time of a failing lane is not transcribed as a measurement"
    metric required_lane_failed_rows "${FAILED:-unknown}" rows "FAIL rows of the same nested required-lane run (exit $RRC); $RLINE"
    echo "MEASURE required_lane_wall_s=not-measured failed=$FAILED"
    RWALL=""
  else
    fail_step "the nested required lane exited $RRC; a wall time of a failing lane is not a measurement"
  fi
fi
if [ -n "$RWALL" ]; then
  metric check_required_wall_s "$RWALL" s "one full scripts/check.sh --lane required (SUPERFRIENDO_CORE_IMPL=$IMPL), single sample; load1 before $LB0 after $(load1); cpus $CPUS; $RLINE"
  echo "MEASURE required_lane_wall_s=$RWALL"
fi

# ---- sanitizer coverage, read from the objects the required lane built --------------------------------------
SANLIB=$(find "$W/req/work" -path '*lib-san*' -name libsuperfriendo.a 2>/dev/null | head -n 1)
SANCON="$W/req/work/consumer-build/superfriendo-contract"
nsan() { [ -f "$1" ] && /usr/bin/nm --no-llvm-bc -u "$1" 2>/dev/null | grep -c -E '___(asan|ubsan)_' ; }
SL=$(nsan "${SANLIB:-/nonexistent}"); SC=$(nsan "$SANCON")
SL=${SL:-0}; SC=${SC:-0}
if [ "$SL" -gt 0 ] && [ "$SC" -gt 0 ]; then
  SV="ASan and UBSan: library $SL and consumer $SC sanitizer runtime references"
elif [ "$SC" -gt 0 ]; then
  SV="ASan and UBSan on the consumer only ($SC references); the library objects carry none"
else
  SV="no sanitizer runtime references found in the sanitized library or consumer"
fi
metric sanitizer_coverage "$SV; LSan and MSan are unsupported on macOS (counting allocator and poison differential instead)" - "nm -u of the lib-san libsuperfriendo.a and the superfriendo-contract consumer built by build-relocate in the nested required lane, counting ___asan_ and ___ubsan_ references"

# ---- toolchain acquisition ---------------------------------------------------------------------------------
if [ "$IMPL" = c ]; then
  metric toolchain_download_mb 0 MB "preinstalled Apple clang, CMake; llvm@21 preinstalled for wasm"
  metric toolchain_unpacked_mb 0 MB "preinstalled Apple clang, CMake; llvm@21 preinstalled for wasm"
  metric toolchain_install_s 0 s "preinstalled Apple clang, CMake; llvm@21 preinstalled for wasm"
else
  UNP="not installed"
  if [ -d .toolchain ]; then UNP=$(du -sk .toolchain 2>/dev/null | awk '{ printf "%.1f", $1 / 1024 }'); fi
  metric toolchain_download_mb "not re-measured here" MB "recorded at acquisition by plan 01-14 (docs/decisions/G1-toolchain.md lists the planned size)"
  metric toolchain_unpacked_mb "$UNP" MB "du -sk .toolchain at measurement time"
  metric toolchain_install_s "not re-measured here" s "recorded at acquisition by plan 01-14"
fi

# ---- wasm build steps and undefined symbols ---------------------------------------------------------------
# shellcheck source=scripts/lib/purity.sh
. "$ROOT/scripts/lib/purity.sh" || exit 2
if [ "$IMPL" = c ]; then
  WLOG="$W/wasm.log"
  CHECK_OUT="$W/wasm-out" /bin/bash checks/wasm-core-object.sh > "$WLOG" 2>&1
  WRC=$?
  if [ "$WRC" = 2 ]; then tail -n 5 "$WLOG" >&2; exit 2; fi
  NMS=$(find "$W/wasm-out/purity/wasm" -name '*.nm-u' 2>/dev/null)
  if [ -z "$NMS" ]; then
    WSYM="not measured: the wasm32 compile failed"
  else
    # shellcheck disable=SC2086
    WSYM=$(cat $NMS | awk 'NF { print $NF }' | sort -u | tr '\n' ' ')
    [ -n "$WSYM" ] || WSYM=none
  fi
  metric wasm32_core_undefined_symbols "$WSYM" symbols "llvm-nm -u over the wasm32 -mcpu=mvp core object(s) of checks/wasm-core-object.sh (exit $WRC); expected none under D-08"
  metric steps_to_wasm_build 2 steps "checks/wasm-core-object.sh: (1) clang --target=wasm32 -mcpu=mvp -ffreestanding -c per core source, (2) llvm-nm -u on the object; no linker and no wasm toolchain download (llvm@21 preinstalled)"
else
  WRC=0
  ( cd "$ROOT/rs" && cargo build --release --locked --offline --target wasm32v1-none -p superfriendo-core ) > "$W/wasm.log" 2>&1 || WRC=$?
  if [ "$WRC" != 0 ]; then
    tail -n 8 "$W/wasm.log" | sed 's/^/  | /'
    WSYM="not measured: the wasm32v1-none build of superfriendo-core failed (exit $WRC)"
  else
    RL=$(find "$CARGO_TARGET_DIR/wasm32v1-none/release" -maxdepth 1 -name 'libsuperfriendo_core*.rlib' 2>/dev/null | head -n 1)
    if [ -z "$RL" ]; then WSYM="not measured: no superfriendo-core rlib under the wasm32v1-none release dir"
    else
      WSYM=$("$PURITY_LLVM/llvm-nm" -u "$RL" 2>/dev/null | awk '$1 == "U" { print $2 }' | sort -u | tr '\n' ' ')
      [ -n "$WSYM" ] || WSYM=none
    fi
  fi
  metric wasm32_core_undefined_symbols "$WSYM" symbols "llvm-nm -u over the object members of the wasm32v1-none superfriendo-core rlib, listed verbatim; a fact, not a trigger"
  metric steps_to_wasm_build 2 steps "(1) cargo build --release --target wasm32v1-none -p superfriendo-core, (2) llvm-nm -u on the rlib; the target itself is installed once by scripts/bootstrap-rust.sh"
fi

# ---- libfuturo hook figures, from the Task 3 spike output when present --------------------------------------
SP="build/spike/libfuturo-$IMPL-imported.txt"
spike_key() { [ -f "$SP" ] && awk -v k="$1=" 'index($0, k) == 1 { print substr($0, length(k) + 1); exit }' "$SP"; }
if [ -f "$SP" ] && [ "$(spike_key measured)" = yes ]; then
  metric libfuturo_hook_cmake_lines "$(spike_key cmake_lines_added)" lines "$SP (route imported)"
  metric libfuturo_new_network_fetches "$(spike_key network_fetches_new)" fetches "$SP (route imported)"
  metric libfuturo_hash_pin "$(spike_key hash_pin)" - "$SP (route imported)"
else
  metric libfuturo_hook_cmake_lines pending lines "scripts/libfuturo-spike.sh output not present or not measured"
  metric libfuturo_new_network_fetches pending fetches "scripts/libfuturo-spike.sh output not present or not measured"
  metric libfuturo_hash_pin pending - "scripts/libfuturo-spike.sh output not present or not measured"
fi

if [ "$IMPL" = c ]; then
  metric consumer_edits_needed "0 (baseline)" edits "the header, consumer and checks were written against the C skeleton; Rust is judged by plan 01-15"
else
  metric consumer_edits_needed pending edits "measured by checks/tracer-rust-equivalence.sh (plan 01-15)"
fi
metric machine_cpus "$CPUS" cpus "sysctl hw.ncpu"
metric machine_load_avg_start "$LOAD_START" load "sysctl vm.loadavg, 1 minute value at the start of the measurement"
metric machine_load_avg_end "$(load1)" load "sysctl vm.loadavg, 1 minute value at the end of the measurement"

# ---- bind to the tree, then write ----------------------------------------------------------------------------
TH1=$(/bin/bash scripts/tree-hash.sh) || { echo "ENV: tree hash failed" >&2; exit 2; }
H1=${TH1%% *}
if [ "$H1" != "$H0" ]; then
  echo "FAIL-REASON: measure.tree-changed the tree hash moved during the measurement ($H0 to $H1)"
  exit 1
fi
{
  printf 'source_tree_sha256\t%s\thex\tscripts/tree-hash.sh at measurement start\n' "$H0"
  printf 'worktree\t%s\t-\tscripts/tree-hash.sh\n' "$WT0"
  printf 'core_impl\t%s\t-\tnm of the measured plain libsuperfriendo.a\n' "$DETECT"
  cat "$METRICS"
} > "$OUTF"
NM=$(grep -c . "$METRICS")
echo "measure-tracer: impl=$IMPL tree=$H0 worktree=$WT0 metrics=$NM written to $OUTF"
awk -F'\t' '{ printf "MEASURE %s=%s %s\n", $1, $2, $3 }' "$METRICS"
