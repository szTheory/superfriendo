#!/bin/bash
# checks/profile-rule-cross-check.sh - the duplicated 0x7FD6 profile rule must agree (Phase 56, HEADER-04; T-56-09).
# The adapter (libretro/superfriendo_libretro.c) and the build-tree tool (consumer/admission.c) each carry the same
# static profile_for helper inside stable marker comments (profile-rule-begin / profile-rule-end). This required check
# extracts each marked body with sed, compiles two tiny drivers in its own mktemp directory and requires byte-identical
# output over a fixture table: lengths 0x7FD5, 0x7FD6, 0x7FD7 and 0x8000, with byte 0x7FD6 set to 0x00, 0x01 and 0x02
# where in bounds. A missing clang or an unextractable block exits 2; a disagreement prints a stable FAIL-REASON token
# and exits 1. `--control` mutates one extracted copy (0x02 to 0x03) and requires the comparison to detect it, so a
# detector that accepts everything fails (it exits 0, which the runner records as E_CONTROL_PASSED). The check is
# read-only on the repo and writes only its own mktemp directory; it adds no public function (the locked [Duplicated
# profile rule] decision).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: profile-rule-cross-check.sh [--control]" >&2; exit 2 ;;
esac

ADAPTER=libretro/superfriendo_libretro.c
TOOL=consumer/admission.c
[ -f "$ADAPTER" ] || { echo "ENV: $ADAPTER is missing" >&2; exit 2; }
[ -f "$TOOL" ] || { echo "ENV: $TOOL is missing" >&2; exit 2; }
command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-profile-rule.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

# extract_block SOURCE OUTPUT: writes the marked helper body; returns 1 when the block is missing, empty or wrong.
extract_block() {
  sed -n '/profile-rule-begin/,/profile-rule-end/p' "$1" | sed '1d;$d' > "$2" || return 1
  [ -s "$2" ] || return 1
  grep -q 'static const char \*profile_for(const uint8_t \*bytes, size_t size)' "$2" || return 1
  return 0
}

# write_driver BLOCK OUTPUT: the extracted helper plus the shared fixture driver.
write_driver() {
  {
    echo '#include <stddef.h>'
    echo '#include <stdint.h>'
    echo '#include <stdio.h>'
    cat "$1"
    cat <<'DRIVER_END'
static const uint32_t k_sizes[4] = {0x7FD5u, 0x7FD6u, 0x7FD7u, 0x8000u};
static const uint32_t k_values[3] = {0x00u, 0x01u, 0x02u};
int main(void) {
  static uint8_t bytes[0x8000u];
  uint32_t s;
  uint32_t v;
  for (s = 0u; s < 4u; s++) {
    for (v = 0u; v < 3u; v++) {
      bytes[0x7FD6u] = (uint8_t)k_values[v];
      printf("%u %u %s\n", (unsigned)k_sizes[s], (unsigned)k_values[v], profile_for(bytes, (size_t)k_sizes[s]));
    }
  }
  return 0;
}
DRIVER_END
  } > "$2"
}

# compile_driver SOURCE BINARY: returns 1 and prints the compiler output on failure.
compile_driver() {
  clang -std=c17 -Wall -Wextra -Werror "$1" -o "$2" > "$T/compile.log" 2>&1 || { cat "$T/compile.log" >&2; return 1; }
  return 0
}

# run_pair ADAPTER_BLOCK TOOL_BLOCK OUT_A OUT_B: 0 agreement, 1 disagreement, 2 build/run failure.
run_pair() {
  write_driver "$1" "$T/adapter.c" || return 2
  write_driver "$2" "$T/tool.c" || return 2
  compile_driver "$T/adapter.c" "$T/adapter.bin" || return 2
  compile_driver "$T/tool.c" "$T/tool.bin" || return 2
  "$T/adapter.bin" > "$3" || return 2
  "$T/tool.bin" > "$4" || return 2
  diff -u "$3" "$4" > "$T/profile.diff"
  return $?
}

extract_block "$ADAPTER" "$T/adapter.inc" || { echo "ENV: the adapter profile-rule block is unextractable" >&2; exit 2; }
extract_block "$TOOL" "$T/tool.inc" || { echo "ENV: the tool profile-rule block is unextractable" >&2; exit 2; }

if [ "$CONTROL" = 1 ]; then
  # Mutate one extracted copy (0x02 -> 0x03). The fixture row with value 0x02 at an in-bounds length must then differ;
  # a detector that accepts everything sees agreement and exits 0, which the runner records as E_CONTROL_PASSED.
  sed 's/0x02u/0x03u/' "$T/adapter.inc" > "$T/adapter-mutant.inc" || exit 2
  run_pair "$T/adapter-mutant.inc" "$T/tool.inc" "$T/mutant.out" "$T/tool-control.out"
  rc=$?
  if [ "$rc" = 1 ]; then
    echo "FAIL-REASON: profile.cross-check the control detected the mutated rule"
    exit 1
  fi
  if [ "$rc" = 0 ]; then
    echo "profile-rule-cross-check: control did not detect the mutated rule" >&2
    exit 0
  fi
  echo "ENV: the control driver failed to build or run" >&2
  exit 2
fi

run_pair "$T/adapter.inc" "$T/tool.inc" "$T/adapter.out" "$T/tool.out"
rc=$?
if [ "$rc" = 0 ]; then
  echo "profile-rule-cross-check: both implementations agree over $(wc -l < "$T/adapter.out" | tr -d ' ') fixture rows"
  exit 0
fi
if [ "$rc" = 1 ]; then
  cat "$T/profile.diff" >&2
  echo "FAIL-REASON: profile.cross-check the adapter and tool profile rules disagree"
  exit 1
fi
echo "ENV: a driver failed to build or run" >&2
exit 2
