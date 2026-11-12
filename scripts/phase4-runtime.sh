#!/bin/bash
# scripts/phase4-runtime.sh - local proposal and single-use gates for Phase 4 runtime evidence.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

SOURCE_KEY=$(git rev-parse --short=12 HEAD 2>/dev/null) || { echo 'ENV: git commit unavailable' >&2; exit 2; }
EVIDENCE="build/evidence/phase4-runtime-$SOURCE_KEY"
APPROVAL="$EVIDENCE/approval.tsv"
CONSUMED="$EVIDENCE/consumption.tsv"
PACKAGE_ROOT=build/phase4-runtime/package-manifest/prerequisite
PREFIX=build/phase4-runtime/package-manifest/install-moved
MANIFEST="$PREFIX/share/xkq/package.sha256"
IDENTITY="$PREFIX/share/xkq/source-identity.tsv"
LIBRARY="$PREFIX/lib/libxkq.a"
HEADER="$PREFIX/include/xkq/xkq.h"
CONTENT="$PACKAGE_ROOT/fixtures/s0-source/run-a/diag-s0-pass.sfc"
RECORDING="$PACKAGE_ROOT/fixtures/s0/frame-red.xkqr"
EXPECTATION="$PACKAGE_ROOT/fixtures/s0/frame-red.expect"
PROFILE="$PREFIX/share/xkq/profiles/s0-ntsc-lorom.profile"
RUNTIME_LOCK="$EVIDENCE/.runtime-lock"

usage() {
  echo 'usage: phase4-runtime.sh --plan|--plan-check|--approval-check|--run-required|--run-throughput' >&2
  exit 2
}

hash_file() {
  if command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | awk '{ print $1 }'
  elif command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | awk '{ print $1 }'
  else return 1; fi
}

command_from_argv() {
  local arg quoted
  RUNNER_COMMAND=
  for arg in "$@"; do
    printf -v quoted '%q' "$arg"
    if [ -n "$RUNNER_COMMAND" ]; then RUNNER_COMMAND="$RUNNER_COMMAND $quoted"
    else RUNNER_COMMAND=$quoted; fi
  done
}

value_of() { # value_of FILE KEY: exactly one key=value record, else empty
  awk -F= -v key="$2" '$1 == key { n++; value=substr($0, index($0, "=") + 1) }
    END { if (n == 1) print value }' "$1"
}

host_os() { sw_vers -productVersion 2>/dev/null || uname -s; }
host_arch() { uname -m; }
host_model() {
  local model
  model=$(sysctl -n hw.model 2>/dev/null || true)
  [ -n "$model" ] || model=$(ioreg -rd1 -c IOPlatformExpertDevice 2>/dev/null |
    awk -F '"' '/"model"/ { print $4; exit }')
  [ -n "$model" ] && echo "$model" || echo unknown
}
host_cpus() { sysctl -n hw.ncpu 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo unknown; }

tree_record() { /bin/bash scripts/tree-hash.sh; }

source_binding_ok() {
  local current tree commit worktree
  current=$(tree_record) || return 1
  tree=${current%% *}
  worktree=${current##*worktree=}
  commit=$(git rev-parse HEAD 2>/dev/null) || return 1
  [ "$worktree" = clean ] &&
    [ "$(value_of "$APPROVAL" candidate_commit)" = "$commit" ] &&
    [ "$(value_of "$APPROVAL" candidate_tree_sha256)" = "$tree" ]
}

artifact_binding_ok() {
  [ -f "$MANIFEST" ] && [ -f "$IDENTITY" ] && [ -x "$PREFIX/bin/xkq-run" ] &&
  [ "$(hash_file "$MANIFEST")" = "$(value_of "$APPROVAL" package_manifest_sha256)" ] &&
  [ "$(hash_file "$IDENTITY")" = "$(value_of "$APPROVAL" source_identity_sha256)" ] &&
  [ "$(hash_file "$PREFIX/bin/xkq-run")" = "$(value_of "$APPROVAL" runner_sha256)" ] &&
  [ "$(hash_file "$LIBRARY")" = "$(value_of "$APPROVAL" library_sha256)" ] &&
  [ "$(hash_file "$HEADER")" = "$(value_of "$APPROVAL" header_sha256)" ] &&
  [ "$(hash_file "$PROFILE")" = "$(value_of "$APPROVAL" profile_sha256)" ] &&
  [ "$(value_of "$IDENTITY" build_id)" = "$(value_of "$APPROVAL" build_id)" ] &&
  [ "$(value_of "$IDENTITY" source_commit)" = "$(value_of "$APPROVAL" candidate_commit)" ] &&
  [ "$(value_of "$IDENTITY" source_tree_sha256)" = "$(value_of "$APPROVAL" candidate_tree_sha256)" ] &&
  [ "$(value_of "$IDENTITY" fixture_content_sha256)" = "$(value_of "$APPROVAL" content_sha256)" ] &&
  [ "$(hash_file "$CONTENT")" = "$(value_of "$APPROVAL" content_sha256)" ] &&
  [ "$(hash_file "$RECORDING")" = "$(value_of "$APPROVAL" recording_sha256)" ] &&
  [ "$(hash_file "$EXPECTATION")" = "$(value_of "$APPROVAL" expectation_sha256)" ] &&
  [ "$(hash_file "$PROFILE")" = "$(value_of "$IDENTITY" profile_sha256)" ]
}

host_binding_ok() {
  [ "$(value_of "$APPROVAL" host_os)" = "$(host_os)" ] &&
  [ "$(value_of "$APPROVAL" host_arch)" = "$(host_arch)" ] &&
  [ "$(value_of "$APPROVAL" host_model)" = "$(host_model)" ] &&
  [ "$(value_of "$APPROVAL" host_cpu_count)" = "$(host_cpus)" ] &&
  [ "$(value_of "$APPROVAL" compiler)" = "$(value_of "$IDENTITY" compiler)" ] &&
  [ "$(value_of "$APPROVAL" cmake_version)" = "$(value_of "$IDENTITY" cmake_version)" ] &&
  [ "$(value_of "$APPROVAL" target)" = "$(value_of "$IDENTITY" target)" ] &&
  [ "$(value_of "$APPROVAL" flags_sha256)" = "$(value_of "$IDENTITY" flags_sha256)" ] &&
  [ "$(value_of "$APPROVAL" max_build_jobs)" = 4 ] &&
  [ "$(value_of "$APPROVAL" idle_limit_seconds)" = 150 ] &&
  [ "$(value_of "$APPROVAL" loaded_limit_seconds)" = 240 ] &&
  [ "$(value_of "$APPROVAL" profile)" = s0-ntsc-lorom ] &&
  [ "$(value_of "$APPROVAL" requested_master_clocks)" = 100000 ] &&
  [ "$(value_of "$APPROVAL" seed)" = 0123456789abcdef ] &&
  [ "$(value_of "$APPROVAL" input_event)" = at:47352,port:0,state:0a52 ] &&
  [ "$(value_of "$APPROVAL" output_mode)" = raw-video-raw-audio-in-memory-digests-no-files ] &&
  [ "$(value_of "$APPROVAL" required_command)" = '/bin/bash scripts/check.sh --lane required --require-clean' ] &&
  [ "$(value_of "$APPROVAL" throughput_warmups)" = 0 ] &&
  [ "$(value_of "$APPROVAL" throughput_timeout_each_seconds)" = 60 ] &&
  [ "$(value_of "$APPROVAL" throughput_timeout_total_seconds)" = 180 ] &&
  [ "$(value_of "$APPROVAL" hosted_runs)" = 0 ] &&
  [ "$(value_of "$APPROVAL" failure_policy)" = stop-on-first-failure-no-retry ]
}

approval_allows() {
  local window=$1
  [ -f "$APPROVAL" ] || { echo 'REFUSED: runtime.approval-missing'; return 1; }
  [ "$(head -n 1 "$APPROVAL")" = 'format=xkq-runtime-approval-v1' ] || {
    echo 'REFUSED: runtime.approval-format'; return 1;
  }
  [ "$(value_of "$APPROVAL" owner_reply)" != '' ] &&
  [ "$(value_of "$APPROVAL" approval_recorded_utc)" != '' ] || {
    echo 'REFUSED: runtime.approval-reply'; return 1;
  }
  source_binding_ok || { echo 'REFUSED: runtime.candidate-binding'; return 1; }
  artifact_binding_ok || { echo 'REFUSED: runtime.artifact-binding'; return 1; }
  host_binding_ok || { echo 'REFUSED: runtime.host-binding'; return 1; }
  case "$window" in
    required)
      [ "$(value_of "$APPROVAL" required_runs)" = 1 ] &&
        [ "$(value_of "$APPROVAL" approve_required)" = yes ] || {
          echo 'REFUSED: runtime.required-window'; return 1;
        } ;;
    throughput)
      [ "$(value_of "$APPROVAL" throughput_runs)" = 3 ] &&
        [ "$(value_of "$APPROVAL" approve_throughput)" = yes ] || {
          echo 'REFUSED: runtime.throughput-window'; return 1;
        } ;;
    *) return 1 ;;
  esac
  return 0
}

window_consumed() {
  local window=$1
  [ -f "$CONSUMED" ] && awk -F '\t' -v wanted="$window" '$1 == wanted { found=1 } END { exit !found }' "$CONSUMED"
}

consume_window() {
  local window=$1 detail=$2 approval_hash
  mkdir -p "$EVIDENCE" || return 1
  mkdir "$RUNTIME_LOCK" 2>/dev/null || { echo 'REFUSED: runtime.concurrent-or-locked'; return 1; }
  if window_consumed "$window"; then
    rmdir "$RUNTIME_LOCK" 2>/dev/null || true
    echo "REFUSED: runtime.window-consumed $window"
    return 1
  fi
  [ -f "$CONSUMED" ] || printf 'window\tdetail\tresult\tapproval_sha256\n' > "$CONSUMED" || return 1
  approval_hash=$(hash_file "$APPROVAL") || return 1
  printf '%s\t%s\tstarted\t%s\n' "$window" "$detail" "$approval_hash" >> "$CONSUMED" || return 1
  return 0
}

finish_window() {
  local window=$1 detail=$2 result=$3 approval_hash
  approval_hash=$(hash_file "$APPROVAL") || approval_hash=missing
  printf '%s\t%s\t%s\t%s\n' "$window" "$detail" "$result" "$approval_hash" >> "$CONSUMED"
  rmdir "$RUNTIME_LOCK" 2>/dev/null || true
}

sample_record_ok() {
  local log=$1 expected elapsed rate chunks expected_rate elapsed_seconds whole fraction
  local first_observations observations metadata first_metadata
  for expected in \
    "throughput.schema=xkq-throughput-v1" \
    "throughput.profile=s0-ntsc-lorom" \
    "throughput.requested_end=100000" \
    "throughput.emulated_master_clocks=100004" \
    "throughput.actual_end=100004" \
    "throughput.overshoot_clocks=4" \
    "throughput.frames=1" \
    "throughput.audio_samples=149" \
    "throughput.content_sha256=$(value_of "$APPROVAL" content_sha256)" \
    "throughput.recording_sha256=$(value_of "$APPROVAL" recording_sha256)" \
    "throughput.expectation_sha256=$(value_of "$APPROVAL" expectation_sha256)" \
    "throughput.package_manifest_sha256=$(value_of "$APPROVAL" package_manifest_sha256)" \
    "throughput.source_identity_sha256=$(value_of "$APPROVAL" source_identity_sha256)" \
    "throughput.source_commit=$(value_of "$APPROVAL" candidate_commit)" \
    "throughput.source_tree_sha256=$(value_of "$APPROVAL" candidate_tree_sha256)" \
    "throughput.runner_sha256=$(value_of "$APPROVAL" runner_sha256)" \
    "throughput.library_sha256=$(value_of "$APPROVAL" library_sha256)" \
    "throughput.header_sha256=$(value_of "$APPROVAL" header_sha256)" \
    "throughput.profile_sha256=$(value_of "$APPROVAL" profile_sha256)" \
    "throughput.build_id=$(value_of "$APPROVAL" build_id)" \
    "throughput.compiler=$(value_of "$APPROVAL" compiler)" \
    "throughput.cmake_version=$(value_of "$APPROVAL" cmake_version)" \
    "throughput.target=$(value_of "$APPROVAL" target)" \
    "throughput.flags_sha256=$(value_of "$APPROVAL" flags_sha256)" \
    'throughput.output_mode=raw-video-raw-audio-in-memory-digests-no-files' \
    'throughput.clock=host-CLOCK_MONOTONIC'; do
    grep -Fqx "$expected" "$log" || return 1
  done
  elapsed=$(awk -F= '$1 == "throughput.elapsed_ns" { n++; value=$2 } END { if (n == 1) print value }' "$log")
  elapsed_seconds=$(awk -F= '$1 == "throughput.elapsed_seconds" { n++; value=$2 } END { if (n == 1) print value }' "$log")
  rate=$(awk -F= '$1 == "throughput.master_clocks_per_second" { n++; value=$2 } END { if (n == 1) print value }' "$log")
  chunks=$(awk -F= '$1 == "throughput.audio_chunks" { n++; value=$2 } END { if (n == 1) print value }' "$log")
  printf '%s\n' "$elapsed" | grep -Eq '^[1-9][0-9]*$' || return 1
  printf '%s\n' "$rate" | grep -Eq '^[1-9][0-9]*$' || return 1
  printf '%s\n' "$chunks" | grep -Eq '^[1-9][0-9]*$' || return 1
  [ "$elapsed" -le 60000000000 ] || return 1
  whole=$((elapsed / 1000000000))
  fraction=$((elapsed % 1000000000))
  printf -v expected 'throughput.elapsed_seconds=%s.%09d' "$whole" "$fraction"
  grep -Fqx "$expected" "$log" || return 1
  expected_rate=$((100004000000000 / elapsed))
  [ "$rate" = "$expected_rate" ] || return 1
  observations=$(grep -E '^digest\.(progress|video|audio)=' "$log" | LC_ALL=C sort)
  [ "$(printf '%s\n' "$observations" | wc -l | tr -d '[:space:]')" = 3 ] || return 1
  metadata=$(grep '^throughput\.' "$log" |
    grep -Ev '^throughput\.(elapsed_ns|elapsed_seconds|master_clocks_per_second)=')
  case "$log" in
    *throughput-1.log)
      printf '%s\n' "$observations" > "$EVIDENCE/throughput-observations.txt"
      printf '%s\n' "$metadata" > "$EVIDENCE/throughput-metadata.txt" ;;
    *)
      [ -f "$EVIDENCE/throughput-observations.txt" ] || return 1
      first_observations=$(cat "$EVIDENCE/throughput-observations.txt")
      [ "$observations" = "$first_observations" ] || return 1
      [ -f "$EVIDENCE/throughput-metadata.txt" ] || return 1
      first_metadata=$(cat "$EVIDENCE/throughput-metadata.txt")
      [ "$metadata" = "$first_metadata" ] || return 1 ;;
  esac
  return 0
}

plan_check() {
  local lane_row real_line mutant_count perf_row
  lane_row=$(awk -F '\t' '$1 == "03-14" { print $2 ":" $3; n++ } END { if (n != 1) exit 1 }' checks/lane-budget.tsv) || {
    echo 'FAIL-REASON: runtime.budget-row'; return 1;
  }
  [ "$lane_row" = '150:240' ] || { echo 'FAIL-REASON: runtime.budget-changed'; return 1; }
  grep -Fq 'real 319.13' build/lane-budget/03-preapproval.log || {
    echo 'FAIL-REASON: runtime.historical-overrun-missing'; return 1;
  }
  mutant_count=$(awk -F '\t' 'NF >= 1 && $1 !~ /^#/ && $1 != "id" { n++ } END { print n+0 }' checks/mutants.tsv)
  [ "$mutant_count" = 15 ] || { echo 'FAIL-REASON: runtime.mutant-set-changed'; return 1; }
  perf_row=$(awk -F '\t' '$1 == "perf-throughput" { n++; print $2 ":" $3 ":" $5 ":" $7 } END { if (n != 1) exit 1 }' checks/inventory.tsv) || {
    echo 'FAIL-REASON: runtime.throughput-row'; return 1;
  }
  [ "$perf_row" = 'required:L0:60:throughput.math-control' ] || {
    echo 'FAIL-REASON: runtime.throughput-row-changed'; return 1;
  }
  echo 'runtime-plan-check: 319.13s remains over 240s; limits 150/240, 4 jobs, 14 mutants plus none retained'
}

print_plan() {
  local tree commit status worktree pkg_hash identity_hash runner_hash library_hash header_hash
  local source_commit source_tree content_hash recording_hash expectation_hash profile_hash
  local build_id compiler cmake_version target flags_hash
  local binding=complete
  status=$(tree_record) || { echo 'ENV: source tree hash unavailable'; return 2; }
  tree=${status%% *}; worktree=${status##*worktree=}
  commit=$(git rev-parse HEAD 2>/dev/null) || { echo 'ENV: git commit unavailable'; return 2; }
  [ "$worktree" = clean ] || binding=incomplete
  if [ -f "$MANIFEST" ] && [ -f "$IDENTITY" ] && [ -x "$PREFIX/bin/xkq-run" ] &&
     [ -f "$LIBRARY" ] && [ -f "$HEADER" ] && [ -f "$CONTENT" ] &&
     [ -f "$RECORDING" ] && [ -f "$EXPECTATION" ] && [ -f "$PROFILE" ]; then
    pkg_hash=$(hash_file "$MANIFEST") || return 2
    identity_hash=$(hash_file "$IDENTITY") || return 2
    runner_hash=$(hash_file "$PREFIX/bin/xkq-run") || return 2
    library_hash=$(hash_file "$LIBRARY") || return 2
    header_hash=$(hash_file "$HEADER") || return 2
    source_commit=$(value_of "$IDENTITY" source_commit)
    source_tree=$(value_of "$IDENTITY" source_tree_sha256)
    content_hash=$(hash_file "$CONTENT") || return 2
    recording_hash=$(hash_file "$RECORDING") || return 2
    expectation_hash=$(hash_file "$EXPECTATION") || return 2
    profile_hash=$(hash_file "$PROFILE") || return 2
    build_id=$(value_of "$IDENTITY" build_id)
    compiler=$(value_of "$IDENTITY" compiler)
    cmake_version=$(value_of "$IDENTITY" cmake_version)
    target=$(value_of "$IDENTITY" target)
    flags_hash=$(value_of "$IDENTITY" flags_sha256)
    [ "$source_commit" = "$commit" ] && [ "$source_tree" = "$tree" ] || binding=incomplete
  else
    pkg_hash=missing identity_hash=missing runner_hash=missing library_hash=missing header_hash=missing
    source_commit=missing source_tree=missing build_id=missing compiler=missing cmake_version=missing target=missing flags_hash=missing
    content_hash=missing recording_hash=missing expectation_hash=missing profile_hash=missing
    binding=incomplete
  fi
  echo 'format=xkq-phase4-runtime-proposal-v1'
  echo "proposal_status=$binding"
  echo "source_commit=$commit"
  echo "source_tree_sha256=$tree"
  echo "worktree=$worktree"
  echo "package_manifest_sha256=$pkg_hash"
  echo "source_identity_sha256=$identity_hash"
  echo "installed_runner_sha256=$runner_hash"
  echo "installed_library_sha256=$library_hash"
  echo "installed_header_sha256=$header_hash"
  echo "package_source_commit=$source_commit"
  echo "package_source_tree_sha256=$source_tree"
  echo "profile=s0-ntsc-lorom"
  echo "profile_sha256=$profile_hash"
  echo "content_sha256=$content_hash"
  echo "recording_sha256=$recording_hash"
  echo "expectation_sha256=$expectation_hash"
  echo "build_id=$build_id"
  echo "compiler=$compiler"
  echo "cmake_version=$cmake_version"
  echo "target=$target"
  echo "flags_sha256=$flags_hash"
  echo 'requested_master_clocks=100000'
  echo 'seed=0123456789abcdef'
  echo 'input_event=at:47352,port:0,state:0a52'
  echo 'output_mode=raw-video-raw-audio-in-memory-digests-no-files'
  echo 'timing_scope=create-load-advance-observe-assert-destroy'
  echo 'local_required_command=/bin/bash scripts/check.sh --lane required --require-clean'
  echo 'local_required_runs=1'
  echo 'throughput_command=installed xkq-run --measure-throughput'
  echo 'throughput_samples=3'
  echo 'throughput_warmups=0'
  echo 'throughput_timeout_each_seconds=60'
  echo 'throughput_timeout_total_seconds=180'
  echo 'hosted_runs=0 (separate exact approval required; G5 Actions disabled)'
  echo 'idle_target_seconds=150'
  echo 'loaded_target_seconds=240'
  echo 'maximum_build_jobs=4'
  echo 'run_failure_policy=consume-before-run; stop-on-first-failure; no-retry'
  echo "host_os=$(host_os)"
  echo "host_arch=$(host_arch)"
  echo "host_model=$(host_model)"
  echo "host_cpu_count=$(host_cpus)"
  echo "host_uptime_snapshot=$(uptime 2>/dev/null || echo unavailable)"
  echo "evidence_path=$EVIDENCE"
  if [ "$binding" != complete ]; then
    echo 'binding_note=commit/tree and installed package/workload hashes must agree before owner window approval'
  fi
}

approval_check() {
  local temp now available saved_approval saved_evidence saved_consumed reason rc sample_rc
  argument_control || return $?
  temp=$(mktemp -d "${TMPDIR:-/tmp}/xkq-phase4-gate.XXXXXX") || return 2
  now="$temp/consumption.tsv"
  saved_approval=$APPROVAL
  saved_evidence=$EVIDENCE
  saved_consumed=$CONSUMED
  APPROVAL="$temp/missing.tsv"
  reason=$(approval_allows required 2>&1)
  rc=$?
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.approval-missing' ] || {
    APPROVAL=$saved_approval; rm -rf "$temp";
    echo 'FAIL-REASON: runtime.control-missing-approval'; return 1;
  }
  printf 'format=xkq-runtime-approval-v1\nowner_reply=synthetic-only\napproval_recorded_utc=2000-01-01T00:00:00Z\n' \
    > "$temp/wrong.tsv" || { APPROVAL=$saved_approval; rm -rf "$temp"; return 2; }
  APPROVAL="$temp/wrong.tsv"
  reason=$(approval_allows required 2>&1)
  rc=$?
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.candidate-binding' ] || {
    APPROVAL=$saved_approval; rm -rf "$temp";
    echo 'FAIL-REASON: runtime.control-stale-binding'; return 1;
  }
  APPROVAL=$saved_approval
  printf 'window\tdetail\tresult\tapproval_sha256\n' > "$now"
  CONSUMED=$now
  if window_consumed throughput; then
    rm -rf "$temp"; echo 'FAIL-REASON: runtime.control-empty'; return 1
  fi
  printf 'throughput\t1/3\tstarted\tsynthetic\n' >> "$now"
  if window_consumed throughput; then
    available=0
  else
    available=1
  fi
  rm -rf "$temp"
  CONSUMED=$saved_consumed
  [ "$available" = 0 ] || { echo 'FAIL-REASON: runtime.consumed-window-reusable'; return 1; }
  temp=$(mktemp -d "${TMPDIR:-/tmp}/xkq-phase4-identity.XXXXXX") || return 2
  EVIDENCE=$temp
  APPROVAL="$temp/sample-approval.tsv"
  cat > "$APPROVAL" <<'APPROVAL_EOF'
format=xkq-runtime-approval-v1
candidate_commit=0000000000000000000000000000000000000000
candidate_tree_sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
package_manifest_sha256=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb
source_identity_sha256=cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc
content_sha256=dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd
recording_sha256=eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee
expectation_sha256=ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff
runner_sha256=1111111111111111111111111111111111111111111111111111111111111111
library_sha256=2222222222222222222222222222222222222222222222222222222222222222
header_sha256=3333333333333333333333333333333333333333333333333333333333333333
profile_sha256=4444444444444444444444444444444444444444444444444444444444444444
build_id=0000000000000000
compiler=AppleClang-21.0.0
cmake_version=4.4.3
target=arm64-apple-darwin
flags_sha256=5555555555555555555555555555555555555555555555555555555555555555
APPROVAL_EOF
  cat > "$temp/throughput-1.log" <<'SAMPLE_EOF'
throughput.schema=xkq-throughput-v1
throughput.profile=s0-ntsc-lorom
throughput.requested_end=100000
throughput.actual_end=100004
throughput.overshoot_clocks=4
throughput.frames=1
throughput.audio_samples=149
throughput.audio_chunks=25
throughput.emulated_master_clocks=100004
throughput.content_sha256=dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd
throughput.recording_sha256=eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee
throughput.expectation_sha256=ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff
throughput.package_manifest_sha256=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb
throughput.source_identity_sha256=cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc
throughput.source_commit=0000000000000000000000000000000000000000
throughput.source_tree_sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
throughput.runner_sha256=1111111111111111111111111111111111111111111111111111111111111111
throughput.library_sha256=2222222222222222222222222222222222222222222222222222222222222222
throughput.header_sha256=3333333333333333333333333333333333333333333333333333333333333333
throughput.profile_sha256=4444444444444444444444444444444444444444444444444444444444444444
throughput.build_id=0000000000000000
throughput.compiler=AppleClang-21.0.0
throughput.cmake_version=4.4.3
throughput.target=arm64-apple-darwin
throughput.flags_sha256=5555555555555555555555555555555555555555555555555555555555555555
throughput.output_mode=raw-video-raw-audio-in-memory-digests-no-files
throughput.clock=host-CLOCK_MONOTONIC
throughput.elapsed_ns=200000000
throughput.elapsed_seconds=0.200000000
throughput.master_clocks_per_second=500020
digest.progress=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa (repeatability observation)
digest.video=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb (repeatability observation)
digest.audio=cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc (repeatability observation)
SAMPLE_EOF
  sample_record_ok "$temp/throughput-1.log" || {
    APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp";
    echo 'FAIL-REASON: runtime.control-valid-sample'; return 1;
  }
  sed 's/^throughput.content_sha256=dddd/throughput.content_sha256=9999/' \
    "$temp/throughput-1.log" > "$temp/throughput-2.log" || {
      APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp"; return 2;
    }
  sample_record_ok "$temp/throughput-2.log"
  sample_rc=$?
  [ "$sample_rc" != 0 ] || {
    APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp";
    echo 'FAIL-REASON: runtime.output-identity-mismatch'; return 1;
  }
  sed 's/^digest.video=bbbb/digest.video=9999/' \
    "$temp/throughput-1.log" > "$temp/throughput-3.log" || {
      APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp"; return 2;
    }
  sample_record_ok "$temp/throughput-3.log"
  sample_rc=$?
  APPROVAL=$saved_approval
  EVIDENCE=$saved_evidence
  rm -rf "$temp"
  [ "$sample_rc" != 0 ] || { echo 'FAIL-REASON: runtime.output-digest-mismatch'; return 1; }
  if [ -e "$APPROVAL" ]; then
    echo 'runtime-approval-check: local record present; exact candidate/resource validation remains fail-closed'
  else
    echo 'runtime-approval-check: missing/stale authority, reused window and mismatched sample identity are refused'
  fi
}

argument_control() {
  local temp input_dir runner manifest content recording expectation capture expected
  temp=$(mktemp -d "${TMPDIR:-/tmp}/xkq-phase4-argv.XXXXXX") || return 2
  input_dir="$temp/input space ' ; touch injected; #"
  mkdir -p "$input_dir" || { rm -rf "$temp"; return 2; }
  runner="$input_dir/runner ' ; touch injected; #.sh"
  manifest="$input_dir/package manifest.sha256"
  content="$input_dir/fixture content.sfc"
  recording="$input_dir/input recording.xkqr"
  expectation="$input_dir/semantic expectation.txt"
  capture="$temp/argv.txt"
  expected="$temp/expected.txt"
  cat > "$runner" <<'RUNNER_EOF'
#!/bin/bash
printf '%s\n' "$@" > "$CAPTURE"
RUNNER_EOF
  chmod +x "$runner" || { rm -rf "$temp"; return 2; }
  command_from_argv "$runner" --measure-throughput --package-manifest "$manifest" \
    --content "$content" --recording "$recording" --expect "$expectation" \
    --profile s0-ntsc-lorom
  printf '%s\n' --measure-throughput --package-manifest "$manifest" \
    --content "$content" --recording "$recording" --expect "$expectation" \
    --profile s0-ntsc-lorom > "$expected"
  (cd "$temp" && CAPTURE="$capture" /bin/bash -c "$RUNNER_COMMAND") || {
    rm -rf "$temp"; echo 'FAIL-REASON: runtime.argument-control-runner'; return 1;
  }
  if [ -e "$temp/injected" ] || ! cmp -s "$expected" "$capture"; then
    rm -rf "$temp"; echo 'FAIL-REASON: runtime.argument-control-argv'; return 1
  fi
  rm -rf "$temp"
  echo 'runtime-argument-control: spaces, apostrophes and shell metacharacters remain argv data'
}

run_required() {
  local run_id out uptime_file log rc budget_rc
  approval_allows required || return 2
  mkdir -p "$EVIDENCE" || return 2
  consume_window required 1/1 || return 2
  out="$EVIDENCE/required.log"
  uptime_file="$EVIDENCE/uptime.before"
  uptime > "$uptime_file" 2>&1 || { finish_window required 1/1 setup-failed; return 2; }
  CMAKE_BUILD_PARALLEL_LEVEL=4 /usr/bin/time -p /bin/bash scripts/check.sh --lane required --require-clean > "$out" 2>&1
  rc=$?
  cat "$out"
  /bin/bash scripts/lane-budget.sh --plan 03-14 --from-log "$out" --uptime-from "$uptime_file"
  budget_rc=$?
  finish_window required 1/1 "exit=$rc,budget_exit=$budget_rc"
  [ "$rc" = 0 ] && [ "$budget_rc" = 0 ]
}

run_throughput() {
  local sample runner runner_cmd log sample_rc timeout_rc start total allowance remaining
  approval_allows throughput || return 2
  for path in "$CONTENT" "$RECORDING" "$EXPECTATION" "$PROFILE" "$MANIFEST" "$PREFIX/bin/xkq-run"; do
    [ -f "$path" ] || { echo "ENV: throughput input missing: $path" >&2; return 2; }
  done
  mkdir -p "$EVIDENCE" || return 2
  consume_window throughput 3-samples || return 2
  sample=1
  total=0
  runner="$PREFIX/bin/xkq-run"
  while [ "$sample" -le 3 ]; do
    command_from_argv "$runner" --measure-throughput --package-manifest "$MANIFEST" \
      --content "$CONTENT" --recording "$RECORDING" --expect "$EXPECTATION" \
      --profile s0-ntsc-lorom
    runner_cmd=$RUNNER_COMMAND
    log="$EVIDENCE/throughput-$sample.log"
    {
      echo "sample=$sample"
      echo "host_os=$(host_os)"
      echo "host_arch=$(host_arch)"
      echo "host_model=$(host_model)"
      echo "host_cpu_count=$(host_cpus)"
      uptime 2>&1
    } > "$EVIDENCE/host-throughput-$sample.txt" || return 2
    printf 'throughput\t%s/3\tstarted\t%s\n' "$sample" "$(hash_file "$APPROVAL")" >> "$CONSUMED" || return 2
    start=$SECONDS
    . "$ROOT/scripts/lib/run-row.sh"
    MARK="$EVIDENCE/timeout-mark"
    remaining=$((180 - total))
    allowance=60
    [ "$remaining" -ge "$allowance" ] || allowance=$remaining
    [ "$allowance" -gt 0 ] || { finish_window throughput "$sample/3" total-timeout; return 1; }
    run_row "$allowance" "$log" "$runner_cmd"
    sample_rc=$RC
    timeout_rc=$TIMEDOUT
    total=$((total + SECONDS - start))
    cat "$log"
    if [ "$sample_rc" != 0 ] || [ "$timeout_rc" != 0 ]; then
      printf 'throughput\t%s/3\tfailed-exit=%s-timeout=%s\t%s\n' \
        "$sample" "$sample_rc" "$timeout_rc" "$(hash_file "$APPROVAL")" >> "$CONSUMED"
      finish_window throughput "$sample/3" "failed-exit=$sample_rc-timeout=$timeout_rc"
      echo 'STOP: throughput window consumed; no retries or remaining samples after a failed sample'
      return 1
    fi
    sample_record_ok "$log" || {
      printf 'throughput\t%s/3\tfailed-record\t%s\n' "$sample" "$(hash_file "$APPROVAL")" >> "$CONSUMED"
      finish_window throughput "$sample/3" failed-record
      echo 'FAIL-REASON: runtime.throughput-record'
      return 1
    }
    printf 'throughput\t%s/3\tpass\t%s\n' "$sample" "$(hash_file "$APPROVAL")" >> "$CONSUMED"
    sample=$((sample + 1))
    [ "$total" -le 180 ] || {
      finish_window throughput "$sample/3" total-timeout
      echo 'FAIL-REASON: runtime.throughput-total-timeout'
      return 1
    }
  done
  finish_window throughput 3/3 complete
  printf 'throughput-summary samples=3 elapsed_wrapper_seconds=%s\n' "$total"
}

case "${1:-}" in
  --plan)
    [ "$#" = 1 ] || usage
    plan_check || exit $?
    print_plan
    ;;
  --plan-check)
    [ "$#" = 1 ] || usage
    plan_check
    ;;
  --approval-check)
    [ "$#" = 1 ] || usage
    approval_check
    ;;
  --run-required)
    [ "$#" = 1 ] || usage
    run_required
    ;;
  --run-throughput)
    [ "$#" = 1 ] || usage
    run_throughput
    ;;
  *) usage ;;
esac
