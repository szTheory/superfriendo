#!/bin/bash
# checks/core-mutants.sh - the core contract tests must fail when the core is deliberately broken (plan 02-15; D-25,
# COR-06, CPU-03 primitive). Every row of checks/mutants.tsv except `none` is applied exactly once to a temp copy of
# c/core and tests/core (never to the tree), the core object is rebuilt unsanitized at -O0 (with the purity flags of
# scripts/lib/purity.sh). When mutations and include checks prove the test units independent, their objects are compiled
# once per invocation and linked against each mutant; otherwise each mutant gets the prior full source compilation.
# The hosted superfriendo-core-tests binary uses every tests/core/*.c except the vector-runner files cpu_vectors.c and vecjson.c,
# so cases added by later plans are picked up without editing this script, and
# every listed case is run on its own. The failing case names must be non-empty and equal to the hand-derived
# `core=` set of the row. Rows may also declare the vector suites `mini=` and `sample=` (plan 02-13, SPEC `ops:XX[,YY]` or
# `-`): the vector runner is then built from the same temp copy (unsanitized -O0, cpu_vectors.c vecjson.c sha256.c) and run
# with --report-failing on the LIVE vector file, ratchet and pins (and the waivers for the sample); the failing tests must be
# exactly the tests of that file whose opcode is listed. A suite not named in the row is not run (and not built).
#   MUTANT ID detected failing=A,B        the observed failing set equals the declared set
#   MUTANT ID survived                    no case failed:                 FAIL-REASON: mutants.survived
#   MUTANT ID mismatch declared=.. observed=..   a different set failed: FAIL-REASON: mutants.mismatch
#   a row whose old text is not found exactly once, that changes nothing, or whose copy does not build:
#                                                                         FAIL-REASON: mutants.not-applied
# Mutants are built and run concurrently (bounded job count min(12, hw.ncpu), each in its own temp root); their
# results are printed afterwards in checks/mutants.tsv order, so the output is deterministic.
# Suites `dsp` and `apu` (Phase 7 gap closure W1, DEV-M4): SPEC is a comma list of CASE names of tests/apu/dsp_tests.c or
# tests/apu/apu_tests.c (the names of checks/dsp-tests.expected and checks/apu-tests.expected). The standalone APU test is built
# unsanitized at -O0 from the mutated temp copy (c/apu/dsp.c, or c/apu/*.c) and run; the cases whose `CASE name` line is
# missing from its output (a failing case prints FAIL and no CASE line) must be exactly the declared set, and must not be empty.
# `--control` runs only the `none` row (it changes a comment) as if a detection was required: it must print
# `MUTANT none survived` and `FAIL-REASON: mutants.survived` and exit 1.
# Phase 12 flags (DEV2-M8; defaults are byte-identical): `--table PATH` (default checks/mutants.tsv), `--expect N` (the exact mutant
# count of that table, default 139), `--id NAME` (the row the --control preflight corrupts, default bus-double-charge),
# `--exclude-prefix P1,P2` (cases whose name starts with a listed prefix are not run, by any mutant or by the survival control, and a
# row whose declared core= set names such a case is refused: mutants.excluded-declared; the excluded count is printed as excluded=K).
# `--param-control` runs preflight-level scenarios on temp tables (no build) and ends `core-mutants: param control ok`.
# Exit 0 pass, 1 failure, 2 environment or usage (`ENV:` when clang is missing).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
CONTROL=0
PREFLIGHT_ONLY=0
TABLE=checks/mutants.tsv
EXPECT_ARG=""
ID_ARG=bus-double-charge
ID_EXPLICIT=0
EXCLUDE_PREFIXES=""
PARAM_CONTROL=0
SHARD_SET=0 SHARD_I="" SHARD_N="" SHARD_MUTANTS=0
USAGE="usage: core-mutants.sh [--control|--param-control|--preflight|--preflight-table PATH] [--table PATH] [--expect N] [--id NAME] [--exclude-prefix P1,P2] [--shard i/N]"
usage_die() { echo "$USAGE" >&2; exit 2; }
while [ "$#" -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1; shift ;;
    --param-control) PARAM_CONTROL=1; shift ;;
    --preflight) PREFLIGHT_ONLY=1; shift ;;
    --preflight-table)
      [ "$#" -ge 2 ] || usage_die
      PREFLIGHT_ONLY=1; TABLE=$2; shift 2 ;;
    --table)
      [ "$#" -ge 2 ] || usage_die
      TABLE=$2; shift 2 ;;
    --expect)
      [ "$#" -ge 2 ] || usage_die
      case "$2" in ''|*[!0-9]*|0|0[0-9]*) usage_die ;; esac
      EXPECT_ARG=$2; shift 2 ;;
    --id)
      [ "$#" -ge 2 ] || usage_die
      [ -n "$2" ] || usage_die
      ID_ARG=$2; ID_EXPLICIT=1; shift 2 ;;
    --exclude-prefix)
      [ "$#" -ge 2 ] || usage_die
      EXCLUDE_PREFIXES=$2; shift 2
      case "$EXCLUDE_PREFIXES" in ''|,*|*,|*,,*) usage_die ;; esac ;;
    --shard)
      [ "$#" -ge 2 ] || usage_die
      case "$2" in */*) ;; *) usage_die ;; esac
      case "$2" in *[!0-9/]*|/*|*/) usage_die ;; esac
      SHARD_I=${2%%/*}; SHARD_N=${2#*/}
      case "$SHARD_I" in ''|*[!0-9]*|0|0[0-9]*) usage_die ;; esac
      case "$SHARD_N" in ''|*[!0-9]*|0|0[0-9]*) usage_die ;; esac
      [ "$SHARD_I" -le "$SHARD_N" ] || usage_die
      SHARD_SET=1; shift 2 ;;
    *) usage_die ;;
  esac
done
[ "$CONTROL" = 0 ] || [ "$SHARD_SET" = 0 ] || usage_die
command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
[ -f "$TABLE" ] || { echo "ENV: $TABLE is missing" >&2; exit 2; }
# check_id_known: the --id row exists in the table (else FAIL-REASON: mutants.id-unknown; callers exit 2).
check_id_known() {
  awk -F '\t' -v id="$ID_ARG" '$1 == id { f = 1 } END { exit !f }' "$TABLE" || {
    echo "FAIL-REASON: mutants.id-unknown $ID_ARG is not a row of $TABLE"
    return 1
  }
}
if [ "$PARAM_CONTROL" = 0 ] && { [ "$CONTROL" = 1 ] || [ "$ID_EXPLICIT" = 1 ]; }; then
  check_id_known || exit 2
fi
RD=$(clang -print-resource-dir 2>/dev/null) || { echo "ENV: clang -print-resource-dir failed" >&2; exit 2; }

# count_occurrences FILE OLD: number of occurrences of the exact single-line text OLD in FILE.
count_occurrences() {
  OLD_TEXT=$2 awk 'BEGIN { old = ENVIRON["OLD_TEXT"]; n = 0 }
    { s = $0; while ((i = index(s, old)) > 0) { n++; s = substr(s, i + length(old)) } }
    END { print n }' "$1"
}

# substitute FILE OLD NEW OUT: copy FILE to OUT with the one occurrence of OLD replaced by NEW.
substitute() {
  OLD_TEXT=$2 NEW_TEXT=$3 awk 'BEGIN { old = ENVIRON["OLD_TEXT"]; new = ENVIRON["NEW_TEXT"] }
    { i = index($0, old); if (i > 0) print substr($0, 1, i - 1) new substr($0, i + length(old)); else print $0 }' "$1" > "$4"
}

# vector_expected FILE OPS: the names of the tests of FILE whose opcode (the first two characters of the name, lowercase
# hex) is one of the comma separated OPS; sorted, one per line. Derived from the file and the declaration only.
vector_expected() {
  awk -v ops="$2" 'BEGIN { n = split(ops, a, ","); for (i = 1; i <= n; i++) want[tolower(a[i])] = 1 }
    { k = index($0, "\"name\": \""); if (k == 0) next
      nm = substr($0, k + 9); nm = substr(nm, 1, index(nm, "\"") - 1)
      if (tolower(substr(nm, 1, 2)) in want) print nm }' "$1" | sort
}

# excluded_filter: stdin case names to stdout, without those that start with a prefix of $EXCLUDE_PREFIXES (all when none is set).
excluded_filter() {
  awk -v pre="$EXCLUDE_PREFIXES" 'BEGIN { n = split(pre, a, ",") }
    { for (i = 1; i <= n; i++) if (a[i] != "" && index($0, a[i]) == 1) next; print }'
}

REUSE_TEST_OBJECTS=1
HAS_VECTOR_MUTANT=0
EXCLUDED_COUNT=0
# Plan 59-03 (MODE-19, MODE-20) moves the count 108 -> 110 -> 112 -> 114, one row per rule: task 1 adds
# sys-m0-bg-count and sys-m0-rank, task 2 sys-m0-math-bg4 and sys-m0-mosaic-mask, task 3 sys-m0-bg34-nba and
# sys-m0-bg4sc (107 existing + 7 new = 114, the ruling block in checks/mutants.tsv).
# Plan 60-02 (OBJ-03, OAM priority rotation) adds sys-obj-rotation-base and sys-obj-rotation-advance in task 1
# (114 -> 116) and five more rows in task 2 (116 -> 121): sys-obj-timeover-limit, sys-obj-timeover-order,
# sys-obj-timeover-flag, sys-obj-rangeover-flag and sys-obj-flags-clear.
# Plan 60-03 (OBJ-01, the per-mode ranked OBJ candidate) adds sys-obj-mode2345-rank and sys-obj-allmode-call in
# task 1 (121 -> 123) and sys-obj-mode0-rank in task 2 (123 -> 124).
# Plan 60-04 (OBJ-01, OBJ-02, the 256-dot hires OBJ at the hires column) adds sys-obj-hires-column, sys-obj-256dot
# and sys-obj-m5-prio-bit in task 1 (124 -> 127) and sys-obj-m6-backdrop in task 2 (127 -> 128).
# Plan 60-05 (OBJ-05, the direct-colour OBJ gate) adds sys-math-direct-obj-gate in task 1 (128 -> 129).
# Plan 61-01 (BEAM-02) adds sys-ppu-slhv-transition (129 -> 130) and sys-ppu-ophct-selector (130 -> 131):
#   the always-re-latch guard kills ppu.slhv-latch only (ppu.ophct-opvct clears the latch via $213F before each
#   re-latch), and the OPHCT selector toggle moved to bit 20 kills ppu.ophct-opvct only (ppu.slhv-latch reads
#   no $213C).
# Plan 61-02 (BEAM-01, BEAM-03) adds sys-m7-s8-sign, sys-ppu-stat77-map and sys-ppu-stat78-latch (131 -> 134):
#   the sign-extension drop kills ppu.mul2134 only (its negative-M7B control reads 0x01 instead of 0xFF; the
#   positive and changed-M7A controls are unchanged), the STAT77 time-over bit moved to bit 0 kills ppu.stat77
#   only (0x001 reads 0x01 instead of 0x81, and the 0x003/0x3FF pokes read 0x41 instead of 0xC1), and the STAT78
#   latch bit moved to bit 5 kills ppu.stat78 only (the latched read returns 0x23 instead of 0x43; the 0x03 and
#   0x83 assertions are unchanged).
# Plan 61-03 (BEAM-04) adds sys-ppu-hblank-threshold (134 -> 135): the threshold dropped from 1024 to 512 master
#   clocks flips only the $4212 guest's middle read (about horizontal 776) from clear to set, so ppu.hvboj-hblank
#   fails on its byte-1 bit-6 assertion; the first read (about 84) and the third (about 1118) are unchanged, and
#   s0.status-peek only masks 0x81, so neither flips.
# Plan 61-04 (DMA-01, DMA-02, DMA-03) task 1 REMOVES sys-hdma-refuse-pattern (135 -> 134): patterns 5-7 are modelled
#   now, so the refusal term it mutated no longer exists, and the shared eight-entry table keeps every control & 7
#   index in bounds. sys-hdma-mode3-length is repointed at the shared table `{1u, 2u, 2u, 4u, 4u, 4u, 2u, 4u}` with the
#   re-derived set core=s0.dma-transfer,ppu.hdma-patterns,ppu.hdma-counter,ppu.hdma-linecount,ppu.hdma-channels,
#   ppu.hdma-indirect,ppu.hdma-guest: s0.dma-transfer loops all eight patterns and fails at its mode-3 third byte, and
#   the six HDMA cases are the old set unchanged.
# Plan 61-04 (DMA-01, DMA-02, DMA-03) task 2 adds sys-hdma-midframe-latch (134 -> 135), the one-for-one replacement for
#   the removed pattern-refusal row, so the count is preserved. The live $43n0 read applies the mid-frame pattern-5
#   rewrite at once and kills ppu.hdma-midframe-dmap only (the checked line writes 0x34,0x35,0x34,0x35 instead of the
#   latched 0x34,0x34,0x35,0x35; the frame-boundary control is unchanged). The three extended sets were re-derived by
#   hand from the new case's log-count and offset assertions: sys-hdma-mode3-length (two bytes on the checked line),
#   sys-hdma-init-start (the wrong address reads the zeroed 0x1010 counter and ends the channel) and sys-hdma-repeat-bit
#   (0x8A without the repeat flag transfers on line 0 only); sys-hdma-indirect-step and sys-hdma-zero-ends are unchanged
#   (the case is direct and its checked line is inside the ten-line block, before the terminator).
# Review fix WR-01 adds sys-hdma-indirect-latch (135 -> 136): snes_hdma_next_entry reads the live $43n0 indirect bit
#   instead of the frame-start latched control, killed by ppu.hdma-indirect-latch only. Five existing rows gain the new
#   case in their declared sets (repeat-bit, init-start, indirect-step, mode3-length, midframe-latch); the derivation is
#   in checks/mutants.tsv.
# Plan 63-02 (DMAD-01, DMAD-04, EVID-05) adds sys-dma-adjust-superseded and sys-dma-adjust-3-fixed (136 -> 138):
#   sys-dma-adjust-superseded restores the superseded bit-5/bit-6 rule for the A-bus step. Hand-derived from the case
#   operands: with bits 5 and 6 clear the old ternary increments, so dma.fixed-vram (0x09, and its 0x19 sub-run),
#   dma.fixed-oam (0x08), dma.decrement (0x11) and s0.dma-transfer (its 0x09 fixed and 0x11 decrement blocks) all read
#   ascending; the 0x20 sub-run of dma.adjust-unused-bits decrements (bit 5 set) so its A1T ends 0x01F8 instead of
#   0x0208. Those five fail (six after Phase 64-02). sys-dma-adjust-3-fixed makes adjust 11 increment instead of
#   fixed, which at that time only dma.fixed-vram's 0x19 sub-run exercised (its word $0000 becomes 0x2211; Phase
#   64-02 adds dma.fixed-oam's 0x18); every other case uses adjust 00/01/10 only, so the set is exactly
#   dma.fixed-vram.
# Plan 64-02 (AUDIT-02) supersedes that last sentence ("every other case uses adjust 00/01/10 only, so the set is
#   exactly dma.fixed-vram"). dma.fixed-oam gains a 0x18 sub-run (mode 0, adjust 11 => fixed, the roadmap literal):
#   eight fixed reads of $7E0200 give OAM[0..7] = 0x11, OAM address 8 and A1T $0200. It is a new adjust-11 exercise
#   killed by sys-dma-adjust-3-fixed, which makes adjust 11 increment so OAM[1] becomes 0x22 while the base 0x08
#   (adjust 01) still passes; the declared set therefore becomes exactly dma.fixed-oam,dma.fixed-vram. s0.dma-boundary's
#   new data byte is killed by sys-dma-adjust-superseded: control 0x40 becomes fixed, so the surviving low byte is 0x11
#   not 0x5A, and its declared set becomes exactly
#   dma.adjust-unused-bits,dma.decrement,dma.fixed-oam,dma.fixed-vram,s0.dma-boundary,s0.dma-transfer. No row is
#   added: EXPECT_MUTANTS stays 138.
# Phase 70 (FIXT-01, FIXT-04) adds sys-wai-nmi-wake (138 -> 139): the row removes the NMI term from
#   sched_wai_wake, so a WAI guest is only woken by an IRQ edge. The WAI guest executes WAI at file 0x007A
#   and the NMI at 46969 must wake it, so firstframe.wai never leaves WAI, never runs the handler, never
#   clears forced blank and never reaches frame 3. The NMI variant is polling-driven (it spins, not waits)
#   and the WAI-without-NMI control has no NMI edge to lose, so the declared set is exactly
#   core=firstframe.wai.
EXPECT_MUTANTS=139
[ -z "$EXPECT_ARG" ] || EXPECT_MUTANTS=$EXPECT_ARG
EXPECT_ROWS=$((EXPECT_MUTANTS + 1))
preflight_mutants() {
  local rows id file old new expect n spec suite value
  local case_name case_names ops op vector_file wanted
  local seen_core seen_mini seen_sample
  rows=$(awk -F '\t' -v EXPECT_ROWS="$EXPECT_ROWS" -v EXPECT_MUTANTS="$EXPECT_MUTANTS" '
    /^#/ || NF == 0 { next }
    $1 == "id" { if ($2 != "file" || NF != 5) bad = 1; header++; next }
    NF != 5 || $1 == "" || $2 == "" || $3 == "" || $4 == "" || $5 == "" { bad = 1 }
    seen[$1]++ { bad = 1 }
    { rows++; if ($1 == "none") none++; else mutants++ }
    END {
      if (header != 1 || bad) exit 1
      if (none != 1) exit 3
      if (rows != EXPECT_ROWS || mutants != EXPECT_MUTANTS) exit 4
      print rows
    }' "$TABLE")
  case $? in
    0) ;;
    3) echo "FAIL-REASON: mutants.control-missing $TABLE needs exactly one none row"; return 1 ;;
    4) echo "FAIL-REASON: mutants.count $TABLE does not hold exactly $EXPECT_MUTANTS mutants plus the none row"; return 1 ;;
    *) echo 'FAIL-REASON: mutants.preflight-table malformed, duplicate, or unexpected row count'; return 1 ;;
  esac
  # shard partition: 1-based ordinal over the mutant rows (none excluded); row k belongs to shard ((k-1) % N) + 1.
  # The whole table was validated above, so a malformed table fails in every shard, not only in the one that holds it.
  SHARD_MUTANTS=0
  if [ "$SHARD_SET" = 1 ]; then
    SHARD_MUTANTS=$(awk -F '\t' -v n="$SHARD_N" -v i="$SHARD_I" '
      /^#/ || NF == 0 { next }
      $1 == "id" || $1 == "none" { next }
      { k++; if (((k - 1) % n) + 1 == i) c++ }
      END { print c + 0 }' "$TABLE")
    [ "$SHARD_MUTANTS" -gt 0 ] || {
      echo "FAIL-REASON: mutants.shard-empty shard=$SHARD_I/$SHARD_N has no mutant rows"
      return 1
    }
  fi
  case_names=$(awk -F '"' '/^[[:space:]]*\{"[^\"]+",[[:space:]]*case_/ { print $2 }' \
    "$ROOT/tests/core/core_tests.c") || return 1
  REUSE_TEST_OBJECTS=1
  HAS_VECTOR_MUTANT=0
  EXCLUDED_COUNT=0
  if [ -n "$EXCLUDE_PREFIXES" ]; then
    EXCLUDED_COUNT=$(( $(printf '%s\n' "$case_names" | grep -c .) - $(printf '%s\n' "$case_names" | excluded_filter | grep -c .) ))
  fi
  while IFS="$(printf '\t')" read -r id file old new expect; do
    case "$id" in ''|'#'*|id) continue ;; esac
    case "$file" in c/core/*.inc) ;; *) REUSE_TEST_OBJECTS=0 ;; esac
    [ -f "$ROOT/$file" ] || {
      echo "FAIL-REASON: mutants.not-applied $id source file missing"
      return 1
    }
    n=$(count_occurrences "$ROOT/$file" "$old") || return 2
    [ "$n" = 1 ] && [ "$old" != "$new" ] || {
      echo "FAIL-REASON: mutants.not-applied $id source match count=$n"
      return 1
    }
    local has_core=0 has_mini=0 has_sample=0 has_dsp=0 has_apu=0 seen_dsp=0 seen_apu=0 expected_list
    seen_core=0; seen_mini=0; seen_sample=0
    for spec in $(printf '%s' "$expect" | tr ';' ' '); do
      suite=${spec%%=*}
      value=${spec#*=}
      case "$suite" in
        core)
          [ "$seen_core" = 0 ] || { echo "FAIL-REASON: mutants.preflight-expectation $id duplicate core set"; return 1; }
          seen_core=1
          has_core=1
          [ "$value" != "" ] || { echo "FAIL-REASON: mutants.preflight-expectation $id empty core set"; return 1; }
          if [ "$value" != "-" ]; then
            for case_name in $(printf '%s' "$value" | tr ',' ' '); do
              printf '%s\n' "$case_names" | grep -Fqx "$case_name" || {
                echo "FAIL-REASON: mutants.preflight-expectation $id unknown core case $case_name"
                return 1
              }
              if [ -n "$EXCLUDE_PREFIXES" ] && [ -z "$(printf '%s\n' "$case_name" | excluded_filter)" ]; then
                echo "FAIL-REASON: mutants.excluded-declared $id declares $case_name, which --exclude-prefix removes from the run"
                return 1
              fi
            done
          fi
          ;;
        mini|sample)
          if [ "$suite" = mini ]; then
            [ "$seen_mini" = 0 ] || { echo "FAIL-REASON: mutants.preflight-expectation $id duplicate mini set"; return 1; }
            seen_mini=1; has_mini=1
          else
            [ "$seen_sample" = 0 ] || { echo "FAIL-REASON: mutants.preflight-expectation $id duplicate sample set"; return 1; }
            seen_sample=1; has_sample=1
          fi
          # the survival control runs the none row, which builds the vector runner even for a table with no vector mutant
          [ "$id" != none ] || [ "$CONTROL" != 1 ] || HAS_VECTOR_MUTANT=1
          if [ "$value" = "-" ]; then continue; fi
          case "$value" in ops:*) ops=${value#ops:} ;; *)
            echo "FAIL-REASON: mutants.preflight-expectation $id invalid $suite set"
            return 1 ;;
          esac
          [ -n "$ops" ] || { echo "FAIL-REASON: mutants.preflight-expectation $id empty $suite op set"; return 1; }
          if [ "$suite" = mini ]; then
            vector_file="$ROOT/fixtures/cpu/mini-vectors.jsonl"
          else
            vector_file="$ROOT/fixtures/third-party/ssts-65816/sample.jsonl"
          fi
          for op in $(printf '%s' "$ops" | tr ',' ' '); do
            case "$op" in [0-9A-Fa-f][0-9A-Fa-f]) ;; *)
              echo "FAIL-REASON: mutants.preflight-expectation $id malformed $suite opcode"
              return 1 ;;
            esac
            op=$(printf '%s' "$op" | tr 'a-f' 'A-F')
            grep -Fqx "op=$op" "$ROOT/checks/cpu-implemented.txt" || {
              echo "FAIL-REASON: mutants.preflight-expectation $id unimplemented $suite opcode $op"
              return 1
            }
          done
          wanted=$(vector_expected "$vector_file" "$ops") || return 1
          [ -n "$wanted" ] || {
            echo "FAIL-REASON: mutants.preflight-expectation $id no $suite vectors match"
            return 1
          }
          HAS_VECTOR_MUTANT=1
          ;;
        dsp|apu)
          if [ "$suite" = dsp ]; then
            [ "$seen_dsp" = 0 ] || { echo "FAIL-REASON: mutants.preflight-expectation $id duplicate dsp set"; return 1; }
            seen_dsp=1; has_dsp=1
          else
            [ "$seen_apu" = 0 ] || { echo "FAIL-REASON: mutants.preflight-expectation $id duplicate apu set"; return 1; }
            seen_apu=1; has_apu=1
          fi
          expected_list="$ROOT/checks/$suite-tests.expected"
          [ -n "$value" ] && [ "$value" != "-" ] || { echo "FAIL-REASON: mutants.preflight-expectation $id empty $suite set"; return 1; }
          for case_name in $(printf '%s' "$value" | tr ',' ' '); do
            grep -Fqx "$case_name" "$expected_list" || {
              echo "FAIL-REASON: mutants.preflight-expectation $id unknown $suite case $case_name"
              return 1
            }
          done
          ;;
        *)
          echo "FAIL-REASON: mutants.preflight-expectation $id unknown suite $suite"
          return 1
          ;;
      esac
    done
    [ "$has_core" = 1 ] || [ "$has_mini" = 1 ] || [ "$has_sample" = 1 ] || [ "$has_dsp" = 1 ] || [ "$has_apu" = 1 ] || {
      echo "FAIL-REASON: mutants.preflight-expectation $id missing suite declaration"
      return 1
    }
    [ "$id" != none ] || [ "$expect" = 'core=-;mini=-;sample=-' ] || {
      echo 'FAIL-REASON: mutants.preflight-expectation none row is not the survival control'
      return 1
    }
  done < "$TABLE"
  if grep -E -q '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"][^>"]+\.inc[>"]' \
      "$ROOT"/tests/core/*.c "$ROOT"/tests/core/*.h "$ROOT"/c/core/*.h \
      "$ROOT"/c/core/*.inc "$ROOT"/consumer/sha256.c "$ROOT"/consumer/sha256.h 2>/dev/null ||
     grep -E -q '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"][^>"]+\.c[>"]' \
       "$ROOT"/tests/core/*.c "$ROOT"/tests/core/*.h "$ROOT"/c/core/*.h \
       "$ROOT"/consumer/sha256.c "$ROOT"/consumer/sha256.h 2>/dev/null ||
     grep -E -q '__(FILE|BASE_FILE|FILE_NAME|DATE|TIME|TIMESTAMP)__' "$ROOT"/tests/core/*.c "$ROOT"/tests/core/*.h \
       "$ROOT"/c/core/*.h "$ROOT"/consumer/sha256.c "$ROOT"/consumer/sha256.h 2>/dev/null; then
    REUSE_TEST_OBJECTS=0
  fi
  [ "$rows" = "$EXPECT_ROWS" ] || return 1
  if [ "$SHARD_SET" = 1 ]; then
    echo "core-mutants preflight: $EXPECT_MUTANTS mutants, 1 survival control; source edits and expected cases verified${EXCLUDE_PREFIXES:+; excluded=$EXCLUDED_COUNT} shard=$SHARD_I/$SHARD_N mutants=$SHARD_MUTANTS"
  elif [ -n "$EXCLUDE_PREFIXES" ]; then
    echo "core-mutants preflight: $EXPECT_MUTANTS mutants, 1 survival control; source edits and expected cases verified; excluded=$EXCLUDED_COUNT"
  else
    echo "core-mutants preflight: $EXPECT_MUTANTS mutants, 1 survival control; source edits and expected cases verified"
  fi
}

SHARED_OBJECTS=
CORE_TEST_OBJECTS=
VECTOR_TEST_OBJECTS=
prepare_shared_objects() {
  local src name
  SHARED_OBJECTS="$T/shared"
  CORE_TEST_OBJECTS="$SHARED_OBJECTS/core-tests"
  VECTOR_TEST_OBJECTS="$SHARED_OBJECTS/vectors"
  mkdir -p "$CORE_TEST_OBJECTS" "$VECTOR_TEST_OBJECTS" || return 2
  for src in "$ROOT"/tests/core/*.c; do
    case "${src##*/}" in cpu_vectors.c|vecjson.c) continue ;; esac
    name=${src##*/}; name=${name%.c}
    clang -std=c17 -O0 -fwrapv -I"$ROOT/c/core" -I"$ROOT/consumer" \
      -c "$src" -o "$CORE_TEST_OBJECTS/$name.o" >> "$T/shared-core.log" 2>&1 || {
        echo 'FAIL-REASON: mutants.shared-test-build core test objects failed'
        tail -n 8 "$T/shared-core.log" | sed 's/^/  | /'
        return 1
      }
  done
  clang -std=c17 -O0 -fwrapv -I"$ROOT/c/core" -I"$ROOT/consumer" \
    -c "$ROOT/consumer/sha256.c" -o "$SHARED_OBJECTS/sha256.o" >> "$T/shared-core.log" 2>&1 || {
      echo 'FAIL-REASON: mutants.shared-test-build shared sha256 object failed'
      tail -n 8 "$T/shared-core.log" | sed 's/^/  | /'
      return 1
    }
  if [ "$HAS_VECTOR_MUTANT" = 1 ]; then
    for name in cpu_vectors vecjson; do
      clang -std=c17 -O0 -fwrapv -I"$ROOT/c/core" -I"$ROOT/consumer" \
        -c "$ROOT/tests/core/$name.c" -o "$VECTOR_TEST_OBJECTS/$name.o" >> "$T/shared-vectors.log" 2>&1 || {
          echo "FAIL-REASON: mutants.shared-test-build vector object $name failed"
          tail -n 8 "$T/shared-vectors.log" | sed 's/^/  | /'
          return 1
        }
    done
  fi
}

run_preflight_control() {
  local bad_table="$T/mutants-bad.tsv" output rc
  awk -F '\t' -v OFS='\t' -v id="$ID_ARG" '$1 == id { $3 = "__missing_mutant_text__" } { print }' \
    "$TABLE" > "$bad_table" || return 1
  if cmp -s "$TABLE" "$bad_table"; then
    echo "FAIL-REASON: mutants.preflight-control corruption of $ID_ARG changed nothing"
    return 1
  fi
  output=$(/bin/bash "$ROOT/checks/core-mutants.sh" --preflight-table "$bad_table" --expect "$EXPECT_MUTANTS" \
    ${EXCLUDE_PREFIXES:+--exclude-prefix "$EXCLUDE_PREFIXES"} 2>&1)
  rc=$?
  [ "$rc" = 1 ] && printf '%s\n' "$output" | grep -Fqx \
    "FAIL-REASON: mutants.not-applied $ID_ARG source match count=0" || {
      echo "FAIL-REASON: mutants.preflight-control rc=$rc"
      printf '%s\n' "$output" | sed 's/^/  | /'
      return 1
    }
  echo 'CONTROL mutant-table preflight rejected a missing source replacement before builds'
}

# run_mutant IDX ID FILE OLD NEW EXPECT: one mutant in its own temp root; writes res/IDX.out and res/IDX.rc
# (rc 0 detected, 1 survived, 2 mismatch, 3 not applied).
run_mutant() {
  local idx=$1 id=$2 file=$3 old=$4 new=$5 expect=$6
  local w="$T/m$idx" out="$T/res/$idx.out" n spec suite cases observed="" name bin
  local d_core="" d_mini="" d_sample="" have_core=0 have_mini=0 have_sample=0
  local o_core="" o_mini="" o_sample="" any_empty=0 bad=0 report="" vbin="" set vfile ops want got
  local d_dsp="" d_apu="" have_dsp=0 have_apu=0 o_dsp="" o_apu="" abin
  mkdir -p "$w/c" "$w/tests" "$w/consumer" "$w/fixtures" "$w/docs/cpu" "$w/checks" || { echo "ENV: cannot create $w" > "$out"; echo 3 > "$T/res/$idx.rc"; return; }
  cp -R "$ROOT/c/core" "$w/c/core" && cp -R "$ROOT/c/apu" "$w/c/apu" && cp -R "$ROOT/tests/core" "$w/tests/core" && cp -R "$ROOT/tests/apu" "$w/tests/apu" && cp -R "$ROOT/tests/bus" "$w/tests/bus" &&
    cp "$ROOT/consumer/sha256.c" "$ROOT/consumer/sha256.h" "$ROOT/consumer/state_layout.h" "$w/consumer/" && cp "$ROOT/fixtures/sha256.vectors" "$w/fixtures/" &&
    cp "$ROOT/docs/cpu/opcodes.tsv" "$ROOT/docs/cpu/recipes.tsv" "$w/docs/cpu/" && cp "$ROOT/checks/cpu-implemented.txt" "$w/checks/" ||
    { echo "ENV: cannot copy the sources into $w" > "$out"; echo 3 > "$T/res/$idx.rc"; return; }
  chmod -R u+w "$w" || { echo "ENV: cannot make the disposable mutant copy writable" > "$out"; echo 3 > "$T/res/$idx.rc"; return; }
  if [ ! -f "$w/$file" ]; then
    echo "FAIL-REASON: mutants.not-applied $id file $file is not in the copy" > "$out"; echo 3 > "$T/res/$idx.rc"; return
  fi
  n=$(count_occurrences "$w/$file" "$old")
  if [ "$n" != 1 ]; then
    echo "FAIL-REASON: mutants.not-applied $id found $n" > "$out"; echo 3 > "$T/res/$idx.rc"; return
  fi
  substitute "$w/$file" "$old" "$new" "$w/$file.new"
  if cmp -s "$w/$file" "$w/$file.new"; then
    echo "FAIL-REASON: mutants.not-applied $id changed nothing" > "$out"; echo 3 > "$T/res/$idx.rc"; return
  fi
  mv "$w/$file.new" "$w/$file" || { echo "ENV: mv failed" > "$out"; echo 3 > "$T/res/$idx.rc"; return; }
  # the declared sets: suite core (case names or -), suites mini and sample (ops:XX[,YY] or -)
  for spec in $(printf '%s' "$expect" | tr ';' ' '); do
    suite=${spec%%=*}
    case "$suite" in
      core) d_core=${spec#*=}; have_core=1 ;;
      mini) d_mini=${spec#*=}; have_mini=1 ;;
      sample) d_sample=${spec#*=}; have_sample=1 ;;
      dsp) d_dsp=${spec#*=}; have_dsp=1 ;;
      apu) d_apu=${spec#*=}; have_apu=1 ;;
      *) echo "FAIL-REASON: mutants.not-applied $id unknown suite $suite" > "$out"; echo 3 > "$T/res/$idx.rc"; return ;;
    esac
  done
  [ "$d_core" = "-" ] && d_core=""
  # the core object: the purity flags at -O0; the tests: hosted, every tests/core/*.c except the vector runner
  # (a row that declares only dsp= or apu= never links the core object, so it does not build it)
  if { [ "$have_core" = 1 ] || [ "$have_mini" = 1 ] || [ "$have_sample" = 1 ]; } &&
     ! clang -std=c17 -ffreestanding -fno-builtin -nostdinc -isystem "$RD/include" -fno-stack-protector \
       -mgeneral-regs-only -fwrapv -O0 -Wall -Wextra -c "$w/c/core/sys.c" -o "$w/core.o" > "$w/core.log" 2>&1; then
    { echo "FAIL-REASON: mutants.not-applied $id the mutated core did not compile, log $w/core.log"; sed 's/^/  | /' "$w/core.log" | head -n 8; } > "$out"
    echo 3 > "$T/res/$idx.rc"; return
  fi
  if [ "$have_core" = 1 ]; then
    bin="$w/superfriendo-core-tests"
    if [ "$REUSE_TEST_OBJECTS" = 1 ]; then
      if ! clang -std=c17 -O0 -fwrapv -I"$w/c/core" -I"$w/consumer" \
          "$CORE_TEST_OBJECTS"/*.o "$SHARED_OBJECTS/sha256.o" "$w/core.o" -o "$bin" > "$w/tests.log" 2>&1; then
        { echo "FAIL-REASON: mutants.not-applied $id the linked test binary did not build, log $w/tests.log"; sed 's/^/  | /' "$w/tests.log" | head -n 8; } > "$out"
        echo 3 > "$T/res/$idx.rc"; return
      fi
    else
      local srcs=""
      for name in "$w"/tests/core/*.c; do
        case "$(basename "$name")" in cpu_vectors.c|vecjson.c) continue ;; esac
        srcs="$srcs $name"
      done
      # shellcheck disable=SC2086
      if ! clang -std=c17 -O0 -fwrapv -I"$w/c/core" -I"$w/consumer" $srcs "$w/consumer/sha256.c" "$w/core.o" -o "$bin" > "$w/tests.log" 2>&1; then
        { echo "FAIL-REASON: mutants.not-applied $id the mutated test binary did not build, log $w/tests.log"; sed 's/^/  | /' "$w/tests.log" | head -n 8; } > "$out"
        echo 3 > "$T/res/$idx.rc"; return
      fi
    fi
    cases=$("$bin" list) || { echo "FAIL-REASON: mutants.not-applied $id the list subcommand failed" > "$out"; echo 3 > "$T/res/$idx.rc"; return; }
    if [ -n "$EXCLUDE_PREFIXES" ]; then cases=$(printf '%s\n' $cases | excluded_filter); fi
    # Every case is an independent, read-only process: it reads fixtures under --root and writes
    # nothing there, so a bounded pool is safe and makes the sweep's wall time track the suite
    # size rather than the runner's per-process cost. Each case owns its log, exit code and name
    # file, and the observed set is collected after the pool drains, so the result is
    # order-independent. The pool size is overridable for a serial comparison run.
    MUTANT_CASE_JOBS=${MUTANT_CASE_JOBS:-4}
    case "$MUTANT_CASE_JOBS" in ''|*[!0-9]*|0) MUTANT_CASE_JOBS=4 ;; esac
    rm -rf "$w/cases" && mkdir -p "$w/cases" ||
      { echo "ENV: cannot create $w/cases" > "$out"; echo 3 > "$T/res/$idx.rc"; return; }
    case_idx=0
    for name in $cases; do
      case_idx=$((case_idx + 1))
      ( "$bin" case "$name" --root "$w" > "$w/cases/$case_idx.log" 2>&1
        echo $? > "$w/cases/$case_idx.rc"
        printf '%s\n' "$name" > "$w/cases/$case_idx.name" ) &
      if [ $((case_idx % MUTANT_CASE_JOBS)) -eq 0 ]; then wait; fi
    done
    wait
    for case_rc in "$w"/cases/*.rc; do
      [ -f "$case_rc" ] || continue
      [ "$(cat "$case_rc")" = 0 ] || observed="$observed $(cat "${case_rc%.rc}.name")"
    done
    o_core=$(printf '%s\n' $observed | sort | tr '\n' ',' | sed 's/,$//')
    d_core=$(printf '%s\n' $(printf '%s' "$d_core" | tr ',' ' ') | sort | tr '\n' ',' | sed 's/,$//')
  fi
  # the APU unit suites: the standalone test is built unsanitized at -O0 from the mutated copy; the cases whose CASE line is
  # missing from its output are the failing ones
  for set in dsp apu; do
    if [ "$set" = dsp ]; then
      [ "$have_dsp" = 1 ] || continue
      srcs="$w/c/apu/dsp.c"
    else
      [ "$have_apu" = 1 ] || continue
      srcs="$w/c/apu/spc700.c $w/c/apu/dsp.c"
    fi
    abin="$w/superfriendo-$set-tests"
    # shellcheck disable=SC2086
    if ! clang -std=c17 -fwrapv -O0 -I"$w/c/apu" "$w/tests/apu/${set}_tests.c" $srcs -o "$abin" > "$w/$set.log" 2>&1; then
      { echo "FAIL-REASON: mutants.not-applied $id the mutated $set test did not build, log $w/$set.log"; sed 's/^/  | /' "$w/$set.log" | head -n 8; } > "$out"
      echo 3 > "$T/res/$idx.rc"; return
    fi
    "$abin" > "$w/$set.out" 2> "$w/$set.err"
    sed -n 's/^CASE //p' "$w/$set.out" | sort > "$w/$set.cases"
    awk '/^#/ || NF == 0 { next } { print }' "$ROOT/checks/$set-tests.expected" | sort > "$w/$set.want"
    got=$(comm -23 "$w/$set.want" "$w/$set.cases" | tr '\n' ',' | sed 's/,$//')
    want=$(printf '%s\n' $(printf '%s' "$(if [ "$set" = dsp ]; then echo "$d_dsp"; else echo "$d_apu"; fi)" | tr ',' ' ') | sort | tr '\n' ',' | sed 's/,$//')
    if [ "$set" = dsp ]; then o_dsp=$got; d_dsp=$want; else o_apu=$got; d_apu=$want; fi
  done
  # the vector suites: the vector runner is built from the temp copy (unsanitized -O0) only when a suite is declared
  if [ "$have_mini" = 1 ] || [ "$have_sample" = 1 ]; then
    vbin="$w/superfriendo-cpu-vectors"
    if [ "$REUSE_TEST_OBJECTS" = 1 ]; then
      if ! clang -std=c17 -O0 -fwrapv -I"$w/c/core" -I"$w/consumer" \
          "$VECTOR_TEST_OBJECTS"/*.o "$SHARED_OBJECTS/sha256.o" "$w/core.o" -o "$vbin" > "$w/vec.log" 2>&1; then
        { echo "FAIL-REASON: mutants.not-applied $id the linked vector runner did not build, log $w/vec.log"; sed 's/^/  | /' "$w/vec.log" | head -n 8; } > "$out"
        echo 3 > "$T/res/$idx.rc"; return
      fi
    else
      if ! clang -std=c17 -O0 -fwrapv -I"$w/c/core" -I"$w/consumer" "$w/tests/core/cpu_vectors.c" "$w/tests/core/vecjson.c" \
           "$w/consumer/sha256.c" "$w/core.o" -o "$vbin" > "$w/vec.log" 2>&1; then
        { echo "FAIL-REASON: mutants.not-applied $id the mutated vector runner did not build, log $w/vec.log"; sed 's/^/  | /' "$w/vec.log" | head -n 8; } > "$out"
        echo 3 > "$T/res/$idx.rc"; return
      fi
    fi
    for set in mini sample; do
      if [ "$set" = mini ]; then
        [ "$have_mini" = 1 ] || continue
        vfile=$ROOT/fixtures/cpu/mini-vectors.jsonl; ops=$d_mini
      else
        [ "$have_sample" = 1 ] || continue
        vfile=$ROOT/fixtures/third-party/ssts-65816/sample.jsonl; ops=$d_sample
      fi
      want=""
      case "$ops" in
        -) ;;
        ops:*)
          ops=${ops#ops:}
          for name in $(printf '%s' "$ops" | tr ',' ' '); do
            if ! grep -q "^op=$(printf '%s' "$name" | tr 'a-f' 'A-F')\$" "$ROOT/checks/cpu-implemented.txt"; then
              echo "FAIL-REASON: mutants.not-applied $id suite $set names opcode $name, which is not in checks/cpu-implemented.txt" > "$out"
              echo 3 > "$T/res/$idx.rc"; return
            fi
          done
          want=$(vector_expected "$vfile" "$ops")
          if [ -z "$want" ]; then
            echo "FAIL-REASON: mutants.not-applied $id suite $set: no test of the file has opcode $ops" > "$out"; echo 3 > "$T/res/$idx.rc"; return
          fi
          ;;
        *) echo "FAIL-REASON: mutants.not-applied $id suite $set: spec '$ops' is neither - nor ops:XX[,YY]" > "$out"; echo 3 > "$T/res/$idx.rc"; return ;;
      esac
      if [ "$set" = sample ]; then
        ASAN_OPTIONS=abort_on_error=1 "$vbin" --vectors "$vfile" --implemented "$ROOT/checks/cpu-implemented.txt" --pins "$ROOT/checks/cpu-vectors.pins" \
          --set "$set" --waivers "$ROOT/checks/ssts65816-waivers.tsv" --report-failing > "$w/vec.out" 2> "$w/vec.err"
      else
        ASAN_OPTIONS=abort_on_error=1 "$vbin" --vectors "$vfile" --implemented "$ROOT/checks/cpu-implemented.txt" --pins "$ROOT/checks/cpu-vectors.pins" \
          --set "$set" --report-failing > "$w/vec.out" 2> "$w/vec.err"
      fi
      got=$(sed -n 's/^FAILING //p' "$w/vec.out" | sort)
      if [ "$set" = mini ]; then o_mini=$got; d_mini=$want; else o_sample=$got; d_sample=$want; fi
    done
  fi
  # verdict: a suite that declares failures but saw none is a survivor; any other difference is a mismatch
  if [ "$have_core" = 1 ] && [ -z "$o_core" ]; then any_empty=1; fi
  if [ "$have_mini" = 1 ] && [ -z "$o_mini" ]; then any_empty=1; fi
  if [ "$have_sample" = 1 ] && [ -z "$o_sample" ]; then any_empty=1; fi
  if [ "$have_dsp" = 1 ] && [ -z "$o_dsp" ]; then any_empty=1; fi
  if [ "$have_apu" = 1 ] && [ -z "$o_apu" ]; then any_empty=1; fi
  if [ "$have_dsp" = 1 ] && [ "$o_dsp" != "$d_dsp" ]; then bad=1; fi
  if [ "$have_apu" = 1 ] && [ "$o_apu" != "$d_apu" ]; then bad=1; fi
  if [ "$have_core" = 1 ] && [ "$o_core" != "$d_core" ]; then bad=1; fi
  if [ "$have_mini" = 1 ] && [ "$o_mini" != "$d_mini" ]; then bad=1; fi
  if [ "$have_sample" = 1 ] && [ "$o_sample" != "$d_sample" ]; then bad=1; fi
  if [ "$any_empty" = 1 ]; then
    echo "MUTANT $id survived" > "$out"; echo 1 > "$T/res/$idx.rc"
  elif [ "$bad" = 0 ]; then
    [ "$have_core" = 1 ] && report="failing=$o_core"
    [ "$have_dsp" = 1 ] && report="$report dsp=$o_dsp"
    [ "$have_apu" = 1 ] && report="$report apu=$o_apu"
    [ "$have_mini" = 1 ] && report="$report mini=$(printf '%s\n' "$o_mini" | grep -c .)"
    [ "$have_sample" = 1 ] && report="$report sample=$(printf '%s\n' "$o_sample" | grep -c .)"
    echo "MUTANT $id detected ${report# }" > "$out"; echo 0 > "$T/res/$idx.rc"
  else
    report=""
    [ "$have_core" = 1 ] && report="core declared=${d_core:--} observed=$o_core"
    [ "$have_dsp" = 1 ] && report="$report; dsp declared=$d_dsp observed=$o_dsp"
    [ "$have_apu" = 1 ] && report="$report; apu declared=$d_apu observed=$o_apu"
    [ "$have_mini" = 1 ] && report="$report; mini declared=$(printf '%s\n' "$d_mini" | grep -c .) observed=$(printf '%s\n' "$o_mini" | grep -c .) missing=$(comm -23 <(printf '%s\n' "$d_mini") <(printf '%s\n' "$o_mini") | tr '\n' ',') extra=$(comm -13 <(printf '%s\n' "$d_mini") <(printf '%s\n' "$o_mini") | tr '\n' ',')"
    [ "$have_sample" = 1 ] && report="$report; sample declared=$(printf '%s\n' "$d_sample" | grep -c .) observed=$(printf '%s\n' "$o_sample" | grep -c .) missing=$(comm -23 <(printf '%s\n' "$d_sample") <(printf '%s\n' "$o_sample") | head -n 5 | tr '\n' ',') extra=$(comm -13 <(printf '%s\n' "$d_sample") <(printf '%s\n' "$o_sample") | head -n 5 | tr '\n' ',')"
    echo "MUTANT $id mismatch ${report#; }" > "$out"; echo 2 > "$T/res/$idx.rc"
  fi
}

# run_param_control: preflight-level scenarios on temp tables; never a build (DEV2-M8 harness control).
run_param_control() {
  local P row hdr out rc want name self="$ROOT/checks/core-mutants.sh" saved_table saved_expect saved_id saved_ex bad pair s1 s2
  P=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-mutants-param.XXXXXX") || return 2
  T=$P
  trap 'rm -rf "$T"' EXIT
  row=bus-alias-ppu1-cpu
  hdr=$(awk -F '\t' '$1 == "id"' checks/mutants.tsv)
  [ -n "$hdr" ] || { echo "FAIL-REASON: mutants.param-control header"; return 1; }
  { printf '%s\n' "$hdr"; awk -F '\t' '$1 == "none"' checks/mutants.tsv; awk -F '\t' -v r="$row" '$1 == r' checks/mutants.tsv; } > "$P/one.tsv"
  { printf '%s\n' "$hdr"; awk -F '\t' '$1 == r' r="$row" checks/mutants.tsv; } > "$P/nonone.tsv"
  # 1. a mutant count different from --expect is refused
  out=$(/bin/bash "$self" --preflight-table "$P/one.tsv" --expect 2 2>&1); rc=$?
  [ "$rc" = 1 ] && printf '%s\n' "$out" | grep -q '^FAIL-REASON: mutants.count ' || { echo "FAIL-REASON: mutants.param-control count-mismatch"; return 1; }
  echo "CONTROL count-mismatch detected"
  # 2. a table without a none row is refused
  out=$(/bin/bash "$self" --preflight-table "$P/nonone.tsv" --expect 1 2>&1); rc=$?
  [ "$rc" = 1 ] && printf '%s\n' "$out" | grep -q '^FAIL-REASON: mutants.control-missing ' || { echo "FAIL-REASON: mutants.param-control none-missing"; return 1; }
  echo "CONTROL none-missing detected"
  # 3. the exclusion removes exactly the matching cases (counted independently from checks/core-tests.expected)
  out=$(/bin/bash "$self" --preflight-table "$P/one.tsv" --expect 1 --exclude-prefix apu. 2>&1); rc=$?
  want=$(grep -c '^apu\.' checks/core-tests.expected)
  [ "$rc" = 0 ] && [ "$want" -gt 0 ] && printf '%s\n' "$out" | grep -q "; excluded=$want\$" || { echo "FAIL-REASON: mutants.param-control exclude-count"; return 1; }
  echo "CONTROL exclude-count detected excluded=$want"
  out=$(/bin/bash "$self" --preflight-table "$P/one.tsv" --expect 1 --exclude-prefix nosuchprefix. 2>&1); rc=$?
  [ "$rc" = 0 ] && printf '%s\n' "$out" | grep -q '; excluded=0$' || { echo "FAIL-REASON: mutants.param-control exclude-zero"; return 1; }
  echo "CONTROL exclude-zero detected"
  # 4. a row declaring an excluded case is refused
  out=$(/bin/bash "$self" --preflight-table "$P/one.tsv" --expect 1 --exclude-prefix bus. 2>&1); rc=$?
  [ "$rc" = 1 ] && printf '%s\n' "$out" | grep -q '^FAIL-REASON: mutants.excluded-declared ' || { echo "FAIL-REASON: mutants.param-control excluded-declared"; return 1; }
  echo "CONTROL excluded-declared detected"
  # 5. the preflight control of a small table, in-process: a real --id passes, an --id absent from the table does not
  saved_table=$TABLE; saved_expect=$EXPECT_MUTANTS; saved_id=$ID_ARG; saved_ex=$EXCLUDE_PREFIXES
  TABLE=$P/one.tsv; EXPECT_MUTANTS=1; ID_ARG=$row; EXCLUDE_PREFIXES=""
  out=$(run_preflight_control 2>&1) || { echo "FAIL-REASON: mutants.param-control control-forward"; printf '%s\n' "$out" | sed 's/^/  | /'; return 1; }
  echo "CONTROL control-forward detected"
  ID_ARG=nosuchrow
  check_id_known > /dev/null 2>&1 && { echo "FAIL-REASON: mutants.param-control id-unknown"; return 1; }
  out=$(run_preflight_control 2>&1) && { echo "FAIL-REASON: mutants.param-control id-unknown"; return 1; }
  TABLE=$saved_table; EXPECT_MUTANTS=$saved_expect; ID_ARG=$saved_id; EXCLUDE_PREFIXES=$saved_ex
  echo "CONTROL id-unknown detected"
  # 6. shard selection: --control is refused, malformed shards are refused, the per-shard counts are
  #    ceil(N/2) and floor(N/2) derived from EXPECT_MUTANTS (so no literal here binds to the table count),
  #    a table that cannot sum to EXPECT_MUTANTS is refused, and an empty shard is refused.
  out=$(/bin/bash "$self" --control --shard 1/2 2>&1); rc=$?
  [ "$rc" = 2 ] || { echo "FAIL-REASON: mutants.param-control shard-control rc=$rc"; return 1; }
  echo "CONTROL shard-control detected"
  for bad in 3/2 0/2 1/0 1/; do
    out=$(/bin/bash "$self" --preflight --shard "$bad" 2>&1); rc=$?
    [ "$rc" = 2 ] || { echo "FAIL-REASON: mutants.param-control shard-malformed $bad rc=$rc"; return 1; }
  done
  echo "CONTROL shard-malformed detected"
  s1=$(( (EXPECT_MUTANTS + 1) / 2 ))
  s2=$(( EXPECT_MUTANTS / 2 ))
  for pair in "1/2:$s1" "2/2:$s2"; do
    out=$(/bin/bash "$self" --preflight-table checks/mutants.tsv --expect "$EXPECT_MUTANTS" --shard "${pair%%:*}" 2>&1); rc=$?
    [ "$rc" = 0 ] && printf '%s\n' "$out" | grep -q "shard=${pair%%:*} mutants=${pair##*:}\$" || {
      echo "FAIL-REASON: mutants.param-control shard-count ${pair} rc=$rc"
      printf '%s\n' "$out" | sed 's/^/  | /'
      return 1
    }
  done
  echo "CONTROL shard-count detected $s1+$s2"
  awk -F '\t' -v drop="$row" '($1 == "id") || ($1 != drop) { print }' checks/mutants.tsv > "$P/minus-one.tsv"
  out=$(/bin/bash "$self" --preflight-table "$P/minus-one.tsv" --expect "$EXPECT_MUTANTS" --shard 1/2 2>&1); rc=$?
  [ "$rc" = 1 ] && printf '%s\n' "$out" | grep -q '^FAIL-REASON: mutants.count ' || { echo "FAIL-REASON: mutants.param-control shard-count-mismatch rc=$rc"; return 1; }
  echo "CONTROL shard-count-mismatch detected"
  out=$(/bin/bash "$self" --preflight-table "$P/one.tsv" --expect 1 --shard 2/2 2>&1); rc=$?
  [ "$rc" = 1 ] && printf '%s\n' "$out" | grep -q '^FAIL-REASON: mutants.shard-empty' || { echo "FAIL-REASON: mutants.param-control shard-empty rc=$rc"; return 1; }
  echo "CONTROL shard-empty detected"
  rm -rf "$P"
  echo "core-mutants: param control ok"
}
if [ "$PARAM_CONTROL" = 1 ]; then
  run_param_control || exit $?
  exit 0
fi

preflight_mutants || exit $?
[ "$PREFLIGHT_ONLY" = 0 ] || exit 0

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-mutants.XXXXXX") || exit 2
trap 'kill $(jobs -p) 2>/dev/null; rm -rf "$T"' EXIT
mkdir -p "$T/res" || exit 2
if [ "$CONTROL" = 1 ]; then run_preflight_control || exit 1; fi

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
export CHECK_OUT
. "$ROOT/scripts/lib/ensure-s0-fixtures.sh" || exit 2
. "$ROOT/scripts/lib/ensure-size-fixtures.sh" || exit 2
. "$ROOT/scripts/lib/ensure-ppu-fixtures.sh" || exit 2
. "$ROOT/scripts/lib/ensure-dma-fixtures.sh" || exit 2
. "$ROOT/scripts/lib/ensure-firstframe-fixtures.sh" || exit 2
. "$ROOT/scripts/lib/ensure-apumix-fixtures.sh" || exit 2
ensure_s0_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: mutants.s0-fixtures'; exit 2; }
ensure_cart_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: mutants.cart-fixtures'; exit 2; }
ensure_size_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: mutants.size-fixtures'; exit 2; }
ensure_ppu_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: mutants.ppu-fixtures'; exit 2; }
ensure_dma_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: mutants.dma-fixtures'; exit 2; }
ensure_firstframe_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: mutants.firstframe-fixtures'; exit 2; }
ensure_apumix_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: mutants.apumix-fixtures'; exit 2; }

JOBS=$(sysctl -n hw.ncpu 2>/dev/null)
case "$JOBS" in ''|*[!0-9]*) JOBS=1 ;; esac
[ "$JOBS" -gt 12 ] && JOBS=12
[ "$JOBS" -lt 1 ] && JOBS=1

if [ "$REUSE_TEST_OBJECTS" = 1 ]; then
  prepare_shared_objects || exit $?
fi

# Read the table, start the mutants with a bounded job count. MUT_K is the 1-based ordinal over every
# mutant row (none excluded) in table order, so the shard partition matches the unsharded run's order.
IDX=0
MUT_K=0
while IFS="$(printf '\t')" read -r id file old new expect; do
  case "$id" in ''|'#'*|id) continue ;; esac
  if [ "$CONTROL" = 1 ]; then
    [ "$id" = none ] || continue
  else
    [ "$id" != none ] || continue
    MUT_K=$((MUT_K + 1))
    if [ "$SHARD_SET" = 1 ] && [ $(( (MUT_K - 1) % SHARD_N + 1 )) -ne "$SHARD_I" ]; then continue; fi
  fi
  IDX=$((IDX + 1))
  while [ "$(jobs -r | wc -l | tr -d ' ')" -ge "$JOBS" ]; do sleep 0.2; done
  run_mutant "$IDX" "$id" "$file" "$old" "$new" "$expect" &
done < "$TABLE"
wait
if [ "$SHARD_SET" = 1 ] && [ "$IDX" != "$SHARD_MUTANTS" ]; then
  echo "FAIL-REASON: mutants.shard-count shard=$SHARD_I/$SHARD_N ran $IDX mutant(s), preflight counted $SHARD_MUTANTS"
  exit 1
fi
if [ "$IDX" = 0 ]; then
  echo "FAIL-REASON: mutants.not-applied $TABLE has no mutant rows to run"
  exit 1
fi

NOTAPPLIED=0; SURVIVED=0; MISMATCH=0
i=1
while [ "$i" -le "$IDX" ]; do
  cat "$T/res/$i.out"
  case "$(cat "$T/res/$i.rc" 2>/dev/null)" in
    0) ;;
    1) SURVIVED=$((SURVIVED + 1)) ;;
    2) MISMATCH=$((MISMATCH + 1)) ;;
    *) NOTAPPLIED=$((NOTAPPLIED + 1)) ;;
  esac
  i=$((i + 1))
done

if [ "$NOTAPPLIED" != 0 ]; then
  echo "FAIL-REASON: mutants.not-applied $NOTAPPLIED mutant(s) could not be applied, rebuilt or run"
  exit 1
fi
if [ "$SURVIVED" != 0 ]; then
  echo "FAIL-REASON: mutants.survived $SURVIVED mutant(s) were not detected by any core test case"
  exit 1
fi
if [ "$MISMATCH" != 0 ]; then
  echo "FAIL-REASON: mutants.mismatch $MISMATCH mutant(s) were caught by a different set of cases than declared"
  exit 1
fi
if [ "$SHARD_SET" = 1 ]; then
  echo "core-mutants: $IDX mutant(s) each detected by exactly its declared cases shard=$SHARD_I/$SHARD_N rows=$EXPECT_MUTANTS mutants=$IDX${EXCLUDE_PREFIXES:+ excluded=$EXCLUDED_COUNT}"
elif [ -n "$EXCLUDE_PREFIXES" ]; then
  echo "core-mutants: $IDX mutant(s) each detected by exactly its declared cases excluded=$EXCLUDED_COUNT"
else
  echo "core-mutants: $IDX mutant(s) each detected by exactly its declared cases"
fi
