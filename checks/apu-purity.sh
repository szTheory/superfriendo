#!/bin/bash
# checks/apu-purity.sh - the purity rules of c/core (checks/core-purity.sh, COR-01) applied to the standalone audio
# units in c/apu (plan 07-02; APU-01). It copies c/apu/*.{c,h,inc} into a temp root as c/core and runs
# checks/core-purity.sh --root on it, so the compiled objects (Mach-O arm64 and x86_64 ELF) are judged by exactly the
# same rules: imports a subset of memcpy/memset/memmove/memcmp, allowlisted sections (no mutable static), no
# privileged opcode, no floating point, no stored `seed`.
# Usage: apu-purity.sh [--control]. Exit 0 clean, 1 finding, 2 environment.
#   --control  plants a file-scope mutable static in the temp copy and requires `FAIL-REASON: purity.section`;
#              then prints that line and exits 1.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: apu-purity.sh [--control]" >&2; exit 2 ;;
esac
[ -d c/apu ] || { echo "ENV: c/apu is missing" >&2; exit 2; }
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-apupurity.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

mkdir -p "$D/root/c/core" "$D/out" || exit 2
for f in c/apu/*.c c/apu/*.h c/apu/*.inc; do
  [ -f "$f" ] || continue
  cp "$f" "$D/root/c/core/" || exit 2
done
chmod -R u+w "$D/root/c/core" || exit 2

if [ "$CONTROL" = 1 ]; then
  {
    echo 'static int purity_control_counter;'
    echo 'int purity_control_bump(void) { purity_control_counter += 1; return purity_control_counter; }'
  } > "$D/root/c/core/purity_control_plant.c"
fi

CHECK_OUT="$D/out" /bin/bash checks/core-purity.sh --root "$D/root" > "$D/run.log" 2>&1
RC=$?
cat "$D/run.log"
if [ "$CONTROL" = 1 ]; then
  if [ "$RC" = 1 ] && grep -qx 'FAIL-REASON: purity.section' "$D/run.log"; then
    echo "apu-purity control: the planted mutable static was caught"
    exit 1
  fi
  echo "FAIL-REASON: apu-purity.control-misfire the planted mutable static was not caught as purity.section (exit $RC)"
  exit 1
fi
exit "$RC"
