#!/bin/bash
# Structural and fail-closed gate for the Phase 3 S0 candidate profile.
# Usage: s0-profile.sh [--ready | --confirmed | --control]
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

MODE=pending
case "${1:-}" in
  "") ;;
  --ready) MODE=ready ;;
  --confirmed) MODE=confirmed ;;
  --control) MODE=control ;;
  *) echo 'usage: s0-profile.sh [--ready | --confirmed | --control]' >&2; exit 2 ;;
esac
PROFILE=profiles/s0-ntsc-lorom.profile
CLAIMS_DIR=${CHECK_CLAIMS_DIR:-claims}
REQUIRED='id status profile_scoped_claims owner_confirmed hardware_revision region region_timing scanline_master_clocks scanline_dots master_clocks_per_dot lines_per_frame visible_lines visible_start_line vblank_start_line short_line_policy field_line_variation frame_boundary c3_choice c3_evidence_status c3_evidence_ref cartridge_mapping enhancement_chips sram peripherals video_width video_height video_interlace ipl_source apu_shortcut power_on_ram power_on_phase beam_phase_mapping power_on_region_tags c4_timestamp_domain c4_input_order c4_capture_point c4_auto_poll_start_offset_master c4_auto_poll_busy_end_offset_master c4_busy_interval c4_auto_poll_repeat_rule c4_evidence_status c4_evidence_ref effect_time_offset same_timestamp_order nmi_acknowledgement irq_acknowledgement interrupt_priority nmi_irq_evidence_status nmi_irq_evidence_ref dma_accounting master_clock_hz_numerator master_clock_hz_denominator smp_clock_hz_numerator smp_clock_hz_denominator smp_master_ratio_numerator smp_master_ratio_denominator dsp_output_rate_hz_numerator dsp_output_rate_hz_denominator dsp_smp_ratio_numerator dsp_smp_ratio_denominator sample_numerator sample_denominator sample_epoch_master_clock sample_initial_remainder audio_phase_mapping smp_dsp_ratio ratio_evidence_status ratio_evidence_ref phase_evidence_status phase_evidence_ref profile_evidence_status source_basis owner_record'

fail() { echo "FAIL-REASON: $1 ${2:-}"; return 1; }
value() {
  awk -F= -v wanted="$1" '$1 == wanted { n++; v=substr($0, index($0, "=") + 1) } END { if (n == 1) print v }' "$2"
}
check_structure() {
  local file=$1 key reason value_out
  [ -f "$file" ] || { fail s0.profile.missing-file "$file"; return 1; }
  reason=$(awk -F= -v keys="$REQUIRED" '
    function error(t) { reason=t; print t; exit }
    BEGIN { n=split(keys, a, " "); for (i=1; i<=n; i++) allowed[a[i]]=1 }
    /^[ \t]*#/ || /^[ \t]*$/ { next }
    index($0, "=") == 0 { error("s0.profile.malformed-line") }
    {
      k=substr($0, 1, index($0, "=")-1)
      if (!(k in allowed)) error("s0.profile.unknown-field")
      if (seen[k]++) error("s0.profile.duplicate-field")
      v=substr($0, index($0, "=")+1)
      if (v == "") error("s0.profile.empty-field")
    }
    END { if (reason == "") for (i=1; i<=n; i++) if (!(a[i] in seen)) { reason="s0.profile.missing-field"; print reason; exit } }
  ' "$file")
  if [ -n "$reason" ]; then fail "$reason" "$file"; return 1; fi
  for key in $REQUIRED; do
    value_out=$(value "$key" "$file")
    [ -n "$value_out" ] || { fail s0.profile.missing-field "$key"; return 1; }
  done
  [ "$(value id "$file")" = s0-ntsc-lorom ] || { fail s0.profile.bad-id 'expected s0-ntsc-lorom'; return 1; }
  case "$(value status "$file")" in candidate-pending|tested-pending|confirmed) ;; *) fail s0.profile.bad-status 'candidate status is not recognized'; return 1 ;; esac
  [ "$(value profile_scoped_claims "$file")" = none ] || { fail s0.profile.pending-claim-policy 'profile_scoped_claims must remain none'; return 1; }
  [ "$(value hardware_revision "$file")" = model-not-qualified ] || { fail s0.profile.revision-stance 'candidate revision must remain model-not-qualified'; return 1; }
  [ "$(value region "$file")" = NTSC ] || { fail s0.profile.region 'candidate region must remain NTSC'; return 1; }
  [ "$(value cartridge_mapping "$file")" = LoROM ] || { fail s0.profile.mapping 'candidate mapping must remain LoROM'; return 1; }
  [ "$(value owner_record "$file")" = docs/decisions/G4-first-profile.md ] || { fail s0.profile.g4-record-path 'unexpected G4 record path'; return 1; }
  return 0
}
check_no_claim() {
  local f
  for f in "$CLAIMS_DIR"/*.claim; do
    [ -f "$f" ] || continue
    if awk -F= '$1 == "status" && $2 == "current" { current=1 } $1 == "profile" && $2 == "s0-ntsc-lorom" { scoped=1 } END { exit !(current && scoped) }' "$f"; then
      fail s0.profile.claim-before-g4 "$f"
      return 1
    fi
  done
  return 0
}
check_ready() {
  local file=$1 key
  for key in c3 c4 ratio phase; do
    [ "$(value "${key}_evidence_status" "$file")" = tested ] || { fail s0.profile.evidence-pending "$key evidence is not marked tested"; return 1; }
    case "$(value "${key}_evidence_ref" "$file")" in ""|candidate|none) fail s0.profile.evidence-reference "$key has no tested evidence reference"; return 1 ;; esac
  done
  return 0
}
sha256_file() {
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | awk '{print $1}'
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | awk '{print $1}'
  else
    return 2
  fi
}
check_confirmed() {
  local file=$1 record date decision reply recorded_hash actual_hash
  record=$(value owner_record "$file")
  [ -f "$record" ] || { fail s0.profile.g4-record "missing $record"; return 1; }
  date=$(value owner_confirmed "$file")
  case "$date" in G4:????-??-??) date=${date#G4:} ;; *) fail s0.profile.confirmation-forged 'profile owner_confirmed is not a dated G4 record'; return 1 ;; esac
  [ "$(value profile_id "$record")" = s0-ntsc-lorom ] || { fail s0.profile.g4-record 'profile_id mismatch'; return 1; }
  [ "$(value decision_date "$record")" = "$date" ] || { fail s0.profile.g4-record 'decision date mismatch'; return 1; }
  decision=$(value decision "$record")
  case "$decision" in confirm|amend-and-confirm) ;; *) fail s0.profile.g4-record 'decision is not an explicit confirmation'; return 1 ;; esac
  reply=$(value owner_reply "$record")
  [ -n "$reply" ] || { fail s0.profile.g4-record 'owner reply is missing'; return 1; }
  [ -n "$(value tested_implementation "$record")" ] || { fail s0.profile.g4-record 'tested implementation reference is missing'; return 1; }
  [ -n "$(value evidence "$record")" ] || { fail s0.profile.g4-record 'evidence reference is missing'; return 1; }
  recorded_hash=$(value profile_sha256 "$record")
  actual_hash=$(sha256_file "$file") || { fail s0.profile.hash-tool 'no shasum/sha256sum available'; return 1; }
  [ "$recorded_hash" = "$actual_hash" ] || { fail s0.profile.g4-record 'profile_sha256 mismatch'; return 1; }
  return 0
}
validate() {
  local file=$1 mode=$2
  check_structure "$file" || return 1
  if [ "$mode" = confirmed ]; then
    [ "$(value owner_confirmed "$file")" != no ] || { fail s0.profile.confirmation-pending 'G4 remains pending'; return 1; }
    check_ready "$file" || return 1
    check_confirmed "$file" || return 1
    return 0
  fi
  [ "$(value owner_confirmed "$file")" = no ] || { fail s0.profile.confirmation-forged 'pending candidate must keep owner_confirmed=no'; return 1; }
  check_no_claim || return 1
  if [ "$mode" = ready ]; then check_ready "$file" || return 1; fi
  return 0
}

if [ "$MODE" = control ]; then
  T=$(mktemp -d "${TMPDIR:-/tmp}/s0-profile.XXXXXX") || exit 2
  trap 'rm -rf "$T"' EXIT
  awk -F= '$1 != "region_timing" { print }' "$PROFILE" > "$T/missing.profile"
  if validate "$T/missing.profile" pending > "$T/missing.out" 2>&1; then
    echo 'CONTROL missing-field undetected'
    exit 1
  fi
  grep -Fq 'FAIL-REASON: s0.profile.missing-field' "$T/missing.out" || { echo 'CONTROL missing-field wrong-token'; cat "$T/missing.out"; exit 1; }
  echo 'CONTROL missing-field detected (s0.profile.missing-field)'
  awk -F= '{ if ($1 == "owner_confirmed") print "owner_confirmed=G4:2026-11-11"; else if ($1 == "c3_evidence_status" || $1 == "c4_evidence_status" || $1 == "ratio_evidence_status" || $1 == "phase_evidence_status") print $1 "=tested"; else if ($1 == "c3_evidence_ref" || $1 == "c4_evidence_ref" || $1 == "ratio_evidence_ref" || $1 == "phase_evidence_ref") print $1 "=control-fixture"; else print }' "$PROFILE" > "$T/forged.profile"
  if validate "$T/forged.profile" confirmed > "$T/forged.out" 2>&1; then
    echo 'CONTROL forged-confirmation undetected'
    exit 1
  fi
  grep -Fq 'FAIL-REASON: s0.profile.g4-record' "$T/forged.out" || { echo 'CONTROL forged-confirmation wrong-token'; cat "$T/forged.out"; exit 1; }
  echo 'CONTROL forged-confirmation detected (s0.profile.g4-record)'
  awk -F= '{ if ($1 == "c4_evidence_status") print "c4_evidence_status=candidate"; else print }' "$PROFILE" > "$T/not-ready.profile"
  if validate "$T/not-ready.profile" ready > "$T/ready.out" 2>&1; then
    echo 'CONTROL ready-gate undetected'
    exit 1
  fi
  grep -Fq 'FAIL-REASON: s0.profile.evidence-pending' "$T/ready.out" || { echo 'CONTROL ready-gate wrong-token'; cat "$T/ready.out"; exit 1; }
  echo 'CONTROL ready-gate detected (s0.profile.evidence-pending)'
  mkdir -p "$T/claims" || exit 2
  printf '%s\n' 'id=control-claim' 'status=current' 'profile=s0-ntsc-lorom' > "$T/claims/control-claim.claim"
  CLAIMS_DIR="$T/claims"
  if validate "$PROFILE" pending > "$T/claim.out" 2>&1; then
    echo 'CONTROL pending-claim undetected'
    exit 1
  fi
  grep -Fq 'FAIL-REASON: s0.profile.claim-before-g4' "$T/claim.out" || { echo 'CONTROL pending-claim wrong-token'; cat "$T/claim.out"; exit 1; }
  echo 'CONTROL pending-claim detected (s0.profile.claim-before-g4)'
  echo 'FAIL-REASON: s0.profile.control-detected missing-field forged-confirmation ready-gate pending-claim'
  exit 1
fi

validate "$PROFILE" "$MODE" || exit 1
case "$MODE" in
  pending) echo 's0-profile: field-check summary PASS; complete pending candidate; G4 open; profile_scoped_claims=none' ;;
  ready) echo 's0-profile: tested C3/C4/ratio/phase evidence present; G4 owner confirmation still required' ;;
  confirmed) echo 's0-profile: G4 owner record, profile date, and candidate hash match' ;;
esac
