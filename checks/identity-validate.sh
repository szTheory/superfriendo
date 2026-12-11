#!/bin/bash
# checks/identity-validate.sh - the final required row: writes the run identity record and rejects a
# stale or foreign artifact (FND-04, D-23, D-24, ROADMAP SC3: an artifact from a different source
# revision cannot satisfy the check).
# Usage: identity-validate.sh [--consumer PATH] [--control]
#        identity-validate.sh --package-evidence --package-prefix PREFIX --package-manifest PATH
#          --run-manifest PATH --package-output DIR --package-content PATH --package-recording PATH
#          --package-expectation PATH --focused-out DIR
#   Writes OUT/run-identity.txt (OUT is the parent of CHECK_OUT, normally build/check) with
#   scripts/lib/identity.sh, then validates it and prints one `VALIDATE CHECK ok|fail` line per check:
#     stale          recomputed tree hash == the record's source_tree_sha256 (a tree edited mid-run)   identity.stale
#     build-id       the consumer's printed build_id == first 16 hex of the recomputed hash           identity.build-id
#     artifact       the on-disk sha256 of the plain lib, header and consumer == the record           identity.artifact
#     path-leak      no working directory, home directory or /Users/ in the record or claim summary   identity.path-leak
#     not-last       identity-validate is the last row of the lane in CHECK_INVENTORY                 identity.not-last
#     summary-lint   claim-lint over claim-summary.txt; runs only when claim-check is in the lane,
#                    else `VALIDATE summary-lint skipped claim-check-not-in-lane`                     identity.summary-lint,
#                                                                                                     identity.summary-missing
#     claim-worktree record claim lines, summary lines and the recomputed state agree on
#                    worktree=clean|dirty; with CHECK_REQUIRE_CLEAN=1 no claim line may be dirty      identity.claim-worktree
#     power-on-override  (record_lint) core.power_on_override is `none` or `missing`                  identity.override-in-record
#     seed-source    (record_lint) seed_source and core.seed_source are each recording, fixed, cli
#                    or missing (never host-entropy)                                                  identity.seed-source
#     vectors-full   (record_lint) cpu_vectors.full is ran: followed by digits, not-run or missing
#                    (the mini lanes write missing)                                                  identity.vectors-full
#   Every record_lint verdict accepts `missing`, so the identity-determinism mini lane (which runs no
#   core-tests row and therefore writes `missing` for every core.* key) keeps passing; later plans add
#   their verdicts to the same function under the same rule.
#   All checks run before the verdict; `FAIL-REASON:` names the first failing check in the order above.
#   --consumer PATH  consumer used for the build_id comparison (default CHECK_OUT/consumer-build/superfriendo-replay)
#   --control        plants bad records (override, seed source, vector count, missing S0 fields) and requires
#                    record_lint to report the precise identity tokens; with S0 rows selected, it also plants
#                    missing, wrong-profile and wrong-content evidence artifacts; then
#                    rebuilds the consumer from the moved prefix with -DSUPERFRIENDO_BUILD_ID=0000000000000000 and
#                    validates with it; must fail with identity.build-id only (the record goes to a temp
#                    file so the real record of the passing run stays)
# Needs the same environment as every row (CHECK_OUT, CHECK_RESULTS, CHECK_INVENTORY, CHECK_LANE,
# CHECK_TREE_SHA256); a direct run falls back to the newest build/check/*/results.tsv, feedback only.
# Exit 0 pass, 1 finding, 2 environment.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner
# shellcheck source=../scripts/lib/identity.sh
. "$ROOT/scripts/lib/identity.sh"

CONSUMER="" CONTROL=0 PACKAGE_MODE=0
PACKAGE_PREFIX="" PACKAGE_MANIFEST="" PACKAGE_RUN_MANIFEST="" PACKAGE_OUTPUT=""
PACKAGE_CONTENT="" PACKAGE_RECORDING="" PACKAGE_EXPECTATION="" FOCUSED_OUT=""
usage() {
  echo "usage: identity-validate.sh [--consumer PATH] [--control]" >&2
  echo "       identity-validate.sh --package-evidence --package-prefix PREFIX --package-manifest PATH" >&2
  echo "         --run-manifest PATH --package-output DIR --package-content PATH --package-recording PATH" >&2
  echo "         --package-expectation PATH --focused-out DIR" >&2
  exit 2
}
while [ $# -gt 0 ]; do
  case "$1" in
    --consumer) [ $# -ge 2 ] || usage; CONSUMER=$2; shift 2 ;;
    --control) CONTROL=1; shift ;;
    --package-evidence) PACKAGE_MODE=1; shift ;;
    --package-prefix) [ $# -ge 2 ] || usage; PACKAGE_PREFIX=$2; shift 2 ;;
    --package-manifest) [ $# -ge 2 ] || usage; PACKAGE_MANIFEST=$2; shift 2 ;;
    --run-manifest) [ $# -ge 2 ] || usage; PACKAGE_RUN_MANIFEST=$2; shift 2 ;;
    --package-output) [ $# -ge 2 ] || usage; PACKAGE_OUTPUT=$2; shift 2 ;;
    --package-content) [ $# -ge 2 ] || usage; PACKAGE_CONTENT=$2; shift 2 ;;
    --package-recording) [ $# -ge 2 ] || usage; PACKAGE_RECORDING=$2; shift 2 ;;
    --package-expectation) [ $# -ge 2 ] || usage; PACKAGE_EXPECTATION=$2; shift 2 ;;
    --focused-out) [ $# -ge 2 ] || usage; FOCUSED_OUT=$2; shift 2 ;;
    *) usage ;;
  esac
done

if [ "$PACKAGE_MODE" = 1 ]; then
  [ "$CONTROL" = 0 ] && [ -n "$PACKAGE_PREFIX" ] && [ -n "$PACKAGE_MANIFEST" ] && \
    [ -n "$PACKAGE_RUN_MANIFEST" ] && [ -n "$PACKAGE_OUTPUT" ] && [ -n "$PACKAGE_CONTENT" ] && \
    [ -n "$PACKAGE_RECORDING" ] && [ -n "$PACKAGE_EXPECTATION" ] && [ -n "$FOCUSED_OUT" ] || usage
  mkdir -p "$FOCUSED_OUT" || exit 2
  FOCUSED_OUT=$(cd "$FOCUSED_OUT" && pwd -P) || exit 2
  FOCUSED_RESULTS="$FOCUSED_OUT/focused-results.tsv"
  FOCUSED_INVENTORY="$FOCUSED_OUT/focused-inventory.tsv"
  FOCUSED_IDENTITY="$FOCUSED_OUT/package-run-identity.txt"
  printf 'run_id\tid\tstatus\texit_code\tstarted\tended\tseconds\tpost\n' > "$FOCUSED_RESULTS" || exit 2
  printf '# focused package evidence inventory\n' > "$FOCUSED_INVENTORY" || exit 2
  FOCUSED_TREE=$(/bin/bash "$ROOT/scripts/tree-hash.sh") || exit 2
  CHECK_OUT="$FOCUSED_OUT" CHECK_RESULTS="$FOCUSED_RESULTS" CHECK_INVENTORY="$FOCUSED_INVENTORY" \
    CHECK_LANE=package-focused CHECK_TREE_SHA256="${FOCUSED_TREE%% *}" \
    CHECK_WORKTREE="${FOCUSED_TREE##*worktree=}" CHECK_PACKAGE_MANIFEST="$PACKAGE_MANIFEST" \
    CHECK_PACKAGE_RUN_MANIFEST="$PACKAGE_RUN_MANIFEST" \
    identity_write "$FOCUSED_IDENTITY" "$FOCUSED_RESULTS" "$FOCUSED_INVENTORY" || exit 2
  identity_package_validate "$PACKAGE_PREFIX" "$PACKAGE_MANIFEST" "$PACKAGE_RUN_MANIFEST" \
    "$PACKAGE_OUTPUT" "$PACKAGE_CONTENT" "$PACKAGE_RECORDING" "$PACKAGE_EXPECTATION" || {
      echo 'VALIDATE package-evidence fail'; echo 'FAIL-REASON: identity.package-evidence'; exit 1;
    }
  [ "$(identity_package_value "$FOCUSED_IDENTITY" package_manifest_sha256)" = "$(identity_hash "$PACKAGE_MANIFEST")" ] && \
    [ "$(identity_package_value "$FOCUSED_IDENTITY" package_run_manifest_sha256)" = "$(identity_hash "$PACKAGE_RUN_MANIFEST")" ] || {
      echo 'VALIDATE package-identity fail'; echo 'FAIL-REASON: identity.package-identity'; exit 1;
    }
  echo 'VALIDATE package-evidence ok'
  echo "identity-validate: focused package record $(identity_hash "$FOCUSED_IDENTITY")"
  exit 0
fi

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
export CHECK_OUT
OUT=$(dirname "$CHECK_OUT")
INV=${CHECK_INVENTORY:-checks/inventory.tsv}
LANE=${CHECK_LANE:-required}
RES=${CHECK_RESULTS:-}
if [ -z "$RES" ]; then
  RES=$(ls -t build/check/*/results.tsv 2>/dev/null | head -n 1)
  [ -n "$RES" ] || { echo "ENV: CHECK_RESULTS is unset and there is no earlier build/check/*/results.tsv; run scripts/check.sh" >&2; exit 2; }
  echo "NOTE standalone run, reading $RES; only the runner's own results are evidence"
fi
[ -f "$RES" ] || { echo "ENV: results file not found: $RES" >&2; exit 2; }
[ -f "$INV" ] || { echo "ENV: inventory not found: $INV" >&2; exit 2; }
[ -n "${CHECK_RUN_ID:-}" ] || CHECK_RUN_ID=$(awk -F'\t' 'NR == 1 { print $1; exit }' "$RES")
[ -n "$CONSUMER" ] || CONSUMER="$CHECK_OUT/consumer-build/superfriendo-replay"

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-idval.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

FIRST="" NFAIL=0
verdict() {  # NAME TOKEN ok|fail [DETAIL]
  if [ "$3" = ok ]; then
    echo "VALIDATE $1 ok"
  else
    echo "VALIDATE $1 fail ${4:-}"
    NFAIL=$((NFAIL + 1))
    [ -n "$FIRST" ] || FIRST="$2 ${4:-}"
  fi
}

# record_lint FILE: the verdicts that read only the identity record FILE (plan 02-14). Every verdict
# accepts `missing` (the mini lane without core-tests writes it for each core.* key).
_rl_value() { grep -m 1 "^$2=" "$1" 2>/dev/null | cut -d= -f2-; }
record_lint() {
  local f=$1 ov k bad="" state missing="" manifest_keys record_keys manifest_hash record_hash control_log
  local control_ids control_assertions control_hash control_count assertion_count
  ov=$(_rl_value "$f" core.power_on_override)
  case "$ov" in
    none|missing) verdict power-on-override identity.override-in-record ok ;;
    *) verdict power-on-override identity.override-in-record fail "core.power_on_override='${ov:-absent}' (only none is allowed in a record)" ;;
  esac
  for k in seed_source core.seed_source; do
    case "$(_rl_value "$f" "$k")" in
      recording|fixed|cli|missing) ;;
      *) bad="$bad $k" ;;
    esac
  done
  if [ -z "$bad" ]; then verdict seed-source identity.seed-source ok
  else verdict seed-source identity.seed-source fail "not recording, fixed, cli or missing:$bad"; fi
  k=$(_rl_value "$f" cpu_vectors.full)
  case "$k" in
    not-run|missing) verdict vectors-full identity.vectors-full ok ;;
    ran:?*) case "${k#ran:}" in
              *[!0-9]*) verdict vectors-full identity.vectors-full fail "cpu_vectors.full='$k' (ran: must be followed by digits)" ;;
              *) verdict vectors-full identity.vectors-full ok ;;
            esac ;;
    *) verdict vectors-full identity.vectors-full fail "cpu_vectors.full='${k:-absent}' (ran:N, not-run or missing)" ;;
  esac
  state=$(identity_s0_inventory_state "$INV" "$LANE")
  if [ "$state" = partial ]; then
    verdict s0-evidence identity.s0-evidence fail 'S0 source/profile/replay rows are incomplete in the selected inventory'
  elif [ "$state" = complete ]; then
    for k in s0.evidence_sha256 s0.run_id s0.source_tree_sha256 s0.fixture_dir s0.profile_sha256 \
      s0.spec_sha256 s0.generator_sha256 s0.generator_wrapper_sha256 s0.report_schema_sha256 \
      s0.recording_sha256 s0.recording_content_sha256 s0.recording_seed s0.recording_profile s0.recording_time_unit \
      s0.profile_id s0.profile_c3_choice s0.profile_c4_auto_poll_repeat_rule s0.profile_power_on_phase \
      s0.profile_beam_phase_mapping s0.profile_sample_numerator s0.profile_sample_denominator \
      s0.digest_progress s0.digest_video s0.digest_audio s0.assertions_ids s0.controls_ids s0.cases_ids \
      s0.assertions_count s0.controls_count s0.cases_count s0.guest_pass_verdict s0.guest_fail_verdict s0.report_version \
      s0.control_row_controls_ids s0.control_row_assertions_ids s0.control_row_log_sha256 \
      s0.control_row_controls_count s0.control_row_assertions_count; do
      case "$(_rl_value "$f" "$k")" in ''|missing) missing="$missing $k" ;; esac
    done
    if [ -n "$missing" ]; then
      verdict s0-evidence identity.s0-evidence fail "missing S0 identity fields:$missing"
    elif [ ! -s "$CHECK_OUT/s0-run-evidence.tsv" ]; then
      verdict s0-evidence identity.s0-evidence fail 'current-run S0 evidence manifest is missing'
    else
      manifest_keys=$(grep '^s0\.' "$CHECK_OUT/s0-run-evidence.tsv" | LC_ALL=C sort)
      record_keys=$(grep '^s0\.' "$f" | grep -v '^s0.evidence_sha256=' | grep -v '^s0.control_row_' | LC_ALL=C sort)
      manifest_hash=$(identity_hash "$CHECK_OUT/s0-run-evidence.tsv")
      record_hash=$(_rl_value "$f" s0.evidence_sha256)
      control_log="$(dirname "$RES")/logs/s0-replay.control.log"
      control_ids=$(identity_s0_csv "$control_log" controls)
      control_assertions=$(identity_s0_csv "$control_log" assertions)
      control_hash=$(identity_hash "$control_log")
      control_count=$(grep -Ec '^S0-(CONTROL|AUDIO-CONTROL) [^ ]+ ok([[:space:]]|$)' "$control_log" 2>/dev/null)
      assertion_count=$(grep -c '^ASSERT-OK ' "$control_log" 2>/dev/null)
      if [ -n "$manifest_keys" ] && [ "$manifest_keys" = "$record_keys" ] && [ "$record_hash" = "$manifest_hash" ] && \
         [ "$(_rl_value "$f" s0.control_row_controls_ids)" = "$control_ids" ] && \
         [ "$(_rl_value "$f" s0.control_row_assertions_ids)" = "$control_assertions" ] && \
         [ "$(_rl_value "$f" s0.control_row_log_sha256)" = "$control_hash" ] && \
         [ "$(_rl_value "$f" s0.control_row_controls_count)" = "$control_count" ] && \
         [ "$(_rl_value "$f" s0.control_row_assertions_count)" = "$assertion_count" ]; then
        verdict s0-evidence identity.s0-evidence ok
      else
        verdict s0-evidence identity.s0-evidence fail 'record fields or digest differ from the run manifest'
      fi
    fi
  fi
}

if [ "$CONTROL" = 1 ]; then
  # planted records: each must be reported with its token before anything else is attempted
  printf '%s\n' 'format=x' 'seed_source=recording' 'core.seed_source=fixed' 'core.power_on_override=fill:ff' > "$T/plant-override.txt"
  printf '%s\n' 'format=x' 'seed_source=recording' 'core.seed_source=host-entropy' 'core.power_on_override=none' > "$T/plant-seed.txt"
  GOT=$( NFAIL=0; FIRST=""; record_lint "$T/plant-override.txt" > /dev/null; echo "${FIRST%% *}" )
  [ "$GOT" = identity.override-in-record ] || { echo "FAIL-REASON: identity.plant-undetected power-on-override"; exit 1; }
  GOT=$( NFAIL=0; FIRST=""; record_lint "$T/plant-seed.txt" > /dev/null; echo "${FIRST%% *}" )
  [ "$GOT" = identity.seed-source ] || { echo "FAIL-REASON: identity.plant-undetected seed-source"; exit 1; }
  printf '%s\n' 'format=x' 'seed_source=recording' 'core.seed_source=fixed' 'core.power_on_override=none' 'cpu_vectors.full=ran:many' > "$T/plant-full.txt"
  GOT=$( NFAIL=0; FIRST=""; record_lint "$T/plant-full.txt" > /dev/null; echo "${FIRST%% *}" )
  [ "$GOT" = identity.vectors-full ] || { echo "FAIL-REASON: identity.plant-undetected vectors-full"; exit 1; }
  if [ "$(identity_s0_inventory_state "$INV" "$LANE")" = complete ]; then
    printf '%s\n' 'format=x' 'seed_source=recording' 'core.seed_source=fixed' 'core.power_on_override=none' 'cpu_vectors.full=not-run' > "$T/plant-missing-s0.txt"
    GOT=$( NFAIL=0; FIRST=""; record_lint "$T/plant-missing-s0.txt" > /dev/null; echo "${FIRST%% *}" )
    [ "$GOT" = identity.s0-evidence ] || { echo "FAIL-REASON: identity.s0-identity-undetected missing S0 evidence"; exit 1; }
    S0_RUN=${CHECK_RUN_ID:-$(awk -F'\t' 'NR == 1 { print $1; exit }' "$RES")}
    S0_TREE=${CHECK_TREE_SHA256:-}
    if [ -z "$S0_TREE" ]; then
      S0_TH=$(/bin/bash "$ROOT/scripts/tree-hash.sh") || exit 2
      S0_TREE=${S0_TH%% *}
    fi
    S0_LOGDIR="$(dirname "$RES")/logs"
    S0_TOKEN=$(identity_s0_validate_manifest "$T/missing-s0-evidence.tsv" "$RES" "$INV" "$LANE" \
      "$S0_LOGDIR" "$S0_RUN" "$S0_TREE" "$S0_TREE")
    S0_RC=$?
    [ "$S0_RC" = 1 ] && [ "$S0_TOKEN" = identity.s0-evidence ] || {
      echo "FAIL-REASON: identity.s0-missing-artifact-undetected token=${S0_TOKEN:-none}"; exit 1;
    }
    echo 'CONTROL s0-missing-artifact detected identity.s0-evidence'
    [ -s "$CHECK_OUT/s0-run-evidence.tsv" ] || { echo 'FAIL-REASON: identity.s0-baseline-missing'; exit 1; }
    sed 's/^s0.profile_sha256=.*/s0.profile_sha256=0000000000000000000000000000000000000000000000000000000000000000/' \
      "$CHECK_OUT/s0-run-evidence.tsv" > "$T/wrong-s0-profile.tsv" || exit 2
    S0_TOKEN=$(identity_s0_validate_manifest "$T/wrong-s0-profile.tsv" "$RES" "$INV" "$LANE" \
      "$S0_LOGDIR" "$S0_RUN" "$S0_TREE" "$S0_TREE")
    S0_RC=$?
    [ "$S0_RC" = 1 ] && [ "$S0_TOKEN" = identity.s0-profile ] || {
      echo "FAIL-REASON: identity.s0-wrong-profile-undetected token=${S0_TOKEN:-none}"; exit 1;
    }
    echo 'CONTROL s0-wrong-profile detected identity.s0-profile'
    sed 's/^s0.recording_content_sha256=.*/s0.recording_content_sha256=0000000000000000000000000000000000000000000000000000000000000000/' \
      "$CHECK_OUT/s0-run-evidence.tsv" > "$T/wrong-s0-content.tsv" || exit 2
    S0_TOKEN=$(identity_s0_validate_manifest "$T/wrong-s0-content.tsv" "$RES" "$INV" "$LANE" \
      "$S0_LOGDIR" "$S0_RUN" "$S0_TREE" "$S0_TREE")
    S0_RC=$?
    [ "$S0_RC" = 1 ] && [ "$S0_TOKEN" = identity.s0-recording ] || {
      echo "FAIL-REASON: identity.s0-wrong-content-undetected token=${S0_TOKEN:-none}"; exit 1;
    }
    echo 'CONTROL s0-wrong-content detected identity.s0-recording'
    awk -F'\t' -v lane="$LANE" '$1 == "s0-replay" && $2 == lane { print }' "$INV" > "$T/partial-s0-inventory.tsv" || exit 2
    S0_TOKEN=$(identity_s0_validate_manifest "$CHECK_OUT/s0-run-evidence.tsv" "$RES" "$T/partial-s0-inventory.tsv" \
      "$LANE" "$S0_LOGDIR" "$S0_RUN" "$S0_TREE" "$S0_TREE")
    S0_RC=$?
    [ "$S0_RC" = 1 ] && [ "$S0_TOKEN" = identity.s0-inventory ] || {
      echo "FAIL-REASON: identity.s0-partial-inventory-undetected token=${S0_TOKEN:-none}"; exit 1;
    }
    echo 'CONTROL s0-partial-inventory detected identity.s0-inventory'
  fi
fi

if [ "$CONTROL" = 1 ]; then
  # A consumer for "another tree": same moved prefix, same flags as build-relocate, a foreign build id.
  PM="$CHECK_OUT/prefix-moved"
  [ -d "$PM" ] || { echo "ENV: $PM is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
  SAN="-fsanitize=address,undefined -fno-sanitize-recover=all"
  if ! { cmake -S "$ROOT/consumer" -B "$T/foreign" -DSUPERFRIENDO_PREFIX="$PM" -DSUPERFRIENDO_BUILD_ID=0000000000000000 \
           -DCMAKE_C_FLAGS="$SAN -ffile-prefix-map=$CHECK_OUT=check-out" &&
         cmake --build "$T/foreign" --target superfriendo-replay; } > "$T/foreign.log" 2>&1; then
    tail -n 15 "$T/foreign.log" >&2
    echo "ENV: could not build the foreign-id consumer" >&2
    exit 2
  fi
  CONSUMER="$T/foreign/superfriendo-replay"
  REC="$T/run-identity.txt"
else
  REC="$OUT/run-identity.txt"
fi

identity_write "$REC" "$RES" "$INV" || exit 2

# Recompute from the working tree NOW; the record carries the hash taken at the start of the run.
TH=$(/bin/bash "$ROOT/scripts/tree-hash.sh") || { echo "ENV: tree hash failed" >&2; exit 2; }
NOW_TREE=${TH%% *}
NOW_WT=${TH##*worktree=}
rec_value() { grep -m 1 "^$1=" "$REC" | cut -d= -f2-; }


# stale: the tree changed between the start of the run and now
REC_TREE=$(rec_value source_tree_sha256)
if [ "$REC_TREE" = "$NOW_TREE" ]; then verdict stale identity.stale ok
else verdict stale identity.stale fail "record tree ${REC_TREE:0:16} != current tree ${NOW_TREE:0:16}"; fi

# build-id: the consumer carries the id of the tree it was built from
FIX="$CHECK_OUT/fixtures/diag-l0.bin"
if [ ! -x "$CONSUMER" ] || [ ! -f "$FIX" ]; then
  verdict build-id identity.build-id fail "consumer or content is missing"
else
  ASAN_OPTIONS=abort_on_error=1 "$CONSUMER" --content "$FIX" --recording "$ROOT/fixtures/l0/good.xkqr" > "$T/consumer.out" 2>&1
  GOT=$(grep -m 1 '^build_id=' "$T/consumer.out" | cut -d= -f2-)
  WANT=$(printf '%s' "$NOW_TREE" | cut -c1-16)
  if [ -n "$GOT" ] && [ "$GOT" = "$WANT" ]; then verdict build-id identity.build-id ok
  else verdict build-id identity.build-id fail "consumer build_id '${GOT:-none}' != tree $WANT"; fi
fi

# artifact: what is on disk now is what the record says the checks exercised
ART_BAD=""
check_artifact() {  # KEY FILE
  local want have
  want=$(rec_value "$1")
  have=$(identity_hash "$2")
  { [ "$have" != missing ] && [ "$want" = "$have" ]; } || ART_BAD="$ART_BAD $1"
}
check_artifact artifact.lib_plain.sha256 "$CHECK_OUT/prefix-plain/lib/libsuperfriendo.a"
check_artifact artifact.header.sha256 "$CHECK_OUT/prefix-plain/include/superfriendo/superfriendo.h"
check_artifact artifact.consumer.sha256 "$CHECK_OUT/consumer-build/superfriendo-replay"
if [ -z "$ART_BAD" ]; then verdict artifact identity.artifact ok
else verdict artifact identity.artifact fail "differs or missing:$ART_BAD"; fi

# path-leak: no working directory, home directory or /Users/ in the record or the claim summary
SUMMARY="$CHECK_OUT/claim-summary.txt"
LEAK=0
for needle in "$ROOT" "$CHECK_OUT" "${HOME:-}" /Users/; do
  [ -n "$needle" ] && [ "$needle" != / ] || continue
  if grep -qF -- "$needle" "$REC" || { [ -f "$SUMMARY" ] && grep -qF -- "$needle" "$SUMMARY"; }; then LEAK=1; fi
done
if [ "$LEAK" = 0 ]; then verdict path-leak identity.path-leak ok
else verdict path-leak identity.path-leak fail "a working directory, home directory or /Users/ value appears in the record or summary"; fi

# not-last: nothing may run after this row, or the record would not cover it
LAST=$(awk -F'\t' -v lane="$LANE" '/^#/ || NF == 0 || ($1 == "id" && $2 == "lane") { next }
  $2 == lane { last = $1 } END { print last }' "$INV")
if [ "$LAST" = identity-validate ]; then verdict not-last identity.not-last ok
else verdict not-last identity.not-last fail "last row of lane $LANE is '$LAST'"; fi

# summary-lint and claim-worktree: only where claim-check is in the lane (the full required lane always is)
if identity_claims_in_lane "$INV" "$LANE"; then
  if [ ! -f "$SUMMARY" ]; then
    verdict summary-lint identity.summary-missing fail "claim-summary.txt was not written by claim-check"
    verdict claim-worktree identity.claim-worktree fail "no claim summary to compare with"
  else
    if /bin/bash "$ROOT/checks/claim-lint.sh" --file "$SUMMARY" > "$T/lint.out" 2>&1; then verdict summary-lint identity.summary-lint ok
    else verdict summary-lint identity.summary-lint fail "claim-lint rejected the claim summary: $(grep -m 1 '^LINT' "$T/lint.out")"; fi
    # the record, the summary and the recomputed state must agree; a dirty claim is not citable (D-24)
    WTBAD=""
    n=0
    while IFS= read -r line; do
      n=$((n + 1))
      cid=${line#claim=}; cid=${cid%% *}
      rw=${line##* worktree=}
      sw=$(grep "^claim $cid " "$SUMMARY" | head -n 1 | sed 's/.* worktree=\([a-z]*\).*/\1/')
      [ "$rw" = "$sw" ] && [ "$rw" = "$NOW_WT" ] || WTBAD="$WTBAD $cid(record=$rw summary=${sw:-none} now=$NOW_WT)"
      [ "${CHECK_REQUIRE_CLEAN:-0}" != 1 ] || [ "$rw" = clean ] || WTBAD="$WTBAD $cid(dirty under --require-clean)"
    done < <(grep '^claim=' "$REC")
    [ "$n" -gt 0 ] || WTBAD=" no claim line in the record"
    if [ -z "$WTBAD" ]; then verdict claim-worktree identity.claim-worktree ok
    else verdict claim-worktree identity.claim-worktree fail "$WTBAD"; fi
  fi
else
  echo "VALIDATE summary-lint skipped claim-check-not-in-lane"
fi

# power-on-override and seed-source (and the later record_lint verdicts): the record alone decides
record_lint "$REC"

S0_STATE=$(identity_s0_inventory_state "$INV" "$LANE")
if [ "$S0_STATE" = complete ]; then
  S0_FILE="$CHECK_OUT/s0-run-evidence.tsv"
  S0_TOKEN=$(identity_s0_validate_manifest "$S0_FILE" "$RES" "$INV" "$LANE" \
    "$(dirname "$RES")/logs" "$CHECK_RUN_ID" "$REC_TREE" "$NOW_TREE")
  S0_RC=$?
  S0_WANT=$(rec_value s0.evidence_sha256)
  S0_HAVE=$(identity_hash "$S0_FILE")
  if [ "$S0_RC" = 0 ] && [ "$S0_TOKEN" = ok ] && [ "$S0_HAVE" != missing ] && [ "$S0_WANT" = "$S0_HAVE" ]; then
    verdict s0-manifest identity.s0-manifest ok
  else
    verdict s0-manifest identity.s0-manifest fail "${S0_TOKEN:-identity.s0-evidence} manifest hash or current-run fields differ"
  fi
fi

if [ "$NFAIL" -gt 0 ]; then
  echo "FAIL-REASON: $FIRST"
  exit 1
fi
echo "identity-validate: record bound to tree ${NOW_TREE:0:16} ($(wc -l < "$REC" | tr -d ' ') keys, worktree=$NOW_WT)"
exit 0
