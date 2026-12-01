#!/bin/bash
# Focused control: the WASI replay evidence default directory must lie outside the directory that
# scripts/check.sh wipes (`rm -rf "$OA"`, default OUT=build/check). Not wired into scripts/check.sh.
# Usage: evidence-outside-check-wipe.sh [--control]
#   (default)  fail with FAIL-REASON: evidence.under-check-wipe if the evidence default is under the check out dir.
#   --control  same extraction on a temp copy of wasm-replay.sh whose default points under build/check; must fail.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

extract_replay_default() { # FILE -> default path of WASM_REPLAY_OUT
  sed -n 's/^WASM_REPLAY_OUT=\${WASM_REPLAY_OUT:-\([^}]*\)}.*$/\1/p' "$1" | head -1
}
extract_check_out() { # scripts/check.sh default OUT=
  sed -n 's/^.* OUT=\([^ ]*\) .*$/\1/p' "$1" | head -1
}
norm() { case "$1" in /*) printf '%s\n' "$1" ;; *) printf '%s\n' "$ROOT/$1" ;; esac | sed 's#/*$##'; }

evaluate() { # replay-script -> prints result; return 0 pass, 1 fail
  local rs="$1" ev out evn outn reason
  ev=$(extract_replay_default "$rs"); out=$(extract_check_out scripts/check.sh)
  if [ -z "$ev" ] || [ -z "$out" ]; then echo "FAIL-REASON: evidence.default-not-found"; return 2; fi
  evn=$(norm "$ev"); outn=$(norm "$out")
  echo "evidence default: $ev"; echo "check wipe dir:   $out"
  if [ "$evn" = "$outn" ] || [ "${evn#"$outn"/}" != "$evn" ]; then
    reason=evidence.under-check-wipe; echo "FAIL-REASON: $reason"; return 1
  fi
  case "$ev" in build/evidence/*) ;; *) echo "FAIL-REASON: evidence.not-under-build-evidence"; return 1 ;; esac
  echo "PASS evidence default is outside the check wipe dir and under build/evidence/"
  return 0
}

if [ "${1:-}" = "--control" ]; then
  T=$(mktemp -d) || exit 2
  trap 'rm -rf "$T"' EXIT
  sed 's#^WASM_REPLAY_OUT=\${WASM_REPLAY_OUT:-[^}]*}#WASM_REPLAY_OUT=${WASM_REPLAY_OUT:-build/check/phase04-wasi-replay}#' checks/wasm-replay.sh > "$T/wasm-replay.sh"
  out=$(evaluate "$T/wasm-replay.sh"); rc=$?
  printf '%s\n' "$out"
  if [ "$rc" = 1 ] && printf '%s\n' "$out" | grep -q 'FAIL-REASON: evidence.under-check-wipe'; then
    echo "PASS control failed as designed with evidence.under-check-wipe"; exit 0
  fi
  echo "FAIL-REASON: control.did-not-fail"; exit 1
fi

evaluate checks/wasm-replay.sh || exit 1

# (d) report-only: other evidence writers whose default lies under build/check
echo "scan: other writers defaulting under build/check (report only)"
found=0
for f in checks/*.sh scripts/*.sh; do
  [ -f "$f" ] || continue
  if grep -nE '^[A-Z_]*(EVIDENCE|REPLAY)[A-Z_]*=\$\{[A-Z_]+:-build/check' "$f" >/dev/null 2>&1; then
    grep -nE '^[A-Z_]*(EVIDENCE|REPLAY)[A-Z_]*=\$\{[A-Z_]+:-build/check' "$f" | sed "s#^#finding: $f:#"; found=1
  fi
done
[ "$found" = 0 ] && echo "none found"
if [ -s build/evidence/phase04-wasi-replay/run.cZ8Va0/evidence/evidence.tsv ]; then
  echo "note: historical 04-06 evidence.tsv present"
else
  echo "note: historical 04-06 evidence.tsv (build/evidence/phase04-wasi-replay/run.cZ8Va0/evidence/evidence.tsv) is absent: unrecoverable; no replay rerun authorized"
fi
exit 0
