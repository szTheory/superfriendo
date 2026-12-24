#!/bin/bash
# Synthetic controls for the production audio expectation observer. No machine audio is run here.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
SCOPE_RECORD=docs/decisions/phase7-audio-scope.md
PROFILE=profiles/s0-ntsc-lorom.profile
MUTANTS_TSV=checks/audio-stats-mutants.tsv

scope_record_error() {
  printf 'FAIL-REASON: audio.scope-owner %s\n' "$1" >&2
  return 1
}

validate_scope_record() {
  local record=$1 status decision owner_reply_date owner_reply profile_id profile_sha256 machine_audio_scope
  local observer_evidence actual_profile_sha256

  if [ ! -f "$record" ] || [ -L "$record" ]; then
    scope_record_error 'the actual owner reply record is absent'
    return 1
  fi
  status=$(sed -n 's/^status: //p' "$record")
  decision=$(sed -n 's/^decision: //p' "$record")
  owner_reply_date=$(sed -n 's/^owner_reply_date: //p' "$record")
  owner_reply=$(sed -n 's/^owner_reply: //p' "$record")
  profile_id=$(sed -n 's/^profile_id: //p' "$record")
  profile_sha256=$(sed -n 's/^profile_sha256: //p' "$record")
  machine_audio_scope=$(sed -n 's/^machine_audio_scope: //p' "$record")
  observer_evidence=$(sed -n 's/^observer_evidence: //p' "$record")

  [ "$status" = confirmed ] || {
    scope_record_error 'the record is absent or pending an actual owner reply'
    return 1
  }
  case "$decision" in
    observer-only|keep-machine-open) ;;
    *) scope_record_error 'the decision does not match a bounded RUN-04 option'; return 1 ;;
  esac
  printf '%s\n' "$owner_reply_date" | grep -Eq '^[0-9]{4}-[0-9]{2}-[0-9]{2}$' || {
    scope_record_error 'the record has no actual reply date'
    return 1
  }
  case "$owner_reply" in
    ''|pending|none|'[pending]'|'"pending"'|TODO*)
      scope_record_error 'the record has no attributable owner reply text'
      return 1
      ;;
  esac
  [ "$profile_id" = s0-ntsc-lorom ] && [ -f "$PROFILE" ] && \
    grep -Fxq 'hardware_revision=model-not-qualified' "$PROFILE" && \
    grep -Fxq 'ipl_source=clean-room-original;g9-option-a;ipl-fidelity-not-hardware;no-nintendo-bytes' "$PROFILE" && \
    grep -Fxq 'apu_shortcut=none;spc700-dsp-model-native-32khz;no-hardware-audio-claim' "$PROFILE" || {
      scope_record_error 'the confirmed integrated APU model scope changed'
      return 1
    }
  [ "$machine_audio_scope" = dsp-model-native-32khz-no-hardware-audio-claim ] || {
    scope_record_error 'the decision record overstates machine audio evidence'
    return 1
  }
  case "$observer_evidence" in
    ''|pending|none|TODO*) scope_record_error 'the decision is not bound to observer evidence'; return 1 ;;
    *audio-observer*) ;;
    *) scope_record_error 'the evidence reference does not name the audio observer'; return 1 ;;
  esac

  if command -v shasum >/dev/null 2>&1; then
    actual_profile_sha256=$(shasum -a 256 "$PROFILE" | awk '{print $1}') || return 2
  elif command -v sha256sum >/dev/null 2>&1; then
    actual_profile_sha256=$(sha256sum "$PROFILE" | awk '{print $1}') || return 2
  else
    echo 'ENV: no SHA-256 tool for the scope record profile binding' >&2
    return 2
  fi
  [ "$profile_sha256" = "$actual_profile_sha256" ] || {
    scope_record_error 'the decision is bound to a different S0 profile revision'
    return 1
  }
  return 0
}

MODE=${1:---selftest}
[ "$#" -le 1 ] || { echo 'usage: audio-observer.sh [--selftest|--control|--scope-record-check]' >&2; exit 2; }
case "$MODE" in
  --scope-record-check)
    validate_scope_record "$SCOPE_RECORD" || exit $?
    echo 'audio-observer: actual owner scope record is bound to the unchanged integrated APU model'
    exit 0
    ;;
  --selftest|--control) ;;
  *) echo 'usage: audio-observer.sh [--selftest|--control|--scope-record-check]' >&2; exit 2 ;;
esac

CHECK_OUT=${CHECK_OUT:-build/check/work}
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BUILD="$CHECK_OUT/consumer-build"
BIN="$BUILD/superfriendo-audio-observer"
REUSE_CURRENT_PREREQUISITES=0

current_row_pass() {
  [ -n "${CHECK_RUN_ID:-}" ] && [ -f "${CHECK_RESULTS:-}" ] && \
    awk -F '\t' -v run="$CHECK_RUN_ID" -v id="$1" \
      '$1 == run && $2 == id && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
       END { exit !found }' "$CHECK_RESULTS"
}

prepare_observer() {
  if [ -n "${CHECK_RUN_ID:-}" ] && [ -n "${CHECK_TREE_SHA256:-}" ] && current_row_pass build-relocate; then
    local tree
    tree=$(/bin/bash scripts/tree-hash.sh) || return 2
    if [ "${tree%% *}" = "$CHECK_TREE_SHA256" ] && [ -d "$CHECK_OUT/prefix-moved" ] && \
       [ -f "$BUILD/CMakeCache.txt" ] && [ -f "$BUILD/imported-location.txt" ] && \
       [ "$(cat "$BUILD/imported-location.txt")" = "$CHECK_OUT/prefix-moved/lib/libsuperfriendo.a" ]; then
      REUSE_CURRENT_PREREQUISITES=1
    fi
  fi

  if [ "$REUSE_CURRENT_PREREQUISITES" = 0 ]; then
    CHECK_OUT="$CHECK_OUT" /bin/bash checks/gen-l0-repro.sh || return $?
    CHECK_OUT="$CHECK_OUT" /bin/bash checks/build-relocate.sh || return $?
  fi
  [ -x "$BIN" ] || { echo "ENV: $BIN is missing after moved-consumer configuration" >&2; return 2; }
  if ! cmake --build "$BUILD" --target superfriendo-audio-observer > "$CHECK_OUT/audio-observer-build.log" 2>&1; then
    tail -n 25 "$CHECK_OUT/audio-observer-build.log" >&2
    echo 'FAIL-REASON: audio.observer the observer test target did not build' >&2
    return 1
  fi
  return 0
}

expected_cases() {
  printf '%s\n' \
    'audio-observer.clean-signal' \
    'audio-observer.equal-count-silence' \
    'audio-observer.constant-nonzero-stuck' \
    'audio-observer.missing-chunk' \
    'audio-observer.null-descriptor-refused' \
    'audio-observer.null-nonzero-payload-refused' \
    'audio-observer.malformed-format-refused' \
    'audio-observer.malformed-channels-refused' \
    'audio-observer.misaligned-payload-refused' \
    'audio-observer.truncated-payload-refused' \
    'audio-observer.wrong-descriptor-count-refused' \
    'audio-observer.zero-null-valid-but-not-signal' \
    'audio-observer.sample-total-overflow-refused' \
    'audio-observer.nonzero-total-overflow-refused' \
    'audio-observer.chunk-total-overflow-refused' \
    'audio-observer.repeated-index-refused' \
    'audio-observer.audio-stats.changing' \
    'audio-observer.audio-stats.constant' \
    'audio-observer.audio-stats.silent' \
    'audio-observer.audio-stats.dc' \
    'audio-observer.audio-stats.clip-negative-rail' \
    'audio-observer.audio-stats.clip-positive-only' \
    'audio-observer.audio-stats.right-only-change' \
    'audio-observer.audio-stats.chunk-boundary' \
    'audio-observer.audio-stats.wrong-dc-offset' \
    'audio-observer.audio-stats.wrong-clip-fraction' \
    'audio-observer.audio-stats.wrong-nonuniform' \
    'audio-observer.audio-stats.wrong-rms' \
    'audio-observer.audio-stats.wrong-peak'
}

validate_observer_output() {
  local output=$1 actual_cases case_count
  actual_cases=$(printf '%s\n' "$output" | awk '/^(ok|not ok) [0-9]+ - / {
    sub(/^(ok|not ok) [0-9]+ - /, "")
    print
  }')
  case_count=$(printf '%s\n' "$output" | awk '/^(ok|not ok) [0-9]+ - / { count += 1 } END { print count + 0 }')
  if [ "$actual_cases" != "$(expected_cases)" ] || [ "$case_count" != 29 ] || \
     ! printf '%s\n' "$output" | grep -Fqx '1..29' || printf '%s\n' "$output" | grep -q '^not ok '; then
    echo 'FAIL-REASON: audio.observer missing, extra, reordered or failing named signal case' >&2
    return 1
  fi
  printf '%s\n' "$output" | grep -Fqx '# ASSERT-OK signal-nonzero' || {
    echo 'FAIL-REASON: audio.observer clean signal assertion was not evaluated' >&2
    return 1
  }
  printf '%s\n' "$output" | grep -Fqx '# ASSERT-OK signal-distinct' || {
    echo 'FAIL-REASON: audio.observer clean distinct-value assertion was not evaluated' >&2
    return 1
  }
  return 0
}

bypass_was_detected() {
  local output=$1 exit_code=$2
  [ "$exit_code" = 1 ] && \
    printf '%s\n' "$output" | grep -Fqx 'not ok 1 - audio-observer.clean-signal' && \
    ! printf '%s\n' "$output" | grep -Fqx '# ASSERT-OK signal-nonzero' && \
    ! validate_observer_output "$output" >/dev/null 2>&1
}

scope_record_controls() {
  local control_dir absent_output pending_output
  control_dir=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-audio-scope.XXXXXX") || return 2
  if validate_scope_record "$control_dir/absent.md" > "$control_dir/absent.out" 2>&1; then
    rm -rf "$control_dir"
    echo 'FAIL-REASON: audio.observer absent scope record was accepted' >&2
    return 1
  fi
  absent_output=$(cat "$control_dir/absent.out")
  if ! printf '%s\n' "$absent_output" | grep -Fq 'FAIL-REASON: audio.scope-owner'; then
    rm -rf "$control_dir"
    echo 'FAIL-REASON: audio.observer absent scope refusal had the wrong reason' >&2
    return 1
  fi
  printf '%s\n' \
    'status: pending' \
    'decision: observer-only' \
    'owner_reply_date: pending' \
    'owner_reply: pending' \
    'profile_id: s0-ntsc-lorom' \
    'profile_sha256: synthetic-no-authority' \
    'machine_audio_scope: dsp-model-native-32khz-no-hardware-audio-claim' \
    'observer_evidence: synthetic audio-observer control only; no owner authority' \
    > "$control_dir/pending.md"
  if validate_scope_record "$control_dir/pending.md" > "$control_dir/pending.out" 2>&1; then
    rm -rf "$control_dir"
    echo 'FAIL-REASON: audio.observer pending scope record was accepted' >&2
    return 1
  fi
  pending_output=$(cat "$control_dir/pending.out")
  if ! printf '%s\n' "$pending_output" | grep -Fq 'FAIL-REASON: audio.scope-owner'; then
    rm -rf "$control_dir"
    echo 'FAIL-REASON: audio.observer pending scope refusal had the wrong reason' >&2
    return 1
  fi
  rm -rf "$control_dir"
  echo 'audio-observer: absent and pending scope controls rejected (synthetic fixtures; no owner authority)'
  return 0
}

# ---- audio-stats mutant sweep (one row of checks/audio-stats-mutants.tsv, built plain in a temp directory) ----
known_audio_stats_scenarios() {
  printf '%s\n' \
    'audio-stats.changing' \
    'audio-stats.constant' \
    'audio-stats.silent' \
    'audio-stats.dc' \
    'audio-stats.clip-negative-rail' \
    'audio-stats.clip-positive-only' \
    'audio-stats.right-only-change' \
    'audio-stats.chunk-boundary' \
    'audio-stats.wrong-dc-offset' \
    'audio-stats.wrong-clip-fraction' \
    'audio-stats.wrong-nonuniform' \
    'audio-stats.wrong-rms' \
    'audio-stats.wrong-peak'
}

count_occurrences() {  # count_occurrences FILE TEXT : exact, literal
  awk -v old="$2" 'BEGIN { n = 0 } { s = $0; while ((i = index(s, old)) > 0) { n++; s = substr(s, i + length(old)) } } END { print n }' "$1"
}

apply_edit() {  # apply_edit FILE OLD NEW : exactly one occurrence of OLD else ENV; the file must change
  local n
  n=$(count_occurrences "$1" "$2") || exit 2
  [ "$n" = 1 ] || { echo "ENV: edit text found $n times in ${1##*/} (the source drifted): $2" >&2; exit 2; }
  awk -v old="$2" -v new="$3" '{ i = index($0, old); if (i > 0) print substr($0, 1, i - 1) new substr($0, i + length(old)); else print $0 }' "$1" > "$1.new" || exit 2
  if cmp -s "$1" "$1.new"; then rm -f "$1.new"; return 1; fi
  mv "$1.new" "$1" || exit 2
}

sorted_set() {  # sorted_set LIST : a comma or space separated list as one sorted, space separated line
  printf '%s\n' "$1" | tr ', ' '\n\n' | grep -v '^$' | sort | tr '\n' ' '
}

mutant_sweep() {
  local data_rows row id old new want n scenario clean_out clean_rc mut_out mut_rc fails got want_names prefixed
  VARROOT=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-audio-mutants.XXXXXX") || return 2
  trap 'rm -rf "$VARROOT"' EXIT

  data_rows=$(awk -F '\t' 'BEGIN { n = 0 } /^#/ { next } /^[[:space:]]*$/ { next } { n++ } END { print n + 0 }' "$MUTANTS_TSV") || return 2
  [ "$data_rows" = 1 ] || {
    echo "ENV: $MUTANTS_TSV must hold exactly one data row (found $data_rows)" >&2
    return 2
  }
  row=$(awk -F '\t' '/^#/ { next } /^[[:space:]]*$/ { next } { print; exit }' "$MUTANTS_TSV") || return 2
  IFS=$'\t' read -r id old new want <<< "$row"
  [ -n "$id" ] && [ -n "$old" ] && [ -n "$new" ] && [ -n "$want" ] || {
    echo 'ENV: the audio-stats mutant row needs four non-empty TAB-separated fields' >&2
    return 2
  }
  [ "$old" != "$new" ] || { echo 'ENV: the audio-stats mutant old and new text are identical' >&2; return 2; }
  n=$(count_occurrences consumer/audio_stats.c "$old") || return 2
  [ "$n" = 1 ] || {
    echo "ENV: the audio-stats mutant old text occurs $n times in consumer/audio_stats.c (expected exactly 1)" >&2
    return 2
  }
  for scenario in $(printf '%s\n' "$want" | tr ',' ' '); do
    known_audio_stats_scenarios | grep -Fqx "$scenario" || {
      echo "ENV: the audio-stats mutant declares an unknown scenario: $scenario" >&2
      return 2
    }
  done

  mkdir -p "$VARROOT/clean" "$VARROOT/mut" || return 2
  cp consumer/audio_stats.c consumer/audio_stats.h "$VARROOT/clean/" || return 2
  cp consumer/tests/audio-stats-selftest.c "$VARROOT/clean/" || return 2
  cp consumer/audio_stats.c consumer/audio_stats.h "$VARROOT/mut/" || return 2
  cp consumer/tests/audio-stats-selftest.c "$VARROOT/mut/" || return 2

  /usr/bin/cc -std=c17 -O0 -Wall -Wextra -fwrapv -DAUDIO_STATS_SELFTEST -I"$VARROOT/clean" \
    -o "$VARROOT/clean/driver" "$VARROOT/clean/audio-stats-selftest.c" "$VARROOT/clean/audio_stats.c" \
    > "$VARROOT/clean-build.log" 2>&1 || {
      tail -n 10 "$VARROOT/clean-build.log" >&2
      echo 'FAIL-REASON: audio.observer.mutant-build the clean audio-stats driver does not compile' >&2
      return 1
    }
  clean_out=$("$VARROOT/clean/driver" 2>&1); clean_rc=$?
  if [ "$clean_rc" != 0 ] || ! printf '%s\n' "$clean_out" | grep -Fqx '1..13' || \
     printf '%s\n' "$clean_out" | grep -q '^not ok '; then
    printf '%s\n' "$clean_out" >&2
    echo 'FAIL-REASON: audio.observer.mutant-build the clean audio-stats driver did not pass 13/13' >&2
    return 1
  fi

  apply_edit "$VARROOT/mut/audio_stats.c" "$old" "$new" || {
    echo 'FAIL-REASON: audio.observer.mutant-misapplied the edit did not change consumer/audio_stats.c' >&2
    return 1
  }
  /usr/bin/cc -std=c17 -O0 -Wall -Wextra -fwrapv -DAUDIO_STATS_SELFTEST -I"$VARROOT/mut" \
    -o "$VARROOT/mut/driver" "$VARROOT/mut/audio-stats-selftest.c" "$VARROOT/mut/audio_stats.c" \
    > "$VARROOT/mut-build.log" 2>&1 || {
      tail -n 10 "$VARROOT/mut-build.log" >&2
      echo 'FAIL-REASON: audio.observer.mutant-build the mutant audio-stats driver does not compile' >&2
      return 1
    }
  mut_out=$("$VARROOT/mut/driver" 2>&1); mut_rc=$?
  [ "$mut_rc" = 1 ] || {
    printf '%s\n' "$mut_out" >&2
    echo "FAIL-REASON: audio.observer.mutant-mismatch mutant $id exited $mut_rc instead of 1" >&2
    return 1
  }
  fails=$(printf '%s\n' "$mut_out" | awk '/^not ok [0-9]+ - / { sub(/^not ok [0-9]+ - /, ""); print }')
  got=$(sorted_set "$fails")
  prefixed=$(printf '%s\n' "$want" | tr ',' '\n' | sed '/^$/d; s/^/audio-observer./')
  want_names=$(sorted_set "$prefixed")
  if [ "$got" != "$want_names" ]; then
    echo "FAIL-REASON: audio.observer.mutant-mismatch mutant $id failed '$got' but declared '$want_names'" >&2
    return 1
  fi
  echo "audio-observer: mutant $id failed exactly $want"
  return 0
}

prepare_observer || exit $?

if [ "$MODE" = --selftest ]; then
  out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --selftest 2>&1)
  rc=$?
  printf '%s\n' "$out"
  [ "$rc" = 0 ] || { echo 'FAIL-REASON: audio.observer synthetic observer cases failed' >&2; exit 1; }
  validate_observer_output "$out" || exit 1
  bypass_out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --bypass-evaluator 2>&1)
  bypass_rc=$?
  bypass_was_detected "$bypass_out" "$bypass_rc" || {
    echo 'FAIL-REASON: audio.observer evaluator-bypass control did not detect the mutation' >&2
    exit 1
  }
  echo 'audio-observer: evaluator-bypass control detected as expected'
  scope_record_controls || exit $?
  mutant_sweep || exit $?
  echo 'audio-observer: original synthetic signals passed through the production observer; machine audio is untested'
  exit 0
fi

clean_out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --selftest 2>&1)
clean_rc=$?
if [ "$clean_rc" != 0 ] || ! validate_observer_output "$clean_out"; then
  echo 'CONTROL-FAILED: clean observer prerequisite did not pass' >&2
  exit 0
fi

bypass_out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --bypass-evaluator 2>&1)
bypass_rc=$?
bypass_was_detected "$bypass_out" "$bypass_rc"
if [ "$?" = 0 ]; then
  echo 'FAIL-REASON: audio.observer the clean signal assertion detected an evaluator bypass' >&2
  exit 1
fi
echo 'CONTROL-FAILED: evaluator bypass was not detected' >&2
exit 0
