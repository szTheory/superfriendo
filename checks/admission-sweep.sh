#!/bin/bash
# checks/admission-sweep.sh - load admission is classified by class, reason and farthest stage (Phase 43;
# ADMIT-01, ADMIT-02).
# Runs `superfriendo-admit` from the relocated, sanitized consumer build (checks/build-relocate.sh built it from
# the MOVED install prefix) over ledger-pinned generated images and one-byte mutations in a task-owned
# mktemp directory. Every result must equal the exact nine-field ADMIT line, in the locked field order
# profile, class, reason, stage, admitted, fallback, mapping, region, size:
#   pass image, default advance        class=none reason=none stage=rendered admitted=declared fallback=none mapping=declared region=declared size=declared
#   pass image, --advance 0            class=none reason=none stage=loaded admitted=declared fallback=none mapping=declared region=declared size=declared
#   diag-s0-region-0d.sfc              class=none reason=none stage=rendered admitted=declared fallback=none mapping=declared region=declared size=declared
#   diag-s0-region-ff.sfc              class=none reason=none stage=rendered admitted=inferred fallback=ntsc-assumed mapping=declared region=inferred-ntsc size=declared
#   diag-s0-nonpow2.sfc                class=content-size reason=snes.declared-size-mismatch stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none
#   diag-s0-region-ambiguous.sfc       class=region reason=snes.region-ambiguous stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none
#   pass copy, 0x7FD9 = 0x02           class=region reason=snes.region-not-ntsc stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none
#   diag-s0-copier.sfc                 class=none reason=none stage=rendered admitted=declared fallback=copier-stripped mapping=declared region=declared size=declared
#   diag-size-3m.sfc                   class=none reason=none stage=rendered admitted=declared fallback=mirrored mapping=declared region=declared size=declared
#   diag-size-3m-copier.sfc            class=none reason=none stage=rendered admitted=declared fallback=mirrored,copier-stripped mapping=declared region=declared size=declared
#   diag-size-shape.sfc                class=size reason=snes.size-unsupported-shape stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none
#   sparse over-cap file               class=content-size reason=snes.size-over-cap stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none
#   pass copy, 0x7FD5 = 0x00           class=none reason=none stage=rendered admitted=inferred fallback=ntsc-assumed,mapping-inferred,header-inferred mapping=inferred-lorom region=inferred-ntsc size=inferred
#   zero-filled 32 KiB image           class=header reason=snes.header-missing stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none
#   pass copy, 0x7FC0 = 0x00           class=none reason=none stage=rendered admitted=declared fallback=checksum-mismatch mapping=declared region=declared size=declared
#   pass copy, 0x7FD6 = 0x01           class=cartridge reason=snes.cartridge-unsupported stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none
# A refusal carries the fixed tail admitted=none fallback=none mapping=none region=none size=none, so a later
# refusal-to-admission flip changes values, not line shape. Every emitted line is also checked for the admitted fold:
# admitted must equal the OR-fold of mapping, region and size (any inferred or inferred-ntsc -> inferred; else all
# three declared -> declared; else none), and a mismatch prints admission.admitted-fold. Two region reasons prove the
# class is not the reason. The completeness diff compares every `return "snes...."` literal of c/core/sys.c (minus
# snes.null-envelope) with the tool's table in both directions (admission.completeness); the checksum pair is metadata
# (Phase 56, HEADER-01), so snes.checksum-invalid exists on neither side and a mismatch is the fallback word
# checksum-mismatch, recomputed by the tool from the file bytes. The five class names, three
# stage names and the four source words declared, inferred, inferred-ntsc, none must appear in docs/admission.md
# (admission.doc). A mismatched line
# prints admission.class-mismatch or admission.stage-mismatch; a tool failure prints admission.run.
# `--control` runs the pass-7fd6.sfc cartridge image (real class=cartridge reason=snes.cartridge-unsupported)
# with its expected class altered to content-size reason=snes.size-over-cap and requires the comparison to fail
# with FAIL-REASON: admission.class-mismatch, so a bare non-zero exit is not detection. A stuck-on probe then
# requires the same image with its real expectation to match exactly, so a detector that rejects everything also
# fails. It prints FAIL-REASON: admission.taxonomy-control-detected and exits 1 only when both hold, and
# FAIL-REASON: admission.taxonomy-control-missed (also exit 1) otherwise.
# Needs CHECK_OUT/consumer-build/superfriendo-admit, the seven images under
# CHECK_OUT/fixtures/s0-source/run-a and the three size images under CHECK_OUT/fixtures/size-source/run-a (exit 2
# otherwise); the sparse over-cap file is created in this script's own mktemp directory. The tool reads only the files
# given to it, prints no path and writes nothing; this script writes only its own mktemp directory. Never enables
# LeakSanitizer (unsupported on macOS; the counting allocator is the leak oracle).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: admission-sweep.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BIN="$CHECK_OUT/consumer-build/superfriendo-admit"
FIXDIR="$CHECK_OUT/fixtures/s0-source/run-a"
SIZEDIR="$CHECK_OUT/fixtures/size-source/run-a"
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
for name in diag-s0-pass.sfc diag-s0-fail.sfc diag-s0-copier.sfc diag-s0-nonpow2.sfc diag-s0-region-ambiguous.sfc diag-s0-region-0d.sfc diag-s0-region-ff.sfc; do
  [ -f "$FIXDIR/$name" ] || { echo "ENV: $FIXDIR/$name is missing; run scripts/check.sh (or checks/s0-source.sh) first" >&2; exit 2; }
done
for name in diag-size-3m.sfc diag-size-3m-copier.sfc diag-size-shape.sfc; do
  [ -f "$SIZEDIR/$name" ] || { echo "ENV: $SIZEDIR/$name is missing; run scripts/check.sh (or checks/size-source.sh) first" >&2; exit 2; }
done

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-admission.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

# Field extractors for the locked nine-field line. class, stage, admitted, mapping and region are each followed by
# another field, so they are anchored on the following space; size is the locked last field, so it is end-anchored.
class_of() { sed -n 's/^ADMIT .* class=\([^ ]*\) .*$/\1/p'; }
stage_of() { sed -n 's/^ADMIT .* stage=\([^ ]*\) .*$/\1/p'; }
admitted_of() { sed -n 's/^ADMIT .* admitted=\([^ ]*\) .*$/\1/p'; }
mapping_of() { sed -n 's/^ADMIT .* mapping=\([^ ]*\) .*$/\1/p'; }
region_of() { sed -n 's/^ADMIT .* region=\([^ ]*\) .*$/\1/p'; }
size_of() { sed -n 's/^ADMIT .* size=\([^ ]*\)$/\1/p'; }

# check_line CONTENT EXPECTED [ARGS...]: run the tool, assert the admitted fold on the emitted line, then compare the
# whole line. Returns 1 and prints a stable token on a mismatch; 0 on an exact match.
check_line() {
  local content=$1 expected=$2 out rc actual_class actual_stage want_class want_stage
  local actual_admitted actual_mapping actual_region actual_size want_admitted
  shift 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --content "$content" "$@" 2>"$T/err")
  rc=$?
  if [ "$rc" != 0 ]; then
    cat "$T/err" >&2
    echo "FAIL-REASON: admission.run superfriendo-admit exited $rc"
    return 1
  fi
  # The admitted fold: admitted must be the OR-fold of the three sources on the actual emitted line, so a wrong
  # derivation fails even when the expected line was edited to match it.
  actual_admitted=$(printf '%s\n' "$out" | admitted_of)
  actual_mapping=$(printf '%s\n' "$out" | mapping_of)
  actual_region=$(printf '%s\n' "$out" | region_of)
  actual_size=$(printf '%s\n' "$out" | size_of)
  if [ "$actual_mapping" = inferred ] || [ "$actual_mapping" = inferred-lorom ] || \
     [ "$actual_mapping" = inferred-hirom ] || [ "$actual_region" = inferred ] || \
     [ "$actual_region" = inferred-ntsc ] || [ "$actual_size" = inferred ]; then
    want_admitted=inferred
  elif [ "$actual_mapping" = declared ] && [ "$actual_region" = declared ] && [ "$actual_size" = declared ]; then
    want_admitted=declared
  else
    want_admitted=none
  fi
  if [ "$actual_admitted" != "$want_admitted" ]; then
    echo "FAIL-REASON: admission.admitted-fold expected admitted=$want_admitted from mapping=$actual_mapping region=$actual_region size=$actual_size got '$out'"
    return 1
  fi
  [ "$out" = "$expected" ] && return 0
  actual_class=$(printf '%s\n' "$out" | class_of)
  actual_stage=$(printf '%s\n' "$out" | stage_of)
  want_class=$(printf '%s\n' "$expected" | class_of)
  want_stage=$(printf '%s\n' "$expected" | stage_of)
  if [ "$actual_class" != "$want_class" ]; then
    echo "FAIL-REASON: admission.class-mismatch expected '$expected' got '$out'"
  elif [ "$actual_stage" != "$want_stage" ]; then
    echo "FAIL-REASON: admission.stage-mismatch expected '$expected' got '$out'"
  else
    echo "FAIL-REASON: admission.class-mismatch expected '$expected' got '$out'"
  fi
  return 1
}

# The four mutated pass copies: one byte each, in the task-owned directory. The checksum mutation changes the title
# byte at 0x7FC0 (not code, and not one of the four pair bytes the fold substitutes), so the declared pair no longer
# matches the folded sum and the pair is metadata, not a refusal.
cp "$FIXDIR/diag-s0-pass.sfc" "$T/pass-7fd5.sfc" || exit 2
cp "$FIXDIR/diag-s0-pass.sfc" "$T/pass-7fd6.sfc" || exit 2
cp "$FIXDIR/diag-s0-pass.sfc" "$T/pass-7fd9.sfc" || exit 2
cp "$FIXDIR/diag-s0-pass.sfc" "$T/pass-checksum.sfc" || exit 2
printf '\000' | dd of="$T/pass-7fd5.sfc" bs=1 seek=$((0x7FD5)) conv=notrunc 2>/dev/null || exit 2
printf '\001' | dd of="$T/pass-7fd6.sfc" bs=1 seek=$((0x7FD6)) conv=notrunc 2>/dev/null || exit 2
printf '\002' | dd of="$T/pass-7fd9.sfc" bs=1 seek=$((0x7FD9)) conv=notrunc 2>/dev/null || exit 2
printf '\000' | dd of="$T/pass-checksum.sfc" bs=1 seek=$((0x7FC0)) conv=notrunc 2>/dev/null || exit 2

if [ "$CONTROL" = 1 ]; then
  # The cartridge image (pass-7fd6.sfc, 0x7FD6 = 0x01) really is class=cartridge reason=snes.cartridge-unsupported;
  # an expectation altered to class=content-size reason=snes.size-over-cap must be detected as a class mismatch.
  # Detection requires FAIL-REASON: admission.class-mismatch with the actual class in the message, so a bare
  # non-zero exit (a tool crash, a wrong reason, a stage mismatch) is not detection.
  if check_line "$T/pass-7fd6.sfc" \
      "ADMIT profile=s0-ntsc-lorom class=content-size reason=snes.size-over-cap stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none" \
      > "$T/control.out" 2>&1; then
    echo "FAIL-REASON: admission.taxonomy-control-missed the altered cartridge class was not detected"
    exit 1
  fi
  if ! grep -q '^FAIL-REASON: admission.class-mismatch' "$T/control.out"; then
    echo "FAIL-REASON: admission.taxonomy-control-missed the rejection was not admission.class-mismatch"
    exit 1
  fi
  # Stuck-on probe: a detector that rejects everything is not detection. The same image with its real
  # expectation must still match exactly, or the control is folded into the missed branch.
  if ! check_line "$T/pass-7fd6.sfc" \
      "ADMIT profile=s0-ntsc-lorom class=cartridge reason=snes.cartridge-unsupported stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none" \
      > "$T/control-real.out" 2>&1; then
    echo "FAIL-REASON: admission.taxonomy-control-missed the unaltered line did not match (detector is stuck-on)"
    exit 1
  fi
  echo "FAIL-REASON: admission.taxonomy-control-detected the altered cartridge class (content-size) was detected as a class mismatch"
  exit 1
fi

# The completeness diff: every core content-refusal literal, minus the null-argument id, against the
# tool's table, in both directions.
grep -o 'return "snes\.[a-z-]*"' c/core/sys.c | sed 's/^return "//; s/"$//' | grep -v '^snes\.null-envelope$' | sort -u > "$T/core.ids"
grep -o '"snes\.[a-z-]*"' consumer/admission.c | sed 's/^"//; s/"$//' | sort -u > "$T/tool.ids"
if ! diff -u "$T/core.ids" "$T/tool.ids" > "$T/ids.diff"; then
  cat "$T/ids.diff"
  echo "FAIL-REASON: admission.completeness the tool table and c/core/sys.c refusal ids differ"
  exit 1
fi

# The taxonomy doc must name every class, stage and source word.
for name in region size header cartridge content-size; do
  grep -Fq "$name" docs/admission.md || { echo "FAIL-REASON: admission.doc class $name is missing from docs/admission.md"; exit 1; }
done
for name in refused-at-load loaded rendered; do
  grep -Fq "$name" docs/admission.md || { echo "FAIL-REASON: admission.doc stage $name is missing from docs/admission.md"; exit 1; }
done
for name in declared inferred inferred-ntsc inferred-lorom inferred-hirom none; do
  grep -Fq "$name" docs/admission.md || { echo "FAIL-REASON: admission.doc source word $name is missing from docs/admission.md"; exit 1; }
done

check_line "$FIXDIR/diag-s0-pass.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=none reason=none stage=rendered admitted=declared fallback=none mapping=declared region=declared size=declared" || exit 1
check_line "$FIXDIR/diag-s0-pass.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=none reason=none stage=loaded admitted=declared fallback=none mapping=declared region=declared size=declared" --advance 0 || exit 1
check_line "$FIXDIR/diag-s0-region-0d.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=none reason=none stage=rendered admitted=declared fallback=none mapping=declared region=declared size=declared" || exit 1
check_line "$FIXDIR/diag-s0-region-ff.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=none reason=none stage=rendered admitted=inferred fallback=ntsc-assumed mapping=declared region=inferred-ntsc size=declared" || exit 1
check_line "$FIXDIR/diag-s0-nonpow2.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=content-size reason=snes.declared-size-mismatch stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none" || exit 1
check_line "$FIXDIR/diag-s0-region-ambiguous.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=region reason=snes.region-ambiguous stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none" || exit 1
check_line "$T/pass-7fd9.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=region reason=snes.region-not-ntsc stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none" || exit 1
check_line "$FIXDIR/diag-s0-copier.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=none reason=none stage=rendered admitted=declared fallback=copier-stripped mapping=declared region=declared size=declared" || exit 1
check_line "$SIZEDIR/diag-size-3m.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=none reason=none stage=rendered admitted=declared fallback=mirrored mapping=declared region=declared size=declared" || exit 1
check_line "$SIZEDIR/diag-size-3m-copier.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=none reason=none stage=rendered admitted=declared fallback=mirrored,copier-stripped mapping=declared region=declared size=declared" || exit 1
check_line "$SIZEDIR/diag-size-shape.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=size reason=snes.size-unsupported-shape stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none" || exit 1
dd if=/dev/zero of="$T/overcap.sfc" bs=1 count=0 seek=4194305 2>/dev/null || exit 2
check_line "$T/overcap.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=content-size reason=snes.size-over-cap stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none" || exit 1
check_line "$T/pass-7fd5.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=none reason=none stage=rendered admitted=inferred fallback=ntsc-assumed,mapping-inferred,header-inferred mapping=inferred-lorom region=inferred-ntsc size=inferred" || exit 1
# A genuinely unmappable headerless image: zero fill has no reset vector >= 0x8000 for either mapping, so neither
# candidate qualifies and the inference refuses snes.header-missing (HEADER-03).
dd if=/dev/zero of="$T/unmappable.sfc" bs=1 count=32768 2>/dev/null || exit 2
check_line "$T/unmappable.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=header reason=snes.header-missing stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none" || exit 1
check_line "$T/pass-checksum.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=none reason=none stage=rendered admitted=declared fallback=checksum-mismatch mapping=declared region=declared size=declared" || exit 1
check_line "$T/pass-7fd6.sfc" \
  "ADMIT profile=s0-ntsc-lorom class=cartridge reason=snes.cartridge-unsupported stage=refused-at-load admitted=none fallback=none mapping=none region=none size=none" || exit 1

NIDS=$(grep -c . "$T/core.ids")
echo "admission-sweep: 5 classes region,size,header,cartridge,content-size; 3 stages refused-at-load,loaded,rendered; $NIDS ids classified; 16 cases match"
