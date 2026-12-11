#!/bin/bash
# checks/wasm-replay.sh - one bounded installed native/WASI S0 replay proof.
set -u
set -o pipefail
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

MODE=${1---selftest}
WORKLOAD=s0
WORKLOAD_FLAG=()
WASM_REPLAY_OUT_DEFAULT=build/evidence/phase04-wasi-replay
ROW_LIMIT=120
if [ "$MODE" = --scenario-selftest ]; then
  # Frog Hop short-replay variant (phase 8 window): same harness, scenario workload.
  WORKLOAD=scenario
  WASM_REPLAY_OUT_DEFAULT=build/evidence/phase08-wasi-scenario-replay
  ROW_LIMIT=150
fi
SNAP_MODE=0
EXPECT_TREE=""
if [ "$MODE" = --snapshot-selftest ]; then
  # Phase 11 snapshot variant (plan 11-08): own row limit, own output directory, own evidence keys. The S0 PASS guest
  # with a printf-built recording keeps the WORKLOAD=s0 branches of validate_run (the runner refuses snapshot and
  # resume options together with --workload-content-sha256, so the Frog Hop scenario cannot be used here).
  SNAP_MODE=1
  ROW_LIMIT=150
  WASM_REPLAY_OUT_DEFAULT=build/evidence/phase11-wasi-snapshot-replay
  if [ "${2:-}" = --native-rehearsal ]; then WASM_REPLAY_OUT_DEFAULT=build/evidence/phase11-wasi-snapshot-rehearsal; fi
fi
WASM_REPLAY_OUT=${WASM_REPLAY_OUT:-$WASM_REPLAY_OUT_DEFAULT}
FUEL_LIMIT=1000000000
GUEST_TIMEOUT=30s
MEMORY_LIMIT=67108864
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL

fail() {
  reason=$1
  status=${2-1}
  echo "FAIL-REASON: wasm.$reason" >&2
  exit "$status"
}
usage() {
  echo 'usage: checks/wasm-replay.sh [--plan-check|--selftest|--scenario-selftest|--control|--snapshot-selftest [--native-rehearsal|--plan-check|--expect-tree HASH]]' >&2
  exit 2
}
sha256_of() {
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | awk '{print $1}'
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | awk '{print $1}'
  else
    return 2
  fi
}
manifest_value() {
  awk -F= -v key="$2" '
    $1 == key { count++; value = substr($0, index($0, "=") + 1) }
    END { if (count != 1) exit 1; print value }
  ' "$1"
}
identity_value() {
  manifest_value "$1" "$2"
}
recording_value() {
  awk -F= -v key="$2" '
    $1 == key { count++; value = substr($0, index($0, "=") + 1) }
    END { if (count != 1) exit 1; print value }
  ' "$1"
}
render_command() {
  local label=$1
  shift
  {
    printf '%s' "$label"
    for arg in "$@"; do printf ' %q' "$arg"; done
    printf '\n'
  } >> "$COMMANDS_LOG"
}
remaining_seconds() {
  local remaining=$((ROW_LIMIT - SECONDS))
  [ "$remaining" -gt 0 ] || fail row-timeout
  printf '%s\n' "$remaining"
}
run_bounded() {
  local limit=$1 log=$2
  shift 2
  python3 - "$limit" "$log" "$@" <<'PY'
import os
import signal
import subprocess
import sys

limit = float(sys.argv[1])
log_path = sys.argv[2]
command = sys.argv[3:]
try:
    with open(log_path, "wb") as log:
        try:
            process = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT,
                                       start_new_session=True)
        except OSError as error:
            log.write(("runner could not start command: %s\n" % error).encode())
            sys.exit(127)
        try:
            result = process.wait(timeout=limit)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(process.pid, signal.SIGTERM)
            except ProcessLookupError:
                pass
            try:
                process.wait(timeout=1.0)
            except subprocess.TimeoutExpired:
                try:
                    os.killpg(process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                process.wait()
            log.write(b"FAIL-REASON: wasm.command-timeout\n")
            sys.exit(124)
        sys.exit(result if result >= 0 else 128 - result)
except OSError as error:
    sys.stderr.write("runner log error: %s\n" % error)
    sys.exit(125)
PY
}
run_pair_bounded() {
  local limit=$1 log_a=$2 log_b=$3
  shift 3
  python3 - "$limit" "$log_a" "$log_b" "$@" <<'PY'
import os
import signal
import subprocess
import sys
import time

args = sys.argv[4:]
try:
    split = args.index("--superfriendo-second-command")
except ValueError:
    sys.stderr.write("missing second command separator\n")
    sys.exit(2)
commands = (args[:split], args[split + 1:])
if not commands[0] or not commands[1]:
    sys.stderr.write("empty isolated command\n")
    sys.exit(2)
logs = []
processes = []
timed_out = False
try:
    for path, command in zip(sys.argv[2:4], commands):
        log = open(path, "wb")
        logs.append(log)
        processes.append(subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT,
                                          start_new_session=True))
    deadline = time.monotonic() + float(sys.argv[1])
    while any(process.poll() is None for process in processes):
        if time.monotonic() >= deadline:
            timed_out = True
            for process in processes:
                if process.poll() is None:
                    try:
                        os.killpg(process.pid, signal.SIGTERM)
                    except ProcessLookupError:
                        pass
            for process in processes:
                try:
                    process.wait(timeout=1.0)
                except subprocess.TimeoutExpired:
                    try:
                        os.killpg(process.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                    process.wait()
            break
        time.sleep(0.01)
except OSError as error:
    sys.stderr.write("isolated command could not start: %s\n" % error)
    for process in processes:
        if process.poll() is None:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            process.wait()
    sys.exit(125)
finally:
    for log in logs:
        log.close()
codes = [process.returncode if process.returncode is not None else 125 for process in processes]
codes = [code if code >= 0 else 128 - code for code in codes]
print("%s %s" % (codes[0], codes[1]) if len(codes) == 2 else "125 125")
if timed_out:
    sys.exit(124)
sys.exit(0 if codes == [0, 0] else 1)
PY
}
run_step() {
  local label=$1 log=$2 status limit
  shift 2
  limit=$(remaining_seconds) || return 1
  render_command "$label" "$@"
  run_bounded "$limit" "$log" "$@"
  status=$?
  printf 'STATUS %s %s\n' "$label" "$status" >> "$COMMANDS_LOG"
  if [ "$status" -ne 0 ]; then
    tail -n 30 "$log" >&2
    if [ "$status" -eq 124 ]; then fail command-timeout "$status"; fi
    fail "$label" "$status"
  fi
  return 0
}
valid_hex() {
  case "$1" in
    ''|*[!0-9a-f]*) return 1 ;;
  esac
  [ "${#1}" -eq 64 ]
}
module_preflight() {
  local module=$1 magic
  [ -f "$module" ] && [ ! -L "$module" ] || fail module-missing
  magic=$(od -An -N4 -tx1 "$module" | tr -d '[:space:]') || fail module-invalid
  [ "$magic" = 0061736d ] || fail module-invalid
}
runtime_preflight() {
  local runtime=$1 version
  [ -x "$runtime" ] && [ -f "$runtime" ] || fail runtime-missing
  version=$("$runtime" --version 2>&1) || fail runtime-version
  printf '%s\n' "$version" | grep -Fqx 'wasmtime 50.0.1 (c307ec81d 2026-10-29)' || fail runtime-version
}
assert_rejected() {
  local expected=$1 output status
  shift
  output=$("$@" 2>&1)
  status=$?
  [ "$status" -eq 1 ] || fail "control-$expected-exit"
  printf '%s\n' "$output" | grep -Fq "FAIL-REASON: $expected" || fail "control-$expected-reason"
  echo "CONTROL $expected rejected"
}
assert_resume_refused() {
  local output reason
  output=$("$@" 2>&1)
  reason=$?
  [ "$reason" -eq 2 ] || fail resume-refusal-exit
  printf '%s\n' "$output" | grep -Fq 'usage: checks/wasm-replay.sh' || fail resume-refusal-reason
  echo 'CONTROL wasm.resume-refused incomplete run directories are never resumed'
}
set_manifest_value() {
  local file=$1 key=$2 value=$3
  awk -F= -v key="$key" -v value="$value" '
    NR == 1 { print; next }
    $1 == key { print key "=" value; changed++; next }
    { print }
    END { if (changed != 1) exit 1 }
  ' "$file" > "$file.tmp" || return 1
  mv "$file.tmp" "$file"
}
compare_identity() {
  local native_dir=$1 wasi_dir=$2 field native_value wasi_value
  for field in profile profile_record_sha256 g4_record_sha256; do
    native_value=$(manifest_value "$native_dir/run.manifest" "$field") || fail profile-mismatch
    wasi_value=$(manifest_value "$wasi_dir/run.manifest" "$field") || fail profile-mismatch
    [ "$native_value" = "$wasi_value" ] || fail profile-mismatch
  done
  for field in seed time_unit requested_end content_sha256 recording_sha256 expectation_sha256; do
    native_value=$(manifest_value "$native_dir/run.manifest" "$field") || fail workload-mismatch
    wasi_value=$(manifest_value "$wasi_dir/run.manifest" "$field") || fail workload-mismatch
    [ "$native_value" = "$wasi_value" ] || fail workload-mismatch
  done
  for field in source_commit source_tree_sha256 source_worktree build_id package_build_id fixture_id \
      fixture_ledger_sha256 fixture_content_sha256 hardware_accuracy region cartridge_mapping audio ipl; do
    native_value=$(manifest_value "$native_dir/run.manifest" "$field") || fail source-mismatch
    wasi_value=$(manifest_value "$wasi_dir/run.manifest" "$field") || fail source-mismatch
    [ "$native_value" = "$wasi_value" ] || fail source-mismatch
  done
}
compare_observations() {
  local native_dir=$1 wasi_dir=$2 field file native_digest wasi_digest
  for field in progress video audio; do
    native_digest=$(manifest_value "$native_dir/run.manifest" "replay_digest.$field") || fail digest-mismatch
    wasi_digest=$(manifest_value "$wasi_dir/run.manifest" "replay_digest.$field") || fail digest-mismatch
    valid_hex "$native_digest" && valid_hex "$wasi_digest" || fail digest-mismatch
    [ "$native_digest" = "$wasi_digest" ] || fail digest-mismatch
  done
  for file in progress.tsv video.raw audio.s16le streams.tsv; do
    cmp -s "$native_dir/$file" "$wasi_dir/$file" || fail digest-mismatch
  done
}
strict_run_manifest() {
  local file=$1 keys
  keys='semantic_verdict build_id profile package_manifest_sha256 source_identity_sha256 runner_sha256 library_sha256 header_sha256 source_commit source_tree_sha256 source_worktree package_build_id package_compiler package_target package_cmake_version package_flags_sha256 fixture_id fixture_ledger_sha256 fixture_content_sha256 profile_record_sha256 g4_record_sha256 profile_scoped_claims hardware_accuracy region cartridge_mapping audio ipl time_unit requested_end seed content_sha256 recording_sha256 expectation_sha256 progress.tsv.bytes progress.tsv.sha256 video.raw.bytes video.raw.sha256 audio.s16le.bytes audio.s16le.sha256 streams.tsv.bytes streams.tsv.sha256 replay_digest.progress replay_digest.video replay_digest.audio'
  awk -F= -v keys="$keys" '
    BEGIN {
      expected_count = split(keys, expected_names, " ")
      for (i = 1; i <= expected_count; i++) expected[expected_names[i]] = 1
    }
    NR == 1 { if ($0 != "superfriendo-run-manifest-v1") bad = 1; next }
    {
      if (NF < 2 || $0 !~ /^[^=]+=.+$/) { bad = 1; next }
      key = $1
      if (!(key in expected) || (key in seen)) bad = 1
      seen[key] = 1
    }
    END {
      for (key in expected) if (!(key in seen)) bad = 1
      if (NR != expected_count + 1) bad = 1
      exit bad
    }
  ' "$file"
}
validate_run() {
  local out=$1 prefix=$2 kind=$3 name actual_bytes wanted_bytes actual_hash wanted_hash field
  [ -d "$out" ] && [ ! -L "$out" ] || fail output-directory
  [ -f "$out/run.manifest" ] && [ ! -L "$out/run.manifest" ] || fail completion-missing
  for name in progress.tsv video.raw audio.s16le streams.tsv; do
    [ -f "$out/$name" ] && [ ! -L "$out/$name" ] || fail stream-missing
  done
  local names expected_names
  names=$(cd "$out" && ls -A | LC_ALL=C sort) || fail output-inventory
  expected_names=$(printf '%s\n' audio.s16le progress.tsv run.manifest streams.tsv video.raw | LC_ALL=C sort)
  [ "$names" = "$expected_names" ] || fail output-inventory
  strict_run_manifest "$out/run.manifest" || fail manifest-format
  [ "$(manifest_value "$out/run.manifest" semantic_verdict)" = PASS ] || fail semantic-verdict
  [ "$(manifest_value "$out/run.manifest" profile)" = s0-ntsc-lorom ] || fail profile-mismatch
  [ "$(manifest_value "$out/run.manifest" profile_scoped_claims)" = none ] || fail claim-scope
  [ "$(manifest_value "$out/run.manifest" hardware_accuracy)" = model-not-qualified ] || fail claim-scope
  [ "$(manifest_value "$out/run.manifest" audio)" = dsp-model-native-32khz ] || fail claim-scope
  [ "$(manifest_value "$out/run.manifest" ipl)" = clean-room-original ] || fail claim-scope
  [ "$(manifest_value "$out/run.manifest" region)" = NTSC ] || fail profile-mismatch
  [ "$(manifest_value "$out/run.manifest" cartridge_mapping)" = LoROM ] || fail profile-mismatch
  [ "$(manifest_value "$out/run.manifest" source_tree_sha256)" = "$RUN_TREE" ] || fail source-mismatch
  [ "$(manifest_value "$out/run.manifest" source_commit)" = "$RUN_COMMIT" ] || fail source-mismatch
  [ "$(manifest_value "$out/run.manifest" seed)" = "$EXPECTED_SEED" ] || fail workload-mismatch
  [ "$(manifest_value "$out/run.manifest" time_unit)" = "$EXPECTED_TIME_UNIT" ] || fail workload-mismatch
  [ "$(manifest_value "$out/run.manifest" requested_end)" = "$EXPECTED_END" ] || fail workload-mismatch
  [ "$(manifest_value "$out/run.manifest" content_sha256)" = "$EXPECTED_CONTENT_HASH" ] || fail workload-mismatch
  [ "$(manifest_value "$out/run.manifest" recording_sha256)" = "$EXPECTED_RECORDING_HASH" ] || fail workload-mismatch
  [ "$(manifest_value "$out/run.manifest" expectation_sha256)" = "$EXPECTED_EXPECTATION_HASH" ] || fail workload-mismatch
  [ "$(manifest_value "$out/run.manifest" fixture_id)" = s0-diag-pass ] || fail source-mismatch
  if [ "$WORKLOAD" = s0 ]; then
    [ "$(manifest_value "$out/run.manifest" fixture_content_sha256)" = "$EXPECTED_CONTENT_HASH" ] || fail source-mismatch
  else
    # The scenario ROM is not the package fixture: the package fixture identity stays the S0 one (checked
    # against source-identity.tsv below) and the workload hash is the pinned ROM hash (content_sha256 above).
    [ "$(manifest_value "$out/run.manifest" fixture_content_sha256)" != "$EXPECTED_CONTENT_HASH" ] || fail source-mismatch
  fi

  [ -f "$prefix/share/superfriendo/package.sha256" ] && [ ! -L "$prefix/share/superfriendo/package.sha256" ] || fail package-missing
  [ -f "$prefix/share/superfriendo/source-identity.tsv" ] && [ ! -L "$prefix/share/superfriendo/source-identity.tsv" ] || fail package-missing
  actual_hash=$(sha256_of "$prefix/share/superfriendo/package.sha256") || fail hash-tool
  [ "$(manifest_value "$out/run.manifest" package_manifest_sha256)" = "$actual_hash" ] || fail package-identity
  actual_hash=$(sha256_of "$prefix/share/superfriendo/source-identity.tsv") || fail hash-tool
  [ "$(manifest_value "$out/run.manifest" source_identity_sha256)" = "$actual_hash" ] || fail package-identity
  for name in bin/superfriendo-run lib/libsuperfriendo.a include/superfriendo/superfriendo.h share/superfriendo/docs/decisions/G4-profile-revision-apu-labels.md \
      share/superfriendo/profiles/s0-ntsc-lorom.profile; do
    [ -f "$prefix/$name" ] && [ ! -L "$prefix/$name" ] || fail package-missing
  done
  actual_hash=$(sha256_of "$prefix/bin/superfriendo-run") || fail hash-tool
  [ "$(manifest_value "$out/run.manifest" runner_sha256)" = "$actual_hash" ] || fail package-identity
  actual_hash=$(sha256_of "$prefix/lib/libsuperfriendo.a") || fail hash-tool
  [ "$(manifest_value "$out/run.manifest" library_sha256)" = "$actual_hash" ] || fail package-identity
  actual_hash=$(sha256_of "$prefix/include/superfriendo/superfriendo.h") || fail hash-tool
  [ "$(manifest_value "$out/run.manifest" header_sha256)" = "$actual_hash" ] || fail package-identity
  actual_hash=$(sha256_of "$prefix/share/superfriendo/docs/decisions/G4-profile-revision-apu-labels.md") || fail hash-tool
  [ "$(manifest_value "$out/run.manifest" g4_record_sha256)" = "$actual_hash" ] || fail package-identity
  actual_hash=$(sha256_of "$prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile") || fail hash-tool
  [ "$(manifest_value "$out/run.manifest" profile_record_sha256)" = "$actual_hash" ] || fail profile-mismatch
  for field in source_commit source_tree_sha256 build_id compiler target cmake_version flags_sha256 \
      fixture_id fixture_ledger_sha256 fixture_content_sha256 profile_sha256; do
    case "$field" in
      compiler) name=package_compiler ;;
      target) name=package_target ;;
      cmake_version) name=package_cmake_version ;;
      flags_sha256) name=package_flags_sha256 ;;
      profile_sha256) name=profile_record_sha256 ;;
      *) name=$field ;;
    esac
    [ "$(manifest_value "$out/run.manifest" "$name")" = "$(identity_value "$prefix/share/superfriendo/source-identity.tsv" "$field")" ] || fail package-identity
  done
  [ "$(manifest_value "$out/run.manifest" build_id)" = "$(identity_value "$prefix/share/superfriendo/source-identity.tsv" build_id)" ] || fail package-identity
  if [ "$kind" = wasi ]; then
    [ "$(manifest_value "$out/run.manifest" package_target)" = WASI-wasm32 ] || fail target-identity
  else
    case "$(manifest_value "$out/run.manifest" package_target)" in WASI-*) fail target-identity ;; esac
  fi

  for name in progress.tsv video.raw audio.s16le streams.tsv; do
    actual_bytes=$(wc -c < "$out/$name" | tr -d '[:space:]') || fail stream-size
    wanted_bytes=$(manifest_value "$out/run.manifest" "$name.bytes") || fail stream-size
    [ "$actual_bytes" = "$wanted_bytes" ] || fail stream-size
    actual_hash=$(sha256_of "$out/$name") || fail hash-tool
    wanted_hash=$(manifest_value "$out/run.manifest" "$name.sha256") || fail stream-hash
    [ "$actual_hash" = "$wanted_hash" ] || fail stream-hash
  done
  for field in progress video audio; do
    actual_hash=$(manifest_value "$out/run.manifest" "replay_digest.$field") || fail digest-format
    valid_hex "$actual_hash" || fail digest-format
  done
}
validate_semantics() {
  local log=$1 expected_assertions actual_assertions
  if [ "$WORKLOAD" = s0 ]; then
    grep -Fqx 'ASSERT-OK guest-verdict' "$log" || fail semantic-guest
  else
    grep -Eq '^assert [^ ]+ guest\.wram\.[0-9a-f]+\.[0-9]+ ' "$EXPECTATION" || fail semantic-guest
  fi
  ! grep -q '^ASSERT-FAIL ' "$log" || fail semantic-assertion
  expected_assertions=$(awk '$1 == "assert" { printf "%s ", $2 }' "$EXPECTATION")
  actual_assertions=$(awk '$1 == "ASSERT-OK" { printf "%s ", $2 }' "$log")
  [ "$actual_assertions" = "$expected_assertions" ] || fail semantic-assertion
  grep -Fqx "seed=$EXPECTED_SEED" "$log" || fail workload-mismatch
  grep -Fqx 'profile=s0-ntsc-lorom' "$log" || fail profile-mismatch
  grep -Eq '^progress\.ticks=[1-9][0-9]*$' "$log" || fail progress-missing
  grep -Eq '^progress\.frames=[1-9][0-9]*$' "$log" || fail progress-missing
  for field in progress video audio; do
    grep -Eq "^digest\.$field=[0-9a-f]{64} \(repeatability observation\)$" "$log" || fail digest-missing
  done
}
recorded_negative() {
  local label=$1 command_line=$2 status=$3 output=$4
  printf '%s\n' "$command_line" >> "$COMMANDS_LOG"
  printf 'STATUS %s %s\n' "$label" "$status" >> "$COMMANDS_LOG"
  [ -f "$output" ] || fail "$label-log"
}

run_wasi_target() {
  local status remaining wasi_log
  local -a wasi_command wasi_args
  wasi_log="$WORK/wasi-run.log"
  wasi_args=(--content "/input/common/$CONTENT_NAME" --recording "/input/common/$RECORDING_NAME" \
    --expect "/input/common/$EXPECT_NAME" --profile-record /input/wasi/share/superfriendo/profiles/s0-ntsc-lorom.profile \
    --package-manifest /input/wasi/share/superfriendo/package.sha256 --output-dir /output/wasi ${WORKLOAD_FLAG[@]+"${WORKLOAD_FLAG[@]}"})
  wasi_command=("$WASMTIME" run -W "fuel=$FUEL_LIMIT" -W "timeout=$GUEST_TIMEOUT" \
    -W "max-memory-size=$MEMORY_LIMIT" -S cli=y -S inherit-env=n -S inherit-stdin=n \
    -S inherit-stdout=y -S inherit-stderr=y -S inherit-network=n -S tcp=n -S udp=n \
    -S allow-ip-name-lookup=n -S cwd=/input --dir "$input_root::/input" --dir "$output_root::/output" \
    --argv0 /input/wasi/bin/superfriendo-run "$WASI_MODULE" "${wasi_args[@]}")
  [ ! -e "$wasi_out" ] || fail output-not-fresh
  render_command wasi-run "${wasi_command[@]}"
  remaining=$(remaining_seconds) || fail row-timeout
  run_bounded "$remaining" "$wasi_log" "${wasi_command[@]}"
  status=$?
  printf 'STATUS wasi-run %s\n' "$status" >> "$COMMANDS_LOG"
  [ "$status" -eq 0 ] || { tail -n 50 "$wasi_log" >&2; fail wasi-run; }
  validate_semantics "$wasi_log"
  validate_run "$wasi_out" "$wasi_prefix" wasi
}

run_controls_and_evidence() {
  local before_collision control_root trap_module status remaining native_target wasi_target
  local isolated_a isolated_b pair_statuses pair_reason pair_status_a pair_status_b
  local native_compiler_id wasi_compiler native_compiler wasi_compiler_path
  local native_compiler_hash wasi_compiler_hash wasmtime_hash native_package_hash wasi_package_hash
  local native_run_hash wasi_run_hash field name
  local -a native_command isolated_command_a isolated_command_b

  compare_identity "$native_out" "$wasi_out"
  compare_observations "$native_out" "$wasi_out"
  echo "PASS native and WASI packages completed the same semantic $WORKLOAD replay"
  echo 'PASS progress, video, audio and descriptor evidence match byte for byte'
  echo 'CLAIM determinism-control-only; hardware_accuracy=model-not-qualified; browser=not-tested'

  before_collision=$(sha256_of "$native_out/run.manifest") || fail native-run-manifest
  native_command=("$native_prefix/bin/superfriendo-run" "${NATIVE_ARGS[@]}")
  collision_log="$WORK/output-collision.log"
  render_command native-output-collision "${native_command[@]}"
  remaining=$(remaining_seconds) || fail row-timeout
  run_bounded "$remaining" "$collision_log" "${native_command[@]}"
  status=$?
  printf 'STATUS native-output-collision %s\n' "$status" >> "$COMMANDS_LOG"
  [ "$status" -eq 2 ] && grep -Fq 'REFUSED: output.destination' "$collision_log" || fail output-collision
  [ "$(sha256_of "$native_out/run.manifest")" = "$before_collision" ] || fail output-collision-mutated
  echo 'CONTROL same-output-directory collision refused before replay'
  if [ "$WORKLOAD" = scenario ]; then
    local ctl_out="$output_root/scenario-ctl" ctl_log="$WORK/scenario-ctl.log"
    # Without the explicit workload hash the scenario ROM is not the package fixture: refused.
    run_bounded "$(remaining_seconds)" "$ctl_log" "$native_prefix/bin/superfriendo-run" --content "$common/$CONTENT_NAME" \
      --recording "$common/$RECORDING_NAME" --expect "$common/$EXPECT_NAME" \
      --profile-record "$native_prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile" \
      --package-manifest "$native_prefix/share/superfriendo/package.sha256" --output-dir "$ctl_out-nohash"
    status=$?
    [ "$status" -eq 2 ] && grep -Fq 'REFUSED: package.fixture-content' "$ctl_log" || fail scenario-control-nohash
    # A wrong workload hash is refused too.
    run_bounded "$(remaining_seconds)" "$ctl_log" "$native_prefix/bin/superfriendo-run" --content "$common/$CONTENT_NAME" \
      --recording "$common/$RECORDING_NAME" --expect "$common/$EXPECT_NAME" \
      --profile-record "$native_prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile" \
      --package-manifest "$native_prefix/share/superfriendo/package.sha256" --output-dir "$ctl_out-wronghash" \
      --workload-content-sha256 3333333333333333333333333333333333333333333333333333333333333333
    status=$?
    [ "$status" -eq 2 ] && grep -Fq 'REFUSED: package.fixture-content' "$ctl_log" || fail scenario-control-wronghash
    [ ! -e "$ctl_out-nohash" ] && [ ! -e "$ctl_out-wronghash" ] || fail scenario-control-output
    echo 'CONTROL scenario ROM without or with a wrong workload hash refused package.fixture-content'
  fi

  isolated_a="$output_root/isolated-a"
  isolated_b="$output_root/isolated-b"
  isolated_command_a=("$native_prefix/bin/superfriendo-run" --content "$common/$CONTENT_NAME" \
    --recording "$common/$RECORDING_NAME" --expect "$common/$EXPECT_NAME" \
    --profile-record "$native_prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile" \
    --package-manifest "$native_prefix/share/superfriendo/package.sha256" --output-dir "$isolated_a" ${WORKLOAD_FLAG[@]+"${WORKLOAD_FLAG[@]}"})
  isolated_command_b=("$native_prefix/bin/superfriendo-run" --content "$common/$CONTENT_NAME" \
    --recording "$common/$RECORDING_NAME" --expect "$common/$EXPECT_NAME" \
    --profile-record "$native_prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile" \
    --package-manifest "$native_prefix/share/superfriendo/package.sha256" --output-dir "$isolated_b" ${WORKLOAD_FLAG[@]+"${WORKLOAD_FLAG[@]}"})
  render_command isolated-native-a "${isolated_command_a[@]}"
  render_command isolated-native-b "${isolated_command_b[@]}"
  remaining=$(remaining_seconds) || fail row-timeout
  pair_statuses=$(run_pair_bounded "$remaining" "$WORK/isolated-a.log" "$WORK/isolated-b.log" \
    "${isolated_command_a[@]}" --superfriendo-second-command "${isolated_command_b[@]}")
  pair_reason=$?
  [ "$pair_reason" -eq 0 ] || fail isolated-run "$pair_reason"
  pair_status_a=${pair_statuses%% *}
  pair_status_b=${pair_statuses##* }
  printf 'STATUS isolated-native-a %s\nSTATUS isolated-native-b %s\n' \
    "$pair_status_a" "$pair_status_b" >> "$COMMANDS_LOG"
  [ "$pair_status_a" = 0 ] && [ "$pair_status_b" = 0 ] || fail isolated-run
  validate_semantics "$WORK/isolated-a.log"
  validate_semantics "$WORK/isolated-b.log"
  validate_run "$isolated_a" "$native_prefix" native
  validate_run "$isolated_b" "$native_prefix" native
  compare_identity "$isolated_a" "$isolated_b"
  compare_observations "$isolated_a" "$isolated_b"
  echo 'CONTROL concurrent native invocations produced separate, complete matching evidence'

  control_root="$WORK/controls"
  mkdir -p "$control_root" || fail control-work
  cp -R "$wasi_out" "$control_root/clean" || fail control-copy
  validate_run "$control_root/clean" "$wasi_prefix" wasi
  compare_identity "$native_out" "$control_root/clean"
  compare_observations "$native_out" "$control_root/clean"
  echo 'CONTROL unchanged clean pair accepted'

  cp -R "$control_root/clean" "$control_root/byte-changed" || fail control-copy
  printf '\001' | dd of="$control_root/byte-changed/video.raw" bs=1 seek=0 conv=notrunc 2>/dev/null || fail control-plant
  assert_rejected wasm.stream-hash validate_run "$control_root/byte-changed" "$wasi_prefix" wasi

  cp -R "$control_root/clean" "$control_root/digest-changed" || fail control-copy
  set_manifest_value "$control_root/digest-changed/run.manifest" replay_digest.video \
    0000000000000000000000000000000000000000000000000000000000000000 || fail control-plant
  assert_rejected wasm.digest-mismatch compare_observations "$native_out" "$control_root/digest-changed"

  cp -R "$control_root/clean" "$control_root/wrong-recording" || fail control-copy
  set_manifest_value "$control_root/wrong-recording/run.manifest" recording_sha256 \
    1111111111111111111111111111111111111111111111111111111111111111 || fail control-plant
  assert_rejected wasm.workload-mismatch validate_run "$control_root/wrong-recording" "$wasi_prefix" wasi

  cp -R "$control_root/clean" "$control_root/wrong-profile" || fail control-copy
  set_manifest_value "$control_root/wrong-profile/run.manifest" profile_record_sha256 \
    2222222222222222222222222222222222222222222222222222222222222222 || fail control-plant
  assert_rejected wasm.profile-mismatch validate_run "$control_root/wrong-profile" "$wasi_prefix" wasi

  cp -R "$control_root/clean" "$control_root/missing-stream" || fail control-copy
  rm "$control_root/missing-stream/audio.s16le" || fail control-plant
  assert_rejected wasm.stream-missing validate_run "$control_root/missing-stream" "$wasi_prefix" wasi

  cp -R "$control_root/clean" "$control_root/missing-completion" || fail control-copy
  rm "$control_root/missing-completion/run.manifest" || fail control-plant
  assert_rejected wasm.completion-missing validate_run "$control_root/missing-completion" "$wasi_prefix" wasi

  cp -R "$control_root/clean" "$control_root/interrupted-stage" || fail control-copy
  : > "$control_root/interrupted-stage/.video.raw.stage" || fail control-plant
  assert_rejected wasm.output-inventory validate_run "$control_root/interrupted-stage" "$wasi_prefix" wasi
  echo 'CONTROL interrupted staging file cannot qualify as complete output'

  assert_resume_refused /bin/bash "$ROOT/checks/wasm-replay.sh" --selftest --resume-native "$WORK"

  assert_rejected wasm.runtime-missing runtime_preflight "$WORK/no-such-wasmtime"
  assert_rejected wasm.module-missing module_preflight "$WORK/no-such-module.wasm"
  trap_module="$WORK/trap.wat"
  printf '(module (func (export "_start") unreachable))\n' > "$trap_module" || fail trap-control
  render_command wasm-trap "$WASMTIME" run -W fuel=10000 -W timeout=5s "$trap_module"
  remaining=$(remaining_seconds) || fail row-timeout
  run_bounded "$remaining" "$WORK/trap.log" "$WASMTIME" run -W fuel=10000 -W timeout=5s "$trap_module"
  status=$?
  printf 'STATUS wasm-trap %s\n' "$status" >> "$COMMANDS_LOG"
  [ "$status" -ne 0 ] && grep -Eiq 'unreachable|trap' "$WORK/trap.log" || fail trap-control
  echo 'CONTROL Wasmtime trap exited nonzero with a trap diagnostic'

  native_target=$(manifest_value "$native_out/run.manifest" package_target) || fail native-target-identity
  wasi_target=$(manifest_value "$wasi_out/run.manifest" package_target) || fail wasi-target-identity
  native_compiler_id=$(manifest_value "$native_out/run.manifest" package_compiler) || fail native-compiler-identity
  wasi_compiler=$(manifest_value "$wasi_out/run.manifest" package_compiler) || fail wasi-compiler-identity
  native_compiler=$(command -v clang) || fail native-compiler-missing
  wasi_compiler_path="$ROOT/.tools/wasi-sdk-27.0/bin/clang"
  native_compiler_hash=$(sha256_of "$native_compiler") || fail hash-tool
  wasi_compiler_hash=$(sha256_of "$wasi_compiler_path") || fail hash-tool
  wasmtime_hash=$(sha256_of "$WASMTIME") || fail hash-tool
  native_package_hash=$(sha256_of "$native_prefix/share/superfriendo/package.sha256") || fail hash-tool
  wasi_package_hash=$(sha256_of "$wasi_prefix/share/superfriendo/package.sha256") || fail hash-tool
  native_run_hash=$(sha256_of "$native_out/run.manifest") || fail hash-tool
  wasi_run_hash=$(sha256_of "$wasi_out/run.manifest") || fail hash-tool
  {
    printf 'format=superfriendo-cross-target-evidence-v1\n'
    printf 'source_commit=%s\nsource_tree_sha256=%s\n' "$RUN_COMMIT" "$RUN_TREE"
    printf 'harness_tree_sha256=%s\n' "$(/bin/bash scripts/tree-hash.sh | awk '{print $1}')"
    printf 'native_target=%s\nnative_compiler=%s\nnative_compiler_path=%s\nnative_compiler_sha256=%s\n' \
      "$native_target" "$native_compiler_id" "$native_compiler" "$native_compiler_hash"
    printf 'wasi_target=%s\nwasi_compiler=%s\nwasi_compiler_path=%s\nwasi_compiler_sha256=%s\n' \
      "$wasi_target" "$wasi_compiler" "$wasi_compiler_path" "$wasi_compiler_hash"
    printf 'wasmtime_version=%s\nwasmtime_path=%s\nwasmtime_sha256=%s\n' \
      "$WASMTIME_VERSION" "$WASMTIME" "$wasmtime_hash"
    printf 'fuel_limit=%s\nguest_timeout=%s\nwasm_memory_limit_bytes=%s\nrow_timeout_seconds=%s\n' \
      "$FUEL_LIMIT" "$GUEST_TIMEOUT" "$MEMORY_LIMIT" "$ROW_LIMIT"
    printf 'workload_content_sha256=%s\nrecording_sha256=%s\nexpectation_sha256=%s\n' \
      "$EXPECTED_CONTENT_HASH" "$EXPECTED_RECORDING_HASH" "$EXPECTED_EXPECTATION_HASH"
    printf 'profile=%s\nprofile_record_sha256=%s\nseed=%s\ntime_unit=%s\nrequested_end=%s\n' \
      "$EXPECTED_PROFILE" "$EXPECTED_PROFILE_HASH" "$EXPECTED_SEED" "$EXPECTED_TIME_UNIT" "$EXPECTED_END"
    printf 'native_package_manifest_sha256=%s\nwasi_package_manifest_sha256=%s\n' \
      "$native_package_hash" "$wasi_package_hash"
    printf 'native_run_manifest_sha256=%s\nwasi_run_manifest_sha256=%s\n' \
      "$native_run_hash" "$wasi_run_hash"
    printf 'native_output_dir=%s\nwasi_output_dir=%s\n' "$native_out" "$wasi_out"
    printf 'native_runner_sha256=%s\nwasi_module_sha256=%s\n' \
      "$(manifest_value "$native_out/run.manifest" runner_sha256)" \
      "$(manifest_value "$wasi_out/run.manifest" runner_sha256)"
    printf 'native_exit_status=0\nwasi_exit_status=0\n'
    for field in progress video audio; do
      printf 'replay_digest.%s=%s\n' "$field" \
        "$(manifest_value "$native_out/run.manifest" "replay_digest.$field")"
    done
    for name in progress.tsv video.raw audio.s16le streams.tsv; do
      printf 'native.%s.sha256=%s\nwasi.%s.sha256=%s\n' "$name" \
        "$(sha256_of "$native_out/$name")" "$name" "$(sha256_of "$wasi_out/$name")"
    done
    printf 'native_command='
    grep '^native-run ' "$COMMANDS_LOG" | tail -n 1
    printf 'wasi_command='
    grep '^wasi-run ' "$COMMANDS_LOG" | tail -n 1
  } > "$WORK/evidence/evidence.tsv" || fail evidence-write
  cp "$COMMANDS_LOG" "$WORK/evidence/commands.log" || fail evidence-write
  cp "$WORK/native-run.log" "$WORK/evidence/native-run.log" || fail evidence-write
  cp "$WORK/wasi-run.log" "$WORK/evidence/wasi-run.log" || fail evidence-write
  cp "$WORK/wasi-build/compile_commands.json" "$WORK/evidence/wasi-compile-commands.json" || fail evidence-write
  cp "$WORK/native-build/compile_commands.json" "$WORK/evidence/native-compile-commands.json" || fail evidence-write
  cp "$WORK/native-build.log" "$WORK/evidence/native-build.log" || fail evidence-write
  cp "$WORK/wasi-build.log" "$WORK/evidence/wasi-build.log" || fail evidence-write
  cp "$WORK/isolated-a.log" "$WORK/evidence/isolated-a.log" || fail evidence-write
  cp "$WORK/isolated-b.log" "$WORK/evidence/isolated-b.log" || fail evidence-write
  cp "$native_prefix/share/superfriendo/source-identity.tsv" "$WORK/evidence/native-source-identity.tsv" || fail evidence-write
  cp "$wasi_prefix/share/superfriendo/source-identity.tsv" "$WORK/evidence/wasi-source-identity.tsv" || fail evidence-write
  if [ -f "$WORK/wasi-run-preexecution-refusal.log" ]; then
    cp "$WORK/wasi-run-preexecution-refusal.log" "$WORK/evidence/wasi-run-preexecution-refusal.log" || fail evidence-write
  fi
  echo "PASS evidence=$WORK/evidence/evidence.tsv"
  echo "PASS commands=$WORK/evidence/commands.log"
  echo 'RUN-05=verified determinism_control_only'
  echo 'LIMIT no full lane, throughput, hosted CI, browser or hardware-accuracy claim'
}

plan_normalize() {  # fixed words for the two per-run values of the toolchain self-test output
  sed -e 's|^NOTICE_INVENTORY_PATH=.*|NOTICE_INVENTORY_PATH=<scratch directory>/clean.notices|' \
      -e 's|synthetic digest=[0-9a-f]\{64\}|synthetic digest=<sha256 of the fresh synthetic archive>|'
}

static_plan_check() {
  local bad=0 file plan_out
  echo 'WASI replay plan check (static links and synthetic guards only)'
  for file in c/core/l0_core.c c/core/sys.c c/facade/facade.c CMakeLists.txt \
      consumer/replay.c consumer/recording.c consumer/sha256.c consumer/expect.c \
      fixtures/LEDGER.tsv profiles/s0-ntsc-lorom.profile checks/wasm-core-object.sh; do
    [ -f "$file" ] || { echo "MISSING_SOURCE $file"; bad=1; }
  done
  grep -Fq 'add_executable(superfriendo-run consumer/replay.c consumer/recording.c consumer/sha256.c consumer/expect.c)' CMakeLists.txt || {
    echo 'FAIL-REASON: wasm.runner-source-link'; bad=1;
  }
  grep -Fq 'add_library(superfriendo_core OBJECT c/core/l0_core.c c/core/sys.c)' CMakeLists.txt || {
    echo 'FAIL-REASON: wasm.canonical-core-link'; bad=1;
  }
  grep -Fq 'set_target_properties(superfriendo-run PROPERTIES SUFFIX "")' CMakeLists.txt || {
    echo 'FAIL-REASON: wasm.package-runner-path'; bad=1;
  }
  awk -F '\t' '$1 == "s0-diag-pass" { found = 1 } END { exit !found }' fixtures/LEDGER.tsv || {
    echo 'FAIL-REASON: wasm.original-workload-link'; bad=1;
  }
  grep -Fq 'hardware_accuracy=model-not-qualified' docs/decisions/G4-profile-revision-apu-labels.md || {
    echo 'FAIL-REASON: wasm.profile-scope-link'; bad=1;
  }
  for file in scripts/build-scenario.sh fixtures/scenario/expected-short.expect fixtures/scenario/rom.sha256; do
    [ -f "$file" ] || { echo "MISSING_SOURCE $file"; bad=1; }
  done
  grep -Fq -- '--workload-content-sha256' consumer/replay.c || {
    echo 'FAIL-REASON: wasm.scenario-workload-flag'; bad=1;
  }
  grep -Eq '^assert [^ ]+ guest\.wram\.[0-9a-f]+\.[0-9]+ ' fixtures/scenario/expected-short.expect || {
    echo 'FAIL-REASON: wasm.scenario-semantic-assertion'; bad=1;
  }
  # The synthetic archive of the toolchain self-test is built fresh in a scratch directory on every run (its tar.gz digest and the notice
  # inventory path differ per run); the two values are replaced by fixed words so that the plain --plan-check output is byte-stable
  # (verifier I2, plan 11-09). The exit status of each call is kept.
  plan_out=$(/bin/bash scripts/wasm-toolchain.sh --plan-check) || bad=1
  printf '%s\n' "$plan_out" | plan_normalize
  plan_out=$(/bin/bash scripts/wasm-toolchain.sh --selftest-plan) || bad=1
  printf '%s\n' "$plan_out" | plan_normalize
  [ "$bad" -eq 0 ] || return 1
  echo 'RUN-05=runtime-evidence-not-created-by-plan-check'
  echo 'RESULT=plan-check-pass; canonical C runner/parser/core link verified; no CMake configure, compiler, runtime, or target execution'
}

run_selftest() {
  local native_prefix native_support_prefix native_build native_stage native_moved wasi_build wasi_prefix stage input_root common output_root \
      native_log native_command status
  local native_compiler native_compiler_id native_compiler_hash wasi_compiler wasi_compiler_path wasi_compiler_hash wasmtime_hash
  local native_target wasi_target native_package_hash wasi_package_hash native_run_hash wasi_run_hash
  local control_root

  mkdir -p "$WASM_REPLAY_OUT" || fail work-directory 2
  WASM_REPLAY_OUT=$(cd "$WASM_REPLAY_OUT" && pwd -P) || fail work-directory 2
  WORK=$(mktemp -d "$WASM_REPLAY_OUT/run.XXXXXX") || fail work-directory 2
  COMMANDS_LOG="$WORK/commands.log"
  : > "$COMMANDS_LOG" || fail work-directory 2
  mkdir -p "$WORK/evidence" || fail work-directory 2
  trap 'status=$?; if [ "$status" -ne 0 ]; then echo "wasm-replay evidence retained at $WORK" >&2; fi' EXIT

  /bin/bash scripts/wasm-toolchain.sh --validate-installed > "$WORK/sdk-validate.log" 2>&1 || {
    cat "$WORK/sdk-validate.log" >&2
    fail sdk-install
  }
  /bin/bash scripts/wasm-toolchain.sh --preflight > "$WORK/sdk-preflight.log" 2>&1 || {
    cat "$WORK/sdk-preflight.log" >&2
    fail sdk-preflight
  }
  if command -v wasmtime >/dev/null 2>&1; then WASMTIME=$(command -v wasmtime)
  else fail runtime-missing
  fi
  runtime_preflight "$WASMTIME"
  WASMTIME_VERSION=$("$WASMTIME" --version) || fail runtime-version

  TREE_LINE=$(/bin/bash scripts/tree-hash.sh) || fail source-identity
  RUN_TREE=${TREE_LINE%% *}
  RUN_COMMIT=$(git rev-parse HEAD) || fail source-identity
  valid_hex "$RUN_TREE" || fail source-identity
  [ "${#RUN_COMMIT}" -eq 40 ] || fail source-identity

  native_prereq="$WORK/native-prerequisite"
  mkdir -p "$native_prereq" || fail work-directory 2
  run_step native-gen-l0 "$WORK/gen-l0.log" env CHECK_OUT="$native_prereq" /bin/bash checks/gen-l0-repro.sh
  run_step native-s0-source "$WORK/s0-source.log" env CHECK_OUT="$native_prereq" /bin/bash checks/s0-source.sh
  run_step native-package "$WORK/native-package.log" env CHECK_OUT="$native_prereq" CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/build-relocate.sh
  if [ "$WORKLOAD" = s0 ]; then
    run_step native-s0-fixture "$WORK/s0-fixture.log" /bin/bash scripts/gen-s0.sh "$native_prereq/fixtures/s0"
    run_step native-frame-tap "$WORK/frame-tap.log" env CHECK_OUT="$native_prereq" /bin/bash checks/s0-replay.sh --frame-tap
    S0_DIR="$native_prereq/fixtures/s0"
    CONTENT="$S0_DIR/diag-s0-pass.sfc"
    RECORDING="$S0_DIR/frame-red.xkqr"
    EXPECTATION="$S0_DIR/frame-red.expect"
    CONTENT_NAME=diag-s0-pass.sfc; RECORDING_NAME=frame-red.xkqr; EXPECT_NAME=frame-red.expect
  else
    run_step scenario-build "$WORK/scenario-build.log" /bin/bash scripts/build-scenario.sh --out "$native_prereq/scenario"
    CONTENT="$native_prereq/scenario/frog-hop.sfc"
    RECORDING="$native_prereq/scenario/short.xkqr"
    EXPECTATION="$ROOT/fixtures/scenario/expected-short.expect"
    CONTENT_NAME=frog-hop.sfc; RECORDING_NAME=short.xkqr; EXPECT_NAME=expected-short.expect
    [ "$(sha256_of "$CONTENT")" = "$(cut -d' ' -f1 fixtures/scenario/rom.sha256)" ] || fail source-mismatch
  fi
  native_support_prefix="$native_prereq/prefix-moved"
  [ -x "$native_support_prefix/bin/superfriendo-run" ] && [ -s "$native_support_prefix/share/superfriendo/package.sha256" ] || fail native-package
  [ -s "$CONTENT" ] && [ -s "$RECORDING" ] && [ -s "$EXPECTATION" ] || fail workload-missing
  EXPECTED_CONTENT_HASH=$(sha256_of "$CONTENT") || fail hash-tool
  EXPECTED_RECORDING_HASH=$(sha256_of "$RECORDING") || fail hash-tool
  EXPECTED_EXPECTATION_HASH=$(sha256_of "$EXPECTATION") || fail hash-tool
  EXPECTED_PROFILE=s0-ntsc-lorom
  EXPECTED_PROFILE_HASH=$(sha256_of "$native_prereq/prefix-moved/share/superfriendo/profiles/s0-ntsc-lorom.profile") || fail hash-tool
  EXPECTED_SEED=$(recording_value "$RECORDING" seed) || fail recording-identity
  EXPECTED_TIME_UNIT=$(recording_value "$RECORDING" time_unit) || fail recording-identity
  EXPECTED_END=$(recording_value "$RECORDING" end) || fail recording-identity
  [ "$EXPECTED_SEED" = 0123456789abcdef ] || fail recording-seed
  [ "$EXPECTED_TIME_UNIT" = master-clock ] || fail recording-time-unit
  if [ "$WORKLOAD" = s0 ]; then
    [ "$EXPECTED_END" = 100000 ] || fail recording-end
  else
    # short recording: bounded under 1,000,000 master clocks (2 NMIs)
    [ "$EXPECTED_END" -gt 0 ] && [ "$EXPECTED_END" -lt 1000000 ] || fail recording-end
    WORKLOAD_FLAG=(--workload-content-sha256 "$EXPECTED_CONTENT_HASH")
  fi
  BUILD_ID=$(printf '%s' "$RUN_TREE" | cut -c1-16)

  native_build="$WORK/native-build"
  native_stage="$WORK/native-staged"
  native_moved="$WORK/native-moved"
  run_step native-configure "$WORK/native-configure.log" cmake -S "$ROOT" -B "$native_build" \
    -DCMAKE_BUILD_TYPE=Release -DSUPERFRIENDO_BUILD_ID="$BUILD_ID" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  run_step native-build "$WORK/native-build.log" env ZERO_AR_DATE=1 CMAKE_BUILD_PARALLEL_LEVEL=4 \
    cmake --build "$native_build" --target superfriendo-run --verbose
  run_step native-install "$WORK/native-install.log" cmake --install "$native_build" --prefix "$native_stage" --verbose
  [ ! -e "$native_moved" ] && [ -d "$native_stage" ] || fail native-package-stage
  mv "$native_stage" "$native_moved" || fail native-package-move
  native_prefix="$native_moved"

  input_root="$WORK/input"
  common="$input_root/common"
  output_root="$WORK/output"
  mkdir -p "$common" "$output_root" || fail work-directory 2
  cp -R "$native_prefix" "$input_root/native" || fail native-package-copy
  cp "$CONTENT" "$common/$CONTENT_NAME" || fail workload-copy
  cp "$RECORDING" "$common/$RECORDING_NAME" || fail workload-copy
  cp "$EXPECTATION" "$common/$EXPECT_NAME" || fail workload-copy
  native_prefix="$input_root/native"

  wasi_build="$WORK/wasi-build"
  stage="$WORK/wasi-staged"
  wasi_prefix="$input_root/wasi"
  wasi_compiler="$ROOT/.tools/wasi-sdk-27.0/bin/clang"
  [ -x "$wasi_compiler" ] || fail sdk-compiler
  run_step wasi-configure "$WORK/wasi-configure.log" cmake -S "$ROOT" -B "$wasi_build" \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/wasm32-wasip1.cmake" \
    -DSUPERFRIENDO_WASI_SDK="$ROOT/.tools/wasi-sdk-27.0" \
    -DCMAKE_BUILD_TYPE=Release -DSUPERFRIENDO_BUILD_ID="$BUILD_ID" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  run_step wasi-build "$WORK/wasi-build.log" env ZERO_AR_DATE=1 CMAKE_BUILD_PARALLEL_LEVEL=4 \
    cmake --build "$wasi_build" --target superfriendo-run --verbose
  run_step wasi-install "$WORK/wasi-install.log" cmake --install "$wasi_build" --prefix "$stage" --verbose
  [ ! -e "$wasi_prefix" ] && [ -d "$stage" ] || fail wasi-package-stage
  mv "$stage" "$wasi_prefix" || fail wasi-package-move
  [ -f "$wasi_prefix/bin/superfriendo-run" ] && [ ! -L "$wasi_prefix/bin/superfriendo-run" ] || fail wasi-module-path
  WASI_MODULE="$wasi_prefix/bin/superfriendo-run"
  module_preflight "$WASI_MODULE"
  [ "$(identity_value "$wasi_prefix/share/superfriendo/source-identity.tsv" target)" = WASI-wasm32 ] || fail wasi-target-identity
  [ "$(sha256_of "$wasi_prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile")" = "$EXPECTED_PROFILE_HASH" ] || fail profile-mismatch

  # Copying and chmod establish a read-only input tree; Wasmtime receives only this
  # tree and the separate output parent. It never preopens the checkout or home.
  chmod -R a-w "$input_root" || fail input-readonly
  input_writable=$(find "$input_root" -perm -222 -print) || fail input-readonly
  [ -z "$input_writable" ] || fail input-readonly
  chmod 700 "$output_root" || fail output-permissions
  native_out="$output_root/native"
  wasi_out="$output_root/wasi"
  [ ! -e "$native_out" ] && [ ! -e "$wasi_out" ] || fail output-not-fresh

  NATIVE_ARGS=(--content "$common/$CONTENT_NAME" --recording "$common/$RECORDING_NAME" \
    --expect "$common/$EXPECT_NAME" --profile-record "$native_prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile" \
    --package-manifest "$native_prefix/share/superfriendo/package.sha256" --output-dir "$native_out" ${WORKLOAD_FLAG[@]+"${WORKLOAD_FLAG[@]}"})
  native_command=("$native_prefix/bin/superfriendo-run" "${NATIVE_ARGS[@]}")
  native_log="$WORK/native-run.log"
  render_command native-run "${native_command[@]}"
  remaining=$(remaining_seconds) || fail row-timeout
  run_bounded "$remaining" "$native_log" "${native_command[@]}"
  status=$?
  printf 'STATUS native-run %s\n' "$status" >> "$COMMANDS_LOG"
  [ "$status" -eq 0 ] || { tail -n 40 "$native_log" >&2; fail native-run; }
  validate_semantics "$native_log"
  validate_run "$native_out" "$native_prefix" native

  run_wasi_target

  run_controls_and_evidence
}

# ---- snapshot selftest (Phase 11, plan 11-08; STA-01 WASI half). NOT run in any lane or plan: the WASM window is an owner item.
# Invocation A (target): run the S0 PASS guest to chunk SNAP_CHUNK with --snapshot-at, then to the end; its snapshot bytes must
# equal the NATIVE snapshot bytes of the same run (the native run is done first by this script). Invocation B (target):
# --resume from the NATIVE snapshot staged in the read-only input tree; its re-snapshot at the resume point equals the native
# snapshot, its final snapshot equals the native straight-through final snapshot, and its tail streams equal the native tail.
# --native-rehearsal: the NATIVE runner stands in for both invocations (no wasi-sdk, no wasmtime, no WASM artifact); it
# proves the staging, comparison and refusal logic and the evidence shape and is NOT a WASM run and NOT portability evidence.
SNAP_CHUNK=60
SNAP_RECORDING_END=120000
SNAP_EVENT_AT=47352
SNAP_EVENT_STATE=0a52
SNAP_EVIDENCE_KEYS='format mode source_commit source_tree_sha256 content_sha256 recording_sha256 expectation_sha256 snapshot_chunk native_snapshot_sha256 native_end_snapshot_sha256 target_a_snapshot_sha256 target_a_end_snapshot_sha256 target_b_resnapshot_sha256 target_b_end_snapshot_sha256 native_a_run_manifest_sha256 target_a_run_manifest_sha256 native_b_run_manifest_sha256 target_b_run_manifest_sha256 target_a_exit_status target_b_exit_status fuel_limit wasm_memory_limit_bytes row_timeout_seconds portability_evidence'

snap_guard() {  # the rehearsal never runs a WASM tool: refuse any command word naming one
  local word
  [ "${REHEARSAL:-0}" -eq 1 ] || return 0
  for word in "$@"; do
    case "$word" in
      *wasmtime*|*wasi-sdk*|*wasm32-wasip1*|*.wasm) fail rehearsal-wasm-tool ;;
    esac
  done
  return 0
}
snap_exec_raw() {  # snap_exec_raw LABEL LOG ARGV... : run bounded, record, return the exit status (no failure)
  local label=$1 log=$2 status limit
  shift 2
  snap_guard "$@"
  limit=$(remaining_seconds) || return 1
  render_command "$label" "$@"
  run_bounded "$limit" "$log" "$@"
  status=$?
  printf 'STATUS %s %s\n' "$label" "$status" >> "$COMMANDS_LOG"
  return "$status"
}
snap_exec() {  # snap_exec LABEL LOG ARGV... : as snap_exec_raw, a nonzero status is a failure
  local label=$1 log=$2 status
  snap_exec_raw "$@"
  status=$?
  if [ "$status" -ne 0 ]; then
    tail -n 30 "$log" >&2
    if [ "$status" -eq 124 ]; then fail command-timeout "$status"; fi
    fail "$label" "$status"
  fi
  return 0
}
snap_args_a() {  # snap_args_a COMMON PKG OUT SNAPDIR : capture options, recording to its end
  SNAP_ARGV=(--content "$1/$CONTENT_NAME" --recording "$1/$RECORDING_NAME" --expect "$1/$EXPECT_NAME" \
    --profile-record "$2/share/superfriendo/profiles/s0-ntsc-lorom.profile" --package-manifest "$2/share/superfriendo/package.sha256" \
    --output-dir "$3" --snapshot-at "$SNAP_CHUNK" --snapshot-out "$4/s$SNAP_CHUNK.xkqs" --snapshot-at end --snapshot-out "$4/end.xkqs")
}
snap_args_b() {  # snap_args_b COMMON PKG OUT SNAPDIR SNAPFILE : resume, re-snapshot at the resume point and at the end
  SNAP_ARGV=(--content "$1/$CONTENT_NAME" --recording "$1/$RECORDING_NAME" --expect "$1/$EXPECT_NAME" \
    --profile-record "$2/share/superfriendo/profiles/s0-ntsc-lorom.profile" --package-manifest "$2/share/superfriendo/package.sha256" \
    --output-dir "$3" --resume "$5" --snapshot-at "$SNAP_CHUNK" --snapshot-out "$4/n$SNAP_CHUNK.xkqs" --snapshot-at end --snapshot-out "$4/end.xkqs")
}
snap_target_prefix() {  # snap_target_prefix TARGET RUNNER MODULE : sets SNAP_PREFIX (the command words before the runner arguments)
  local target=$1 runner=$2 module=$3
  if [ "$target" = wasi ]; then
    SNAP_PREFIX=("${WASMTIME:-wasmtime}" run -W "fuel=$FUEL_LIMIT" -W "timeout=$GUEST_TIMEOUT" \
      -W "max-memory-size=$MEMORY_LIMIT" -S cli=y -S inherit-env=n -S inherit-stdin=n \
      -S inherit-stdout=y -S inherit-stderr=y -S inherit-network=n -S tcp=n -S udp=n \
      -S allow-ip-name-lookup=n -S cwd=/input --dir "${SNAP_INPUT_HOST:-INPUT_HOST}::/input" --dir "${SNAP_OUTPUT_HOST:-OUTPUT_HOST}::/output" \
      --argv0 /input/wasi/bin/superfriendo-run "$module")
  else
    SNAP_PREFIX=("$runner")
  fi
}
compare_snapshot_bytes() {  # compare_snapshot_bytes A B : equal bytes, else wasm.snapshot-mismatch
  [ -f "$1" ] && [ ! -L "$1" ] && [ -f "$2" ] && [ ! -L "$2" ] || fail snapshot-missing
  cmp -s "$1" "$2" || fail snapshot-mismatch
}
compare_progress_tail() {  # compare_progress_tail STRAIGHT RESUMED CHUNK : the resumed rows equal the straight rows from CHUNK on
  local s r
  s=$(awk -F'\t' -v c="$3" 'NR > 1 && $1 + 0 >= c' "$1") || fail progress-tail
  r=$(awk 'NR > 1' "$2") || fail progress-tail
  [ -n "$s" ] && [ "$s" = "$r" ] || fail progress-tail
}
validate_resumed_run() {  # validate_resumed_run DIR PREFIX KIND SNAPSHOT_SHA CHUNK : resume keys, then the strict set on a stripped copy
  local out=$1 prefix=$2 kind=$3 want_sha=$4 want_chunk=$5 tmp
  [ -f "$out/run.manifest" ] && [ ! -L "$out/run.manifest" ] || fail completion-missing
  [ "$(manifest_value "$out/run.manifest" resumed_from_snapshot_sha256)" = "$want_sha" ] || fail resume-identity
  [ "$(manifest_value "$out/run.manifest" resume_chunk_index)" = "$want_chunk" ] || fail resume-identity
  [ "$(manifest_value "$out/run.manifest" replay_digest_scope)" = tail-after-resume ] || fail resume-identity
  tmp=$(mktemp -d "$WORK/strip.XXXXXX") || fail control-work 2
  cp -R "$out" "$tmp/d" || fail control-copy
  awk -F= '$1 == "resumed_from_snapshot_sha256" || $1 == "resume_chunk_index" || $1 == "replay_digest_scope" { next } { print }' \
    "$out/run.manifest" > "$tmp/d/run.manifest" || fail control-copy
  validate_run "$tmp/d" "$prefix" "$kind"
}
strict_snapshot_evidence() {  # exactly the SNAP_EVIDENCE_KEYS, each once, after the format line
  awk -F= -v keys="$SNAP_EVIDENCE_KEYS" '
    BEGIN { n = split(keys, names, " "); for (i = 1; i <= n; i++) want[names[i]] = 1 }
    NR == 1 { if ($0 != "format=superfriendo-cross-target-snapshot-evidence-v1") bad = 1; seen["format"] = 1; next }
    { if (NF < 2 || $0 !~ /^[^=]+=.+$/) { bad = 1; next }
      if (!($1 in want) || ($1 in seen)) bad = 1
      seen[$1] = 1 }
    END { for (k in want) if (!(k in seen)) bad = 1; if (NR != n) bad = 1; exit bad }' "$1"
}
snap_stage_check() {  # the native snapshot staged in the read-only input tree is read-only and identical to the source
  [ -f "$2" ] && [ ! -w "$2" ] || fail input-readonly
  cmp -s "$1" "$2" || fail snapshot-stage
}

expect_tree_gate() {  # --expect-tree HASH : the run proceeds only on the tree the owner was asked about (W7 of the Phase 11 verification)
  local line
  [ -n "$EXPECT_TREE" ] || return 0
  valid_hex "$EXPECT_TREE" || fail expect-tree-malformed 2
  line=$(/bin/bash scripts/tree-hash.sh) || fail source-identity
  [ "${line%% *}" = "$EXPECT_TREE" ] || fail source-mismatch
}

run_snapshot_selftest() {
  REHEARSAL=$1
  expect_tree_gate
  local target native_moved native_stage native_build input_root common snaps output_root stage_dir
  local native_runner target_runner target_module wasi_build wasi_stage wasi_prefix pre native_prefix target_prefix
  local common_root pkg_root out_root snap_in_root target_label status remaining s60_sha end_sha
  local a_out b_out a_snap b_snap pre_a pre_b pre_a_snap pre_b_snap field name
  local wasi_compiler wasmtime_hash wasi_compiler_hash control_root plant plant_out
  local -a native_cmd target_cmd

  [ "$REHEARSAL" -eq 1 ] && target=native || target=wasi
  mkdir -p "$WASM_REPLAY_OUT" || fail work-directory 2
  WASM_REPLAY_OUT=$(cd "$WASM_REPLAY_OUT" && pwd -P) || fail work-directory 2
  WORK=$(mktemp -d "$WASM_REPLAY_OUT/run.XXXXXX") || fail work-directory 2
  COMMANDS_LOG="$WORK/commands.log"
  : > "$COMMANDS_LOG" || fail work-directory 2
  mkdir -p "$WORK/evidence" || fail work-directory 2
  trap 'status=$?; if [ "$status" -ne 0 ]; then echo "wasm-replay evidence retained at $WORK" >&2; fi' EXIT

  if [ "$target" = wasi ]; then
    /bin/bash scripts/wasm-toolchain.sh --validate-installed > "$WORK/sdk-validate.log" 2>&1 || { cat "$WORK/sdk-validate.log" >&2; fail sdk-install; }
    /bin/bash scripts/wasm-toolchain.sh --preflight > "$WORK/sdk-preflight.log" 2>&1 || { cat "$WORK/sdk-preflight.log" >&2; fail sdk-preflight; }
    if command -v wasmtime >/dev/null 2>&1; then WASMTIME=$(command -v wasmtime); else fail runtime-missing; fi
    runtime_preflight "$WASMTIME"
    WASMTIME_VERSION=$("$WASMTIME" --version) || fail runtime-version
  fi

  TREE_LINE=$(/bin/bash scripts/tree-hash.sh) || fail source-identity
  RUN_TREE=${TREE_LINE%% *}
  RUN_COMMIT=$(git rev-parse HEAD) || fail source-identity
  valid_hex "$RUN_TREE" || fail source-identity
  [ "${#RUN_COMMIT}" -eq 40 ] || fail source-identity

  # inputs: the S0 PASS guest image and a printf-built recording with one input event, bound to the image
  pre="$WORK/native-pre"
  mkdir -p "$pre/fixtures" || fail work-directory 2
  run_step native-s0-fixture "$WORK/s0-fixture.log" /bin/bash scripts/gen-s0.sh "$pre/fixtures"
  CONTENT="$pre/fixtures/diag-s0-pass.sfc"
  [ -s "$CONTENT" ] || fail workload-missing
  CONTENT_NAME=diag-s0-pass.sfc; RECORDING_NAME=mid120.xkqr; EXPECT_NAME=pad.expect
  EXPECTED_CONTENT_HASH=$(sha256_of "$CONTENT") || fail hash-tool
  RECORDING="$pre/$RECORDING_NAME"
  printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=%s\nseed=0123456789abcdef\nend=%s\n---\nat=%s port=0 state=%s\n' \
    "$EXPECTED_CONTENT_HASH" "$(wc -c < "$CONTENT" | tr -d '[:space:]')" "$SNAP_RECORDING_END" "$SNAP_EVENT_AT" "$SNAP_EVENT_STATE" > "$RECORDING" || fail recording-write
  EXPECTATION="$pre/$EXPECT_NAME"
  printf 'assert guest-verdict guest.report.verdict == 0x600d\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\n' > "$EXPECTATION" || fail recording-write
  EXPECTED_RECORDING_HASH=$(sha256_of "$RECORDING") || fail hash-tool
  EXPECTED_EXPECTATION_HASH=$(sha256_of "$EXPECTATION") || fail hash-tool
  EXPECTED_PROFILE=s0-ntsc-lorom
  EXPECTED_SEED=$(recording_value "$RECORDING" seed) || fail recording-identity
  EXPECTED_TIME_UNIT=$(recording_value "$RECORDING" time_unit) || fail recording-identity
  EXPECTED_END=$(recording_value "$RECORDING" end) || fail recording-identity
  [ "$EXPECTED_SEED" = 0123456789abcdef ] && [ "$EXPECTED_TIME_UNIT" = master-clock ] && [ "$EXPECTED_END" = "$SNAP_RECORDING_END" ] || fail recording-identity
  BUILD_ID=$(printf '%s' "$RUN_TREE" | cut -c1-16)

  # native package: configure, build, install, move (the relocated prefix is what runs)
  native_build="$WORK/native-build"
  native_stage="$WORK/native-staged"
  native_moved="$WORK/native-moved"
  run_step native-configure "$WORK/native-configure.log" cmake -S "$ROOT" -B "$native_build" \
    -DCMAKE_BUILD_TYPE=Release -DSUPERFRIENDO_BUILD_ID="$BUILD_ID" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  run_step native-build "$WORK/native-build.log" env ZERO_AR_DATE=1 CMAKE_BUILD_PARALLEL_LEVEL=4 \
    cmake --build "$native_build" --target superfriendo-run --verbose
  run_step native-install "$WORK/native-install.log" cmake --install "$native_build" --prefix "$native_stage" --verbose
  [ ! -e "$native_moved" ] && [ -d "$native_stage" ] || fail native-package-stage
  mv "$native_stage" "$native_moved" || fail native-package-move
  EXPECTED_PROFILE_HASH=$(sha256_of "$native_moved/share/superfriendo/profiles/s0-ntsc-lorom.profile") || fail hash-tool

  # native pre-run (host paths): straight-through with capture, then a native resume from its snapshot
  pre_a="$pre/a"; pre_b="$pre/b"; pre_a_snap="$pre/a-snap"; pre_b_snap="$pre/b-snap"
  mkdir -p "$pre_a_snap" "$pre_b_snap" || fail work-directory 2
  # the pre-run reads the three inputs from $pre under their common names (the recording and expectation are already there)
  cp "$CONTENT" "$pre/$CONTENT_NAME" || fail workload-copy
  native_prefix="$native_moved"
  snap_args_a "$pre" "$native_prefix" "$pre_a" "$pre_a_snap"
  SNAP_NATIVE_A=("${SNAP_ARGV[@]}")
  native_runner="$native_prefix/bin/superfriendo-run"
  snap_exec native-straight "$WORK/native-straight.log" "$native_runner" "${SNAP_NATIVE_A[@]}"
  s60_sha=$(sha256_of "$pre_a_snap/s$SNAP_CHUNK.xkqs") || fail hash-tool
  end_sha=$(sha256_of "$pre_a_snap/end.xkqs") || fail hash-tool
  snap_args_b "$pre" "$native_prefix" "$pre_b" "$pre_b_snap" "$pre_a_snap/s$SNAP_CHUNK.xkqs"
  snap_exec native-resume "$WORK/native-resume.log" "$native_runner" "${SNAP_ARGV[@]}"
  compare_snapshot_bytes "$pre_a_snap/s$SNAP_CHUNK.xkqs" "$pre_b_snap/n$SNAP_CHUNK.xkqs"
  compare_snapshot_bytes "$pre_a_snap/end.xkqs" "$pre_b_snap/end.xkqs"
  compare_progress_tail "$pre_a/progress.tsv" "$pre_b/progress.tsv" "$SNAP_CHUNK"
  echo "PASS native resume reproduced the native snapshot at chunk $SNAP_CHUNK, the final snapshot and the progress tail"

  # input tree (read-only): the packages, the common inputs and the NATIVE snapshot with its sidecar
  input_root="$WORK/input"
  common="$input_root/common"
  snaps="$input_root/snap"
  output_root="$WORK/output"
  mkdir -p "$common" "$snaps" "$output_root" || fail work-directory 2
  cp -R "$native_moved" "$input_root/native" || fail native-package-copy
  cp "$CONTENT" "$common/$CONTENT_NAME" || fail workload-copy
  cp "$RECORDING" "$common/$RECORDING_NAME" || fail workload-copy
  cp "$EXPECTATION" "$common/$EXPECT_NAME" || fail workload-copy
  cp "$pre_a_snap/s$SNAP_CHUNK.xkqs" "$snaps/s$SNAP_CHUNK.xkqs" || fail snapshot-stage
  cp "$pre_a_snap/s$SNAP_CHUNK.xkqs.sidecar" "$snaps/s$SNAP_CHUNK.xkqs.sidecar" || fail snapshot-stage
  if [ "$target" = wasi ]; then
    wasi_build="$WORK/wasi-build"
    wasi_stage="$WORK/wasi-staged"
    wasi_prefix="$input_root/wasi"
    wasi_compiler="$ROOT/.tools/wasi-sdk-27.0/bin/clang"
    [ -x "$wasi_compiler" ] || fail sdk-compiler
    run_step wasi-configure "$WORK/wasi-configure.log" cmake -S "$ROOT" -B "$wasi_build" \
      -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/wasm32-wasip1.cmake" \
      -DSUPERFRIENDO_WASI_SDK="$ROOT/.tools/wasi-sdk-27.0" \
      -DCMAKE_BUILD_TYPE=Release -DSUPERFRIENDO_BUILD_ID="$BUILD_ID" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    run_step wasi-build "$WORK/wasi-build.log" env ZERO_AR_DATE=1 CMAKE_BUILD_PARALLEL_LEVEL=4 \
      cmake --build "$wasi_build" --target superfriendo-run --verbose
    run_step wasi-install "$WORK/wasi-install.log" cmake --install "$wasi_build" --prefix "$wasi_stage" --verbose
    [ ! -e "$wasi_prefix" ] && [ -d "$wasi_stage" ] || fail wasi-package-stage
    mv "$wasi_stage" "$wasi_prefix" || fail wasi-package-move
    [ -f "$wasi_prefix/bin/superfriendo-run" ] && [ ! -L "$wasi_prefix/bin/superfriendo-run" ] || fail wasi-module-path
    module_preflight "$wasi_prefix/bin/superfriendo-run"
    [ "$(identity_value "$wasi_prefix/share/superfriendo/source-identity.tsv" target)" = WASI-wasm32 ] || fail wasi-target-identity
    [ "$(sha256_of "$wasi_prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile")" = "$EXPECTED_PROFILE_HASH" ] || fail profile-mismatch
    target_prefix="$wasi_prefix"
    target_module="$wasi_prefix/bin/superfriendo-run"
  else
    target_prefix="$input_root/native"
    target_module=""
  fi
  chmod -R a-w "$input_root" || fail input-readonly
  input_writable=$(find "$input_root" -perm -222 -print) || fail input-readonly
  [ -z "$input_writable" ] || fail input-readonly
  chmod 700 "$output_root" || fail output-permissions
  snap_stage_check "$pre_a_snap/s$SNAP_CHUNK.xkqs" "$snaps/s$SNAP_CHUNK.xkqs"
  a_out="$output_root/a"; b_out="$output_root/b"; a_snap="$output_root/a-snap"; b_snap="$output_root/b-snap"
  mkdir -p "$a_snap" "$b_snap" || fail work-directory 2
  [ ! -e "$a_out" ] && [ ! -e "$b_out" ] || fail output-not-fresh

  # the two target invocations; the WASI sandbox sees only /input (read-only) and /output
  SNAP_INPUT_HOST="$input_root"; SNAP_OUTPUT_HOST="$output_root"
  if [ "$target" = wasi ]; then
    common_root=/input/common; pkg_root=/input/wasi; out_root=/output; snap_in_root=/input/snap
  else
    common_root="$common"; pkg_root="$target_prefix"; out_root="$output_root"; snap_in_root="$snaps"
  fi
  snap_target_prefix "$target" "$target_prefix/bin/superfriendo-run" "$target_module"
  snap_args_a "$common_root" "$pkg_root" "$out_root/a" "$out_root/a-snap"
  snap_exec target-a "$WORK/target-a.log" "${SNAP_PREFIX[@]}" "${SNAP_ARGV[@]}"
  validate_semantics "$WORK/target-a.log"
  validate_run "$a_out" "$target_prefix" "$target"
  snap_args_b "$common_root" "$pkg_root" "$out_root/b" "$out_root/b-snap" "$snap_in_root/s$SNAP_CHUNK.xkqs"
  snap_exec target-b "$WORK/target-b.log" "${SNAP_PREFIX[@]}" "${SNAP_ARGV[@]}"
  validate_semantics "$WORK/target-b.log"
  validate_resumed_run "$b_out" "$target_prefix" "$target" "$s60_sha" "$SNAP_CHUNK"

  # comparisons: snapshot bytes against the NATIVE snapshots, then identity, observations and the tail against the native runs
  compare_snapshot_bytes "$pre_a_snap/s$SNAP_CHUNK.xkqs" "$a_snap/s$SNAP_CHUNK.xkqs"
  compare_snapshot_bytes "$pre_a_snap/end.xkqs" "$a_snap/end.xkqs"
  compare_snapshot_bytes "$pre_a_snap/s$SNAP_CHUNK.xkqs" "$b_snap/n$SNAP_CHUNK.xkqs"
  compare_snapshot_bytes "$pre_a_snap/end.xkqs" "$b_snap/end.xkqs"
  compare_identity "$pre_a" "$a_out"
  compare_observations "$pre_a" "$a_out"
  compare_identity "$pre_b" "$b_out"
  compare_observations "$pre_b" "$b_out"
  compare_progress_tail "$pre_a/progress.tsv" "$b_out/progress.tsv" "$SNAP_CHUNK"
  echo "PASS target snapshot at chunk $SNAP_CHUNK and final snapshot equal the native snapshots byte for byte"
  echo 'PASS target resume from the NATIVE snapshot: re-snapshot, final snapshot and tail streams equal the native runs'
  if [ "$REHEARSAL" -eq 1 ]; then
    echo 'NOTE native rehearsal: the native runner stood in for both invocations; this is not a WASM run and gives no portability evidence'
  else
    echo 'CLAIM determinism-control-only; hardware_accuracy=model-not-qualified; browser=not-tested'
  fi

  # controls (native runner, never WASM): a stale snapshot, a flipped byte, a wrong resume identity, a bad evidence shape
  control_root="$WORK/controls"
  mkdir -p "$control_root/s59-snap" || fail control-work
  # a stale snapshot: the native snapshot of an earlier chunk (59) must not pass the byte compare against chunk 60
  SNAP_ARGV=(--content "$pre/$CONTENT_NAME" --recording "$pre/$RECORDING_NAME" --expect "$pre/$EXPECT_NAME" \
    --profile-record "$native_prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile" --package-manifest "$native_prefix/share/superfriendo/package.sha256" \
    --output-dir "$control_root/s59-out" --snapshot-at 59 --snapshot-out "$control_root/s59-snap/s59.xkqs")
  snap_exec control-stale-native "$WORK/control-stale.log" "$native_runner" "${SNAP_ARGV[@]}"
  assert_rejected wasm.snapshot-mismatch compare_snapshot_bytes "$control_root/s59-snap/s59.xkqs" "$a_snap/s$SNAP_CHUNK.xkqs"
  assert_rejected wasm.snapshot-mismatch compare_snapshot_bytes "$control_root/s59-snap/s59.xkqs" "$pre_a_snap/s$SNAP_CHUNK.xkqs"
  # a flipped snapshot byte (sidecar unchanged): the resume is refused before restore
  mkdir -p "$control_root/flip" || fail control-work
  cp "$pre_a_snap/s$SNAP_CHUNK.xkqs" "$control_root/flip/f.xkqs" || fail control-copy
  cp "$pre_a_snap/s$SNAP_CHUNK.xkqs.sidecar" "$control_root/flip/f.xkqs.sidecar" || fail control-copy
  printf '\377' | dd of="$control_root/flip/f.xkqs" bs=1 seek=100000 conv=notrunc 2>/dev/null || fail control-plant
  snap_args_b "$pre" "$native_prefix" "$control_root/flip-out" "$control_root/flip" "$control_root/flip/f.xkqs"
  snap_exec_raw control-flip "$WORK/control-flip.log" "$native_runner" "${SNAP_ARGV[@]}"
  status=$?
  [ "$status" -eq 2 ] && grep -Fqx 'REFUSED: resume.snapshot-sha256' "$WORK/control-flip.log" || fail control-flip-undetected
  [ ! -e "$control_root/flip-out" ] || fail control-flip-output
  echo 'CONTROL flipped snapshot byte refused resume.snapshot-sha256 before restore (no output directory created)'
  # a resumed manifest naming the wrong chunk is rejected
  cp -R "$b_out" "$control_root/wrong-chunk" || fail control-copy
  chmod -R u+w "$control_root/wrong-chunk" || fail control-copy
  set_manifest_value "$control_root/wrong-chunk/run.manifest" resume_chunk_index 59 || fail control-plant
  assert_rejected wasm.resume-identity validate_resumed_run "$control_root/wrong-chunk" "$target_prefix" "$target" "$s60_sha" "$SNAP_CHUNK"
  # the evidence shape: an extra key and a missing key are rejected
  write_snapshot_evidence "$WORK/evidence/evidence.tsv" "$target" "$s60_sha" "$end_sha"
  strict_snapshot_evidence "$WORK/evidence/evidence.tsv" || fail evidence-format
  cp "$WORK/evidence/evidence.tsv" "$control_root/evidence-extra.tsv" || fail control-copy
  printf 'unexpected_key=1\n' >> "$control_root/evidence-extra.tsv"
  assert_rejected wasm.evidence-format snapshot_evidence_valid "$control_root/evidence-extra.tsv"
  awk -F= '$1 != "snapshot_chunk"' "$WORK/evidence/evidence.tsv" > "$control_root/evidence-missing.tsv" || fail control-copy
  assert_rejected wasm.evidence-format snapshot_evidence_valid "$control_root/evidence-missing.tsv"
  cp "$COMMANDS_LOG" "$WORK/evidence/commands.log" || fail evidence-write
  cp "$WORK/target-a.log" "$WORK/evidence/target-a.log" || fail evidence-write
  cp "$WORK/target-b.log" "$WORK/evidence/target-b.log" || fail evidence-write
  echo "PASS evidence=$WORK/evidence/evidence.tsv"
  echo "PASS commands=$WORK/evidence/commands.log"
  if [ "$REHEARSAL" -eq 1 ]; then
    echo 'RUN-05=snapshot-rehearsal-native-only; no WASM tool was invoked'
    echo 'LIMIT native rehearsal is not a WASM run and not portability evidence'
  else
    echo 'RUN-05=verified snapshot-and-tail-single-recording determinism_control_only'
    echo 'LIMIT no full lane, throughput, hosted CI, browser or hardware-accuracy claim'
  fi
}
snapshot_evidence_valid() { strict_snapshot_evidence "$1" || fail evidence-format; }
write_snapshot_evidence() {  # write_snapshot_evidence FILE TARGET S60_SHA END_SHA
  local file=$1 target=$2 s60=$3 endsha=$4 mode portability
  if [ "$target" = native ]; then mode=native-rehearsal; portability=none
  else mode=wasi; portability=snapshot-and-tail-single-recording; fi
  {
    printf 'format=superfriendo-cross-target-snapshot-evidence-v1\nmode=%s\n' "$mode"
    printf 'source_commit=%s\nsource_tree_sha256=%s\n' "$RUN_COMMIT" "$RUN_TREE"
    printf 'content_sha256=%s\nrecording_sha256=%s\nexpectation_sha256=%s\nsnapshot_chunk=%s\n' \
      "$EXPECTED_CONTENT_HASH" "$EXPECTED_RECORDING_HASH" "$EXPECTED_EXPECTATION_HASH" "$SNAP_CHUNK"
    printf 'native_snapshot_sha256=%s\nnative_end_snapshot_sha256=%s\n' "$s60" "$endsha"
    printf 'target_a_snapshot_sha256=%s\ntarget_a_end_snapshot_sha256=%s\n' \
      "$(sha256_of "$a_snap/s$SNAP_CHUNK.xkqs")" "$(sha256_of "$a_snap/end.xkqs")"
    printf 'target_b_resnapshot_sha256=%s\ntarget_b_end_snapshot_sha256=%s\n' \
      "$(sha256_of "$b_snap/n$SNAP_CHUNK.xkqs")" "$(sha256_of "$b_snap/end.xkqs")"
    printf 'native_a_run_manifest_sha256=%s\ntarget_a_run_manifest_sha256=%s\n' \
      "$(sha256_of "$pre_a/run.manifest")" "$(sha256_of "$a_out/run.manifest")"
    printf 'native_b_run_manifest_sha256=%s\ntarget_b_run_manifest_sha256=%s\n' \
      "$(sha256_of "$pre_b/run.manifest")" "$(sha256_of "$b_out/run.manifest")"
    printf 'target_a_exit_status=0\ntarget_b_exit_status=0\n'
    printf 'fuel_limit=%s\nwasm_memory_limit_bytes=%s\nrow_timeout_seconds=%s\nportability_evidence=%s\n' \
      "$FUEL_LIMIT" "$MEMORY_LIMIT" "$ROW_LIMIT" "$portability"
  } > "$file" || fail evidence-write
}

snapshot_plan_check() {  # prints the planned invocation list of --snapshot-selftest without executing anything
  local bad=0 word
  echo 'WASI snapshot selftest plan (printed only; nothing is built, configured or executed)'
  [ -f consumer/replay.c ] && grep -Fq -- '--snapshot-at' consumer/replay.c && grep -Fq -- '--resume' consumer/replay.c || {
    echo 'FAIL-REASON: wasm.snapshot-runner-options'; bad=1; }
  [ -f scripts/gen-s0.sh ] && [ -f docs/runner.md ] || { echo 'FAIL-REASON: wasm.snapshot-inputs'; bad=1; }
  FUEL_LIMIT=1000000000
  SNAP_INPUT_HOST=INPUT_HOST; SNAP_OUTPUT_HOST=OUTPUT_HOST
  CONTENT_NAME=diag-s0-pass.sfc; RECORDING_NAME=mid120.xkqr; EXPECT_NAME=pad.expect
  WASMTIME=wasmtime
  snap_target_prefix wasi /input/wasi/bin/superfriendo-run /input/wasi/bin/superfriendo-run
  snap_args_a /input/common /input/wasi /output/a /output/a-snap
  echo 'PLAN 0 tree gate: with --expect-tree HASH the run refuses (wasm.source-mismatch) before any build or runtime when scripts/tree-hash.sh differs from HASH'
  printf 'PLAN 1 native-straight (native runner, host paths, capture at chunk %s and end)\n' "$SNAP_CHUNK"
  printf 'PLAN 2 native-resume (native runner, resumes from invocation 1 snapshot)\n'
  printf 'PLAN 3 wasi A:'; for word in "${SNAP_PREFIX[@]}" "${SNAP_ARGV[@]}"; do printf ' %q' "$word"; done; printf '\n'
  snap_args_b /input/common /input/wasi /output/b /output/b-snap "/input/snap/s$SNAP_CHUNK.xkqs"
  printf 'PLAN 4 wasi B:'; for word in "${SNAP_PREFIX[@]}" "${SNAP_ARGV[@]}"; do printf ' %q' "$word"; done; printf '\n'
  echo 'PLAN 5 compare snapshot bytes (A snapshot, A end, B re-snapshot, B end) with the native snapshots, then identity, observations and the progress tail'
  echo 'PLAN 6 controls on the native runner only: stale chunk-59 snapshot, flipped snapshot byte, wrong resume chunk, bad evidence shape'
  printf 'LIMITS fuel=%s memory=%s row=%s output=%s\n' "$FUEL_LIMIT" "$MEMORY_LIMIT" 150 build/evidence/phase11-wasi-snapshot-replay
  [ "$bad" -eq 0 ] || return 1
  echo 'RESULT=snapshot-plan-check-pass; invocations listed, nothing executed, no WASM artifact, no wasmtime'
}

control_mismatch() {
  local tmp output status directory
  tmp=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-wasm-control.XXXXXX") || fail control-work 2
  trap 'rm -rf "$tmp"' EXIT
  mkdir -p "$tmp/native" "$tmp/wasi" || fail control-work 2
  for directory in "$tmp/native" "$tmp/wasi"; do
    printf 'progress\n' > "$directory/progress.tsv"
    printf 'video\n' > "$directory/video.raw"
    printf 'audio\n' > "$directory/audio.s16le"
    printf 'streams\n' > "$directory/streams.tsv"
    cat > "$directory/run.manifest" <<'MANIFEST'
superfriendo-run-manifest-v1
replay_digest.progress=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
replay_digest.video=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb
replay_digest.audio=cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc
MANIFEST
  done
  set_manifest_value "$tmp/wasi/run.manifest" replay_digest.video \
    dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd || fail control-plant
  output=$(compare_observations "$tmp/native" "$tmp/wasi" 2>&1)
  status=$?
  [ "$status" -eq 1 ] && printf '%s\n' "$output" | grep -Fq 'FAIL-REASON: wasm.digest-mismatch' || {
    echo 'FAIL-REASON: wasm.digest-control-undetected' >&2
    exit 1
  }
  echo 'FAIL-REASON: wasm.digest-mismatch planted descriptor digest drift was refused' >&2
  exit 1
}

case "$MODE" in
  --plan-check)
    static_plan_check || exit 1
    ;;
  --selftest|--scenario-selftest)
    [ "$#" -eq 1 ] || usage
    run_selftest
    ;;
  --snapshot-selftest)
    case "${2:-}" in
      "") [ "$#" -eq 1 ] || usage; run_snapshot_selftest 0 ;;
      --expect-tree) [ "$#" -eq 3 ] || usage; EXPECT_TREE=$3; run_snapshot_selftest 0 ;;
      --native-rehearsal)
        case "$#" in
          2) run_snapshot_selftest 1 ;;
          4) [ "${3:-}" = --expect-tree ] || usage; EXPECT_TREE=$4; run_snapshot_selftest 1 ;;
          *) usage ;;
        esac ;;
      --plan-check) [ "$#" -eq 2 ] || usage; snapshot_plan_check || exit 1 ;;
      *) usage ;;
    esac
    ;;
  --control)
    control_mismatch
    ;;
  *)
    usage
    ;;
esac
