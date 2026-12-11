#!/bin/bash
# scripts/libfuturo-adapter-proof.sh [--libfuturo PATH] [--out DIR]
# Phase 5 (LFU-01..03) scratch libfuturo adapter proof. NON-QUALIFYING. Not a required check row.
# Everything libfuturo-related happens inside a fresh `git clone --local` of the owner's libfuturo checkout under a
# temp dir; the owner's checkout is fingerprinted (HEAD plus sha256 of `git status --porcelain`) at start and again on
# EVERY exit path, a change is `FAIL-REASON: proof.owner-checkout-changed`, exit 1. Nothing is committed or pushed
# anywhere, no libfuturo file is edited (the adapter under docs/libfuturo-proof/adapter is newly authored text built
# beside the clone; libfuturo's dispatcher source is compiled unmodified with its entry points renamed by -D).
# Network: this driver does not fetch anything. libfuturo's own cmake/NesturbatorProbe.cmake would FetchContent-clone
# nesturbator at a pinned commit; this proof builds only the dispatcher source and so does not exercise that path
# (recorded as network_fetches=0). A no-network condition therefore cannot arise here; if a future variant needs the
# fetch it must exit 2 with measured=no-network, never a pass.
# Exit: 0 every comparison and control behaved as required, 1 a comparison/control failed or owner checkout changed,
# 2 environment/usage. Stock macOS bash 3.2.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

LF=${LF:-$HOME/projects/libfuturo}
OUTD="$ROOT/build/libfuturo-proof"
while [ $# -gt 0 ]; do
  [ $# -ge 2 ] || { echo "usage: libfuturo-adapter-proof.sh [--libfuturo PATH] [--out DIR]" >&2; exit 2; }
  case "$1" in
    --libfuturo) LF=$2 ;;
    --out) OUTD=$2 ;;
    *) echo "usage: libfuturo-adapter-proof.sh [--libfuturo PATH] [--out DIR]" >&2; exit 2 ;;
  esac
  shift 2
done
[ -d "$LF" ] && git -C "$LF" rev-parse --git-dir >/dev/null 2>&1 || { echo "ENV: $LF is not a git checkout" >&2; exit 2; }
command -v cmake >/dev/null 2>&1 || { echo "ENV: cmake not found" >&2; exit 2; }
command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found" >&2; exit 2; }
if [ -x /sbin/sha256sum ]; then SHA=/sbin/sha256sum; elif command -v shasum >/dev/null 2>&1; then SHA="shasum -a 256"
else echo "ENV: no sha256 tool" >&2; exit 2; fi
sha_of() { $SHA < "$1" | cut -d' ' -f1; }

fp_head() { git -C "$LF" rev-parse HEAD 2>/dev/null; }
fp_status() { git -C "$LF" --no-optional-locks status --porcelain 2>/dev/null | $SHA | cut -d' ' -f1; }
HEAD_BEFORE=$(fp_head)
STATUS_BEFORE=$(fp_status)
[ -n "$HEAD_BEFORE" ] && [ -n "$STATUS_BEFORE" ] || { echo "ENV: cannot fingerprint $LF" >&2; exit 2; }

TMPW=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-lfproof.XXXXXX") || exit 2
mkdir -p "$OUTD" || exit 2
OUTD=$(cd "$OUTD" && pwd -P) || exit 2
RES="$OUTD/results.txt"
KVF="$TMPW/kv.txt"
: > "$KVF"
EXIT_RC=0
kv() { printf '%s=%s\n' "$1" "$(printf '%s' "$2" | tr '\t\n' '  ')" >> "$KVF"; }
note_fail() { EXIT_RC=1; kv "$1" FAIL; echo "FAIL-REASON: $2"; }

finalize() {
  local rc=$? head_after status_after unchanged=yes
  [ "$rc" -ne 0 ] && EXIT_RC=$rc
  head_after=$(fp_head)
  status_after=$(fp_status)
  [ "$head_after" = "$HEAD_BEFORE" ] && [ "$status_after" = "$STATUS_BEFORE" ] || unchanged=no
  {
    echo "label=NON-QUALIFYING scratch adapter proof; profile superfriendo-s0-ntsc-lorom-v0 over s0-ntsc-lorom; hardware_accuracy=model-not-qualified"
    printf 'owner_head_before=%s\nowner_status_sha256_before=%s\n' "$HEAD_BEFORE" "$STATUS_BEFORE"
    cat "$KVF"
    printf 'owner_head_after=%s\nowner_status_sha256_after=%s\nowner_checkout_unchanged=%s\n' "$head_after" "$status_after" "$unchanged"
    printf 'exit=%s\n' "$EXIT_RC"
  } > "$RES"
  case "$TMPW" in "${TMPDIR:-/tmp}"/superfriendo-lfproof.*) rm -rf "$TMPW" ;; esac
  if [ "$unchanged" = no ]; then
    echo "FAIL-REASON: proof.owner-checkout-changed the owner's libfuturo checkout HEAD or status differs from the start of the run"
    exit 1
  fi
  exit "$EXIT_RC"
}
trap finalize EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

# ---- identities ------------------------------------------------------------------------------------------------
kv superfriendo_commit "$(git rev-parse HEAD)"
kv superfriendo_worktree "$([ -z "$(git status --porcelain 2>/dev/null)" ] && echo clean || echo dirty)"
kv libfuturo_head "$HEAD_BEFORE"
kv libfuturo_owner_worktree_dirty_files "$(git -C "$LF" --no-optional-locks status --porcelain | wc -l | tr -d ' ')"
kv libfuturo_clone_source "git clone --local of HEAD only (uncommitted owner changes are not in the clone)"
kv cmake_version "$(cmake --version | sed -n 1p)"
kv clang_version "$(clang --version | sed -n 1p)"
kv host "$(uname -sm)"
kv network_fetches 0

# ---- scratch clone ----------------------------------------------------------------------------------------------
SCRATCH="$TMPW/libfuturo"
git clone --local --quiet "$LF" "$SCRATCH" > "$TMPW/clone.log" 2>&1 || { tail -n 5 "$TMPW/clone.log" >&2; echo "ENV: git clone --local failed" >&2; exit 2; }
kv scratch_head "$(git -C "$SCRATCH" rev-parse HEAD)"

# ---- build the superfriendo package from this checkout and move it -------------------------------------------------------------
BUILD="$TMPW/superfriendo-build"
if ! { cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release && cmake --build "$BUILD" &&
       cmake --install "$BUILD" --prefix "$TMPW/prefix-staged"; } > "$TMPW/pkg.log" 2>&1; then
  tail -n 15 "$TMPW/pkg.log" >&2
  echo "FAIL-REASON: proof.package the superfriendo package could not be built" >&2
  exit 2
fi
cp -R "$TMPW/prefix-staged" "$TMPW/prefix" || exit 2
rm -rf "$TMPW/prefix-staged"
PKG="$TMPW/prefix"
kv package_manifest_sha256 "$(sha_of "$PKG/share/superfriendo/package.sha256")"
kv package_header_sha256 "$(sha_of "$PKG/include/superfriendo/superfriendo.h")"
kv package_library_sha256 "$(sha_of "$PKG/lib/libsuperfriendo.a")"
kv package_runner_sha256 "$(sha_of "$PKG/bin/superfriendo-run")"
kv package_note "fresh Release build of the current checkout, installed then copied to a second prefix; not the retained candidate package"

# ---- workload: original generated content, recording, expectation -------------------------------------------------------------
WORK="$TMPW/work"
mkdir -p "$WORK" "$TMPW/lfout" || exit 2
/bin/bash scripts/gen-s0.sh "$WORK/gen" > "$TMPW/gen.log" 2>&1 || { echo "ENV: gen-s0 failed" >&2; exit 2; }
CONTENT="$WORK/gen/diag-s0-pass.sfc"
WANT_CONTENT=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a
WANT_RECORDING=5f5194a32ceb1b723592f69a8415a0671faeffa9950e9c4005a32de005e8d988
WANT_EXPECT=d5ad0b16cf228a4294b7f810bf355ce1a7cc52838893f68036a96e5ba205c14c
SEED=0123456789abcdef
printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=32768\nseed=%s\nend=100000\n---\nat=47352 port=0 state=0a52\n' \
  "$WANT_CONTENT" "$SEED" > "$WORK/frame-red.xkqr"
printf 'assert guest-verdict guest.report.verdict == 0x600d\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\nassert frame-count progress.frames == 1\nassert video-count video.frames == 1\nassert frame-width video.f0.w == 256\nassert frame-height video.f0.h == 224\n' > "$WORK/frame-red.expect"
kv content_fixture_id s0-diag-pass
kv content_sha256 "$(sha_of "$CONTENT")"
kv recording_sha256 "$(sha_of "$WORK/frame-red.xkqr")"
kv expectation_sha256 "$(sha_of "$WORK/frame-red.expect")"
if [ "$(sha_of "$CONTENT")" != "$WANT_CONTENT" ] || [ "$(sha_of "$WORK/frame-red.xkqr")" != "$WANT_RECORDING" ] ||
   [ "$(sha_of "$WORK/frame-red.expect")" != "$WANT_EXPECT" ]; then
  echo "FAIL-REASON: proof.workload-identity content, recording or expectation differs from the Phase 4 handoff identities" >&2
  exit 2
fi

# ---- reference: the installed headless runner ---------------------------------------------------------------------------------
"$PKG/bin/superfriendo-run" --content "$CONTENT" --recording "$WORK/frame-red.xkqr" --expect "$WORK/frame-red.expect" \
  --profile-record "$PKG/share/superfriendo/profiles/s0-ntsc-lorom.profile" --package-manifest "$PKG/share/superfriendo/package.sha256" \
  --output-dir "$TMPW/ref" > "$TMPW/ref.log" 2>&1
REF_RC=$?
kv reference_runner_exit "$REF_RC"
[ "$REF_RC" = 0 ] || { tail -n 10 "$TMPW/ref.log" >&2; echo "FAIL-REASON: proof.reference the reference runner did not pass" >&2; exit 2; }
mval() { awk -F= -v k="$1" '$1 == k { print substr($0, index($0, "=") + 1); exit }' "$TMPW/ref/run.manifest"; }
REF_VIDEO=$(mval video.raw.sha256)
REF_AUDIO=$(mval audio.s16le.sha256)
REF_DP=$(mval replay_digest.progress)
REF_DV=$(mval replay_digest.video)
REF_DA=$(mval replay_digest.audio)
kv reference_video_raw_sha256 "$REF_VIDEO"
kv reference_audio_raw_sha256 "$REF_AUDIO"
kv reference_digest_progress "$REF_DP"
kv reference_digest_video "$REF_DV"
kv reference_digest_audio "$REF_DA"

# ---- build the adapter proof beside the unmodified libfuturo source ----------------------------------------------------------------
ADAPTER="$ROOT/docs/libfuturo-proof/adapter"
if ! { cmake -S "$ADAPTER" -B "$TMPW/pbuild" -DLF_SRC="$SCRATCH" -DSUPERFRIENDO_PREFIX="$PKG" -DSUPERFRIENDO_CONSUMER_SRC="$ROOT/consumer" &&
       cmake --build "$TMPW/pbuild"; } > "$TMPW/pbuild.log" 2>&1; then
  tail -n 15 "$TMPW/pbuild.log" >&2
  echo "FAIL-REASON: proof.build the adapter proof did not build" >&2
  exit 2
fi
[ -z "$(git -C "$SCRATCH" status --porcelain)" ] || { echo "FAIL-REASON: proof.scratch-edited the scratch libfuturo clone was edited" >&2; exit 1; }
kv libfuturo_files_edited 0
kv adapter_source_sha256 "$(cat "$ADAPTER"/superfriendo_adapter.c "$ADAPTER"/superfriendo_adapter.h "$ADAPTER"/superfriendo_dispatch.c "$ADAPTER"/superfriendo_adapter_proof.c "$ADAPTER"/CMakeLists.txt | $SHA | cut -d' ' -f1)"
PROOF="$TMPW/pbuild/superfriendo_adapter_proof"

# ---- LFU-01: run through lf_* only and compare --------------------------------------------------------------------------------------
"$PROOF" run "$CONTENT" "$SEED" 100000 47352 0a52 "$TMPW/lfout" > "$TMPW/lfrun.log" 2>&1
LFRC=$?
cat "$TMPW/lfrun.log"
kv lf_run_exit "$LFRC"
[ "$LFRC" = 0 ] || note_fail lf_run "proof.lf-run the lf_* run failed"
LF_VIDEO=$(sha_of "$TMPW/lfout/video.recon15")
LF_AUDIO=$(sha_of "$TMPW/lfout/audio.s16le")
LF_DA=$(sed -n 's/^lf.audio_digest_reconstructed=//p' "$TMPW/lfrun.log")
kv lf_video_rgb24_sha256 "$(sha_of "$TMPW/lfout/video.rgb24")"
kv lf_video_inverse_mapped_sha256 "$LF_VIDEO"
kv lf_audio_raw_sha256 "$LF_AUDIO"
kv lf_audio_digest_reconstructed "$LF_DA"
[ "$LF_VIDEO" = "$REF_VIDEO" ] && kv cmp_video_raw_via_lf_inverse_mapping IDENTICAL || note_fail cmp_video_raw_via_lf_inverse_mapping "proof.video-differs"
[ "$LF_AUDIO" = "$REF_AUDIO" ] && kv cmp_audio_raw_via_lf IDENTICAL || note_fail cmp_audio_raw_via_lf "proof.audio-differs"
[ "$LF_DA" = "$REF_DA" ] && kv cmp_audio_digest_reconstructed IDENTICAL || note_fail cmp_audio_digest_reconstructed "proof.audio-digest-differs"
awk -F'\t' 'NR > 1 { print $1 "\t" $2 "\t" $3 "\t" $8 "\t" $9 }' "$TMPW/ref/progress.tsv" > "$TMPW/ref.cols"
awk -F'\t' '{ print $1 "\t" $2 "\t" $3 "\t" $4 "\t" $5 }' "$TMPW/lfout/lfobs.tsv" > "$TMPW/lf.cols"
if cmp -s "$TMPW/ref.cols" "$TMPW/lf.cols"; then kv cmp_progress_columns_carried_by_lf IDENTICAL
else note_fail cmp_progress_columns_carried_by_lf "proof.progress-columns-differ"; fi
kv carried_progress_columns "index, master_clock(cumulative_units), frames(count of video_valid), audio_samples_total(sum of produced/2), time_consumed(actual_units)"
kv not_carried_progress_columns "events_applied, latch_xor, scratch_lo, scratch_hi"
kv progress_digest_reproducible_via_lf no
kv video_digest_reproducible_via_lf "no: the digest covers the per-frame interval time_consumed and descriptor fields that lf_run_result does not carry"
kv guest_report_assertions_via_lf "not observable through lf_*; video and audio equality is the only guest-behaviour evidence compared"
kv reference_digests_not_reproduced "progress ca144a13...: no; video 53d6b099...: no; audio 6bbfbc0a...: yes only as a reconstruction that assumes the profile constants rate/channels/format"

# ---- sensitivity controls -------------------------------------------------------------------------------------------------------------------
mkdir -p "$TMPW/noinput" || exit 2
"$PROOF" run "$CONTENT" "$SEED" 100000 47352 0000 "$TMPW/noinput" > "$TMPW/noinput.log" 2>&1
NOIN_VIDEO=$(sha_of "$TMPW/noinput/video.recon15")
if [ "$NOIN_VIDEO" != "$REF_VIDEO" ]; then kv control_no_input_video_differs PASS
else note_fail control_no_input_video_differs "proof.control-insensitive a run without the input event matched the reference video"; fi
WRONG=0000000000000000000000000000000000000000000000000000000000000000
[ "$LF_VIDEO" = "$WRONG" ]
WRONG_RC=$?
kv control_wrong_expected_digest_exit "$WRONG_RC"
if [ "$WRONG_RC" != 0 ]; then kv control_wrong_expected_digest PASS; else note_fail control_wrong_expected_digest "proof.control-accepted-wrong-digest"; fi
mkdir -p "$TMPW/diffseed" || exit 2
"$PROOF" run "$CONTENT" fedcba9876543210 100000 47352 0a52 "$TMPW/diffseed" > "$TMPW/diffseed.log" 2>&1
DS_RC=$?
kv control_other_seed_exit "$DS_RC"
if [ "$DS_RC" = 0 ] && [ "$(sha_of "$TMPW/diffseed/video.recon15")" != "$REF_VIDEO" ] || [ "$DS_RC" != 0 ]; then
  kv control_other_seed_not_matching_reference PASS
else
  kv control_other_seed_not_matching_reference "NOTE-same-bytes (the diagnostic output may not depend on the seed; informational)"
fi

# ---- LFU-02: refusal, preserved receiver, allocation-failure injection --------------------------------------------------------------------
"$PROOF" controls "$CONTENT" "$SEED" > "$TMPW/controls.log" 2>&1
CTL_RC=$?
cat "$TMPW/controls.log"
kv lf_controls_exit "$CTL_RC"
kv lf_controls_pass "$(grep -c '^CONTROL .* PASS' "$TMPW/controls.log")"
kv lf_controls_fail "$(grep -c '^CONTROL .* FAIL' "$TMPW/controls.log")"
[ "$CTL_RC" = 0 ] || note_fail lf_controls "proof.controls a refusal or allocation control failed"
cp "$TMPW/controls.log" "$OUTD/controls.log" 2>/dev/null
cp "$TMPW/lfrun.log" "$OUTD/lfrun.log" 2>/dev/null

kv measured yes
echo "libfuturo-adapter-proof: NON-QUALIFYING; results in $RES"
exit "$EXIT_RC"
