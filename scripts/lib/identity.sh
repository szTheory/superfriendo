#!/bin/bash
# scripts/lib/identity.sh - sourced by checks/identity-validate.sh, checks/identity-determinism.sh and
# checks/claim-check.sh (a helper, not a check; FND-04, D-23, D-24, D-39). Stock macOS bash 3.2, awk, sort.
#
# identity_write OUT_FILE RESULTS INVENTORY [LOGDIR]
#     Writes the run identity record: `key=value` lines, `LC_ALL=C` sorted, the line
#     `format=ID` (ID read from docs/identifiers.tsv, kind identity_format) forced first.
#     A pure function of its inputs: RESULTS (the runner's results.tsv), INVENTORY, the source tree
#     (CHECK_TREE_SHA256 and CHECK_WORKTREE from the runner, else scripts/tree-hash.sh), the fixture
#     ledger, the artifacts under CHECK_OUT (default build/check/work), the claims, and the l0-replay
#     log in LOGDIR (default: logs next to RESULTS). It writes no timestamp, no run id, no absolute
#     path, no user name and never hashes the record itself. A missing input is written as `missing`
#     so that the validator, not the writer, decides whether it matters.
# identity_claims_in_lane INVENTORY LANE
#     Exit 0 when the inventory has a claim-check row in LANE (the claim summary then exists).
# identity_rung_name Lk
#     The rung name of claims/RUNGS.md (L0 diagnostic ... L6 hardware).
# identity_hash FILE
#     Lowercase hex sha256 of FILE, or `missing`.
#
# Record keys: format source_commit worktree source_tree_sha256 tool.* (no Rust tool keys since gate G2
# confirmed C17, plan 01-17) profile_id seed seed_source
# power_on_policy check_inventory_sha256 check.ID fixture_ledger_sha256 fixture.ID.sha256
# core.seed core.seed_source core.power_on_policy core.sync_policy core.power_on_override core.wram_fold_xor (from the
# core-tests log's run record, plan 02-14, D-28; `missing` where no core-tests row ran) and
# core.power_on_table_sha256 core.power_on_golden_sha256 (docs/power-on.tsv, fixtures/seed/golden-v1.tsv)
# core.sweep_seeds_sha256 core.sweep_runs (the required seed-sweep.log record and committed seed list)
# cpu_vectors.pin cpu_vectors.sample_sha256 cpu_vectors.tests cpu_vectors.trace_sha256 (the vector set the
# run used, from the cpu-vectors-sample log, plan 02-06; `missing` where that row did not run, as in the
# identity-determinism mini lane) and cpu_vectors.full=ran:N|not-run (D-28, H4: N from the `ran=` line of a
# cpu-vectors-full log in the run being recorded, else not-run; the required lane never runs that scheduled row)
# recording.good.sha256 artifact.lib_plain.sha256 artifact.header.sha256 artifact.consumer.sha256
# digest.progress digest.video digest.audio, then either one `claim=...` line per current claim or
# `claim_summary=not-in-lane` (a lane without claim-check, the identity-determinism mini lane).

IDENTITY_ROOT=${IDENTITY_ROOT:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)}
# shellcheck source=ledger.sh
. "$IDENTITY_ROOT/scripts/lib/ledger.sh"

identity_hash() {
  if [ -f "$1" ]; then ledger_sha256 "$1"; else echo missing; fi
}

identity_rung_name() {
  case "$1" in
    L0) echo diagnostic ;;
    L1) echo vectors ;;
    L2) echo suite ;;
    L3) echo register-rom ;;
    L4) echo replay ;;
    L5) echo owner-local ;;
    L6) echo hardware ;;
    *) echo unknown ;;
  esac
}

identity_claims_in_lane() {
  awk -F'\t' -v lane="$2" '/^#/ || NF == 0 { next } $1 == "claim-check" && $2 == lane { found = 1 }
    END { exit !found }' "$1"
}

# first line of a tool's version output, or `absent`
_identity_tool() {
  local out
  out=$("$@" 2>/dev/null | head -n 1) || out=""
  if [ -z "$out" ]; then echo absent; else printf '%s\n' "$out"; fi
}

# _identity_log_value LOG KEY : the first token of the value of the first `KEY=` line, or `missing`
_identity_log_value() {
  local v
  [ -f "$1" ] || { echo missing; return; }
  v=$(grep -m 1 "^$2=" "$1" 2>/dev/null | cut -d= -f2- | cut -d' ' -f1)
  if [ -z "$v" ]; then echo missing; else echo "$v"; fi
}

identity_write() {
  local out=$1 results=$2 inv=$3 logdir=${4:-}
  local root=$IDENTITY_ROOT work=${CHECK_OUT:-$IDENTITY_ROOT/build/check/work}
  local lane=${CHECK_LANE:-required} tmp fmt th tree wt log id path file clog vlog flog fullran
  [ -n "$logdir" ] || logdir="$(dirname "$results")/logs"
  log="$logdir/l0-replay.log"
  clog="$logdir/core-tests.log"
  slog="$logdir/seed-sweep.log"
  vlog="$logdir/cpu-vectors-sample.log"
  flog="$logdir/cpu-vectors-full.log"
  fmt=$(awk -F'\t' '$1 == "identity_format" { print $3; exit }' "$root/docs/identifiers.tsv")
  [ -n "$fmt" ] || { echo "ENV: docs/identifiers.tsv has no identity_format row" >&2; return 2; }
  tree=${CHECK_TREE_SHA256:-}
  wt=${CHECK_WORKTREE:-}
  if [ -z "$tree" ] || [ -z "$wt" ]; then
    th=$(/bin/bash "$root/scripts/tree-hash.sh") || { echo "ENV: tree hash failed" >&2; return 2; }
    [ -n "$tree" ] || tree=${th%% *}
    [ -n "$wt" ] || wt=${th##*worktree=}
  fi
  tmp=$(mktemp "${TMPDIR:-/tmp}/xkq-identity.XXXXXX") || return 2

  {
    echo "source_commit=$(git -C "$root" rev-parse HEAD 2>/dev/null || echo unknown)"
    echo "worktree=$wt"
    echo "source_tree_sha256=$tree"
    echo "tool.bash=$BASH_VERSION"
    echo "tool.cc=$(_identity_tool cc --version)"
    echo "tool.cmake=$(_identity_tool cmake --version)"
    echo "tool.ninja=$(_identity_tool ninja --version)"
    echo "tool.llvm21=$(_identity_tool "${PURITY_LLVM:-/opt/homebrew/opt/llvm@21/bin}/clang" --version)"
    echo "tool.git=$(_identity_tool git --version)"
    echo "tool.os=$(uname -sm)"
    if [ -x /sbin/sha256sum ]; then echo "tool.sha256=sha256sum"; else echo "tool.sha256=shasum -a 256"; fi
    echo "profile_id=$(awk -F'\t' '$1 == "machine_profile_id" { print $3; exit }' "$root/docs/identifiers.tsv")"
    echo "seed=$(_identity_log_value "$log" seed)"
    echo "seed_source=$(_identity_log_value "$log" seed_source)"
    echo "power_on_policy=$(_identity_log_value "$log" power_on_policy)"
    echo "check_inventory_sha256=$(identity_hash "$inv")"
    # one line per executed row except identity-validate itself (it has no record yet)
    awk -F'\t' '$1 ~ /^RUN-COMPLETE/ || NF < 3 || $2 == "identity-validate" { next }
      { print "check." $2 "=" $3 }' "$results"
    echo "fixture_ledger_sha256=$(identity_hash "$root/fixtures/LEDGER.tsv")"
    while IFS=$'\t' read -r id path _rest; do
      case "$path" in
        generated:*) file="$work/fixtures/${path#generated:}" ;;
        *) file="$root/$path" ;;
      esac
      echo "fixture.$id.sha256=$(identity_hash "$file")"
    done < <(ledger_rows "$root/fixtures/LEDGER.tsv")
    echo "recording.good.sha256=$(identity_hash "$root/fixtures/l0/good.xkqr")"
    echo "artifact.lib_plain.sha256=$(identity_hash "$work/prefix-plain/lib/libxkq.a")"
    echo "artifact.header.sha256=$(identity_hash "$work/prefix-plain/include/xkq/xkq.h")"
    echo "artifact.consumer.sha256=$(identity_hash "$work/consumer-build/xkq-replay")"
    echo "core.seed=$(_identity_log_value "$clog" seed)"
    echo "core.seed_source=$(_identity_log_value "$clog" seed_source)"
    echo "core.power_on_policy=$(_identity_log_value "$clog" power_on_policy)"
    echo "core.sync_policy=$(_identity_log_value "$clog" sync_policy)"
    echo "core.power_on_override=$(_identity_log_value "$clog" power_on_override)"
    echo "core.wram_fold_xor=$(_identity_log_value "$clog" wram_fold_xor)"
    echo "core.sweep_seeds_sha256=$(_identity_log_value "$slog" sweep_seeds_sha256)"
    echo "core.sweep_runs=$(_identity_log_value "$slog" sweep_runs)"
    # the vectors used: the sample row's log decides, the pin and the sample hash come from committed files
    if [ -f "$vlog" ]; then
      echo "cpu_vectors.pin=$(sed -n 's/^# pin_commit=//p' "$root/fixtures/third-party/ssts-65816/MANIFEST.tsv" 2>/dev/null | head -n 1)"
      echo "cpu_vectors.sample_sha256=$(identity_hash "$root/fixtures/third-party/ssts-65816/sample.jsonl")"
    else
      echo "cpu_vectors.pin=missing"
      echo "cpu_vectors.sample_sha256=missing"
    fi
    echo "cpu_vectors.tests=$(_identity_log_value "$vlog" ran)"
    # trace_sha256 is a repeatability observation over the drained bus records, not evidence of correctness
    echo "cpu_vectors.trace_sha256=$(_identity_log_value "$vlog" trace_sha256)"
    # identity values are single tokens: the H4 wording `ran N` is written ran:N
    fullran=$(grep -m 1 '^ran=' "$flog" 2>/dev/null | sed -n 's/^ran=\([0-9][0-9]*\) .*/\1/p')
    if [ -n "$fullran" ]; then echo "cpu_vectors.full=ran:$fullran"; else echo "cpu_vectors.full=not-run"; fi
    echo "core.power_on_table_sha256=$(identity_hash "$root/docs/power-on.tsv")"
    echo "core.power_on_golden_sha256=$(identity_hash "$root/fixtures/seed/golden-v1.tsv")"
    echo "digest.progress=$(_identity_log_value "$log" digest.progress)"
    echo "digest.video=$(_identity_log_value "$log" digest.video)"
    echo "digest.audio=$(_identity_log_value "$log" digest.audio)"
    if identity_claims_in_lane "$inv" "$lane"; then
      # one line per current claim (D-39); only a worktree=clean line is citable evidence (D-24)
      for file in "$root"/claims/*.claim; do
        [ -f "$file" ] || continue
        grep -q '^status=current$' "$file" || continue
        # id, rung, profile and the not_tested count (ids, rungs and profiles hold no spaces)
        # shellcheck disable=SC2046
        set -- $(awk '/^id=/ { id = substr($0, 4) } /^rung=/ { rung = substr($0, 6) }
          /^profile=/ { profile = substr($0, 9) } /^not_tested=./ { nt++ }
          END { printf "%s %s %s %d\n", id, rung, profile, nt }' "$file")
        echo "claim=$1 rung=$2/$(identity_rung_name "$2") profile=$3 not_tested=$4 claim_sha256=$(identity_hash "$file") source_tree_sha256=$tree worktree=$wt"
      done
    else
      echo "claim_summary=not-in-lane"
    fi
  } > "$tmp" || { rm -f "$tmp"; return 2; }

  { echo "format=$fmt"; LC_ALL=C sort "$tmp"; } > "$out" || { rm -f "$tmp"; return 2; }
  rm -f "$tmp"
  return 0
}
