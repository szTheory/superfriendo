#!/bin/bash
# scripts/lib/consumer-stamp.sh - sourced by checks/scenario-replay.sh and checks/prism-replay.sh (a helper,
# not a check). Bash 3.2. Builds the sanitized installed consumer (superfriendo-replay) once per tree state.
#
# consumer_ensure: runs checks/build-relocate.sh only when $CHECK_OUT/consumer-build/.stamp differs from the
# tree hash of the run (CHECK_TREE_SHA256, exported by scripts/check.sh; standalone fallback: the first field of
# scripts/tree-hash.sh, the pattern of scripts/lib/coretests.sh). The stamp is written after a successful build,
# so a second call in the same tree does not run the build (the log $CHECK_OUT/consumer-build.log is not
# rewritten). build-relocate.sh begins with rm -rf of consumer-build, so two rows that share this tree must not
# run concurrently (checks/dag.tsv orders prism-replay after scenario-replay).
# Needs ROOT (the repository root) and CHECK_OUT (absolute) from the caller.
# Test seam CONSUMER_STAMP_TREE_OVERRIDE names a replacement tree-hash value: consumer_ensure then only
# compares it with the stamp, prints `CONSUMER-STAMP rebuild-needed` and returns 10 when it differs, or
# returns 0 when it equals the stamp. It never builds and never writes a stamp.
# Returns 0 on success, 1 after printing a FAIL-REASON on a build failure, 2 after an ENV line.

consumer_tree_hash() {
  local th
  if [ -n "${CHECK_TREE_SHA256:-}" ]; then printf '%s\n' "$CHECK_TREE_SHA256"; return 0; fi
  th=$(/bin/bash "$ROOT/scripts/tree-hash.sh") || return 2
  printf '%s\n' "${th%% *}"
}

consumer_ensure() {
  local b="$CHECK_OUT/consumer-build" want
  if [ -n "${CONSUMER_STAMP_TREE_OVERRIDE:-}" ]; then
    if [ -f "$b/.stamp" ] && [ "$(cat "$b/.stamp")" = "$CONSUMER_STAMP_TREE_OVERRIDE" ]; then return 0; fi
    echo "CONSUMER-STAMP rebuild-needed"
    return 10
  fi
  want=$(consumer_tree_hash) || return 2
  if [ -f "$b/.stamp" ] && [ "$(cat "$b/.stamp")" = "$want" ] && [ -x "$b/superfriendo-replay" ] \
     && [ -f "$CHECK_OUT/fixtures/diag-l0.bin" ]; then
    return 0
  fi
  if [ ! -f "$CHECK_OUT/fixtures/diag-l0.bin" ]; then
    CHECK_OUT="$CHECK_OUT" /bin/bash "$ROOT/checks/gen-l0-repro.sh" || return 2
  fi
  CHECK_OUT="$CHECK_OUT" /bin/bash "$ROOT/checks/build-relocate.sh" >"$CHECK_OUT/consumer-build.log" 2>&1 || {
    tail -n 15 "$CHECK_OUT/consumer-build.log" >&2
    echo "FAIL-REASON: consumer.build checks/build-relocate.sh failed, log $CHECK_OUT/consumer-build.log"
    return 1
  }
  [ -x "$b/superfriendo-replay" ] || { echo "ENV: $b/superfriendo-replay is missing after the build" >&2; return 2; }
  printf '%s\n' "$want" > "$b/.stamp" || return 2
  return 0
}
