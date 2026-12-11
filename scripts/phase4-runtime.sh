#!/bin/bash
# scripts/phase4-runtime.sh - local proposal and single-use gates for Phase 4 runtime evidence.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

SOURCE_KEY=$(git rev-parse --short=12 HEAD 2>/dev/null) || { echo 'ENV: git commit unavailable' >&2; exit 2; }
EVIDENCE="$ROOT/build/evidence/phase4-runtime-$SOURCE_KEY"
APPROVAL="$EVIDENCE/approval.tsv"
CONSUMED="$EVIDENCE/consumption.tsv"
PACKAGE_ROOT=build/phase4-runtime/package-manifest/prerequisite
PREFIX=build/phase4-runtime/package-manifest/install-moved
MANIFEST="$PREFIX/share/superfriendo/package.sha256"
IDENTITY="$PREFIX/share/superfriendo/source-identity.tsv"
LIBRARY="$PREFIX/lib/libsuperfriendo.a"
HEADER="$PREFIX/include/superfriendo/superfriendo.h"
CONTENT="$PACKAGE_ROOT/fixtures/s0-source/run-a/diag-s0-pass.sfc"
RECORDING="$PACKAGE_ROOT/fixtures/s0/frame-red.xkqr"
EXPECTATION="$PACKAGE_ROOT/fixtures/s0/frame-red.expect"
PROFILE="$PREFIX/share/superfriendo/profiles/s0-ntsc-lorom.profile"
RUNTIME_LOCK="$EVIDENCE/.runtime-lock"
WINDOW_APPROVAL_SOURCE=
WINDOW_APPROVAL_SNAPSHOT=
WINDOW_APPROVAL_HASH=
WINDOW_SNAPSHOT_ROOT=

usage() {
  echo 'usage: phase4-runtime.sh --plan|--plan-check|--approval-check|--run-required|--run-throughput' >&2
  exit 2
}

hash_file() {
  local output digest
  [ -f "$1" ] && [ -r "$1" ] || return 1
  if command -v shasum >/dev/null 2>&1; then
    output=$(shasum -a 256 "$1" 2>/dev/null) || return 1
  elif command -v sha256sum >/dev/null 2>&1; then
    output=$(sha256sum "$1" 2>/dev/null) || return 1
  else
    return 1
  fi
  case "$output" in *$'\n'*) return 1 ;; esac
  digest=${output%% *}
  is_sha256 "$digest" || return 1
  case "${output#"$digest"}" in ' '*|$'\t'*) ;; *) return 1 ;; esac
  printf '%s\n' "$digest"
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

record_key_count() {
  awk -F= -v key="$2" '$1 == key { n++ } END { print n+0 }' "$1"
}

is_sha256() {
  case "$1" in ''|*[!0123456789abcdefABCDEF]*) return 1 ;; esac
  [ "${#1}" = 64 ]
}

digest_values_ok() {
  local value
  for value in "$@"; do is_sha256 "$value" || return 1; done
}

digest_fields_ok() {
  local file key value
  file=$1
  shift
  [ -r "$file" ] || return 1
  for key in "$@"; do
    value=$(value_of "$file" "$key") || return 1
    is_sha256 "$value" || return 1
  done
}

approval_digest_fields_ok() {
  digest_fields_ok "$APPROVAL" \
    candidate_tree_sha256 package_manifest_sha256 source_identity_sha256 \
    runner_sha256 library_sha256 header_sha256 profile_sha256 flags_sha256 \
    content_sha256 recording_sha256 expectation_sha256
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
tree_record() { /bin/bash "$ROOT/scripts/tree-hash.sh"; }

source_binding_ok() {
  local commit status
  commit=$(git -C "$ROOT" -c core.fsmonitor=false rev-parse HEAD 2>/dev/null) || return 1
  status=$(git -C "$ROOT" -c core.fsmonitor=false status --porcelain --untracked-files=all 2>/dev/null) || return 1
  [ -z "$status" ] && [ "$(value_of "$APPROVAL" candidate_commit)" = "$commit" ]
}

artifact_binding_ok() {
  [ -f "$MANIFEST" ] && [ -f "$IDENTITY" ] && [ -x "$PREFIX/bin/superfriendo-run" ] &&
  [ "$(hash_file "$MANIFEST")" = "$(value_of "$APPROVAL" package_manifest_sha256)" ] &&
  [ "$(hash_file "$IDENTITY")" = "$(value_of "$APPROVAL" source_identity_sha256)" ] &&
  [ "$(hash_file "$PREFIX/bin/superfriendo-run")" = "$(value_of "$APPROVAL" runner_sha256)" ] &&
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

snapshot_artifact_binding_ok() {
  local saved_prefix saved_manifest saved_identity saved_library saved_header saved_content
  local saved_recording saved_expectation saved_profile rc
  saved_prefix=$PREFIX
  saved_manifest=$MANIFEST
  saved_identity=$IDENTITY
  saved_library=$LIBRARY
  saved_header=$HEADER
  saved_content=$CONTENT
  saved_recording=$RECORDING
  saved_expectation=$EXPECTATION
  saved_profile=$PROFILE
  PREFIX="$WINDOW_SNAPSHOT_ROOT/$PREFIX"
  MANIFEST="$WINDOW_SNAPSHOT_ROOT/$MANIFEST"
  IDENTITY="$WINDOW_SNAPSHOT_ROOT/$IDENTITY"
  LIBRARY="$WINDOW_SNAPSHOT_ROOT/$LIBRARY"
  HEADER="$WINDOW_SNAPSHOT_ROOT/$HEADER"
  CONTENT="$WINDOW_SNAPSHOT_ROOT/$CONTENT"
  RECORDING="$WINDOW_SNAPSHOT_ROOT/$RECORDING"
  EXPECTATION="$WINDOW_SNAPSHOT_ROOT/$EXPECTATION"
  PROFILE="$WINDOW_SNAPSHOT_ROOT/$PROFILE"
  artifact_binding_ok
  rc=$?
  PREFIX=$saved_prefix
  MANIFEST=$saved_manifest
  IDENTITY=$saved_identity
  LIBRARY=$saved_library
  HEADER=$saved_header
  CONTENT=$saved_content
  RECORDING=$saved_recording
  EXPECTATION=$saved_expectation
  PROFILE=$saved_profile
  return "$rc"
}

snapshot_bindings_current() {
  local expected_commit expected_tree status tree worktree commit approval_hash lock_root expected_snapshot
  [ -n "$WINDOW_SNAPSHOT_ROOT" ] && [ -d "$WINDOW_SNAPSHOT_ROOT/.git" ] &&
    [ ! -L "$WINDOW_SNAPSHOT_ROOT" ] && [ ! -L "$WINDOW_SNAPSHOT_ROOT/.git" ] || return 1
  lock_root=$(absolute_project_path "$RUNTIME_LOCK") || return 1
  expected_snapshot="$lock_root/candidate-package-$WINDOW_APPROVAL_HASH"
  [ -d "$lock_root" ] && [ ! -L "$lock_root" ] &&
    [ "$WINDOW_SNAPSHOT_ROOT" = "$expected_snapshot" ] || return 1
  expected_commit=$(value_of "$APPROVAL" candidate_commit) || return 1
  expected_tree=$(value_of "$APPROVAL" candidate_tree_sha256) || return 1
  status=$(cd "$WINDOW_SNAPSHOT_ROOT" && /bin/bash scripts/tree-hash.sh) || return 1
  tree=${status%% *}
  worktree=${status##*worktree=}
  commit=$(git -C "$WINDOW_SNAPSHOT_ROOT" rev-parse HEAD 2>/dev/null) || return 1
  approval_hash=$(hash_file "$WINDOW_APPROVAL_SNAPSHOT") || return 1
  [ "$approval_hash" = "$WINDOW_APPROVAL_HASH" ] &&
    [ "$commit" = "$expected_commit" ] && [ "$tree" = "$expected_tree" ] &&
    [ "$worktree" = clean ] && snapshot_artifact_binding_ok
}

create_runtime_snapshot() {
  local commit snapshot link_list lock_root
  source_binding_ok || return 1
  commit=$(value_of "$APPROVAL" candidate_commit) || return 1
  [ -n "$commit" ] || return 1
  lock_root=$(absolute_project_path "$RUNTIME_LOCK") || return 1
  snapshot="$lock_root/candidate-package-$WINDOW_APPROVAL_HASH"
  [ ! -e "$snapshot" ] && [ ! -L "$snapshot" ] || return 1
  WINDOW_SNAPSHOT_ROOT=$snapshot
  git clone --quiet --no-hardlinks --no-checkout "$ROOT" "$snapshot" || return 1
  git -C "$snapshot" checkout --quiet --detach "$commit" || return 1
  mkdir -p "$snapshot/$(dirname "$PACKAGE_ROOT")" || return 1
  cp -R "$ROOT/$PACKAGE_ROOT" "$snapshot/$PACKAGE_ROOT" || return 1
  cp -R "$ROOT/$PREFIX" "$snapshot/$PREFIX" || return 1
  link_list="$lock_root/.snapshot-links"
  find "$snapshot" -type l -print > "$link_list" || {
    rm -f "$link_list"; return 1;
  }
  if [ -s "$link_list" ]; then rm -f "$link_list"; return 1; fi
  rm -f "$link_list" || return 1
  chmod -R a-w "$snapshot" || return 1
  chmod -R u+w "$snapshot/.git" || return 1
  chmod u+w "$snapshot/build" || return 1
  snapshot_bindings_current || return 1
  [ ! -e "$snapshot/build/check" ] && [ ! -L "$snapshot/build/check" ] || return 1
  # The canonical lane wipes and recreates build/check. Keep this disposable output
  # inside the writable snapshot; a symlink to an absent host directory is dangling,
  # and a symlink to an existing directory would let the lane delete caller-owned data.
  mkdir -p "$snapshot/build/check" || return 1
}

remove_runtime_snapshot() {
  local snapshot lock_root
  [ -z "$WINDOW_SNAPSHOT_ROOT" ] && return 0
  snapshot=$WINDOW_SNAPSHOT_ROOT
  lock_root=$(absolute_project_path "$RUNTIME_LOCK") || return 1
  case "$snapshot" in "$lock_root"/candidate-package-*) ;; *) return 1 ;; esac
  if [ ! -e "$snapshot" ] && [ ! -L "$snapshot" ]; then
    WINDOW_SNAPSHOT_ROOT=
    return 0
  fi
  [ -d "$snapshot" ] && [ ! -L "$snapshot" ] || return 1
  if [ -L "$snapshot/build/check" ]; then rm -f "$snapshot/build/check" || return 1; fi
  find "$snapshot" -type d -exec chmod u+w {} \; || return 1
  rm -rf "$snapshot" || return 1
  WINDOW_SNAPSHOT_ROOT=
}

absolute_project_path() {
  case "$1" in
    /*) printf '%s\n' "$1" ;;
    *) printf '%s/%s\n' "$ROOT" "$1" ;;
  esac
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
  [ "$(value_of "$APPROVAL" max_build_jobs)" = 8 ] &&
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

approval_shape_allows() {
  local window=$1
  [ -f "$APPROVAL" ] || { echo 'REFUSED: runtime.approval-missing'; return 1; }
  [ "$(head -n 1 "$APPROVAL")" = 'format=superfriendo-runtime-approval-v1' ] || {
    echo 'REFUSED: runtime.approval-format'; return 1;
  }
  approval_digest_fields_ok || { echo 'REFUSED: runtime.approval-digest-schema'; return 1; }
  [ "$(value_of "$APPROVAL" owner_reply)" != '' ] &&
  [ "$(value_of "$APPROVAL" approval_recorded_utc)" != '' ] || {
    echo 'REFUSED: runtime.approval-reply'; return 1;
  }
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

approval_allows() {
  local window=$1
  approval_shape_allows "$window" || return 1
  source_binding_ok || { echo 'REFUSED: runtime.candidate-binding'; return 1; }
  artifact_binding_ok || { echo 'REFUSED: runtime.artifact-binding'; return 1; }
  host_binding_ok || { echo 'REFUSED: runtime.host-binding'; return 1; }
  return 0
}

window_consumed() {
  local window=$1
  [ -f "$CONSUMED" ] && awk -F '\t' -v wanted="$window" '$1 == wanted { found=1 } END { exit !found }' "$CONSUMED"
}

path_has_no_symlink_components() {
  local path rest part prefix
  case "$1" in
    /*) path=$1 ;;
    *) path="$ROOT/$1" ;;
  esac
  rest=${path#/}
  prefix=
  while [ -n "$rest" ]; do
    part=${rest%%/*}
    if [ "$part" = "$rest" ]; then rest=; else rest=${rest#*/}; fi
    [ -n "$part" ] || continue
    prefix="$prefix/$part"
    [ ! -L "$prefix" ] || return 1
  done
}

ensure_evidence_directory() {
  path_has_no_symlink_components "$EVIDENCE" || return 1
  mkdir -p "$EVIDENCE" || return 1
  [ -d "$EVIDENCE" ] && [ ! -L "$EVIDENCE" ] || return 1
  chmod 700 "$EVIDENCE" || return 1
  path_has_no_symlink_components "$RUNTIME_LOCK"
}

evidence_outputs_safe() {
  local window path sample
  window=$1
  for path in "$CONSUMED" "$RUNTIME_LOCK" "$EVIDENCE/required.log" \
    "$EVIDENCE/uptime.before" "$EVIDENCE/throughput-observations.txt" \
    "$EVIDENCE/throughput-metadata.txt" "$EVIDENCE/timeout-mark"; do
    path_has_no_symlink_components "$path" || return 1
    [ ! -L "$path" ] || return 1
  done
  sample=1
  while [ "$sample" -le 3 ]; do
    for path in "$EVIDENCE/throughput-$sample.log" "$EVIDENCE/host-throughput-$sample.txt"; do
      path_has_no_symlink_components "$path" || return 1
      [ ! -L "$path" ] || return 1
    done
    sample=$((sample + 1))
  done
  [ ! -L "$WINDOW_APPROVAL_SOURCE" ] || return 1
}

create_exclusive_evidence_file() {
  local path=$1
  path_has_no_symlink_components "$path" || return 1
  [ ! -e "$path" ] && [ ! -L "$path" ] || return 1
  (umask 077; set -C; : > "$path") 2>/dev/null || return 1
  [ -f "$path" ] && [ ! -L "$path" ]
}

prepare_consumption_file() {
  if [ -e "$CONSUMED" ] || [ -L "$CONSUMED" ]; then
    [ -f "$CONSUMED" ] && [ ! -L "$CONSUMED" ]
  else
    create_exclusive_evidence_file "$CONSUMED" || return 1
    printf 'window\tdetail\tresult\tapproval_sha256\n' > "$CONSUMED"
  fi
}

prepare_window_outputs() {
  local window sample path
  window=$1
  if [ "$window" = required ]; then
    create_exclusive_evidence_file "$EVIDENCE/required.log" || return 1
    create_exclusive_evidence_file "$EVIDENCE/uptime.before" || return 1
    return 0
  fi
  create_exclusive_evidence_file "$EVIDENCE/throughput-observations.txt" || return 1
  create_exclusive_evidence_file "$EVIDENCE/throughput-metadata.txt" || return 1
  create_exclusive_evidence_file "$EVIDENCE/timeout-mark" || return 1
  sample=1
  while [ "$sample" -le 3 ]; do
    for path in "$EVIDENCE/throughput-$sample.log" "$EVIDENCE/host-throughput-$sample.txt"; do
      create_exclusive_evidence_file "$path" || return 1
    done
    sample=$((sample + 1))
  done
}

release_runtime_lock() {
  remove_runtime_snapshot || return 1
  [ -z "$WINDOW_APPROVAL_SNAPSHOT" ] || rm -f "$WINDOW_APPROVAL_SNAPSHOT"
  [ -z "$WINDOW_APPROVAL_SOURCE" ] || APPROVAL=$WINDOW_APPROVAL_SOURCE
  WINDOW_APPROVAL_SOURCE=
  WINDOW_APPROVAL_SNAPSHOT=
  WINDOW_APPROVAL_HASH=
  rmdir "$RUNTIME_LOCK" 2>/dev/null || true
}

begin_window() {
  local window=$1 detail=$2 reason rc source_hash snapshot_hash
  WINDOW_APPROVAL_SOURCE=$APPROVAL
  ensure_evidence_directory || {
    WINDOW_APPROVAL_SOURCE=
    echo 'REFUSED: runtime.evidence-path'
    return 1
  }
  evidence_outputs_safe "$window" || {
    WINDOW_APPROVAL_SOURCE=
    echo 'REFUSED: runtime.evidence-output-path'
    return 1
  }
  mkdir "$RUNTIME_LOCK" 2>/dev/null || {
    WINDOW_APPROVAL_SOURCE=
    echo 'REFUSED: runtime.concurrent-or-locked'
    return 1
  }
  WINDOW_APPROVAL_SNAPSHOT="$RUNTIME_LOCK/approval.tsv"
  WINDOW_SNAPSHOT_ROOT=
  if [ -f "$WINDOW_APPROVAL_SOURCE" ] && [ ! -L "$WINDOW_APPROVAL_SOURCE" ]; then
    cp "$WINDOW_APPROVAL_SOURCE" "$WINDOW_APPROVAL_SNAPSHOT" || {
      release_runtime_lock; echo 'REFUSED: runtime.approval-snapshot'; return 1;
    }
    WINDOW_APPROVAL_HASH=$(hash_file "$WINDOW_APPROVAL_SNAPSHOT") || {
      release_runtime_lock; echo 'REFUSED: runtime.approval-snapshot'; return 1;
    }
    source_hash=$(hash_file "$WINDOW_APPROVAL_SOURCE") || {
      release_runtime_lock; echo 'REFUSED: runtime.approval-changed'; return 1;
    }
    [ "$source_hash" = "$WINDOW_APPROVAL_HASH" ] || {
      release_runtime_lock; echo 'REFUSED: runtime.approval-changed'; return 1;
    }
  else
    WINDOW_APPROVAL_HASH=missing
  fi
  APPROVAL=$WINDOW_APPROVAL_SNAPSHOT
  reason=$(approval_shape_allows "$window" 2>&1)
  rc=$?
  if [ "$rc" != 0 ]; then
    release_runtime_lock
    echo "$reason"
    return 1
  fi
  source_binding_ok || {
    release_runtime_lock; echo 'REFUSED: runtime.candidate-binding'; return 1;
  }
  create_runtime_snapshot || {
    release_runtime_lock; echo 'REFUSED: runtime.candidate-package-snapshot'; return 1;
  }
  reason=$(approval_allows "$window" 2>&1)
  rc=$?
  if [ "$rc" != 0 ]; then
    release_runtime_lock
    echo "$reason"
    return 1
  fi
  snapshot_bindings_current || {
    release_runtime_lock; echo 'REFUSED: runtime.candidate-package-snapshot'; return 1;
  }
  source_hash=$(hash_file "$WINDOW_APPROVAL_SOURCE") || {
    release_runtime_lock; echo 'REFUSED: runtime.approval-changed'; return 1;
  }
  snapshot_hash=$(hash_file "$WINDOW_APPROVAL_SNAPSHOT") || {
    release_runtime_lock; echo 'REFUSED: runtime.approval-snapshot-changed'; return 1;
  }
  [ "$source_hash" = "$WINDOW_APPROVAL_HASH" ] &&
    [ "$snapshot_hash" = "$WINDOW_APPROVAL_HASH" ] || {
      release_runtime_lock; echo 'REFUSED: runtime.approval-changed'; return 1;
    }
  if window_consumed "$window"; then
    release_runtime_lock
    echo "REFUSED: runtime.window-consumed $window"
    return 1
  fi
  prepare_consumption_file || { release_runtime_lock; return 1; }
  prepare_window_outputs "$window" || {
    release_runtime_lock; echo 'REFUSED: runtime.evidence-output-path'; return 1;
  }
  evidence_outputs_safe "$window" || {
    release_runtime_lock; echo 'REFUSED: runtime.evidence-output-path'; return 1;
  }
  printf '%s\t%s\tstarted\t%s\n' "$window" "$detail" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED" || {
    release_runtime_lock; return 1;
  }
}

window_bindings_current() {
  local window=$1 reason rc source_hash snapshot_hash
  [ -n "$WINDOW_APPROVAL_SOURCE" ] && [ -n "$WINDOW_APPROVAL_SNAPSHOT" ] || {
    echo 'REFUSED: runtime.window-not-active'; return 1;
  }
  source_hash=$(hash_file "$WINDOW_APPROVAL_SOURCE") || {
    echo 'REFUSED: runtime.approval-changed'; return 1;
  }
  [ "$source_hash" = "$WINDOW_APPROVAL_HASH" ] || {
    echo 'REFUSED: runtime.approval-changed'; return 1;
  }
  snapshot_hash=$(hash_file "$WINDOW_APPROVAL_SNAPSHOT") || {
    echo 'REFUSED: runtime.approval-snapshot-changed'; return 1;
  }
  [ "$snapshot_hash" = "$WINDOW_APPROVAL_HASH" ] || {
    echo 'REFUSED: runtime.approval-snapshot-changed'; return 1;
  }
  reason=$(approval_allows "$window" 2>&1)
  rc=$?
  [ "$rc" = 0 ] || { echo "$reason"; return 1; }
  snapshot_bindings_current || {
    echo 'REFUSED: runtime.candidate-package-snapshot'; return 1;
  }
  source_hash=$(hash_file "$WINDOW_APPROVAL_SOURCE") || {
    echo 'REFUSED: runtime.approval-changed'; return 1;
  }
  snapshot_hash=$(hash_file "$WINDOW_APPROVAL_SNAPSHOT") || {
    echo 'REFUSED: runtime.approval-snapshot-changed'; return 1;
  }
  [ "$source_hash" = "$WINDOW_APPROVAL_HASH" ] || {
    echo 'REFUSED: runtime.approval-changed'; return 1;
  }
  [ "$snapshot_hash" = "$WINDOW_APPROVAL_HASH" ] || {
    echo 'REFUSED: runtime.approval-snapshot-changed'; return 1;
  }
}

finish_window() {
  local window=$1 detail=$2 result=$3 rc
  printf '%s\t%s\t%s\t%s\n' "$window" "$detail" "$result" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
  rc=$?
  release_runtime_lock || return 1
  return "$rc"
}

sample_record_ok() {
  local log=$1 expected key elapsed rate chunks expected_rate elapsed_seconds whole fraction throughput_count
  local first_observations observations metadata first_metadata
  for expected in \
    "throughput.schema=superfriendo-throughput-v1" \
    'throughput.metric=emulated-master-clocks-per-host-monotonic-second' \
    'throughput.timing_scope=create-load-advance-observe-assert-destroy' \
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
    key=${expected%%=*}
    [ "$(record_key_count "$log" "$key")" = 1 ] || return 1
    grep -Fqx "$expected" "$log" || return 1
  done
  throughput_count=$(awk '/^throughput\./ { n++ } END { print n+0 }' "$log") || return 1
  [ "$throughput_count" = 32 ] || return 1
  [ "$(record_key_count "$log" throughput.elapsed_ns)" = 1 ] || return 1
  [ "$(record_key_count "$log" throughput.elapsed_seconds)" = 1 ] || return 1
  [ "$(record_key_count "$log" throughput.master_clocks_per_second)" = 1 ] || return 1
  [ "$(record_key_count "$log" throughput.audio_chunks)" = 1 ] || return 1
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
  printf -v expected '%s.%09d' "$whole" "$fraction"
  [ "$elapsed_seconds" = "$expected" ] || return 1
  expected_rate=$((100004000000000 / elapsed))
  [ "$rate" = "$expected_rate" ] || return 1
  awk -F= '
    /^digest\./ {
      if (index($0, "=") == 0) { bad=1; next }
      name=substr($1, 8)
      if (name != "progress" && name != "video" && name != "audio") { bad=1; next }
      if (seen[name]++) { bad=1; next }
      value=substr($0, index($0, "=") + 1)
      digest=substr(value, 1, 64)
      if (length(digest) != 64 || digest ~ /[^[:xdigit:]]/ ||
          substr(value, 65) != " (repeatability observation)") bad=1
      next
    }
    END {
      if (bad || seen["progress"] != 1 || seen["video"] != 1 || seen["audio"] != 1) exit 1
    }' "$log" || return 1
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
  local lane_row real_line mutant_count perf_row math_row
  lane_row=$(awk -F '\t' '$1 == "03-14" { print $2 ":" $3; n++ } END { if (n != 1) exit 1 }' checks/lane-budget.tsv) || {
    echo 'FAIL-REASON: runtime.budget-row'; return 1;
  }
  [ "$lane_row" = '150:240' ] || { echo 'FAIL-REASON: runtime.budget-changed'; return 1; }
  grep -Fq 'real 319.13' build/lane-budget/03-preapproval.log || {
    echo 'FAIL-REASON: runtime.historical-overrun-missing'; return 1;
  }
  mutant_count=$(awk -F '\t' 'NF >= 1 && $1 !~ /^#/ && $1 != "id" { n++ } END { print n+0 }' checks/mutants.tsv)
  [ "$mutant_count" = 15 ] || { echo 'FAIL-REASON: runtime.mutant-set-changed'; return 1; }
  math_row=$(awk -F '\t' '$1 == "throughput-math-selftest" { n++; print $2 ":" $3 ":" $4 ":" $5 ":" $6 ":" $7 } END { if (n != 1) exit 1 }' checks/inventory.tsv) || {
    echo 'FAIL-REASON: runtime.throughput-math-row'; return 1;
  }
  [ "$math_row" = 'required:L0:/bin/bash checks/perf-throughput.sh --selftest-math:60:/bin/bash checks/perf-throughput.sh --control:throughput.runtime-control' ] || {
    echo 'FAIL-REASON: runtime.throughput-math-row-changed'; return 1;
  }
  perf_row=$(awk -F '\t' '$1 == "perf-throughput" { n++; print $2 ":" $3 ":" $4 ":" $5 ":" $6 ":" $7 } END { if (n != 1) exit 1 }' checks/inventory.tsv) || {
    echo 'FAIL-REASON: runtime.throughput-row'; return 1;
  }
  [ "$perf_row" = 'measured:L0:/bin/bash checks/perf-throughput.sh --run-approved:180:no-control: candidate-bound measurement only; the exact owner-approved three-sample window is required:-' ] || {
    echo 'FAIL-REASON: runtime.throughput-row-changed'; return 1;
  }
  echo 'runtime-plan-check: 319.13s remains over 240s; limits 150/240, 8 jobs, 14 mutants plus none retained'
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
  if [ -f "$MANIFEST" ] && [ -f "$IDENTITY" ] && [ -x "$PREFIX/bin/superfriendo-run" ] &&
     [ -f "$LIBRARY" ] && [ -f "$HEADER" ] && [ -f "$CONTENT" ] &&
     [ -f "$RECORDING" ] && [ -f "$EXPECTATION" ] && [ -f "$PROFILE" ]; then
    pkg_hash=$(hash_file "$MANIFEST") || return 2
    identity_hash=$(hash_file "$IDENTITY") || return 2
    runner_hash=$(hash_file "$PREFIX/bin/superfriendo-run") || return 2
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
  digest_values_ok "$tree" "$pkg_hash" "$identity_hash" "$runner_hash" \
    "$library_hash" "$header_hash" "$source_tree" "$profile_hash" \
    "$content_hash" "$recording_hash" "$expectation_hash" "$flags_hash" || binding=incomplete
  echo 'format=superfriendo-phase4-runtime-proposal-v1'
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
  echo 'throughput_command=installed superfriendo-run --measure-throughput'
  echo 'throughput_samples=3'
  echo 'throughput_warmups=0'
  echo 'throughput_timeout_each_seconds=60'
  echo 'throughput_timeout_total_seconds=180'
  echo 'hosted_runs=0 (separate exact approval required; G5 Actions disabled)'
  echo 'idle_target_seconds=150'
  echo 'loaded_target_seconds=240'
  echo 'maximum_build_jobs=8'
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
  temp=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-phase4-gate.XXXXXX") || return 2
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
  printf 'format=superfriendo-runtime-approval-v1\nowner_reply=synthetic-only\napproval_recorded_utc=2000-01-01T00:00:00Z\n' \
    > "$temp/wrong.tsv" || { APPROVAL=$saved_approval; rm -rf "$temp"; return 2; }
  APPROVAL="$temp/wrong.tsv"
  reason=$(approval_allows required 2>&1)
  rc=$?
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.approval-digest-schema' ] || {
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
  temp=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-phase4-identity.XXXXXX") || return 2
  EVIDENCE=$temp
  APPROVAL="$temp/sample-approval.tsv"
  cat > "$APPROVAL" <<'APPROVAL_EOF'
format=superfriendo-runtime-approval-v1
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
throughput.schema=superfriendo-throughput-v1
throughput.metric=emulated-master-clocks-per-host-monotonic-second
throughput.timing_scope=create-load-advance-observe-assert-destroy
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
  cp "$temp/throughput-1.log" "$temp/throughput-duplicate.log" || {
    APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp"; return 2;
  }
  printf 'throughput.schema=superfriendo-throughput-v1\n' >> "$temp/throughput-duplicate.log"
  if sample_record_ok "$temp/throughput-duplicate.log"; then
    APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp";
    echo 'FAIL-REASON: runtime.control-duplicate-throughput-field'; return 1;
  fi
  sed 's/^throughput.elapsed_seconds=0\.200000000$/throughput.elapsed_seconds=0.300000000/' \
    "$temp/throughput-1.log" > "$temp/throughput-conflicting.log" || {
      APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp"; return 2;
    }
  if sample_record_ok "$temp/throughput-conflicting.log"; then
    APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp";
    echo 'FAIL-REASON: runtime.control-conflicting-elapsed-seconds'; return 1;
  fi
  cp "$temp/throughput-1.log" "$temp/throughput-duplicate-elapsed.log" || {
    APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp"; return 2;
  }
  printf 'throughput.elapsed_seconds=0.300000000\n' >> "$temp/throughput-duplicate-elapsed.log"
  if sample_record_ok "$temp/throughput-duplicate-elapsed.log"; then
    APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp";
    echo 'FAIL-REASON: runtime.control-duplicate-elapsed-seconds'; return 1;
  fi
  sed 's/^digest.progress=.*/digest.progress=bad (repeatability observation)/' \
    "$temp/throughput-1.log" > "$temp/throughput-malformed-digest.log" || {
      APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp"; return 2;
    }
  if sample_record_ok "$temp/throughput-malformed-digest.log"; then
    APPROVAL=$saved_approval; EVIDENCE=$saved_evidence; rm -rf "$temp";
    echo 'FAIL-REASON: runtime.control-malformed-digest'; return 1;
  fi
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
  synthetic_hash_control || return $?
  synthetic_snapshot_control || return $?
  synthetic_evidence_control || return $?
  synthetic_window_control || return $?
  if [ -e "$APPROVAL" ]; then
    echo 'runtime-approval-check: local record present; exact candidate/resource validation remains fail-closed'
  else
    echo 'runtime-approval-check: strict report schema, immutable helper binding, evidence symlink writes, lock ordering, identity drift and consumed-window reuse are refused'
  fi
}

argument_control() {
  local temp input_dir runner manifest content recording expectation capture expected
  temp=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-phase4-argv.XXXXXX") || return 2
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

synthetic_hash_control() {
  local temp saved_approval rc reason
  temp=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-phase4-hash.XXXXXX") || return 2
  saved_approval=$APPROVAL
  printf 'synthetic hash input\n' > "$temp/data" || { rm -rf "$temp"; return 2; }
  hash_file "$temp/missing" >/dev/null 2>&1
  rc=$?
  [ "$rc" != 0 ] || { rm -rf "$temp"; echo 'FAIL-REASON: runtime.control-hash-read-failure'; return 1; }
  shasum() { return 1; }
  hash_file "$temp/data" >/dev/null 2>&1
  rc=$?
  unset -f shasum
  [ "$rc" != 0 ] || { rm -rf "$temp"; echo 'FAIL-REASON: runtime.control-hash-tool-failure'; return 1; }
  shasum() { return 0; }
  hash_file "$temp/data" >/dev/null 2>&1
  rc=$?
  unset -f shasum
  [ "$rc" != 0 ] || { rm -rf "$temp"; echo 'FAIL-REASON: runtime.control-hash-empty-result'; return 1; }
  cat > "$temp/approval.tsv" <<'APPROVAL_EOF'
format=superfriendo-runtime-approval-v1
owner_reply=synthetic-only
approval_recorded_utc=2000-01-01T00:00:00Z
candidate_tree_sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
package_manifest_sha256=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb
source_identity_sha256=cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc
runner_sha256=dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd
library_sha256=eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee
header_sha256=ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff
profile_sha256=1111111111111111111111111111111111111111111111111111111111111111
flags_sha256=2222222222222222222222222222222222222222222222222222222222222222
content_sha256=3333333333333333333333333333333333333333333333333333333333333333
recording_sha256=4444444444444444444444444444444444444444444444444444444444444444
expectation_sha256=5555555555555555555555555555555555555555555555555555555555555555
APPROVAL_EOF
  digest_fields_ok "$temp/approval.tsv" candidate_tree_sha256 package_manifest_sha256 \
    source_identity_sha256 runner_sha256 library_sha256 header_sha256 profile_sha256 \
    flags_sha256 content_sha256 recording_sha256 expectation_sha256 || {
      rm -rf "$temp"; echo 'FAIL-REASON: runtime.control-approval-digest-valid'; return 1;
    }
  cp "$temp/approval.tsv" "$temp/approval-duplicate.tsv" || { rm -rf "$temp"; return 2; }
  printf 'package_manifest_sha256=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\n' \
    >> "$temp/approval-duplicate.tsv"
  ! digest_fields_ok "$temp/approval-duplicate.tsv" candidate_tree_sha256 package_manifest_sha256 \
    source_identity_sha256 runner_sha256 library_sha256 header_sha256 profile_sha256 \
    flags_sha256 content_sha256 recording_sha256 expectation_sha256 || {
      rm -rf "$temp"; echo 'FAIL-REASON: runtime.control-duplicate-digest'; return 1;
    }
  APPROVAL="$temp/approval-duplicate.tsv"
  reason=$(approval_allows required 2>&1)
  rc=$?
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.approval-digest-schema' ] || {
    APPROVAL=$saved_approval; rm -rf "$temp";
    echo 'FAIL-REASON: runtime.control-approval-schema-failure'; return 1;
  }
  sed 's/^content_sha256=.*/content_sha256=not-a-sha256/' "$temp/approval.tsv" > "$temp/approval-invalid.tsv" || {
    APPROVAL=$saved_approval; rm -rf "$temp"; return 2;
  }
  APPROVAL="$temp/approval-invalid.tsv"
  reason=$(approval_allows required 2>&1)
  rc=$?
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.approval-digest-schema' ] || {
    APPROVAL=$saved_approval; rm -rf "$temp";
    echo 'FAIL-REASON: runtime.control-malformed-approval-digest'; return 1;
  }
  cat > "$temp/proposal.tsv" <<'PROPOSAL_EOF'
source_tree_sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
package_manifest_sha256=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb
source_identity_sha256=cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc
installed_runner_sha256=dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd
installed_library_sha256=eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee
installed_header_sha256=ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff
package_source_tree_sha256=1111111111111111111111111111111111111111111111111111111111111111
profile_sha256=2222222222222222222222222222222222222222222222222222222222222222
content_sha256=3333333333333333333333333333333333333333333333333333333333333333
recording_sha256=4444444444444444444444444444444444444444444444444444444444444444
expectation_sha256=5555555555555555555555555555555555555555555555555555555555555555
flags_sha256=6666666666666666666666666666666666666666666666666666666666666666
PROPOSAL_EOF
  digest_fields_ok "$temp/proposal.tsv" source_tree_sha256 package_manifest_sha256 \
    source_identity_sha256 installed_runner_sha256 installed_library_sha256 \
    installed_header_sha256 package_source_tree_sha256 profile_sha256 content_sha256 \
    recording_sha256 expectation_sha256 flags_sha256 || {
      APPROVAL=$saved_approval; rm -rf "$temp";
      echo 'FAIL-REASON: runtime.control-proposal-digest-valid'; return 1;
    }
  sed 's/^content_sha256=.*/content_sha256=not-a-sha256/' "$temp/proposal.tsv" > "$temp/proposal-bad.tsv" || {
    APPROVAL=$saved_approval; rm -rf "$temp"; return 2;
  }
  ! digest_fields_ok "$temp/proposal-bad.tsv" source_tree_sha256 package_manifest_sha256 \
    source_identity_sha256 installed_runner_sha256 installed_library_sha256 \
    installed_header_sha256 package_source_tree_sha256 profile_sha256 content_sha256 \
    recording_sha256 expectation_sha256 flags_sha256 || {
      APPROVAL=$saved_approval; rm -rf "$temp";
      echo 'FAIL-REASON: runtime.control-proposal-digest-schema'; return 1;
    }
  digest_fields_ok "$temp/unreadable.tsv" source_tree_sha256 >/dev/null 2>&1
  rc=$?
  APPROVAL=$saved_approval
  rm -rf "$temp"
  [ "$rc" != 0 ] || { echo 'FAIL-REASON: runtime.control-schema-read-failure'; return 1; }
  echo 'runtime-hash-control: read errors, hash-tool failures and malformed or duplicate approval/proposal digests are refused'
}

synthetic_snapshot_cleanup() {
  local cleanup_rc
  remove_runtime_snapshot
  cleanup_rc=$?
  rm -rf "$temp"
  ROOT=$saved_root
  EVIDENCE=$saved_evidence
  RUNTIME_LOCK=$saved_lock
  APPROVAL=$saved_approval
  PACKAGE_ROOT=$saved_package_root
  PREFIX=$saved_prefix
  MANIFEST=$saved_manifest
  IDENTITY=$saved_identity
  LIBRARY=$saved_library
  HEADER=$saved_header
  CONTENT=$saved_content
  RECORDING=$saved_recording
  EXPECTATION=$saved_expectation
  PROFILE=$saved_profile
  WINDOW_APPROVAL_SOURCE=$saved_window_source
  WINDOW_APPROVAL_SNAPSHOT=$saved_window_approval
  WINDOW_APPROVAL_HASH=$saved_window_hash
  WINDOW_SNAPSHOT_ROOT=$saved_window_root
  return "$cleanup_rc"
}

synthetic_snapshot_control() {
  local temp repo commit tree tree_status content_hash recording_hash expectation_hash profile_hash
  local manifest_hash identity_hash runner_hash library_hash header_hash capture expected result_rc
  local helper_capture lane_output SNAPSHOT_HELPER_CAPTURE check_out
  local saved_root saved_evidence saved_lock saved_approval saved_package_root saved_prefix
  local saved_manifest saved_identity saved_library saved_header saved_content saved_recording
  local saved_expectation saved_profile saved_window_source saved_window_approval saved_window_hash saved_window_root lock_root
  temp=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-phase4-snapshot.XXXXXX") || return 2
  saved_root=$ROOT
  saved_evidence=$EVIDENCE
  saved_lock=$RUNTIME_LOCK
  saved_approval=$APPROVAL
  saved_package_root=$PACKAGE_ROOT
  saved_prefix=$PREFIX
  saved_manifest=$MANIFEST
  saved_identity=$IDENTITY
  saved_library=$LIBRARY
  saved_header=$HEADER
  saved_content=$CONTENT
  saved_recording=$RECORDING
  saved_expectation=$EXPECTATION
  saved_profile=$PROFILE
  saved_window_source=$WINDOW_APPROVAL_SOURCE
  saved_window_approval=$WINDOW_APPROVAL_SNAPSHOT
  saved_window_hash=$WINDOW_APPROVAL_HASH
  saved_window_root=$WINDOW_SNAPSHOT_ROOT
  WINDOW_SNAPSHOT_ROOT=
  repo="$temp/source"
  mkdir -p "$repo/scripts/lib" || { rm -rf "$temp"; return 2; }
  cp "$saved_root/scripts/tree-hash.sh" "$repo/scripts/tree-hash.sh" || {
    rm -rf "$temp"; return 2;
  }
  chmod u+w "$repo/scripts/tree-hash.sh" || {
    rm -rf "$temp"; return 2;
  }
  printf '#!/bin/bash\nprintf "snapshot-lane-budget\\n"\n' > "$repo/scripts/lane-budget.sh" || {
    rm -rf "$temp"; return 2;
  }
  printf 'run_row() { printf "snapshot-run-row\\n" > "$SNAPSHOT_HELPER_CAPTURE"; RC=0; TIMEDOUT=0; }\n' \
    > "$repo/scripts/lib/run-row.sh" || { rm -rf "$temp"; return 2; }
  cat > "$repo/.gitignore" <<'IGNORE_EOF'
/build/
IGNORE_EOF
  printf 'approved-source' > "$repo/scripts/source-marker"
  cat > "$repo/scripts/proof.sh" <<'PROOF_EOF'
#!/bin/bash
printf '%s|%s|%s' "$(cat scripts/source-marker)" \
  "$(cat build/phase4-runtime/package-manifest/prerequisite/fixtures/s0-source/run-a/diag-s0-pass.sfc)" \
  "$(cat build/phase4-runtime/package-manifest/install-moved/bin/superfriendo-run)" > "$1"
PROOF_EOF
  chmod +x "$repo/scripts/proof.sh" || { rm -rf "$temp"; return 2; }
  git -C "$repo" init -q || { rm -rf "$temp"; return 2; }
  git -C "$repo" config user.name synthetic || { rm -rf "$temp"; return 2; }
  git -C "$repo" config user.email synthetic@example.invalid || { rm -rf "$temp"; return 2; }
  git -C "$repo" add .gitignore scripts || { rm -rf "$temp"; return 2; }
  git -C "$repo" commit -q -m synthetic || { rm -rf "$temp"; return 2; }
  ROOT=$repo
  EVIDENCE="$temp/evidence"
  RUNTIME_LOCK=build/synthetic-runtime-lock
  PACKAGE_ROOT=build/phase4-runtime/package-manifest/prerequisite
  PREFIX=build/phase4-runtime/package-manifest/install-moved
  MANIFEST="$PREFIX/share/superfriendo/package.sha256"
  IDENTITY="$PREFIX/share/superfriendo/source-identity.tsv"
  LIBRARY="$PREFIX/lib/libsuperfriendo.a"
  HEADER="$PREFIX/include/superfriendo/superfriendo.h"
  CONTENT="$PACKAGE_ROOT/fixtures/s0-source/run-a/diag-s0-pass.sfc"
  RECORDING="$PACKAGE_ROOT/fixtures/s0/frame-red.xkqr"
  EXPECTATION="$PACKAGE_ROOT/fixtures/s0/frame-red.expect"
  PROFILE="$PREFIX/share/superfriendo/profiles/s0-ntsc-lorom.profile"
  mkdir -p "$repo/$(dirname "$CONTENT")" "$repo/$(dirname "$RECORDING")" \
    "$repo/$(dirname "$EXPECTATION")" "$repo/$(dirname "$MANIFEST")" \
    "$repo/$(dirname "$LIBRARY")" "$repo/$(dirname "$HEADER")" \
    "$repo/$(dirname "$PROFILE")" "$repo/$PREFIX/bin" || {
      synthetic_snapshot_cleanup; return 2;
    }
  printf 'approved-content' > "$repo/$CONTENT"
  printf 'approved-recording' > "$repo/$RECORDING"
  printf 'approved-expectation' > "$repo/$EXPECTATION"
  printf 'approved-manifest' > "$repo/$MANIFEST"
  printf 'approved-library' > "$repo/$LIBRARY"
  printf 'approved-header' > "$repo/$HEADER"
  printf 'approved-profile' > "$repo/$PROFILE"
  printf 'approved-runner' > "$repo/$PREFIX/bin/superfriendo-run"
  chmod +x "$repo/$PREFIX/bin/superfriendo-run" || { synthetic_snapshot_cleanup; return 2; }
  mkdir -p "$repo/build/check" || { synthetic_snapshot_cleanup; return 2; }
  printf 'source-output-owned-by-caller' > "$repo/build/check/owner-marker" || {
    synthetic_snapshot_cleanup; return 2;
  }
  commit=$(git -C "$repo" rev-parse HEAD) || { synthetic_snapshot_cleanup; return 2; }
  tree_status=$(cd "$repo" && /bin/bash scripts/tree-hash.sh) || {
    synthetic_snapshot_cleanup; return 2;
  }
  tree=${tree_status%% *}
  content_hash=$(hash_file "$repo/$CONTENT") || { synthetic_snapshot_cleanup; return 2; }
  recording_hash=$(hash_file "$repo/$RECORDING") || { synthetic_snapshot_cleanup; return 2; }
  expectation_hash=$(hash_file "$repo/$EXPECTATION") || { synthetic_snapshot_cleanup; return 2; }
  profile_hash=$(hash_file "$repo/$PROFILE") || { synthetic_snapshot_cleanup; return 2; }
  printf 'build_id=synthetic\nsource_commit=%s\nsource_tree_sha256=%s\nfixture_content_sha256=%s\nprofile_sha256=%s\ncompiler=synthetic\ncmake_version=synthetic\ntarget=synthetic\nflags_sha256=%s\n' \
    "$commit" "$tree" "$content_hash" "$profile_hash" \
    6666666666666666666666666666666666666666666666666666666666666666 > "$repo/$IDENTITY"
  manifest_hash=$(hash_file "$repo/$MANIFEST") || { synthetic_snapshot_cleanup; return 2; }
  identity_hash=$(hash_file "$repo/$IDENTITY") || { synthetic_snapshot_cleanup; return 2; }
  runner_hash=$(hash_file "$repo/$PREFIX/bin/superfriendo-run") || { synthetic_snapshot_cleanup; return 2; }
  library_hash=$(hash_file "$repo/$LIBRARY") || { synthetic_snapshot_cleanup; return 2; }
  header_hash=$(hash_file "$repo/$HEADER") || { synthetic_snapshot_cleanup; return 2; }
  cat > "$temp/approval-source.tsv" <<APPROVAL_EOF
format=superfriendo-runtime-approval-v1
owner_reply=synthetic-only
approval_recorded_utc=2000-01-01T00:00:00Z
candidate_commit=$commit
candidate_tree_sha256=$tree
package_manifest_sha256=$manifest_hash
source_identity_sha256=$identity_hash
runner_sha256=$runner_hash
library_sha256=$library_hash
header_sha256=$header_hash
profile_sha256=$profile_hash
flags_sha256=6666666666666666666666666666666666666666666666666666666666666666
content_sha256=$content_hash
recording_sha256=$recording_hash
expectation_sha256=$expectation_hash
build_id=synthetic
APPROVAL_EOF
  lock_root=$(absolute_project_path "$RUNTIME_LOCK") || { synthetic_snapshot_cleanup; return 2; }
  mkdir -p "$lock_root" || { synthetic_snapshot_cleanup; return 2; }
  WINDOW_APPROVAL_SOURCE="$temp/approval-source.tsv"
  WINDOW_APPROVAL_SNAPSHOT="$lock_root/approval.tsv"
  cp "$WINDOW_APPROVAL_SOURCE" "$WINDOW_APPROVAL_SNAPSHOT" || {
    synthetic_snapshot_cleanup; return 2;
  }
  APPROVAL=$WINDOW_APPROVAL_SNAPSHOT
  WINDOW_APPROVAL_HASH=$(hash_file "$APPROVAL") || { synthetic_snapshot_cleanup; return 2; }
  helper_capture="$temp/pre-snapshot-tree-helper-fired"
  printf '#!/bin/bash\nprintf executed > "%s"\nexit 0\n' "$helper_capture" > "$repo/scripts/tree-hash.sh"
  chmod +x "$repo/scripts/tree-hash.sh" || { synthetic_snapshot_cleanup; return 2; }
  create_runtime_snapshot >/dev/null 2>&1
  result_rc=$?
  [ "$result_rc" != 0 ] && [ ! -e "$helper_capture" ] || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-pre-snapshot-helper'; return 1;
  }
  git -C "$repo" checkout --quiet -- scripts/tree-hash.sh || {
    synthetic_snapshot_cleanup; return 2;
  }
  create_runtime_snapshot || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-snapshot-create'; return 1;
  }
  check_out="$WINDOW_SNAPSHOT_ROOT/build/check"
  if [ ! -d "$check_out" ] || [ -L "$check_out" ] || [ -n "$(ls -A "$check_out")" ] ||
     [ ! -f "$repo/build/check/owner-marker" ] ||
     [ "$(cat "$repo/build/check/owner-marker")" != source-output-owned-by-caller ]; then
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-snapshot-check-output'; return 1;
  fi
  (
    cd "$WINDOW_SNAPSHOT_ROOT" || exit 1
    [ -d build/check ] && [ ! -L build/check ] || exit 1
    check_out=$(cd build/check && pwd -P) || exit 1
    [ -z "$(ls -A "$check_out")" ] || exit 1
    rm -rf "$check_out" || exit 1
    mkdir -p build/check/work build/check/synthetic-run/logs || exit 1
  ) || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-snapshot-check-output'; return 1;
  }
  [ -d "$check_out/work" ] && [ -d "$check_out/synthetic-run/logs" ] &&
    [ -f "$repo/build/check/owner-marker" ] &&
    [ "$(cat "$repo/build/check/owner-marker")" = source-output-owned-by-caller ] || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-snapshot-check-output-isolation'; return 1;
  }
  printf 'drifted-source' > "$repo/scripts/source-marker"
  printf 'drifted-content' > "$repo/$CONTENT"
  printf 'drifted-runner' > "$repo/$PREFIX/bin/superfriendo-run"
  printf '#!/bin/bash\nprintf "checkout-lane-budget\\n"\n' > "$repo/scripts/lane-budget.sh"
  printf 'run_row() { printf "checkout-run-row\\n" > "$SNAPSHOT_HELPER_CAPTURE"; RC=0; TIMEDOUT=0; }\n' \
    > "$repo/scripts/lib/run-row.sh"
  snapshot_bindings_current || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-original-path-drift'; return 1;
  }
  snapshot_bindings_current || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-helper-snapshot-binding'; return 1;
  }
  helper_capture="$temp/helper-capture.txt"
  lane_output=$(/bin/bash "$WINDOW_SNAPSHOT_ROOT/scripts/lane-budget.sh") || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-lane-budget-snapshot-execution'; return 1;
  }
  SNAPSHOT_HELPER_CAPTURE=$helper_capture
  snapshot_bindings_current || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-run-row-snapshot-binding'; return 1;
  }
  . "$WINDOW_SNAPSHOT_ROOT/scripts/lib/run-row.sh"
  run_row 1 "$temp/run-row.log" synthetic
  printf 'snapshot-lane-budget\nsnapshot-run-row\n' > "$temp/helper-expected.txt"
  printf '%s\n' "$lane_output" > "$temp/helper-actual.txt"
  cat "$helper_capture" >> "$temp/helper-actual.txt"
  if ! cmp -s "$temp/helper-expected.txt" "$temp/helper-actual.txt"; then
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-checkout-helper-executed'; return 1
  fi
  capture="$temp/capture.txt"
  expected="$temp/expected.txt"
  (cd "$WINDOW_SNAPSHOT_ROOT" && /bin/bash scripts/proof.sh "$capture") || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-snapshot-execution'; return 1;
  }
  printf 'approved-source|approved-content|approved-runner' > "$expected"
  if ! cmp -s "$expected" "$capture"; then
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-approved-snapshot-bytes'; return 1
  fi
  helper_capture="$temp/mutable-tree-helper-fired"
  printf '#!/bin/bash\nprintf executed > "%s"\nexit 0\n' "$helper_capture" > "$repo/scripts/tree-hash.sh"
  chmod +x "$repo/scripts/tree-hash.sh" || { synthetic_snapshot_cleanup; return 2; }
  source_binding_ok >/dev/null 2>&1
  result_rc=$?
  [ "$result_rc" != 0 ] && [ ! -e "$helper_capture" ] || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-mutable-tree-helper'; return 1;
  }
  snapshot_bindings_current || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-approved-tree-helper'; return 1;
  }
  chmod u+w "$WINDOW_SNAPSHOT_ROOT/scripts/source-marker" || {
    synthetic_snapshot_cleanup; return 2;
  }
  printf 'tampered-snapshot-source' > "$WINDOW_SNAPSHOT_ROOT/scripts/source-marker"
  snapshot_bindings_current >/dev/null 2>&1
  result_rc=$?
  [ "$result_rc" != 0 ] || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-snapshot-source-drift'; return 1;
  }
  printf 'approved-source' > "$WINDOW_SNAPSHOT_ROOT/scripts/source-marker"
  chmod a-w "$WINDOW_SNAPSHOT_ROOT/scripts/source-marker" || {
    synthetic_snapshot_cleanup; return 2;
  }
  snapshot_bindings_current || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-snapshot-source-restore'; return 1;
  }
  chmod u+w "$WINDOW_SNAPSHOT_ROOT/$CONTENT" || { synthetic_snapshot_cleanup; return 2; }
  printf 'tampered-snapshot-package' > "$WINDOW_SNAPSHOT_ROOT/$CONTENT"
  snapshot_bindings_current >/dev/null 2>&1
  result_rc=$?
  [ "$result_rc" != 0 ] || {
    synthetic_snapshot_cleanup; echo 'FAIL-REASON: runtime.control-snapshot-package-drift'; return 1;
  }
  synthetic_snapshot_cleanup || {
    echo 'FAIL-REASON: runtime.control-snapshot-cleanup'; return 1;
  }
  echo 'runtime-snapshot-control: source/package/helper path drift is isolated and snapshot source/package drift is refused'
}

synthetic_evidence_cleanup() {
  rm -rf "$temp"
  EVIDENCE=$saved_evidence
  CONSUMED=$saved_consumed
  RUNTIME_LOCK=$saved_lock
  APPROVAL=$saved_approval
  WINDOW_APPROVAL_SOURCE=$saved_window_source
}

synthetic_evidence_control() {
  local temp saved_evidence saved_consumed saved_lock saved_approval saved_window_source target reason rc
  temp=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-phase4-evidence.XXXXXX") || return 2
  temp=$(cd "$temp" && pwd -P) || return 2
  saved_evidence=$EVIDENCE
  saved_consumed=$CONSUMED
  saved_lock=$RUNTIME_LOCK
  saved_approval=$APPROVAL
  saved_window_source=$WINDOW_APPROVAL_SOURCE
  target="$temp/outside"
  mkdir -p "$target" || { synthetic_evidence_cleanup; return 2; }
  printf 'protected\n' > "$target/keep.txt"
  ln -s "$target" "$temp/evidence-link" || { synthetic_evidence_cleanup; return 2; }
  EVIDENCE="$temp/evidence-link"
  CONSUMED="$EVIDENCE/consumption.tsv"
  RUNTIME_LOCK="$EVIDENCE/.runtime-lock"
  APPROVAL="$EVIDENCE/approval.tsv"
  WINDOW_APPROVAL_SOURCE=$APPROVAL
  reason=$(begin_window required synthetic-directory-symlink 2>&1)
  rc=$?
  if [ "$rc" = 0 ] || [ "$reason" != 'REFUSED: runtime.evidence-path' ] ||
     [ -e "$RUNTIME_LOCK" ] || [ -e "$CONSUMED" ]; then
    synthetic_evidence_cleanup; echo 'FAIL-REASON: runtime.control-evidence-directory-symlink'; return 1;
  fi
  [ "$(cat "$target/keep.txt")" = protected ] || {
    synthetic_evidence_cleanup; echo 'FAIL-REASON: runtime.control-evidence-directory-write'; return 1;
  }
  EVIDENCE="$temp/evidence"
  CONSUMED="$EVIDENCE/consumption.tsv"
  RUNTIME_LOCK="$EVIDENCE/.runtime-lock"
  APPROVAL="$EVIDENCE/approval.tsv"
  WINDOW_APPROVAL_SOURCE=$APPROVAL
  mkdir "$EVIDENCE" || { synthetic_evidence_cleanup; return 2; }
  ln -s "$target/keep.txt" "$EVIDENCE/required.log" || {
    synthetic_evidence_cleanup; return 2;
  }
  reason=$(begin_window required synthetic-output-symlink 2>&1)
  rc=$?
  if [ "$rc" = 0 ] || [ "$reason" != 'REFUSED: runtime.evidence-output-path' ] ||
     [ -e "$RUNTIME_LOCK" ] || [ -e "$CONSUMED" ]; then
    synthetic_evidence_cleanup; echo 'FAIL-REASON: runtime.control-evidence-output-symlink'; return 1;
  fi
  [ "$(cat "$target/keep.txt")" = protected ] || {
    synthetic_evidence_cleanup; echo 'FAIL-REASON: runtime.control-evidence-output-write'; return 1;
  }
  synthetic_evidence_cleanup
  echo 'runtime-evidence-control: symlinked evidence directories and output files are refused without outside writes'
}

synthetic_window_cleanup() {
  release_runtime_lock
  rm -rf "$temp"
  APPROVAL=$saved_approval
  EVIDENCE=$saved_evidence
  CONSUMED=$saved_consumed
  RUNTIME_LOCK=$saved_lock
  WINDOW_APPROVAL_SOURCE=$saved_window_source
  WINDOW_APPROVAL_SNAPSHOT=$saved_window_snapshot
  WINDOW_APPROVAL_HASH=$saved_window_hash
  WINDOW_SNAPSHOT_ROOT=$saved_window_root
}

synthetic_window_control() {
  local temp saved_approval saved_evidence saved_consumed saved_lock
  local saved_window_source saved_window_snapshot saved_window_hash saved_window_root reason rc expected_hash
  temp=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-phase4-window.XXXXXX") || return 2
  temp=$(cd "$temp" && pwd -P) || return 2
  saved_approval=$APPROVAL
  saved_evidence=$EVIDENCE
  saved_consumed=$CONSUMED
  saved_lock=$RUNTIME_LOCK
  saved_window_source=$WINDOW_APPROVAL_SOURCE
  saved_window_snapshot=$WINDOW_APPROVAL_SNAPSHOT
  saved_window_hash=$WINDOW_APPROVAL_HASH
  saved_window_root=$WINDOW_SNAPSHOT_ROOT
  WINDOW_SNAPSHOT_ROOT=
  EVIDENCE="$temp/evidence"
  CONSUMED="$EVIDENCE/consumption.tsv"
  RUNTIME_LOCK="$EVIDENCE/.runtime-lock"
  APPROVAL="$temp/approval.tsv"
  mkdir -p "$EVIDENCE" || { synthetic_window_cleanup; return 2; }
  cat > "$APPROVAL" <<'APPROVAL_EOF'
format=superfriendo-runtime-approval-v1
owner_reply=synthetic-only
approval_recorded_utc=2000-01-01T00:00:00Z
candidate_tree_sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
package_manifest_sha256=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb
source_identity_sha256=cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc
runner_sha256=dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd
library_sha256=eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee
header_sha256=ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff
profile_sha256=1111111111111111111111111111111111111111111111111111111111111111
flags_sha256=2222222222222222222222222222222222222222222222222222222222222222
content_sha256=3333333333333333333333333333333333333333333333333333333333333333
recording_sha256=4444444444444444444444444444444444444444444444444444444444444444
expectation_sha256=5555555555555555555555555555555555555555555555555555555555555555
required_runs=1
approve_required=yes
APPROVAL_EOF
  cp "$APPROVAL" "$temp/approval-original.tsv" || { synthetic_window_cleanup; return 2; }
  SYNTHETIC_SOURCE_BINDING=current
  SYNTHETIC_ARTIFACT_BINDING=current
  source_binding_ok() {
    [ -d "$RUNTIME_LOCK" ] && [ "$APPROVAL" = "$WINDOW_APPROVAL_SNAPSHOT" ] &&
      [ "$SYNTHETIC_SOURCE_BINDING" = current ]
  }
  artifact_binding_ok() { [ "$SYNTHETIC_ARTIFACT_BINDING" = current ]; }
  host_binding_ok() { return 0; }
  create_runtime_snapshot() { return 0; }
  snapshot_bindings_current() { return 0; }
  create_runtime_snapshot() {
    WINDOW_SNAPSHOT_ROOT="$(absolute_project_path "$RUNTIME_LOCK")/candidate-package-$WINDOW_APPROVAL_HASH"
    mkdir -p "$WINDOW_SNAPSHOT_ROOT/.git"
  }
  snapshot_bindings_current() { [ "${SYNTHETIC_SNAPSHOT_BINDING:-current}" = current ]; }
  expected_hash=$(hash_file "$APPROVAL") || { synthetic_window_cleanup; return 2; }

  APPROVAL="$temp/missing.tsv"
  begin_window required synthetic-missing > "$temp/missing-result.txt" 2>&1
  rc=$?
  reason=$(cat "$temp/missing-result.txt")
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.approval-missing' ] &&
    [ ! -e "$RUNTIME_LOCK" ] || {
      synthetic_window_cleanup; echo 'FAIL-REASON: runtime.control-lock-before-missing-validation'; return 1;
    }
  APPROVAL="$temp/approval.tsv"
  begin_window required synthetic-start > "$temp/start-result.txt" 2>&1
  rc=$?
  if [ "$rc" != 0 ] || [ ! -d "$RUNTIME_LOCK" ] ||
     [ "$WINDOW_APPROVAL_HASH" != "$expected_hash" ] ||
     ! awk -F '\t' -v wanted="$expected_hash" \
       '$1 == "required" && $2 == "synthetic-start" && $3 == "started" && $4 == wanted { found=1 } END { exit !found }' \
       "$CONSUMED"; then
    reason=$(cat "$temp/start-result.txt")
    synthetic_window_cleanup; echo "FAIL-REASON: runtime.control-snapshot-start $reason"; return 1
  fi
  window_bindings_current required > "$temp/current-result.txt" 2>&1
  rc=$?
  [ "$rc" = 0 ] || {
    reason=$(cat "$temp/current-result.txt")
    synthetic_window_cleanup; echo "FAIL-REASON: runtime.control-current-binding $reason"; return 1;
  }
  SYNTHETIC_SOURCE_BINDING=changed
  window_bindings_current required > "$temp/identity-result.txt" 2>&1
  rc=$?
  reason=$(cat "$temp/identity-result.txt")
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.candidate-binding' ] || {
    synthetic_window_cleanup; echo 'FAIL-REASON: runtime.control-identity-drift'; return 1;
  }
  SYNTHETIC_SOURCE_BINDING=current
  SYNTHETIC_ARTIFACT_BINDING=changed
  window_bindings_current required > "$temp/artifact-result.txt" 2>&1
  rc=$?
  reason=$(cat "$temp/artifact-result.txt")
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.artifact-binding' ] || {
    synthetic_window_cleanup; echo 'FAIL-REASON: runtime.control-artifact-drift'; return 1;
  }
  SYNTHETIC_ARTIFACT_BINDING=current
  printf 'changed=yes\n' >> "$WINDOW_APPROVAL_SOURCE"
  window_bindings_current required > "$temp/approval-change-result.txt" 2>&1
  rc=$?
  reason=$(cat "$temp/approval-change-result.txt")
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.approval-changed' ] || {
    synthetic_window_cleanup; echo "FAIL-REASON: runtime.control-approval-drift: $reason"; return 1;
  }
  cp "$temp/approval-original.tsv" "$WINDOW_APPROVAL_SOURCE" || { synthetic_window_cleanup; return 2; }
  printf 'changed=yes\n' >> "$WINDOW_APPROVAL_SNAPSHOT"
  window_bindings_current required > "$temp/snapshot-change-result.txt" 2>&1
  rc=$?
  reason=$(cat "$temp/snapshot-change-result.txt")
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.approval-snapshot-changed' ] || {
    synthetic_window_cleanup; echo 'FAIL-REASON: runtime.control-snapshot-drift'; return 1;
  }
  SYNTHETIC_SOURCE_BINDING=changed
  finish_window required synthetic identity-changed
  if ! awk -F '\t' -v wanted="$expected_hash" \
    'NR > 1 { n++; if ($4 != wanted) mismatch=1 } END { exit !(n == 2 && mismatch != 1) }' "$CONSUMED"; then
    synthetic_window_cleanup; echo 'FAIL-REASON: runtime.control-approved-hash-receipt'; return 1
  fi
  SYNTHETIC_SOURCE_BINDING=current
  begin_window required synthetic-reuse > "$temp/reuse-result.txt" 2>&1
  rc=$?
  reason=$(cat "$temp/reuse-result.txt")
  [ "$rc" != 0 ] && [ "$reason" = 'REFUSED: runtime.window-consumed required' ] &&
    [ ! -e "$RUNTIME_LOCK" ] || {
      synthetic_window_cleanup; echo 'FAIL-REASON: runtime.control-consumed-window-reuse'; return 1;
    }
  synthetic_window_cleanup
  echo 'runtime-window-control: lock, exact approval snapshot, source/artifact identity and single-use receipt pass'
}

run_required() {
  local out uptime_file rc budget_rc identity_rc reason
  begin_window required 1/1 || return 2
  out=$(absolute_project_path "$EVIDENCE/required.log") || return 2
  uptime_file=$(absolute_project_path "$EVIDENCE/uptime.before") || return 2
  uptime > "$uptime_file" 2>&1 || { finish_window required 1/1 setup-failed; return 2; }
  reason=$(window_bindings_current required 2>&1)
  rc=$?
  [ "$rc" = 0 ] || {
    finish_window required 1/1 pre-execution-refused
    echo "$reason"
    return 2
  }
  cd "$WINDOW_SNAPSHOT_ROOT" || { finish_window required 1/1 snapshot-unavailable; return 2; }
  CMAKE_BUILD_PARALLEL_LEVEL=4 /usr/bin/time -p /bin/bash scripts/check.sh --lane required --require-clean > "$out" 2>&1
  rc=$?
  cd "$ROOT" || { finish_window required 1/1 checkout-unavailable; return 2; }
  cat "$out"
  reason=$(window_bindings_current required 2>&1)
  identity_rc=$?
  [ "$identity_rc" = 0 ] || {
    finish_window required 1/1 helper-pre-execution-refused
    echo "$reason"
    return 1
  }
  /bin/bash "$WINDOW_SNAPSHOT_ROOT/scripts/lane-budget.sh" --plan 03-14 --from-log "$out" --uptime-from "$uptime_file"
  budget_rc=$?
  reason=$(window_bindings_current required 2>&1)
  identity_rc=$?
  if [ "$identity_rc" != 0 ]; then echo "FAIL-REASON: runtime.identity-changed-after-run: $reason"; fi
  finish_window required 1/1 "exit=$rc,budget_exit=$budget_rc,identity_exit=$identity_rc" || identity_rc=1
  [ "$rc" = 0 ] && [ "$budget_rc" = 0 ] && [ "$identity_rc" = 0 ]
}

run_throughput() {
  local sample runner runner_cmd log host_log sample_rc timeout_rc start total allowance remaining reason identity_rc original_pwd
  begin_window throughput 3-samples || return 2
  for path in "$WINDOW_SNAPSHOT_ROOT/$CONTENT" "$WINDOW_SNAPSHOT_ROOT/$RECORDING" \
    "$WINDOW_SNAPSHOT_ROOT/$EXPECTATION" "$WINDOW_SNAPSHOT_ROOT/$PROFILE" \
    "$WINDOW_SNAPSHOT_ROOT/$MANIFEST" "$WINDOW_SNAPSHOT_ROOT/$PREFIX/bin/superfriendo-run"; do
    [ -f "$path" ] || {
      finish_window throughput 0/3 setup-failed
      echo "ENV: throughput input missing: $path" >&2
      return 2
    }
  done
  sample=1
  total=0
  runner="$WINDOW_SNAPSHOT_ROOT/$PREFIX/bin/superfriendo-run"
  while [ "$sample" -le 3 ]; do
    command_from_argv "$runner" --measure-throughput --package-manifest "$WINDOW_SNAPSHOT_ROOT/$MANIFEST" \
      --content "$WINDOW_SNAPSHOT_ROOT/$CONTENT" --recording "$WINDOW_SNAPSHOT_ROOT/$RECORDING" \
      --expect "$WINDOW_SNAPSHOT_ROOT/$EXPECTATION" \
      --profile s0-ntsc-lorom
    runner_cmd=$RUNNER_COMMAND
    log=$(absolute_project_path "$EVIDENCE/throughput-$sample.log") || {
      finish_window throughput "$sample/3" setup-failed; return 2;
    }
    host_log=$(absolute_project_path "$EVIDENCE/host-throughput-$sample.txt") || {
      finish_window throughput "$sample/3" setup-failed; return 2;
    }
    {
      echo "sample=$sample"
      echo "host_os=$(host_os)"
      echo "host_arch=$(host_arch)"
      echo "host_model=$(host_model)"
      echo "host_cpu_count=$(host_cpus)"
      uptime 2>&1
    } > "$host_log" || {
      finish_window throughput "$sample/3" setup-failed; return 2;
    }
    printf 'throughput\t%s/3\tstarted\t%s\n' "$sample" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED" || {
      finish_window throughput "$sample/3" receipt-failed; return 2;
    }
    start=$SECONDS
    reason=$(window_bindings_current throughput 2>&1)
    identity_rc=$?
    [ "$identity_rc" = 0 ] || {
      printf 'throughput\t%s/3\tfailed-pre-execution\t%s\n' "$sample" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
      finish_window throughput "$sample/3" pre-execution-refused
      echo "$reason"
      return 1
    }
    . "$WINDOW_SNAPSHOT_ROOT/scripts/lib/run-row.sh"
    MARK=$(absolute_project_path "$EVIDENCE/timeout-mark") || {
      finish_window throughput "$sample/3" setup-failed; return 2;
    }
    remaining=$((180 - total))
    allowance=60
    [ "$remaining" -ge "$allowance" ] || allowance=$remaining
    [ "$allowance" -gt 0 ] || { finish_window throughput "$sample/3" total-timeout; return 1; }
    reason=$(window_bindings_current throughput 2>&1)
    identity_rc=$?
    [ "$identity_rc" = 0 ] || {
      printf 'throughput\t%s/3\tfailed-pre-execution\t%s\n' "$sample" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
      finish_window throughput "$sample/3" pre-execution-refused
      echo "$reason"
      return 1
    }
    original_pwd=$PWD
    cd "$WINDOW_SNAPSHOT_ROOT" || {
      printf 'throughput\t%s/3\tfailed-pre-execution\t%s\n' "$sample" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
      finish_window throughput "$sample/3" snapshot-unavailable
      return 1
    }
    run_row "$allowance" "$log" "$runner_cmd"
    sample_rc=$RC
    timeout_rc=$TIMEDOUT
    cd "$original_pwd" || {
      printf 'throughput\t%s/3\tfailed-identity\t%s\n' "$sample" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
      finish_window throughput "$sample/3" checkout-unavailable
      return 1
    }
    total=$((total + SECONDS - start))
    reason=$(window_bindings_current throughput 2>&1)
    identity_rc=$?
    [ "$identity_rc" = 0 ] || {
      printf 'throughput\t%s/3\tfailed-identity\t%s\n' "$sample" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
      finish_window throughput "$sample/3" identity-changed
      echo "FAIL-REASON: runtime.identity-changed-after-sample: $reason"
      return 1
    }
    cat "$log"
    if [ "$sample_rc" != 0 ] || [ "$timeout_rc" != 0 ]; then
      printf 'throughput\t%s/3\tfailed-exit=%s-timeout=%s\t%s\n' \
        "$sample" "$sample_rc" "$timeout_rc" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
      finish_window throughput "$sample/3" "failed-exit=$sample_rc-timeout=$timeout_rc"
      echo 'STOP: throughput window consumed; no retries or remaining samples after a failed sample'
      return 1
    fi
    sample_record_ok "$log" || {
      printf 'throughput\t%s/3\tfailed-record\t%s\n' "$sample" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
      finish_window throughput "$sample/3" failed-record
      echo 'FAIL-REASON: runtime.throughput-record'
      return 1
    }
    reason=$(window_bindings_current throughput 2>&1)
    identity_rc=$?
    [ "$identity_rc" = 0 ] || {
      printf 'throughput\t%s/3\tfailed-identity\t%s\n' "$sample" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
      finish_window throughput "$sample/3" identity-changed
      echo "FAIL-REASON: runtime.identity-changed-after-sample: $reason"
      return 1
    }
    printf 'throughput\t%s/3\tpass\t%s\n' "$sample" "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
    sample=$((sample + 1))
    [ "$total" -le 180 ] || {
      finish_window throughput "$sample/3" total-timeout
      echo 'FAIL-REASON: runtime.throughput-total-timeout'
      return 1
    }
  done
  reason=$(window_bindings_current throughput 2>&1)
  identity_rc=$?
  [ "$identity_rc" = 0 ] || {
    printf 'throughput\t3/3\tfailed-identity\t%s\n' "$WINDOW_APPROVAL_HASH" >> "$CONSUMED"
    finish_window throughput 3/3 identity-changed
    echo "FAIL-REASON: runtime.identity-changed-after-window: $reason"
    return 1
  }
  finish_window throughput 3/3 complete || return 1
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
