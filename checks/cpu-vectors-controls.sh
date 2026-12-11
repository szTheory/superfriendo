#!/bin/bash
# checks/cpu-vectors-controls.sh - the data-level controls of the CPU vector comparator (plan 02-13; D-25, CPU-02,
# ROADMAP SC1 corrupted-expectation control). A green vector row means the CPU agrees with the vectors only if the
# comparator is able to disagree. This row proves it on the LIVE data:
#   1. the twin: each set's unmodified live file (fixtures/cpu/mini-vectors.jsonl, the vendored G3 sample) must pass
#      with the exact counts the pins say (ran = <set>.tests, fail=0, ratchet = pinned.<set>.unimplemented,
#      pass = ran - ratchet; derived from checks/cpu-vectors.pins and checks/cpu-implemented.txt, never from a run);
#   2. every variant of fixtures/cpu/controls.txt is built at run time from the live file with awk (no mutated copy is
#      committed), refused when the copy equals the file (`cpuctl.unchanged`), run through the same superfriendo-cpu-vectors
#      command as checks/cpu-vectors.sh, and must exit 1 with the declared token (default cpu.vector-mismatch) and,
#      for record-level kinds, exactly one `FAIL name=` line naming the expected test and field (`*` matches any);
#   3. every case of fixtures/cpu/parser-cases.txt replaces line 1 of a copy of the live mini file and must give
#      `cpu.vector-format`.
# Any deviation prints `FAIL-REASON: cpuctl.variant NAME expected=... observed=...` and exits 1.
# `--control` runs the unmodified mini file declared as an expected failure: the runner passes, so the check must print
# `FAIL-REASON: cpuctl.no-failure` and exit 1 (proves the comparison of the declared failure is not vacuous).
# Output: `VARIANT NAME ok`, `PARSER NAME ok`, then `CONTROLS ok variants=N parser_cases=M`.
# Exit 0 pass, 1 finding, 2 environment. Bash 3.2.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: cpu-vectors-controls.sh [--control]" >&2; exit 2 ;;
esac

MINI=fixtures/cpu/mini-vectors.jsonl
SAMPLE=fixtures/third-party/ssts-65816/sample.jsonl
IMPL=checks/cpu-implemented.txt
PINS=checks/cpu-vectors.pins
WAIVERS=checks/ssts65816-waivers.tsv
SPEC=fixtures/cpu/controls.txt
PARSER=fixtures/cpu/parser-cases.txt
for f in "$MINI" "$SAMPLE" "$IMPL" "$PINS" "$WAIVERS" "$SPEC" "$PARSER"; do
  [ -f "$f" ] || { echo "ENV: $f is missing" >&2; exit 2; }
done
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-cpuctl.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# shellcheck source=../scripts/lib/coretests.sh
. "$ROOT/scripts/lib/coretests.sh" || exit 2
coretests_build
RC=$?
[ "$RC" = 0 ] || exit "$RC"
BIN=$CPUVEC_BIN

run_runner() {  # run_runner SET FILE : output in $D/out, exit code in RRC
  local set=$1 file=$2 w=""
  [ "$set" = sample ] && w="--waivers $WAIVERS"
  ASAN_OPTIONS=abort_on_error=1 "$BIN" --vectors "$file" --implemented "$IMPL" --pins "$PINS" --set "$set" $w > "$D/out" 2> "$D/err"
  RRC=$?
  if [ "$RRC" = 2 ]; then cat "$D/out"; cat "$D/err" >&2; exit 2; fi
}

pin() {  # pin KEY FILE : the value of `KEY=N` in FILE
  sed -n "s/^$1=\\([0-9][0-9]*\\)\$/\\1/p" "$2" | head -n 1
}

bad() {  # bad NAME EXPECTED OBSERVED
  echo "FAIL-REASON: cpuctl.variant $1 expected=$2 observed=$3"
  exit 1
}

if [ "$CONTROL" = 1 ]; then
  # The unmodified live mini file, declared to fail: nothing fails, so the declared failure is missing.
  run_runner mini "$MINI"
  if [ "$RRC" = 0 ]; then
    echo "FAIL-REASON: cpuctl.no-failure the unmodified mini file ran clean although a failure was declared"
    exit 1
  fi
  echo "FAIL-REASON: cpuctl.variant control-twin the unmodified mini file did not pass (exit $RRC)"
  exit 1
fi

# ---- 1. the twins ----
for set in mini sample; do
  case "$set" in mini) file=$MINI ;; *) file=$SAMPLE ;; esac
  tests=$(pin "$set.tests" "$PINS")
  unimpl=$(pin "pinned.$set.unimplemented" "$IMPL")
  [ -n "$tests" ] && [ -n "$unimpl" ] || { echo "ENV: the pins of set $set are missing" >&2; exit 2; }
  run_runner "$set" "$file"
  want="ran=$tests pass=$((tests - unimpl)) fail=0 ratchet=$unimpl"
  got=$(sed -n 's/^\(ran=[0-9]* pass=[0-9]* fail=[0-9]* ratchet=[0-9]*\) .*/\1/p' "$D/out")
  if [ "$RRC" != 0 ] || [ "$got" != "$want" ]; then
    bad "twin-$set" "exit=0 $want" "exit=$RRC ${got:-no-summary}"
  fi
  echo "TWIN $set ok $want"
done

# ---- 2. the variants ----
getkv() {  # getkv LINE KEY : the value of KEY="..." or KEY=word on LINE, empty when absent
  awk -v l="$1" -v k="$2" 'BEGIN {
    p = index(l, " " k "="); if (!p) exit
    s = substr(l, p + length(k) + 2)
    if (substr(s, 1, 1) == "\"") { s = substr(s, 2); print substr(s, 1, index(s, "\"") - 1) }
    else { e = index(s, " "); if (e) s = substr(s, 1, e - 1); print s }
  }'
}

# The record-level mutator. Exit 3 when the target test or the targeted part does not exist.
mutate_record() {  # mutate_record IN OUT KIND PARAM TARGET
  awk -v kind="$3" -v par="$4" -v tgt="$5" '
    function xor1(v) { return (v % 2 == 1) ? v - 1 : v + 1 }
    function modulus(r) {
      if (r == "p" || r == "dbr" || r == "pbr") return 256
      if (r == "e") return 2
      return 65536
    }
    {
      if (!done && index($0, "\"name\": \"" tgt "\"") > 0) {
        fi = index($0, "\"final\":"); ci = index($0, "\"cycles\":")
        head = substr($0, 1, fi - 1); fin = substr($0, fi, ci - fi); cyc = substr($0, ci)
        ok = 0
        if (kind == "final-reg") {
          if (match(fin, "\"" par "\": [0-9][0-9]*")) {
            n = length(par) + 4
            v = substr(fin, RSTART + n, RLENGTH - n) + 0
            fin = substr(fin, 1, RSTART + n - 1) ((v + 1) % modulus(par)) substr(fin, RSTART + RLENGTH)
            ok = 1
          }
        } else if (kind == "final-ram") {
          if (match(fin, /"ram": \[\[[0-9][0-9]*, [0-9][0-9]*\]/)) {
            m = substr(fin, RSTART, RLENGTH)
            k = index(m, ", ")
            v = substr(m, k + 2, length(m) - k - 2) + 0
            fin = substr(fin, 1, RSTART - 1) substr(m, 1, k + 1) xor1(v) "]" substr(fin, RSTART + RLENGTH)
            ok = 1
          }
        } else if (kind == "opcode-swap") {
          if (match(head, /"pc": [0-9][0-9]*/)) pc = substr(head, RSTART + 6, RLENGTH - 6) + 0; else pc = -1
          if (match(head, /"pbr": [0-9][0-9]*/)) pbr = substr(head, RSTART + 7, RLENGTH - 7) + 0; else pbr = -1
          if (pc >= 0 && pbr >= 0) {
            key = "[" sprintf("%d", pbr * 65536 + pc) ", "
            k = index(head, key)
            if (k > 0) {
              rest = substr(head, k + length(key))
              e = index(rest, "]")
              head = substr(head, 1, k + length(key) - 1) "0" substr(rest, e)
              ok = 1
            }
          }
        } else {
          # cycle kinds: split the cycles section into pre/piece pairs
          cn = 0; rest = cyc
          while (match(rest, /\[[0-9][0-9]*, (null|[0-9][0-9]*), "[^"]*"\]/)) {
            pre[cn] = substr(rest, 1, RSTART - 1); pc_[cn] = substr(rest, RSTART, RLENGTH)
            rest = substr(rest, RSTART + RLENGTH); cn++
          }
          tail = rest
          if (kind == "drop-cycle") {
            if (cn >= 2) { pre[cn - 1] = ""; pc_[cn - 1] = ""; ok = 1 }
          } else if (par + 0 < cn) {
            i = par + 0; piece = pc_[i]
            p1 = index(piece, ",")
            if (kind == "cycle-addr") {
              a = substr(piece, 2, p1 - 2) + 0
              pc_[i] = "[" (a + 1) substr(piece, p1); ok = 1
            } else if (kind == "cycle-value") {
              r2 = substr(piece, p1 + 2); p2 = index(r2, ",")
              vs = substr(r2, 1, p2 - 1)
              if (vs != "null") {
                pc_[i] = substr(piece, 1, p1 + 1) xor1(vs + 0) substr(r2, p2); ok = 1
              }
            } else if (kind == "cycle-dir") {
              q = index(piece, "\"")
              if (substr(piece, q + 4, 1) == "r") {
                pc_[i] = substr(piece, 1, q + 3) "w" substr(piece, q + 5); ok = 1
              }
            }
          }
          cyc = ""
          for (i = 0; i < cn; i++) cyc = cyc pre[i] pc_[i]
          cyc = cyc tail
        }
        if (!ok) exit 3
        $0 = head fin cyc
        done = 1
      }
      print
    }
    END { if (!done) exit 3 }' "$1" > "$2"
}

NVAR=0
while IFS= read -r line; do
  case "$line" in ""|"#"*) continue ;; "variant "*) ;; *) echo "FAIL-REASON: cpuctl.variant controls.txt unknown directive: $line"; exit 1 ;; esac
  rest=${line#variant }
  name=${rest%% *}
  set=$(getkv "$line" set)
  mut=$(getkv "$line" mutate)
  target=$(getkv "$line" target)
  expect=$(getkv "$line" expect)
  field=$(getkv "$line" field)
  token=$(getkv "$line" token)
  case "$set" in mini) src=$MINI ;; sample) src=$SAMPLE ;; *) bad "$name" "set=mini|sample" "set=$set" ;; esac
  kind=${mut%%:*}
  param=""
  case "$mut" in *:*) param=${mut#*:} ;; esac
  copy="$D/$name.jsonl"
  case "$kind" in
    truncate)
      total=$(awk 'END { print NR }' "$src")
      awk -v n="$total" 'NR == n { $0 = substr($0, 1, int(length($0) / 2)) } { print }' "$src" > "$copy" || exit 2
      ;;
    shrink)
      awk 'NR > 1' "$src" > "$copy" || exit 2
      ;;
    final-reg|final-ram|cycle-addr|cycle-value|cycle-dir|drop-cycle|opcode-swap)
      mutate_record "$src" "$copy" "$kind" "$param" "$target"
      mrc=$?
      if [ "$mrc" != 0 ]; then bad "$name" "a mutation of $mut on test \"$target\"" "mutation-no-target (exit $mrc)"; fi
      ;;
    *) bad "$name" "a known mutate kind" "mutate=$mut" ;;
  esac
  if cmp -s "$src" "$copy"; then
    echo "FAIL-REASON: cpuctl.unchanged $name the mutated copy equals the live file"
    exit 1
  fi
  run_runner "$set" "$copy"
  nfail=$(grep -c '^FAIL name=' "$D/out")
  fails=$(grep '^FAIL name=' "$D/out")
  reason=$(sed -n 's/^FAIL-REASON: \([^ ]*\).*/\1/p' "$D/out" | head -n 1)
  record=1
  case "$kind" in truncate|shrink) record=0 ;; esac
  want_token=${token:-cpu.vector-mismatch}
  want_field=$field
  if [ "$kind" = opcode-swap ]; then
    # byte 0 is BRK: ratchet-expected while op=00 is not listed (no FAIL line, token cpu.ratchet), else a normal test
    if grep -q '^op=00$' "$IMPL"; then
      want_token=cpu.vector-mismatch
    else
      want_token=cpu.ratchet; record=0
    fi
  fi
  if [ "$RRC" != 1 ] || [ "$reason" != "$want_token" ]; then
    bad "$name" "exit=1 token=$want_token" "exit=$RRC token=${reason:-none}"
  fi
  if [ "$record" = 1 ]; then
    if [ "$nfail" != 1 ]; then bad "$name" "one FAIL line for \"$expect\" field=$want_field" "$nfail FAIL lines"; fi
    case "$want_field" in
      '*') pat="FAIL name=\"$expect\" field=" ;;
      *) pat="FAIL name=\"$expect\" field=$want_field " ;;
    esac
    case "$fails " in
      "$pat"*) ;;
      *) bad "$name" "FAIL name=\"$expect\" field=$want_field" "$fails" ;;
    esac
  else
    if [ "$nfail" != 0 ]; then bad "$name" "no FAIL line (token $want_token)" "$fails"; fi
  fi
  echo "VARIANT $name ok token=$want_token"
  NVAR=$((NVAR + 1))
done < "$SPEC"
[ "$NVAR" -ge 1 ] || { echo "FAIL-REASON: cpuctl.variant controls.txt no variants were run"; exit 1; }

# ---- 3. the parser cases ----
NPARSE=0
while IFS= read -r line; do
  case "$line" in ""|"#"*) continue ;; esac
  name=${line%% *}
  text=${line#* }
  case "$text" in
    *@RAM4097@*)
      body=$(awk 'BEGIN { for (i = 0; i < 4097; i++) printf "%s[%d, 0]", (i ? ", " : ""), i }')
      text=${text%%@RAM4097@*}$body${text#*@RAM4097@}
      ;;
  esac
  copy="$D/parser-$name.jsonl"
  { printf '%s\n' "$text"; awk 'NR > 1' "$MINI"; } > "$copy" || exit 2
  if cmp -s "$MINI" "$copy"; then
    echo "FAIL-REASON: cpuctl.unchanged parser-$name the case equals the live file"
    exit 1
  fi
  run_runner mini "$copy"
  reason=$(sed -n 's/^FAIL-REASON: \([^ ]*\).*/\1/p' "$D/out" | head -n 1)
  if [ "$RRC" != 1 ] || [ "$reason" != cpu.vector-format ]; then
    bad "parser-$name" "exit=1 token=cpu.vector-format" "exit=$RRC token=${reason:-none}"
  fi
  echo "PARSER $name ok"
  NPARSE=$((NPARSE + 1))
done < "$PARSER"
[ "$NPARSE" -ge 1 ] || { echo "FAIL-REASON: cpuctl.variant parser-cases.txt no cases were run"; exit 1; }

echo "CONTROLS ok variants=$NVAR parser_cases=$NPARSE"
exit 0
