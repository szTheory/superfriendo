#!/bin/bash
# checks/installed-runner.sh - moved sanitized runner and independent consumer proof (Phase 4, plan 03).
set -u
LC_ALL=C; export LC_ALL
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/phase04-installed}
MODE=${1:---selftest}
[ "$MODE" = --selftest ] || { echo 'usage: installed-runner.sh --selftest' >&2; exit 2; }

TREE_HASH=$(/bin/bash scripts/tree-hash.sh) || exit 2
TREE_HASH=${TREE_HASH%% *}
BUILD_ID=$(printf '%s' "$TREE_HASH" | cut -c1-16)
if [ -n "${CHECK_TREE_SHA256:-}" ] && [ "$CHECK_TREE_SHA256" != "$TREE_HASH" ]; then
  echo 'FAIL-REASON: installed.runner current source tree differs from the check-run identity' >&2
  exit 2
fi
if [ -n "${CHECK_BUILD_ID:-}" ] && [ "$CHECK_BUILD_ID" != "$BUILD_ID" ]; then
  echo 'FAIL-REASON: installed.runner build id differs from the current source tree' >&2
  exit 2
fi
CHECK_TREE_SHA256=$TREE_HASH
CHECK_BUILD_ID=$BUILD_ID
export CHECK_TREE_SHA256 CHECK_BUILD_ID

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
WORK="$CHECK_OUT/installed-runner"
rm -rf "$WORK"
mkdir -p "$WORK" || exit 2
LOG="$WORK/setup.log"

fail() { echo "FAIL-REASON: installed.runner $*" >&2; exit 1; }
sha256_of() {
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | cut -d' ' -f1
  else
    return 2
  fi
}
manifest_value() {
  awk -F= -v wanted="$2" '$1 == wanted { n++; value=substr($0, index($0, "=") + 1) }
    END { if (n == 1) print value; else exit 1 }' "$1"
}
require_installed_runner() {
  [ -x "$1/bin/superfriendo-run" ] || {
    echo 'FAIL-REASON: installed.runner-missing moved package has no executable bin/superfriendo-run'
    return 1
  }
}
require_runner_path() {
  [ "$1" = "$MOVED/bin/superfriendo-run" ] || {
    echo "FAIL-REASON: installed.runner-path expected the moved runner, got '$1'"
    return 1
  }
}
assert_run() {
  local name=$1 dir=$2 log=$3 schema=$4 expected_names actual_names count
  for name in progress.tsv video.raw audio.s16le streams.tsv run.manifest; do
    [ -s "$dir/$name" ] || fail "$dir is missing nonempty $name"
  done
  [ "$(head -n 1 "$dir/run.manifest")" = "$schema" ] || fail "$dir has the wrong run-manifest format"
  [ "$(manifest_value "$dir/run.manifest" semantic_verdict)" = PASS ] || fail "$dir lacks semantic PASS evidence"
  [ "$(grep -Fxc 'ASSERT-OK guest-verdict' "$log")" = 1 ] || fail "$log lacks exactly one guest-verdict assertion"
  ! grep -q '^ASSERT-FAIL ' "$log" || fail "$log contains a failed semantic assertion"
  expected_names=$(awk '$1 == "assert" { print $2 }' "$EXPECTATION" | tr '\n' ' ')
  actual_names=$(awk '$1 == "ASSERT-OK" { printf "%s ", $2 }' "$log")
  [ "$actual_names" = "$expected_names" ] || fail "$log assertion names differ from the original recording expectation"
  count=$(grep -Ec '^digest\.(progress|video|audio)=[0-9a-f]{64} \(repeatability observation\)$' "$log")
  [ "$count" = 3 ] || fail "$log did not report the three separate replay observations"
  for name in progress video audio; do
    [ "$(manifest_value "$dir/run.manifest" "replay_digest.$name")" ] || fail "$dir lacks replay_digest.$name"
  done
}
run_installed() {
  local runner=$1 output_dir=$2 log=$3
  require_runner_path "$runner" || return 1
  ASAN_OPTIONS=abort_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$runner" \
    --content "$CONTENT" --recording "$RECORDING" --expect "$EXPECTATION" \
    --profile-record "$PROFILE" --package-manifest "$PACKAGE_MANIFEST" \
    --output-dir "$output_dir" > "$log" 2>&1
}
expect_package_refusal() {
  local label=$1 runner=$2 manifest=$3 output_dir=$4 log="$WORK/control-$1.log" rc
  ASAN_OPTIONS=abort_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$runner" \
    --content "$CONTENT" --recording "$RECORDING" --expect "$EXPECTATION" \
    --profile-record "$PROFILE" --package-manifest "$manifest" \
    --output-dir "$output_dir" > "$log" 2>&1
  rc=$?
  [ "$rc" = 2 ] || fail "$label package control exited $rc instead of refusal 2"
  grep -Eq '^REFUSED: package\.(payload|manifest|inventory)$' "$log" || \
    fail "$label package control was not refused at package validation"
  [ ! -e "$output_dir" ] || fail "$label package refusal created output before validation"
  echo "CONTROL $label refused before replay"
}

# runner-output owns the exact current S0 fixture, recording, moved install and first installed
# run. It reuses a package only when the enclosing required check has a matching same-run receipt;
# standalone use produces its own prerequisites from the current source tree.
RUNS_BEFORE="$WORK/runner-output.before"
if [ -d "$CHECK_OUT/runner-output" ]; then
  find "$CHECK_OUT/runner-output" -mindepth 1 -maxdepth 1 -type d -name 'run.*' -print | LC_ALL=C sort > "$RUNS_BEFORE"
else
  : > "$RUNS_BEFORE"
fi
if ! CHECK_OUT="$CHECK_OUT" CHECK_TREE_SHA256="$CHECK_TREE_SHA256" CHECK_BUILD_ID="$CHECK_BUILD_ID" \
    /bin/bash checks/runner-output.sh --happy-path > "$LOG" 2>&1; then
  tail -n 30 "$LOG" >&2
  echo 'ENV: installed.runner could not prepare the current moved sanitized package and S0 recording' >&2
  exit 2
fi

run_count=0
CURRENT_RUN=""
while IFS= read -r candidate; do
  if ! grep -Fqx "$candidate" "$RUNS_BEFORE"; then
    CURRENT_RUN=$candidate
    run_count=$((run_count + 1))
  fi
done < <(find "$CHECK_OUT/runner-output" -mindepth 1 -maxdepth 1 -type d -name 'run.*' -print)
[ "$run_count" = 1 ] || fail "expected one fresh runner-output run from this invocation, found $run_count"
BASE="$CHECK_OUT/fixtures/s0"
if [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-pass.sfc" ] && \
   [ -s "$CHECK_OUT/fixtures/s0-source/run-a/frame-red.xkqr" ]; then
  BASE="$CHECK_OUT/fixtures/s0-source/run-a"
fi
CONTENT="$BASE/diag-s0-pass.sfc"
RECORDING="$BASE/frame-red.xkqr"
EXPECTATION="$BASE/frame-red.expect"
MOVED="$CHECK_OUT/prefix-moved"
RUNNER="$MOVED/bin/superfriendo-run"
CONSUMER="$CHECK_OUT/consumer-build/superfriendo-replay"
PROFILE="$MOVED/share/superfriendo/profiles/s0-ntsc-lorom.profile"
PACKAGE_MANIFEST="$MOVED/share/superfriendo/package.sha256"
INSTALLED_PRODUCER_OUT="$CURRENT_RUN/happy-output"
[ -x "$RUNNER" ] && [ -x "$CONSUMER" ] && [ ! -e "$CHECK_OUT/p1" ] || \
  fail 'the old prefix remains or the moved runner/independent consumer is missing'
[ -s "$CONTENT" ] && [ -s "$RECORDING" ] && [ -s "$EXPECTATION" ] && [ -s "$PROFILE" ] && \
  [ -s "$PACKAGE_MANIFEST" ] && [ -s "$INSTALLED_PRODUCER_OUT/run.manifest" ] || \
  fail 'the current S0 workload or installed package evidence is incomplete'
LOC=$(cat "$CHECK_OUT/consumer-build/imported-location.txt" 2>/dev/null)
case "$LOC" in
  "$MOVED"/*) ;;
  *) fail "independent consumer imported '$LOC' outside moved prefix '$MOVED'" ;;
esac
case "$CONSUMER" in
  "$CHECK_OUT/consumer-build/"*) ;;
  *) fail 'independent consumer executable is outside its separate consumer build' ;;
esac
require_installed_runner "$MOVED" || fail 'the moved package runner is missing'
require_runner_path "$RUNNER" || fail 'the positive invocation did not select the moved runner'

INSTALLED_OUT="$WORK/installed-output"
CONSUMER_OUT="$WORK/consumer-output"
INSTALLED_LOG="$WORK/installed.log"
CONSUMER_LOG="$WORK/consumer.log"
run_installed "$RUNNER" "$INSTALLED_OUT" "$INSTALLED_LOG" || {
  cat "$INSTALLED_LOG" >&2
  fail 'the installed sanitized runner did not complete the original S0 replay'
}
ASAN_OPTIONS=abort_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$CONSUMER" \
  --content "$CONTENT" --recording "$RECORDING" --expect "$EXPECTATION" \
  --profile-record "$PROFILE" --output-dir "$CONSUMER_OUT" > "$CONSUMER_LOG" 2>&1 || {
    cat "$CONSUMER_LOG" >&2
    fail 'the separately configured sanitized consumer did not complete the original S0 replay'
  }
assert_run installed "$INSTALLED_OUT" "$INSTALLED_LOG" superfriendo-run-manifest-v1
assert_run consumer "$CONSUMER_OUT" "$CONSUMER_LOG" superfriendo-unbound-run-manifest-v1

for file in progress.tsv video.raw audio.s16le streams.tsv; do
  cmp -s "$INSTALLED_OUT/$file" "$CONSUMER_OUT/$file" || fail "installed runner and consumer differ in $file"
done
for name in progress video audio; do
  installed_digest=$(manifest_value "$INSTALLED_OUT/run.manifest" "replay_digest.$name") || fail "installed manifest lacks $name digest"
  consumer_digest=$(manifest_value "$CONSUMER_OUT/run.manifest" "replay_digest.$name") || fail "consumer manifest lacks $name digest"
  [ "$installed_digest" = "$consumer_digest" ] || fail "installed runner and consumer differ in replay_digest.$name"
done
for file in progress.tsv video.raw audio.s16le streams.tsv; do
  installed_hash=$(sha256_of "$INSTALLED_OUT/$file") || fail "cannot hash installed $file"
  consumer_hash=$(sha256_of "$CONSUMER_OUT/$file") || fail "cannot hash consumer $file"
  [ "$installed_hash" = "$consumer_hash" ] || fail "installed runner and consumer raw hash differs for $file"
  echo "RAW-SHA256 $file=$installed_hash"
done

if ! CHECK_OUT="$WORK/identity" /bin/bash checks/identity-validate.sh --package-evidence \
    --package-prefix "$MOVED" --package-manifest "$PACKAGE_MANIFEST" \
    --run-manifest "$INSTALLED_OUT/run.manifest" --package-output "$INSTALLED_OUT" \
    --package-content "$CONTENT" --package-recording "$RECORDING" \
    --package-expectation "$EXPECTATION" --focused-out "$WORK/identity" > "$WORK/identity.log" 2>&1; then
  cat "$WORK/identity.log" >&2
  fail 'installed package/run manifest validation failed'
fi
cat "$WORK/identity.log"

# Preserve the copy/original-prefix control from build-relocate.sh while reusing this exact fresh
# package rather than paying for another sanitized package build.
SUPERFRIENDO_CONTROL_SOURCE_PREFIX="$MOVED" CHECK_OUT="$CHECK_OUT" CHECK_BUILD_ID="$CHECK_BUILD_ID" \
  /bin/bash checks/build-relocate.sh --control > "$WORK/copy-prefix.log" 2>&1
rc=$?
[ "$rc" = 1 ] && grep -q '^FAIL-REASON: relocate.not-under-prefix copied prefix remains at original path' \
  "$WORK/copy-prefix.log" || {
    cat "$WORK/copy-prefix.log" >&2
    fail 'the existing copied/original-prefix control did not fail at relocate.not-under-prefix'
  }
echo 'CONTROL copied/original prefix rejected at relocate.not-under-prefix'

# A source-built executable may be byte-identical to the installed runner; the qualification seam
# is its path. The clean path passes above, and this real source path must be refused before replay.
SOURCE_RUNNER="$CHECK_OUT/lib-san/superfriendo-run"
[ -x "$SOURCE_RUNNER" ] || fail 'the source-built runner needed for the substitution control is absent'
source_out=$(require_runner_path "$SOURCE_RUNNER" 2>&1)
source_rc=$?
[ "$source_rc" != 0 ] && printf '%s\n' "$source_out" | grep -q '^FAIL-REASON: installed.runner-path ' || \
  fail 'source-runner substitution was not rejected by the moved-path assertion'
echo 'CONTROL source-runner substitution rejected by path assertion'

MISSING="$WORK/missing-runner"
cp -R "$MOVED" "$MISSING" || fail 'could not create the missing-runner control copy'
rm "$MISSING/bin/superfriendo-run" || fail 'could not plant the missing-runner control'
missing_out=$(require_installed_runner "$MISSING" 2>&1)
missing_rc=$?
[ "$missing_rc" != 0 ] && printf '%s\n' "$missing_out" | grep -q '^FAIL-REASON: installed.runner-missing ' || \
  fail 'missing-runner control was not rejected'
echo 'CONTROL missing runner rejected before invocation'

TAMPERED="$WORK/tampered-manifest"
cp -R "$MOVED" "$TAMPERED" || fail 'could not create the tampered-manifest control copy'
sed -E '2s/^[0-9a-f]{64}/0000000000000000000000000000000000000000000000000000000000000000/' \
  "$TAMPERED/share/superfriendo/package.sha256" > "$TAMPERED/share/superfriendo/package.sha256.new" || fail 'could not tamper package manifest'
mv "$TAMPERED/share/superfriendo/package.sha256.new" "$TAMPERED/share/superfriendo/package.sha256" || fail 'could not install tampered manifest'
expect_package_refusal tampered-manifest "$TAMPERED/bin/superfriendo-run" "$TAMPERED/share/superfriendo/package.sha256" \
  "$WORK/tampered-output"

CORRUPT="$WORK/corrupt-payload"
cp -R "$MOVED" "$CORRUPT" || fail 'could not create the corrupt-payload control copy'
printf 'x' >> "$CORRUPT/lib/libsuperfriendo.a" || fail 'could not corrupt the installed library payload'
expect_package_refusal corrupt-payload "$CORRUPT/bin/superfriendo-run" "$CORRUPT/share/superfriendo/package.sha256" \
  "$WORK/corrupt-output"

echo 'installed-runner: moved ASan+UBSan runner and independent sanitized consumer matched semantic S0 assertions, three replay digests, raw output bytes, and package/run manifests'
