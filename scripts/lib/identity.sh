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
# digest.progress digest.video digest.audio, then the S0 run evidence keys and manifest digest when
# the complete s0-source/s0-profile/s0-replay inventory is selected, then either one `claim=...` line
# per current claim or `claim_summary=not-in-lane` (a lane without claim-check, the identity-determinism
# mini lane).

IDENTITY_ROOT=${IDENTITY_ROOT:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)}
# shellcheck source=ledger.sh
. "$IDENTITY_ROOT/scripts/lib/ledger.sh"

identity_hash() {
  if [ -f "$1" ]; then ledger_sha256 "$1"; else echo missing; fi
}

identity_package_value() {
  awk -F= -v key="$2" '$1 == key { n++; value=substr($0, index($0, "=") + 1) }
    END { if (n == 1) print value }' "$1"
}

identity_package_payload_hash() {
  awk -F '\t' -v path="$2" 'NR == 1 { next } $2 == path { n++; hash=$1 }
    END { if (n == 1) print hash }' "$1"
}

identity_package_validate() {
  local prefix=$1 package_manifest=$2 run_manifest=$3 output_dir=$4 content=$5 recording=$6 expectation=$7
  local actual expected config_count config_path path hash value key names index=0
  local source="$prefix/share/superfriendo/source-identity.tsv"
  [ -d "$prefix" ] && [ -f "$package_manifest" ] && [ ! -L "$package_manifest" ] && \
    [ -f "$run_manifest" ] && [ ! -L "$run_manifest" ] && [ -d "$output_dir" ] && \
    [ -f "$content" ] && [ ! -L "$content" ] && [ -f "$recording" ] && [ ! -L "$recording" ] && \
    [ -f "$expectation" ] && [ ! -L "$expectation" ] || return 1
  [ "$package_manifest" = "$prefix/share/superfriendo/package.sha256" ] || return 1
  [ "$(head -n 1 "$package_manifest")" = format=superfriendo-package-manifest-v1 ] || return 1
  if (cd "$prefix" && find . -type l -print | grep -q .); then return 1; fi
  actual=$(cd "$prefix" && find . -type f ! -path './share/superfriendo/package.sha256' -print | sed 's#^./##' | LC_ALL=C sort) || return 1
  config_count=$(printf '%s\n' "$actual" | awk '/^lib\/cmake\/superfriendo\/superfriendoConfig-[A-Za-z0-9_-]+[.]cmake$/ { n++ } END { print n + 0 }')
  [ "$config_count" = 1 ] || return 1
  config_path=$(printf '%s\n' "$actual" | awk '/^lib\/cmake\/superfriendo\/superfriendoConfig-[A-Za-z0-9_-]+[.]cmake$/ { print; exit }')
  expected=$(printf '%s\n' 'bin/sha256.vectors' 'bin/superfriendo-run' 'include/superfriendo/superfriendo.h' \
    'lib/cmake/superfriendo/superfriendoConfig.cmake' "$config_path" 'lib/libsuperfriendo.a' \
    'share/superfriendo/docs/decisions/G4-profile-revision-apu-labels.md' 'share/superfriendo/profiles/s0-ntsc-lorom.profile' \
    'share/superfriendo/source-identity.tsv' | LC_ALL=C sort)
  [ "$expected" = "$actual" ] || return 1
  names=$(tail -n +2 "$package_manifest" | cut -f2-) || return 1
  [ "$names" = "$actual" ] || return 1
  while IFS=$'\t' read -r hash path; do
    [ "$path" != format=superfriendo-package-manifest-v1 ] || continue
    [ "${#hash}" = 64 ] || return 1
    case "$hash" in *[!0-9a-f]*) return 1 ;; esac
    case "$path" in ''|/*|../*|*/../*|*/..|./*|*/./*|*//*|*\\*|*[!A-Za-z0-9._/-]*) return 1 ;; esac
    [ "$hash" = "$(identity_hash "$prefix/$path")" ] || return 1
    index=$((index + 1))
  done < <(tail -n +2 "$package_manifest")
  [ "$index" -gt 0 ] || return 1
  [ "$(identity_package_value "$source" format)" = superfriendo-source-identity-v1 ] || return 1
  for key in source_commit source_tree_sha256 build_id flags_sha256 fixture_ledger_sha256 fixture_content_sha256; do
    value=$(identity_package_value "$source" "$key")
    case "$key" in
      source_commit) [ "${#value}" = 40 ] || return 1 ;;
      build_id) [ "${#value}" = 16 ] || return 1 ;;
      *) [ "${#value}" = 64 ] || return 1 ;;
    esac
    case "$value" in *[!0-9a-f]*) return 1 ;; esac
  done
  [ "$(identity_package_value "$source" build_id)" = "$(printf '%s' "$(identity_package_value "$source" source_tree_sha256)" | cut -c1-16)" ] || return 1
  [ "$(identity_package_value "$source" worktree)" = clean ] || [ "$(identity_package_value "$source" worktree)" = dirty ] || return 1
  for key in compiler target cmake_version; do
    value=$(identity_package_value "$source" "$key")
    [ -n "$value" ] || return 1
    case "$value" in *[!A-Za-z0-9._+-]*) return 1 ;; esac
  done
  [ "$(identity_package_value "$source" profile_sha256)" = "$(identity_hash "$prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile")" ] || return 1
  [ "$(identity_package_value "$source" fixture_id)" = s0-diag-pass ] || return 1
  [ "$(identity_package_value "$source" fixture_content_sha256)" = "$(identity_hash "$content")" ] || return 1
  [ "$(identity_package_value "$run_manifest" semantic_verdict)" = PASS ] || return 1
  [ "$(head -n 1 "$run_manifest")" = superfriendo-run-manifest-v1 ] || return 1
  [ "$(identity_package_value "$run_manifest" package_manifest_sha256)" = "$(identity_hash "$package_manifest")" ] || return 1
  [ "$(identity_package_value "$run_manifest" source_identity_sha256)" = "$(identity_hash "$source")" ] || return 1
  [ "$(identity_package_value "$run_manifest" runner_sha256)" = "$(identity_package_payload_hash "$package_manifest" bin/superfriendo-run)" ] || return 1
  [ "$(identity_package_value "$run_manifest" library_sha256)" = "$(identity_package_payload_hash "$package_manifest" lib/libsuperfriendo.a)" ] || return 1
  [ "$(identity_package_value "$run_manifest" header_sha256)" = "$(identity_package_payload_hash "$package_manifest" include/superfriendo/superfriendo.h)" ] || return 1
  [ "$(identity_package_value "$run_manifest" profile_record_sha256)" = "$(identity_hash "$prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile")" ] || return 1
  [ "$(identity_package_value "$run_manifest" g4_record_sha256)" = "$(identity_hash "$prefix/share/superfriendo/docs/decisions/G4-profile-revision-apu-labels.md")" ] || return 1
  for key in source_commit source_tree_sha256 worktree build_id compiler target cmake_version flags_sha256 fixture_id fixture_ledger_sha256 fixture_content_sha256; do
    case "$key" in
      worktree) value=source_worktree ;;
      build_id) value=package_build_id ;;
      compiler) value=package_compiler ;;
      target) value=package_target ;;
      cmake_version) value=package_cmake_version ;;
      flags_sha256) value=package_flags_sha256 ;;
      *) value=$key ;;
    esac
    [ "$(identity_package_value "$run_manifest" "$value")" = "$(identity_package_value "$source" "$key")" ] || return 1
  done
  [ "$(identity_package_value "$run_manifest" content_sha256)" = "$(identity_hash "$content")" ] || return 1
  [ "$(identity_package_value "$run_manifest" recording_sha256)" = "$(identity_hash "$recording")" ] || return 1
  [ "$(identity_package_value "$run_manifest" expectation_sha256)" = "$(identity_hash "$expectation")" ] || return 1
  for path in progress.tsv video.raw audio.s16le streams.tsv; do
    [ -f "$output_dir/$path" ] && [ ! -L "$output_dir/$path" ] || return 1
    [ "$(identity_package_value "$run_manifest" "$path.bytes")" = "$(wc -c < "$output_dir/$path" | tr -d '[:space:]')" ] || return 1
    [ "$(identity_package_value "$run_manifest" "$path.sha256")" = "$(identity_hash "$output_dir/$path")" ] || return 1
  done
  for key in progress video audio; do
    value=$(identity_package_value "$run_manifest" "replay_digest.$key")
    [ "${#value}" = 64 ] || return 1
    case "$value" in *[!0-9a-f]*) return 1 ;; esac
  done
  for path in "$prefix" "$output_dir" "$content" "$recording" "$expectation" "${HOME:-}" /Users/; do
    [ -n "$path" ] || continue
    if grep -qF -- "$path" "$run_manifest"; then return 1; fi
  done
  return 0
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

identity_s0_inventory_state() {
  awk -F'\t' '
    /^#/ || NF == 0 { next }
    $1 == "s0-source" { source = 1 }
    $1 == "s0-profile" { profile = 1 }
    $1 == "s0-replay" { replay = 1 }
    END {
      n = source + profile + replay
      if (n == 0) print "none"
      else if (n == 3) print "complete"
      else print "partial"
    }' "$1"
}

identity_run_pass() {
  awk -F'\t' -v run="$1" -v id="$2" \
    '$1 == run && $2 == id && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
     END { exit !found }' "$3"
}

identity_kv() {
  awk -F= -v key="$2" '$1 == key { print substr($0, index($0, "=") + 1); exit }' "$1"
}

identity_s0_csv() {
  case "$2" in
    assertions) grep '^ASSERT-OK ' "$1" | awk '{ print $2 }' | LC_ALL=C sort -u | paste -sd, - ;;
    cases) sed -n 's/^CASE s0-\([^ ]*\) ok$/\1/p' "$1" | LC_ALL=C sort -u | paste -sd, - ;;
    controls) grep -E '^S0-(CONTROL|AUDIO-CONTROL) [^ ]+ ok([[:space:]]|$)' "$1" | awk '{ print $2 }' | LC_ALL=C sort -u | paste -sd, - ;;
    *) return 2 ;;
  esac
}

identity_s0_expected_csv() {
  awk -F'\t' -v key="# s0-replay-$2" '$1 == key { print $2; exit }' "$1"
}

identity_s0_validate_manifest() {
  local file=$1 results=$2 inv=$3 lane=$4 logdir=$5 run=$6 record_tree=$7 current_tree=$8
  local state dir s0dir profile recording log control_log key actual expected inventory_expected duplicate pass_digest value guest_pass guest_fail report_version
  state=$(identity_s0_inventory_state "$inv" "$lane")
  [ "$state" = none ] && { echo none; return 0; }
  [ "$state" = complete ] || { echo identity.s0-inventory; return 1; }
  [ -s "$file" ] || { echo identity.s0-evidence; return 1; }
  duplicate=$(awk -F= '$1 ~ /^s0\./ { if (seen[$1]++) { print $1; exit } }' "$file")
  [ -z "$duplicate" ] || { echo identity.s0-evidence; return 1; }
  [ -n "$run" ] && [ -n "$record_tree" ] && [ -n "$current_tree" ] || { echo identity.s0-run; return 1; }
  [ "$(identity_kv "$file" s0.schema)" = 1 ] || { echo identity.s0-evidence; return 1; }
  [ "$(identity_kv "$file" s0.run_id)" = "$run" ] || { echo identity.s0-run; return 1; }
  [ "$(identity_kv "$file" s0.source_tree_sha256)" = "$record_tree" ] && \
    [ "$record_tree" = "$current_tree" ] || { echo identity.s0-tree; return 1; }
  for key in s0.profile_sha256 s0.spec_sha256 s0.generator_sha256 s0.generator_wrapper_sha256 s0.report_schema_sha256 \
    s0.recording_sha256 s0.recording_content_sha256 s0.recording_seed s0.profile_id \
    s0.profile_c3_choice s0.profile_c4_auto_poll_repeat_rule s0.profile_power_on_phase \
    s0.profile_beam_phase_mapping s0.profile_sample_numerator s0.profile_sample_denominator \
    s0.digest_progress s0.digest_video s0.digest_audio s0.assertions_ids s0.controls_ids s0.cases_ids \
    s0.assertions_count s0.controls_count s0.cases_count s0.guest_pass_verdict s0.guest_fail_verdict s0.report_version; do
    [ -n "$(identity_kv "$file" "$key")" ] || { echo identity.s0-evidence; return 1; }
  done
  profile="$IDENTITY_ROOT/profiles/s0-ntsc-lorom.profile"
  [ "$(identity_kv "$file" s0.profile_sha256)" = "$(identity_hash "$profile")" ] || { echo identity.s0-profile; return 1; }
  [ "$(identity_kv "$file" s0.spec_sha256)" = "$(identity_hash "$IDENTITY_ROOT/fixtures/s0/diag-s0.spec")" ] && \
    [ "$(identity_kv "$file" s0.generator_sha256)" = "$(identity_hash "$IDENTITY_ROOT/tools/gen-s0.c")" ] && \
    [ "$(identity_kv "$file" s0.generator_wrapper_sha256)" = "$(identity_hash "$IDENTITY_ROOT/scripts/gen-s0.sh")" ] || { echo identity.s0-generator; return 1; }
  [ "$(identity_kv "$file" s0.report_schema_sha256)" = "$(identity_hash "$IDENTITY_ROOT/consumer/replay.c")" ] || { echo identity.s0-schema; return 1; }
  dir=$(identity_kv "$file" s0.fixture_dir)
  case "$dir" in fixtures/s0|fixtures/s0-source/run-a) ;; *) echo identity.s0-path; return 1 ;; esac
  s0dir="$CHECK_OUT/$dir"
  for key in pass fail copier nonpow2 region_ambiguous truncated unsupported_chip unsupported_sram; do
    case "$key" in
      pass) value=diag-s0-pass.sfc ;;
      fail) value=diag-s0-fail.sfc ;;
      copier) value=diag-s0-copier.sfc ;;
      nonpow2) value=diag-s0-nonpow2.sfc ;;
      region_ambiguous) value=diag-s0-region-ambiguous.sfc ;;
      truncated) value=diag-s0-truncated.sfc ;;
      unsupported_chip) value=diag-s0-unsupported-chip.sfc ;;
      unsupported_sram) value=diag-s0-unsupported-sram.sfc ;;
    esac
    actual=$(identity_hash "$s0dir/$value")
    [ "$actual" != missing ] && [ "$(identity_kv "$file" "s0.image_${key}_sha256")" = "$actual" ] || { echo identity.s0-image; return 1; }
  done
  recording="$s0dir/headless-pass.xkqr"
  [ "$(identity_kv "$file" s0.recording_sha256)" = "$(identity_hash "$recording")" ] || { echo identity.s0-recording; return 1; }
  [ "$(identity_kv "$file" s0.recording_content_sha256)" = "$(identity_hash "$s0dir/diag-s0-pass.sfc")" ] && \
    [ "$(identity_kv "$file" s0.recording_seed)" = "$(identity_kv "$recording" seed)" ] && \
    [ "$(identity_kv "$file" s0.recording_profile)" = "$(identity_kv "$recording" profile)" ] && \
    [ "$(identity_kv "$file" s0.recording_time_unit)" = "$(identity_kv "$recording" time_unit)" ] && \
    [ "$(identity_kv "$file" s0.recording_seed)" = 0123456789abcdef ] && \
    [ "$(identity_kv "$file" s0.recording_profile)" = s0-ntsc-lorom ] && \
    [ "$(identity_kv "$file" s0.recording_time_unit)" = master-clock ] || { echo identity.s0-recording; return 1; }
  for key in c3_choice c4_timestamp_domain c4_input_order c4_capture_point c4_auto_poll_start_offset_master \
    c4_auto_poll_busy_end_offset_master c4_busy_interval c4_auto_poll_repeat_rule power_on_phase beam_phase_mapping \
    smp_master_ratio_numerator smp_master_ratio_denominator dsp_smp_ratio_numerator dsp_smp_ratio_denominator \
    sample_numerator sample_denominator sample_epoch_master_clock sample_initial_remainder audio_phase_mapping \
    apu_shortcut ipl_source; do
    expected=$(identity_kv "$profile" "$key")
    actual=$(identity_kv "$file" "s0.profile_$key")
    [ -n "$expected" ] && [ "$actual" = "$expected" ] || { echo identity.s0-profile; return 1; }
  done
  pass_digest="$s0dir/headless-pass.stdout"
  [ -s "$pass_digest" ] || { echo identity.s0-digest; return 1; }
  for key in progress video audio; do
    expected=$(grep -m 1 "^digest.$key=" "$pass_digest" | sed 's/^digest\.[^=]*=\([0-9a-f]*\) .*/\1/')
    actual=$(identity_kv "$file" "s0.digest_$key")
    case "$actual" in *[!0-9a-f]*|'') echo identity.s0-digest; return 1 ;; esac
    [ "${#actual}" -eq 64 ] && [ "$actual" = "$expected" ] || { echo identity.s0-digest; return 1; }
  done
  log="$logdir/s0-replay.log"
  [ -s "$log" ] || { echo identity.s0-execution; return 1; }
  guest_pass=$(identity_kv "$pass_digest" guest.report.verdict)
  guest_fail=$(identity_kv "$CHECK_OUT/$dir/headless-fail-report.stdout" guest.report.verdict)
  report_version=$(identity_kv "$pass_digest" guest.report.version)
  [ "$guest_pass" = 600d ] && [ "$guest_fail" = dead ] && [ "$report_version" = 1 ] && \
    [ "$(identity_kv "$file" s0.guest_pass_verdict)" = "$guest_pass" ] && \
    [ "$(identity_kv "$file" s0.guest_fail_verdict)" = "$guest_fail" ] && \
    [ "$(identity_kv "$file" s0.report_version)" = "$report_version" ] || { echo identity.s0-report; return 1; }
  for key in assertions controls cases; do
    expected=$(identity_s0_csv "$log" "$key") || { echo identity.s0-execution; return 1; }
    actual=$(identity_kv "$file" "s0.${key}_ids")
    inventory_expected=$(identity_s0_expected_csv "$inv" "$key")
    [ -n "$expected" ] && [ "$actual" = "$expected" ] && [ "$actual" = "$inventory_expected" ] || { echo identity.s0-execution; return 1; }
    case "$key" in
      assertions) expected=$(grep -c '^ASSERT-OK ' "$log") ;;
      controls) expected=$(grep -Ec '^S0-(CONTROL|AUDIO-CONTROL) [^ ]+ ok([[:space:]]|$)' "$log") ;;
      cases) expected=$(grep -c '^CASE s0-' "$log") ;;
    esac
    actual=$(identity_kv "$file" "s0.${key}_count")
    [ "$actual" = "$expected" ] && [ "$actual" -gt 0 ] || { echo identity.s0-execution; return 1; }
  done
  for key in gen-l0-repro build-relocate s0-source s0-profile s0-replay; do
    identity_run_pass "$run" "$key" "$results" || { echo identity.s0-rows; return 1; }
  done
  control_log="$logdir/s0-replay.control.log"
  [ -s "$control_log" ] || { echo identity.s0-execution; return 1; }
  for key in controls assertions; do
    actual=$(identity_s0_csv "$control_log" "$key") || { echo identity.s0-execution; return 1; }
    inventory_expected=$(identity_s0_expected_csv "$inv" "control-row-$key")
    [ -n "$actual" ] && [ "$actual" = "$inventory_expected" ] || { echo identity.s0-execution; return 1; }
  done
  echo ok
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
  local lane=${CHECK_LANE:-required} tmp fmt th tree wt log id path file clog vlog flog fullran s0_state
  local package_manifest_path=${CHECK_PACKAGE_MANIFEST:-} package_run_manifest_path=${CHECK_PACKAGE_RUN_MANIFEST:-}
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
  tmp=$(mktemp "${TMPDIR:-/tmp}/superfriendo-identity.XXXXXX") || return 2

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
    if command -v sha256sum >/dev/null 2>&1; then echo "tool.sha256=sha256sum"; else echo "tool.sha256=shasum -a 256"; fi
    echo "profile_id=$(awk -F'\t' '$1 == "machine_profile_id" { print $3; exit }' "$root/docs/identifiers.tsv")"
    echo "seed=$(_identity_log_value "$log" seed)"
    echo "seed_source=$(_identity_log_value "$log" seed_source)"
    echo "power_on_policy=$(_identity_log_value "$log" power_on_policy)"
    echo "check_inventory_sha256=$(identity_hash "$inv")"
    if [ -n "$package_manifest_path" ] || [ -n "$package_run_manifest_path" ]; then
      [ -n "$package_manifest_path" ] && [ -n "$package_run_manifest_path" ] || {
        rm -f "$tmp"
        echo "ENV: both focused package manifest paths are required" >&2
        return 2
      }
      echo "package_manifest_sha256=$(identity_hash "$package_manifest_path")"
      echo "package_run_manifest_sha256=$(identity_hash "$package_run_manifest_path")"
    fi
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
    echo "artifact.lib_plain.sha256=$(identity_hash "$work/prefix-plain/lib/libsuperfriendo.a")"
    echo "artifact.header.sha256=$(identity_hash "$work/prefix-plain/include/superfriendo/superfriendo.h")"
    echo "artifact.consumer.sha256=$(identity_hash "$work/consumer-build/superfriendo-replay")"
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
    s0_state=$(identity_s0_inventory_state "$inv" "$lane")
    if [ "$s0_state" = complete ]; then
      if [ -s "$work/s0-run-evidence.tsv" ]; then
        grep '^s0\.' "$work/s0-run-evidence.tsv"
        echo "s0.evidence_sha256=$(identity_hash "$work/s0-run-evidence.tsv")"
      else
        echo "s0.evidence_sha256=missing"
      fi
      echo "s0.control_row_controls_ids=$(identity_s0_csv "$logdir/s0-replay.control.log" controls)"
      echo "s0.control_row_assertions_ids=$(identity_s0_csv "$logdir/s0-replay.control.log" assertions)"
      echo "s0.control_row_log_sha256=$(identity_hash "$logdir/s0-replay.control.log")"
      echo "s0.control_row_controls_count=$(grep -Ec '^S0-(CONTROL|AUDIO-CONTROL) [^ ]+ ok([[:space:]]|$)' "$logdir/s0-replay.control.log" 2>/dev/null)"
      echo "s0.control_row_assertions_count=$(grep -c '^ASSERT-OK ' "$logdir/s0-replay.control.log" 2>/dev/null)"
    elif [ "$s0_state" = partial ]; then
      echo 's0.inventory=partial'
    fi
  } > "$tmp" || { rm -f "$tmp"; return 2; }

  { echo "format=$fmt"; LC_ALL=C sort "$tmp"; } > "$out" || { rm -f "$tmp"; return 2; }
  rm -f "$tmp"
  return 0
}
