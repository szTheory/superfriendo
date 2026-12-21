#!/bin/bash
# Static policy, authority and retained-evidence checks for the hosted required path.
set -u
LC_ALL=C; export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

WORKFLOW=.github/workflows/required.yml
WORKFLOW_PLATFORM=.github/workflows/platform-gate.yml
WORKFLOW_RELEASE=.github/workflows/release.yml
WORKFLOW_NAME_A=Super
WORKFLOW_NAME_B=friend
WORKFLOW_TITLE="${WORKFLOW_NAME_A}${WORKFLOW_NAME_B}o required checks"
PLATFORM_WORKFLOW_TITLE='Superfriendo platform gate'
RELEASE_WORKFLOW_TITLE='Superfriendo release'
G5=docs/decisions/G5-hosting.md
WINDOWS=docs/decisions/phase4-runtime-windows.md
CHECKOUT_SHA=3d3c42e5aac5ba805825da76410c181273ba90b1
UPLOAD_SHA=cf430e030ddbb5b0abf93d22962f4752f3646cd9
DOWNLOAD_SHA=d3f86a106a0bac45b974a628896c90dbdf5c8093
LLVM_FORMULA_REF=dd6e54abecf3241795c49082ca071e041e9dbf47
LLVM_FORMULA_SHA=2ba944badd13923d5403ecd413fb9e53513363c748905299ed331557b80b39ff
LLVM_BOTTLE_SHA=63d776e3c1865f647b9c3df8dba8ef2ab024f6f045a07b7f1cdf5af6e0d0e9c3
WASMTIME_SHA=960e5216c7ebd7e9b45e6561d15821b8b801b7d54aee28c7b91921aeb30c65c8
WASMTIME_VERSION='wasmtime 50.0.1 (c307ec81d 2026-10-29)'
WASMTIME_URL='https://github.com/bytecodealliance/wasmtime/releases/download/v50.0.1/wasmtime-v50.0.1-aarch64-macos.tar.xz'
WASMTIME_LINUX_SHA=685466455dd42a14774a86c36c8f2e45cbb9bd6d92a850139315df60a75498a5
WASMTIME_LINUX_URL='https://github.com/bytecodealliance/wasmtime/releases/download/v50.0.1/wasmtime-v50.0.1-x86_64-linux.tar.xz'
LINUX_LLVM_MANIFEST=checks/ci-toolchain-linux.sha256
LINUX_PURITY_LLVM=/usr/lib/llvm-21/bin
KITWARE_KEY_FPR=4DBEBE3EEC96E7B8C6EC5BE99E92FDC6C5B9BA75
KITWARE_KEY_URL='https://apt.kitware.com/keys/kitware-archive-latest.asc'
KITWARE_REPO='deb [signed-by=/usr/share/keyrings/kitware-archive-keyring.gpg] https://apt.kitware.com/ubuntu/ noble main'
REQUIRED_COMMAND='/bin/bash scripts/check.sh --lane required --require-clean'
REQUIRED_COMMAND_1='/bin/bash scripts/check.sh --lane required --require-clean --shard 1/3'
REQUIRED_COMMAND_2='/bin/bash scripts/check.sh --lane required --require-clean --shard 2/3'
REQUIRED_COMMAND_3='/bin/bash scripts/check.sh --lane required --require-clean --shard 3/3'
CLASSIFY_JOB='classify'
CLASSIFY_NAME='Classify change'
REQUIRED_JOB_1='required-shard-1'
REQUIRED_JOB_2='required-shard-2'
REQUIRED_JOB_3='required-shard-3'
AGGREGATOR_JOB='ci-required'
AGGREGATOR_NAME='CI required'
REQUIRED_JOB_NAME_1='Canonical required lane (shard 1 of 3)'
REQUIRED_JOB_NAME_2='Canonical required lane (shard 2 of 3)'
REQUIRED_JOB_NAME_3='Light required lane (shard 3 of 3)'
REQUIRED_LANE_STEP_1='Run the required lane (shard 1 of 3)'
REQUIRED_LANE_STEP_2='Run the required lane (shard 2 of 3)'
REQUIRED_LANE_STEP_3='Run the required lane (shard 3 of 3)'
COLLECT_COMMAND_1='/bin/bash checks/ci-workflow.sh --collect-evidence --shard 1/3'
COLLECT_COMMAND_2='/bin/bash checks/ci-workflow.sh --collect-evidence --shard 2/3'
COLLECT_COMMAND_3='/bin/bash checks/ci-workflow.sh --collect-evidence --shard 3/3'
SHARD_COUNT=3
LANE_TARGET_SECONDS=240
LANE_STEP_TIMEOUT_MINUTES=20
LIGHT_LANE_STEP_TIMEOUT_MINUTES=15
LLVM_STEP_TIMEOUT_MINUTES=10
CMAKE_STEP_TIMEOUT_MINUTES=5
WASMTIME_STEP_TIMEOUT_MINUTES=2
MAX_JOB_MINUTES=35
LIGHT_MAX_JOB_MINUTES=20
CLASSIFY_JOB_MINUTES=5
AGGREGATOR_JOB_MINUTES=5
ARTIFACT_RETENTION_DAYS=7
CONCURRENCY_GROUP='  group: required-${{ github.workflow }}-${{ github.ref }}'
CONCURRENCY_CANCEL='  cancel-in-progress: true'
PLATFORM_CONCURRENCY_GROUP='  group: platform-gate-${{ github.workflow }}-${{ github.ref }}'
RELEASE_CONCURRENCY_GROUP='  group: release-${{ github.ref }}'
reason=""
SELFTEST_TMP=""
TAB=$(printf '\t')

fail() {
  reason=$1
  echo "FAIL-REASON: ci.$reason" >&2
  return 1
}

usage() {
  echo "usage: ci-workflow.sh --selftest | --authority-check | --execute-approved | --evidence-check [--evidence-dir DIR]... | --collect-evidence [--evidence-dir DIR] [--shard i/N]" >&2
  exit 2
}

count_exact() {
  awk -v wanted="$1" '$0 == wanted { n++ } END { print n + 0 }' "$2"
}

# The exact required-lane command for shard I of N (N defaults to 3, the workflow's shard count).
shard_command() {  # I [N]
  case "${2:-3}:$1" in
    3:1) printf '%s' "$REQUIRED_COMMAND_1" ;;
    3:2) printf '%s' "$REQUIRED_COMMAND_2" ;;
    3:3) printf '%s' "$REQUIRED_COMMAND_3" ;;
    *) printf '/bin/bash scripts/check.sh --lane required --require-clean --shard %s/%s' "$1" "${2:-3}" ;;
  esac
}

# The job id GitHub reports for shard I.
shard_job_id() {  # I
  case "$1" in
    1) printf '%s' "$REQUIRED_JOB_1" ;;
    2) printf '%s' "$REQUIRED_JOB_2" ;;
    3) printf '%s' "$REQUIRED_JOB_3" ;;
    *) printf 'required-shard-%s' "$1" ;;
  esac
}

count_contains() {
  awk -v wanted="$1" 'index($0, wanted) { n++ } END { print n + 0 }' "$2"
}

expect_exact() {
  local wanted=$1 file=$2 count=$3 observed
  observed=$(count_exact "$wanted" "$file")
  [ "$observed" -eq "$count" ] || { reason="workflow.line-count:$wanted:$observed"; return 1; }
}

expect_contains() {
  local wanted=$1 file=$2 count=$3 observed
  observed=$(count_contains "$wanted" "$file")
  [ "$observed" -eq "$count" ] || { reason="workflow.fragment-count:$wanted:$observed"; return 1; }
}

# Print the step-level timeout-minutes value inside the INDEX-th named step (empty if none).
step_timeout() {  # FILE STEPNAME [INDEX]
  awk -v step="      - name: $2" -v want="${3:-1}" '
    $0 == step { n++; if (n == want) { inside = 1; next } }
    inside && /^      - name:/ { exit }
    inside && /^        timeout-minutes:/ { sub(/^        timeout-minutes: */, ""); print; exit }
  ' "$1"
}

step_timeout_pin() {  # FILE STEPNAME EXPECTED [INDEX]
  local observed
  observed=$(step_timeout "$1" "$2" "${4:-1}")
  [ "$observed" = "$3" ] || { reason="workflow.step-timeout:$2:$observed"; return 1; }
}

EXPORT_STEP_NAME='Export runner temp paths for later steps'
WASMTIME_STEP_NAME='Install the pinned Wasmtime release'

# Print the name of the first step (text after "      - name: "), empty if none.
first_step_name() {
  awk '/^      - name: / { sub(/^      - name: /, ""); print; exit }' "$1"
}

# Print the line number of the first step whose name equals $2 (empty if none).
step_line() {
  awk -v step="      - name: $2" '$0 == step { print NR; exit }' "$1"
}

# GitHub rejects the runner context in job-level fields. Print the line number of the first
# runner-context expression found in the top-level region before the first job's steps, or in the
# second job's header (between its id line and its steps: line). Empty when none.
job_header_runner_expression() {
  awk '
    /^  [a-z0-9-]+:$/ { injob = 1; next }
    injob && /^    steps:$/ { injob = 0; next }
    injob && /[$][{][{][^}]*runner[.[]/ { print NR; exit }
  ' "$1"
}

# Print the run body of the INDEX-th export step with the ten-space indent removed.
export_step_body() {  # FILE [INDEX]
  awk -v step="      - name: $EXPORT_STEP_NAME" -v want="${2:-1}" '
    $0 == step { n++; if (n == want) { inside = 1; next } }
    inside && /^      - name:/ { exit }
    inside && /^        run: [|]$/ { body = 1; next }
    inside && body { sub(/^          /, ""); print }
  ' "$1"
}

# Execute one export step body against a scratch RUNNER_TEMP and GITHUB_ENV and require the
# exact expected lines, naming that shard's evidence directory. Shards 1 and 2 also export the
# Wasmtime path; the light shard 3 does not install Wasmtime.
check_export_body() {  # FILE INDEX [WITH_WASMTIME]
  local file=$1 idx=$2 with_wasmtime=${3:-yes} scratch body_file expected_file rc=0
  scratch=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ci-export.XXXXXX") || { reason="workflow.export-step:scratch"; return 1; }
  body_file=$scratch/body.sh
  expected_file=$scratch/expected
  export_step_body "$file" "$idx" > "$body_file"
  if [ ! -s "$body_file" ]; then
    rm -rf "$scratch"
    reason="workflow.export-step:no-body:$idx"
    return 1
  fi
  {
    [ "$with_wasmtime" != yes ] || echo "WASMTIME=$scratch/rt/wasmtime/wasmtime"
    echo "CI_EVIDENCE_DIR=$scratch/rt/ci-required-evidence-shard-$idx"
    echo "CI_ENV_REPORT=$scratch/rt/ci-required-evidence-shard-$idx/environment.tsv"
  } > "$expected_file"
  : > "$scratch/genv"
  if ! env -i PATH=/usr/bin:/bin RUNNER_TEMP="$scratch/rt" GITHUB_ENV="$scratch/genv" /bin/bash -c "$(cat "$body_file")" >/dev/null 2>&1; then
    rc=1
    reason="workflow.export-step:body-failed:$idx"
  elif ! cmp -s "$scratch/genv" "$expected_file"; then
    rc=1
    reason="workflow.export-step:env-mismatch:$idx"
  fi
  rm -rf "$scratch"
  return "$rc"
}

# All three shard jobs export their own shard-specific evidence directory.
export_step_check() {  # FILE
  local file=$1
  check_export_body "$file" 1 yes || return 1
  check_export_body "$file" 2 yes || return 1
  check_export_body "$file" 3 no || return 1
  return 0
}

# Print the name of the first step in job ID.
block_first_step() {  # FILE ID
  job_block "$1" "$2" | awk '/^      - name: / { sub(/^      - name: /, ""); print; exit }'
}

# Parse the workflow the way GitHub does, when actionlint is available. Missing tool is an
# explicit notice by default and a hard failure under SUPERFRIENDO_REQUIRE_ACTIONLINT=1.
actionlint_check() {
  local file=${1:-$WORKFLOW} bin=${2:-actionlint} output status
  if ! command -v "$bin" >/dev/null 2>&1; then
    if [ "${SUPERFRIENDO_REQUIRE_ACTIONLINT:-}" = 1 ]; then
      reason=workflow.actionlint-missing
      return 1
    fi
    echo "ci-workflow: NOTICE actionlint not installed; GitHub-side workflow parse check SKIPPED (set SUPERFRIENDO_REQUIRE_ACTIONLINT=1 to make this a hard failure)" >&2
    return 0
  fi
  output=$("$bin" -no-color "$file" 2>&1)
  status=$?
  if [ "$status" -ne 0 ]; then
    reason=workflow.actionlint-failed
    printf '%s\n' "$output" >&2
    return 1
  fi
  return 0
}

# True when a step cap in minutes is at least the reported lane target. The cap is
# enforced by the runner; the target is a reported verdict, never an enforced kill.
step_cap_covers_target() {
  case "$1" in ''|*[!0-9]*) return 1 ;; esac
  [ $(($1 * 60)) -ge "$LANE_TARGET_SECONDS" ]
}

# Require the first occurrence of each listed fragment to appear on a strictly later line
# than the previous one. The list is a here-document, never a pipe, so reason survives.
llvm_order_check() {
  local file=$1 frag line prev=0
  while IFS= read -r frag; do
    [ -n "$frag" ] || continue
    [ "$frag" != @LLVM_FORMULA_SHA@ ] || frag=$LLVM_FORMULA_SHA
    line=$(awk -v w="$frag" 'index($0, w) { print NR; exit }' "$file")
    [ -n "$line" ] || { reason="workflow.llvm-order:$frag"; return 1; }
    [ "$line" -gt "$prev" ] || { reason="workflow.llvm-order:$frag"; return 1; }
    prev=$line
  done <<'EOF'
Formula/l/llvm@21.rb
@LLVM_FORMULA_SHA@
brew tap-new
brew trust
cp "$formula_path"
brew --cache
ghcr.io/token
blobs/sha256:
unset pull_header
brew install --force-bottle
du -sk /opt/homebrew/Cellar
EOF
  return 0
}

# Require exactly one top-level concurrency block, positioned between permissions: and jobs:,
# carrying the exact per-ref group and cancel-in-progress: true. A changed group or a disabled
# cancel refuses with its own reason, so a superseded run cannot silently stop being cancelled.
concurrency_check() {
  local file=$1 group=${2:-$CONCURRENCY_GROUP} cancel=${3:-$CONCURRENCY_CANCEL} count pos_permissions pos_concurrency pos_jobs value
  count=$(awk '$0 == "concurrency:" { n++ } END { print n + 0 }' "$file")
  [ "$count" -eq 1 ] || { reason="workflow.concurrency:block"; return 1; }
  count=$(awk -v wanted="$group" '$0 == wanted { n++ } END { print n + 0 }' "$file")
  [ "$count" -eq 1 ] || { reason="workflow.concurrency:group"; return 1; }
  count=$(awk -v wanted="$cancel" '$0 == wanted { n++ } END { print n + 0 }' "$file")
  [ "$count" -eq 1 ] || { reason="workflow.concurrency:cancel"; return 1; }
  pos_permissions=$(awk '$0 == "permissions:" { print NR; exit }' "$file")
  pos_concurrency=$(awk '$0 == "concurrency:" { print NR; exit }' "$file")
  pos_jobs=$(awk '$0 == "jobs:" { print NR; exit }' "$file")
  for value in "$pos_permissions" "$pos_concurrency" "$pos_jobs"; do
    case "$value" in ''|*[!0-9]*) reason="workflow.concurrency:position"; return 1 ;; esac
  done
  if [ "$pos_permissions" -ge "$pos_concurrency" ] || [ "$pos_concurrency" -ge "$pos_jobs" ]; then
    reason="workflow.concurrency:position"
    return 1
  fi
  reason=""
  return 0
}

# Print the lines of job ID (a two-space-indented key) from a workflow file.
job_block() {  # FILE ID
  awk -v id="  $2:" '
    $0 == id { inside = 1; print; next }
    inside && /^  [^ ]/ { exit }
    inside { print }
  ' "$1"
}

# Number of jobs declared under jobs:.
job_count_of() {  # FILE
  awk '/^jobs:$/ { inside=1; next } inside && /^[^ ]/ { inside=0 } inside && /^  [^ ]+:$/ { n++ } END { print n + 0 }' "$1"
}

block_count_exact() {  # FILE ID LINE
  job_block "$1" "$2" | awk -v wanted="$3" '$0 == wanted { n++ } END { print n + 0 }'
}

block_count_contains() {  # FILE ID FRAGMENT
  job_block "$1" "$2" | awk -v wanted="$3" 'index($0, wanted) { n++ } END { print n + 0 }'
}

block_expect_exact() {  # FILE ID LINE COUNT
  local observed
  observed=$(block_count_exact "$1" "$2" "$3")
  [ "$observed" -eq "$4" ] || { reason="workflow.block-line:$2:$3:$observed"; return 1; }
  return 0
}

block_expect_contains() {  # FILE ID FRAGMENT COUNT
  local observed
  observed=$(block_count_contains "$1" "$2" "$3")
  [ "$observed" -eq "$4" ] || { reason="workflow.block-fragment:$2:$3:$observed"; return 1; }
  return 0
}

# Reject the safety-relevant tokens that must never appear in a PR-gating or platform workflow.
forbidden_tokens() {  # FILE
  local file=$1 forbidden
  for forbidden in \
    'pull_request_target' 'workflow_run' 'release:' 'secrets.' \
    'write-all' 'contents: write' 'packages: write' 'id-token: write' \
    'actions/cache' 'cache:' 'strategy:' 'container:' 'services:' \
    'self-hosted' 'continue-on-error:' '|| true' 'paths:' 'paths-ignore:'; do
    if grep -Fq -- "$forbidden" "$file"; then
      reason="workflow.forbidden:$forbidden"
      return 1
    fi
  done
  return 0
}

workflow_check() {
  local file=${1:-$WORKFLOW} job_count permission_count if_count id
  [ -f "$file" ] && [ ! -L "$file" ] || { reason=workflow_missing; return 1; }
  expect_exact "name: $WORKFLOW_TITLE" "$file" 1 || return 1
  expect_exact 'permissions:' "$file" 1 || return 1
  expect_exact '  contents: read' "$file" 1 || return 1
  expect_exact 'jobs:' "$file" 1 || return 1
  job_count=$(job_count_of "$file")
  [ "$job_count" -eq 5 ] || { reason="workflow.job-count:$job_count"; return 1; }
  local runner_line
  runner_line=$(job_header_runner_expression "$file")
  [ -z "$runner_line" ] || { reason="workflow.job-level-runner-context:$runner_line"; return 1; }
  for id in "$CLASSIFY_JOB" "$REQUIRED_JOB_1" "$REQUIRED_JOB_2" "$REQUIRED_JOB_3" "$AGGREGATOR_JOB"; do
    expect_exact "  $id:" "$file" 1 || return 1
  done
  expect_exact "    name: $CLASSIFY_NAME" "$file" 1 || return 1
  expect_exact "    name: $REQUIRED_JOB_NAME_1" "$file" 1 || return 1
  expect_exact "    name: $REQUIRED_JOB_NAME_2" "$file" 1 || return 1
  expect_exact "    name: $REQUIRED_JOB_NAME_3" "$file" 1 || return 1
  expect_exact "    name: $AGGREGATOR_NAME" "$file" 1 || return 1
  expect_exact '    runs-on: ubuntu-24.04' "$file" 5 || return 1
  expect_exact "    timeout-minutes: $MAX_JOB_MINUTES" "$file" 2 || return 1
  expect_exact "    timeout-minutes: $LIGHT_MAX_JOB_MINUTES" "$file" 1 || return 1
  expect_exact "        timeout-minutes: $LLVM_STEP_TIMEOUT_MINUTES" "$file" 2 || return 1
  expect_exact "        timeout-minutes: $CMAKE_STEP_TIMEOUT_MINUTES" "$file" 2 || return 1
  expect_exact "        timeout-minutes: $WASMTIME_STEP_TIMEOUT_MINUTES" "$file" 2 || return 1
  expect_exact "        timeout-minutes: $LANE_STEP_TIMEOUT_MINUTES" "$file" 2 || return 1
  expect_exact "        timeout-minutes: $LIGHT_LANE_STEP_TIMEOUT_MINUTES" "$file" 1 || return 1
  expect_exact '        timeout-minutes: 4' "$file" 0 || return 1
  step_timeout_pin "$file" 'Install the pinned LLVM 21 toolchain' "$LLVM_STEP_TIMEOUT_MINUTES" 1 || return 1
  step_timeout_pin "$file" 'Install the pinned CMake from the Kitware archive' "$CMAKE_STEP_TIMEOUT_MINUTES" 1 || return 1
  step_timeout_pin "$file" 'Install the pinned Wasmtime release' "$WASMTIME_STEP_TIMEOUT_MINUTES" 1 || return 1
  step_timeout_pin "$file" "$REQUIRED_LANE_STEP_1" "$LANE_STEP_TIMEOUT_MINUTES" 1 || return 1
  step_timeout_pin "$file" "$REQUIRED_LANE_STEP_2" "$LANE_STEP_TIMEOUT_MINUTES" 1 || return 1
  step_timeout_pin "$file" "$REQUIRED_LANE_STEP_3" "$LIGHT_LANE_STEP_TIMEOUT_MINUTES" 1 || return 1
  expect_exact "        run: $REQUIRED_COMMAND_1" "$file" 1 || return 1
  expect_exact "        run: $REQUIRED_COMMAND_2" "$file" 1 || return 1
  expect_exact "        run: $REQUIRED_COMMAND_3" "$file" 1 || return 1
  expect_exact "        run: $COLLECT_COMMAND_1" "$file" 1 || return 1
  expect_exact "        run: $COLLECT_COMMAND_2" "$file" 1 || return 1
  expect_exact "        run: $COLLECT_COMMAND_3" "$file" 1 || return 1
  expect_exact "        uses: actions/checkout@$CHECKOUT_SHA" "$file" 4 || return 1
  expect_exact "        uses: actions/upload-artifact@$UPLOAD_SHA" "$file" 3 || return 1
  expect_exact '          persist-credentials: false' "$file" 4 || return 1
  expect_exact '          fetch-depth: 0' "$file" 4 || return 1
  expect_exact '          retention-days: 7' "$file" 3 || return 1
  expect_exact '          if-no-files-found: error' "$file" 3 || return 1
  expect_exact '        if: always()' "$file" 6 || return 1
  if_count=$(count_contains 'if:' "$file")
  [ "$if_count" -eq 9 ] || { reason="workflow.if-count:$if_count"; return 1; }
  expect_contains "PURITY_LLVM: $LINUX_PURITY_LLVM" "$file" 2 || return 1
  # CMake's default search finds /usr/bin/cc (GCC) before clang; both full shards pin CC explicitly.
  expect_contains "CC: $LINUX_PURITY_LLVM/clang" "$file" 2 || return 1
  expect_contains "manifest=$LINUX_LLVM_MANIFEST" "$file" 2 || return 1
  expect_contains "$WASMTIME_LINUX_URL" "$file" 2 || return 1
  expect_contains "$WASMTIME_LINUX_SHA" "$file" 2 || return 1
  expect_contains "$WASMTIME_VERSION" "$file" 2 || return 1
  expect_contains "$KITWARE_KEY_FPR" "$file" 2 || return 1
  expect_contains "$KITWARE_REPO" "$file" 2 || return 1
  expect_contains 'sudo apt-get install -y "$dir"/pool/main/l/llvm-toolchain-21/*.deb' "$file" 2 || return 1
  expect_contains 'sha256sum --check -' "$file" 4 || return 1
  expect_contains 'ci-environment.sh --check' "$file" 2 || return 1
  expect_contains 'ci-workflow.sh --collect-evidence' "$file" 3 || return 1
  expect_contains 'ci-required-evidence' "$file" 12 || return 1
  expect_contains 'ci-required-evidence-shard-1' "$file" 3 || return 1
  expect_contains 'ci-required-evidence-shard-2' "$file" 3 || return 1
  expect_contains 'ci-required-evidence-shard-3' "$file" 3 || return 1
  expect_contains 'CI_JOB_STATUS: ${{ job.status }}' "$file" 3 || return 1
  expect_contains '>> "$GITHUB_ENV"' "$file" 8 || return 1
  # The classifier resolves the PR base/head or the push before/after and emits code=.
  block_expect_exact "$file" "$CLASSIFY_JOB" "    timeout-minutes: $CLASSIFY_JOB_MINUTES" 1 || return 1
  block_expect_exact "$file" "$CLASSIFY_JOB" '    outputs:' 1 || return 1
  block_expect_exact "$file" "$CLASSIFY_JOB" '      code: ${{ steps.classify.outputs.code }}' 1 || return 1
  block_expect_exact "$file" "$CLASSIFY_JOB" '        id: classify' 1 || return 1
  block_expect_contains "$file" "$CLASSIFY_JOB" 'scripts/classify-changes.sh --base "$base" --head "$head"' 1 || return 1
  block_expect_contains "$file" "$CLASSIFY_JOB" '>> "$GITHUB_OUTPUT"' 1 || return 1
  # The full shards gate on the classifier; the light shard always runs and installs nothing.
  for id in "$REQUIRED_JOB_1" "$REQUIRED_JOB_2"; do
    block_expect_exact "$file" "$id" '    needs: classify' 1 || return 1
    block_expect_exact "$file" "$id" "    if: needs.classify.outputs.code == 'true'" 1 || return 1
    block_expect_contains "$file" "$id" 'Install the pinned LLVM 21 toolchain' 1 || return 1
    block_expect_contains "$file" "$id" 'Install the pinned CMake from the Kitware archive' 1 || return 1
    block_expect_contains "$file" "$id" 'Install the pinned Wasmtime release' 1 || return 1
    block_expect_contains "$file" "$id" 'ci-environment.sh --check' 1 || return 1
  done
  for id in "$REQUIRED_JOB_1" "$REQUIRED_JOB_2" "$REQUIRED_JOB_3"; do
    [ "$(block_first_step "$file" "$id")" = "$EXPORT_STEP_NAME" ] || { reason="workflow.step-order:$id"; return 1; }
  done
  export_step_check "$file" || return 1
  block_expect_exact "$file" "$REQUIRED_JOB_3" '    needs: classify' 0 || return 1
  block_expect_exact "$file" "$REQUIRED_JOB_3" "    if: needs.classify.outputs.code == 'true'" 0 || return 1
  block_expect_contains "$file" "$REQUIRED_JOB_3" 'Install the pinned LLVM' 0 || return 1
  block_expect_contains "$file" "$REQUIRED_JOB_3" 'Install the pinned CMake' 0 || return 1
  block_expect_contains "$file" "$REQUIRED_JOB_3" 'Install the pinned Wasmtime' 0 || return 1
  block_expect_contains "$file" "$REQUIRED_JOB_3" 'ci-environment.sh --check' 0 || return 1
  # The single required context: every shard result is evaluated explicitly.
  block_expect_exact "$file" "$AGGREGATOR_JOB" '    needs: [classify, required-shard-1, required-shard-2, required-shard-3]' 1 || return 1
  block_expect_exact "$file" "$AGGREGATOR_JOB" '    if: always()' 1 || return 1
  block_expect_exact "$file" "$AGGREGATOR_JOB" "    timeout-minutes: $AGGREGATOR_JOB_MINUTES" 1 || return 1
  block_expect_contains "$file" "$AGGREGATOR_JOB" 'CLASSIFY: ${{ needs.classify.result }}' 1 || return 1
  block_expect_contains "$file" "$AGGREGATOR_JOB" 'SHARD1: ${{ needs.required-shard-1.result }}' 1 || return 1
  block_expect_contains "$file" "$AGGREGATOR_JOB" 'SHARD2: ${{ needs.required-shard-2.result }}' 1 || return 1
  block_expect_contains "$file" "$AGGREGATOR_JOB" 'SHARD3: ${{ needs.required-shard-3.result }}' 1 || return 1
  block_expect_contains "$file" "$AGGREGATOR_JOB" 'skipped' 2 || return 1
  permission_count=$(awk '/^permissions:$/ { inside=1; next } inside && /^[^ ]/ { inside=0 } inside && /^  [a-z_]+: (read|write|none)$/ { n++ } END { print n + 0 }' "$file")
  [ "$permission_count" -eq 1 ] || { reason="workflow.permission-count:$permission_count"; return 1; }
  forbidden_tokens "$file" || return 1
  # The PR workflow has no scheduled lane; that belongs to platform-gate.yml.
  grep -Fq 'schedule:' "$file" && { reason="workflow.forbidden:schedule:"; return 1; }
  local actual_events expected_events
  actual_events=$(sed -n '/^on:$/,/^permissions:$/p' "$file" | sed '$d')
  expected_events=$(cat <<'EOF'
on:
  push:
    branches: [main]
  pull_request:
    branches: [main]
  workflow_dispatch:

EOF
)
  if [ "$actual_events" != "$expected_events" ]; then
    reason=workflow.event-block
    return 1
  fi
  concurrency_check "$file" || return 1
  reason=""
  return 0
}

platform_gate_check() {
  local file=${1:-$WORKFLOW_PLATFORM} job_count id
  [ -f "$file" ] && [ ! -L "$file" ] || { reason=platform.missing; return 1; }
  expect_exact "name: $PLATFORM_WORKFLOW_TITLE" "$file" 1 || return 1
  expect_exact 'permissions:' "$file" 1 || return 1
  expect_exact '  contents: read' "$file" 1 || return 1
  expect_exact '  actions: read' "$file" 1 || return 1
  expect_exact 'jobs:' "$file" 1 || return 1
  job_count=$(job_count_of "$file")
  [ "$job_count" -eq 3 ] || { reason="platform.job-count:$job_count"; return 1; }
  for id in guard macos windows; do expect_exact "  $id:" "$file" 1 || return 1; done
  expect_exact '    runs-on: ubuntu-24.04' "$file" 1 || return 1
  expect_exact '    runs-on: macos-15' "$file" 1 || return 1
  expect_exact '    runs-on: windows-latest' "$file" 1 || return 1
  expect_exact '  schedule:' "$file" 1 || return 1
  expect_contains 'cron:' "$file" 1 || return 1
  expect_contains 'workflow_dispatch:' "$file" 1 || return 1
  expect_contains 'workflow_call:' "$file" 1 || return 1
  # The guard compares the last successful run with the main head and skips when it already covers it.
  block_expect_exact "$file" guard '    outputs:' 1 || return 1
  block_expect_exact "$file" guard '      needed: ${{ steps.guard.outputs.needed }}' 1 || return 1
  block_expect_contains "$file" guard 'gh run list --workflow platform-gate.yml' 1 || return 1
  block_expect_contains "$file" guard 'needed=false' 1 || return 1
  block_expect_contains "$file" guard 'needed=true' 1 || return 1
  # The macOS job runs all three shards with the pinned Homebrew bottle and aarch64 Wasmtime.
  block_expect_exact "$file" macos '    needs: guard' 1 || return 1
  block_expect_exact "$file" macos "    if: needs.guard.outputs.needed == 'true'" 1 || return 1
  block_expect_contains "$file" macos "PURITY_LLVM: /opt/homebrew/opt/llvm@21/bin" 1 || return 1
  block_expect_contains "$file" macos "$LLVM_FORMULA_REF/Formula/l/llvm@21.rb" 1 || return 1
  block_expect_contains "$file" macos "$LLVM_BOTTLE_SHA" 2 || return 1
  block_expect_contains "$file" macos "$WASMTIME_URL" 1 || return 1
  block_expect_contains "$file" macos "$WASMTIME_SHA" 1 || return 1
  block_expect_contains "$file" macos '--out build/check/platform-shard-1 --shard 1/3' 1 || return 1
  block_expect_contains "$file" macos '--out build/check/platform-shard-2 --shard 2/3' 1 || return 1
  block_expect_contains "$file" macos '--out build/check/platform-shard-3 --shard 3/3' 1 || return 1
  # The Windows job is a compile-only probe and is not labelled a required lane.
  block_expect_exact "$file" windows '    needs: guard' 1 || return 1
  block_expect_exact "$file" windows "    if: needs.guard.outputs.needed == 'true'" 1 || return 1
  block_expect_contains "$file" windows 'Windows compile probe (not a required lane)' 1 || return 1
  block_expect_contains "$file" windows 'cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang' 1 || return 1
  block_expect_contains "$file" windows 'cmake --build build' 1 || return 1
  block_expect_contains "$file" windows 'ctest --test-dir build' 1 || return 1
  forbidden_tokens "$file" || return 1
  concurrency_check "$file" "$PLATFORM_CONCURRENCY_GROUP" || return 1
  reason=""
  return 0
}

release_check() {
  local file=${1:-$WORKFLOW_RELEASE} job_count id permission_count forbidden
  [ -f "$file" ] && [ ! -L "$file" ] || { reason=release.missing; return 1; }
  expect_exact "name: $RELEASE_WORKFLOW_TITLE" "$file" 1 || return 1
  expect_exact 'jobs:' "$file" 1 || return 1
  job_count=$(job_count_of "$file")
  [ "$job_count" -eq 5 ] || { reason="release.job-count:$job_count"; return 1; }
  for id in preflight linux macos windows publish; do expect_exact "  $id:" "$file" 1 || return 1; done
  expect_exact '    runs-on: ubuntu-24.04' "$file" 3 || return 1
  expect_exact '    runs-on: macos-15' "$file" 1 || return 1
  expect_exact '    runs-on: windows-latest' "$file" 1 || return 1
  expect_contains 'tags:' "$file" 1 || return 1
  # The trigger line must be a real YAML key, not a comment; the quoted literal must appear once.
  expect_exact "    tags: ['v*']" "$file" 1 || return 1
  expect_contains "'v*'" "$file" 1 || return 1
  expect_contains 'workflow_dispatch:' "$file" 1 || return 1
  expect_exact "        uses: actions/checkout@$CHECKOUT_SHA" "$file" 5 || return 1
  expect_exact "        uses: actions/upload-artifact@$UPLOAD_SHA" "$file" 2 || return 1
  expect_exact "        uses: actions/download-artifact@$DOWNLOAD_SHA" "$file" 1 || return 1
  # The preflight refuses an unsafe, absent or moved tag, an existing release, a dirty tree,
  # a missing notes file and a wrong asset set before any build starts.
  block_expect_contains "$file" preflight 'docs/release-notes/$TAG.md' 1 || return 1
  block_expect_contains "$file" preflight 'git ls-remote --tags' 1 || return 1
  block_expect_contains "$file" preflight 'git rev-parse HEAD' 1 || return 1
  block_expect_contains "$file" preflight 'gh release view' 1 || return 1
  block_expect_contains "$file" preflight 'git status --porcelain' 1 || return 1
  block_expect_contains "$file" preflight 'checks/release-assets.expected' 1 || return 1
  # T-66-12: the tag must be v-prefixed and shell-safe, and the existing-release lookup must
  # fail closed on any outcome other than a not-found response.
  block_expect_exact "$file" preflight '            v*) ;;' 1 || return 1
  block_expect_contains "$file" preflight '*[!0-9A-Za-z._-]*)' 1 || return 1
  block_expect_contains "$file" preflight '*"release not found"*|*"Not Found"*)' 1 || return 1
  block_expect_contains "$file" preflight 'the release lookup failed unexpectedly' 1 || return 1
  # Each platform gate must wait for the preflight, so a build cannot start before the gate.
  for id in linux macos windows; do
    block_expect_exact "$file" "$id" '    needs: preflight' 1 || return 1
  done
  # Every release checkout refuses persisted credentials.
  expect_exact '          persist-credentials: false' "$file" 5 || return 1
  # Each platform reruns its own gate from scratch and stages through the release command,
  # handing it the resolved tag so the staged .info matches the published version.
  block_expect_contains "$file" linux 'scripts/release.sh --platform linux-x86_64' 1 || return 1
  block_expect_contains "$file" macos 'scripts/release.sh --platform macos-arm64' 1 || return 1
  for id in linux macos; do
    block_expect_contains "$file" "$id" 'scripts/check.sh --lane required --require-clean --out build/check/release-' 1 || return 1
    block_expect_contains "$file" "$id" '--version "$TAG"' 1 || return 1
  done
  block_expect_contains "$file" windows 'cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang' 1 || return 1
  # The Linux gate runs the same lane, so it needs the same explicit compiler choice.
  block_expect_contains "$file" linux "CC: $LINUX_PURITY_LLVM/clang" 1 || return 1
  # The publish job depends on the preflight and every platform, refuses skipped/cancelled,
  # verifies every checksum, asserts the owner-approved asset list and only then creates a
  # prerelease with the reviewed notes file.
  block_expect_exact "$file" publish '    needs: [preflight, linux, macos, windows]' 1 || return 1
  block_expect_exact "$file" publish '    if: always()' 1 || return 1
  block_expect_exact "$file" publish '    permissions:' 1 || return 1
  block_expect_exact "$file" publish '      contents: write' 1 || return 1
  block_expect_contains "$file" publish 'PREFLIGHT: ${{ needs.preflight.result }}' 1 || return 1
  block_expect_contains "$file" publish 'LINUX: ${{ needs.linux.result }}' 1 || return 1
  block_expect_contains "$file" publish 'MACOS: ${{ needs.macos.result }}' 1 || return 1
  block_expect_contains "$file" publish 'WINDOWS: ${{ needs.windows.result }}' 1 || return 1
  block_expect_contains "$file" publish 'skipped and cancelled refuse' 1 || return 1
  block_expect_contains "$file" publish "find dist -mindepth 2 -maxdepth 2 -name 'SHA256SUMS-*'" 1 || return 1
  block_expect_contains "$file" publish 'sha256sum --check --strict' 2 || return 1
  block_expect_contains "$file" publish 'checks/release-assets.expected' 2 || return 1
  block_expect_contains "$file" publish 'vars.RELEASE_OWNER_APPROVED' 2 || return 1
  block_expect_contains "$file" publish 'gh release create "$TAG" --prerelease --verify-tag' 1 || return 1
  block_expect_contains "$file" publish '--notes-file "docs/release-notes/$TAG.md"' 1 || return 1
  # contents: write is the only write permission and only the publish job has it.
  permission_count=$(grep -Fc 'contents: write' "$file")
  [ "$permission_count" -eq 1 ] || { reason="release.write-permission-count:$permission_count"; return 1; }
  expect_exact '  contents: read' "$file" 1 || return 1
  for forbidden in \
    'pull_request_target' 'workflow_run' 'secrets.' 'write-all' 'packages: write' \
    'id-token: write' 'actions/cache' 'cache:' 'strategy:' 'container:' 'services:' \
    'self-hosted' 'continue-on-error:' '|| true' 'paths:' 'paths-ignore:'; do
    if grep -Fq -- "$forbidden" "$file"; then
      reason="release.forbidden:$forbidden"
      return 1
    fi
  done
  concurrency_check "$file" "$RELEASE_CONCURRENCY_GROUP" '  cancel-in-progress: false' || return 1
  reason=""
  return 0
}

workflow_check_all() {
  workflow_check "$WORKFLOW" || return 1
  platform_gate_check "$WORKFLOW_PLATFORM" || return 1
  release_check "$WORKFLOW_RELEASE" || return 1
  return 0
}

timeout_allowed() {
  local configured=$1 maximum=$2
  case "$configured:$maximum" in *[!0-9:]*) return 1 ;; esac
  [ "$configured" -le "$maximum" ]
}

record_field() {
  local file=$1 key=$2 wanted=$3 count value
  count=$(awk -F= -v k="$key" '$1 == k { n++ } END { print n + 0 }' "$file")
  [ "$count" -eq 1 ] || return 1
  value=$(sed -n "s/^$key=//p" "$file")
  [ "$value" = "$wanted" ]
}

# Print the key=value lines of the hosted window record with the highest window_sequence.
# Each line equal to the format line starts a record; the closing fence line ends it. A record
# without a sequence counts as 0 and a later record wins a tie. A file with no format line (the
# selftest fixtures) is one record.
latest_window_record() {
  awk '
    function flush() {
      if (inrec && (!have || seq + 0 >= bestseq + 0)) { best = buf; bestseq = seq; have = 1 }
      inrec = 0
    }
    $0 == "format=phase4-hosted-window-v1" { flush(); inrec = 1; fmt = 1; seq = 0; buf = $0 "\n"; all = all $0 "\n"; next }
    /^```/ { flush(); next }
    /^[a-z_0-9]+=/ {
      all = all $0 "\n"
      if (inrec) {
        buf = buf $0 "\n"
        if ($0 ~ /^window_sequence=[0-9]+$/) { seq = $0; sub(/^window_sequence=/, "", seq) }
      }
    }
    END { flush(); if (fmt) printf "%s", best; else printf "%s", all }
  ' "$1"
}

authority_check() {
  local g5=${1:-$G5} windows=${2:-$WINDOWS} actual workflow_sha latest g5_seq win_seq
  [ -f "$g5" ] && [ ! -L "$g5" ] || { reason=authority.g5-missing; return 1; }
  workflow_sha=$(shasum -a 256 "$WORKFLOW" | awk '{ print $1 }') || { reason=authority.workflow-hash; return 1; }
  # NOTE (G10, 2026-12-03): project_license=unselected below is the FROZEN approval-time text of the owner-approved record, not the current licence
  # (current: Apache-2.0, asserted by checks/check-ledger.sh; docs/decisions/G10-licence.md). The record is never rewritten to match.
  # NOTE (G5 sixth amendment, 2026-12-03): repository_actions/enable_actions/max_runs are the FROZEN approval-time text of the owner-approved record, not the
  # current state (Actions are enabled by the owner; docs/decisions/github-settings-and-actions-2026-12-03.md). The record is never rewritten to match.
  for actual in \
    'decision=approved' \
    'repository=szTheory/superfriendo' \
    'visibility=private' \
    'default_branch=main' \
    "workflow=$WORKFLOW" \
    "workflow_sha256=$workflow_sha" \
    "checkout_action_sha=$CHECKOUT_SHA" \
    "upload_action_sha=$UPLOAD_SHA" \
    'runner_label=ubuntu-24.04' \
    'runner_arch=X64' \
    'max_job_minutes=35' \
    'max_required_step_minutes=20' \
    'lane_target_seconds=240' \
    'lane_target_enforcement=reported-not-enforced' \
    'amended_max_run_cost_usd=1.55' \
    'max_runs=one' \
    'workflow_triggers=push-main,pull-request-main,workflow_dispatch' \
    'push_paths_ignore=none' \
    'concurrency=per-ref-cancel-in-progress' \
    'repository_actions=disabled-until-runtime-window' \
    'enable_actions=after-window-approval' \
    'repeat_run_spend=owner-accepted-per-trigger' \
    'account_billing=unknown-accepted' \
    'artifact_retention_days=7' \
    'core_mutants_row_timeout_seconds=900' \
    'required_jobs=5' \
    'shard_count=3' \
    'core_mutants_b_row_timeout_seconds=900' \
    'shard_assignment=core-mutants:1,core-mutants-b:2,light-lane:3' \
    'pr_ci=linux-only' \
    'required_context=CI required' \
    'platform_gate=weekly-on-main-change' \
    'release_publish=owner-gated' \
    'light_lane_shard=3' \
    'linux_llvm_manifest=checks/ci-toolchain-linux.sha256' \
    'wasmtime_linux_asset=wasmtime-v50.0.1-x86_64-linux.tar.xz' \
    "wasmtime_linux_asset_sha256=$WASMTIME_LINUX_SHA" \
    "kitware_key_fingerprint=$KITWARE_KEY_FPR" \
    'release_assets_file=checks/release-assets.expected' \
    "llvm_formula_ref=$LLVM_FORMULA_REF" \
    "llvm_formula_sha256=$LLVM_FORMULA_SHA" \
    "llvm_bottle_sha256=$LLVM_BOTTLE_SHA" \
    'llvm_download_ceiling_bytes=1073741824' \
    'llvm_installed_ceiling_bytes=4294967296' \
    'llvm_license=Apache-2.0 WITH LLVM-exception' \
    'wasmtime_version=50.0.1' \
    'wasmtime_asset=wasmtime-v50.0.1-aarch64-macos.tar.xz' \
    "wasmtime_asset_sha256=$WASMTIME_SHA" \
    'wasmtime_download_ceiling_bytes=67108864' \
    'wasmtime_installed_ceiling_bytes=134217728' \
    'wasmtime_license=Apache-2.0 WITH LLVM-exception' \
    'repository_creation=approved' \
    'source_upload=approved' \
    'hosted_execution=window-gated' \
    'public_visibility=not-authorized' \
    'project_license=unselected' \
    'prior_candidate_result=dispatch-rejected-http-422-no-run-no-compute' \
    'prior_hosted_run_result=run-46765782584-failed-llvm-install-lane-not-run' \
    'prior_hosted_run_result_2=run-46772683523-failed-llvm-size-check-lane-not-run' \
    'installed_size_method=du-sk-cellar-llvm@21-no-dereference' \
    'prior_hosted_run_result_3=run-46786464626-lane-pass-collector-failed-evidence-incomplete' \
    'evidence_identity_source=build-check-run-identity-txt-copied-to-required' \
    'install_method=local-tap-superfriendo-local-trusted-no-git-fully-qualified' \
    'hosted_total_spend_cap_usd=5'; do
    if ! record_field "$g5" "${actual%%=*}" "${actual#*=}"; then
      reason=authority.g5-scope-mismatch
      return 1
    fi
  done
  grep -Eq '^source_commit=[0-9a-f]{40}$' "$g5" || { reason=authority.source-commit-unbound; return 1; }
  grep -Eq '^source_tree_sha256=[0-9a-f]{64}$' "$g5" || { reason=authority.source-tree-unbound; return 1; }
  grep -Eq '^owner_reply=.+$' "$g5" || { reason=authority.owner-reply-missing; return 1; }
  grep -Eq '^owner_reply_attribution=owner$' "$g5" || { reason=authority.owner-attribution-missing; return 1; }
  grep -Eq '^decision_date=[0-9]{4}-[0-9]{2}-[0-9]{2}$' "$g5" || { reason=authority.date-missing; return 1; }
  grep -Eq '^local_qualified_commit=[0-9a-f]{40}$' "$g5" || { reason=authority.local-qualified-unbound; return 1; }
  grep -Eq '^amendment_owner_reply=.+$' "$g5" || { reason=authority.amendment-reply-missing; return 1; }
  grep -Eq '^amendment_owner_reply_attribution=owner$' "$g5" || { reason=authority.amendment-attribution-missing; return 1; }
  grep -Eq '^amendment_date=[0-9]{4}-[0-9]{2}-[0-9]{2}$' "$g5" || { reason=authority.amendment-date-missing; return 1; }
  grep -Eq '^correction_owner_reply=.+$' "$g5" || { reason=authority.correction-reply-missing; return 1; }
  grep -Eq '^correction_owner_reply_attribution=owner$' "$g5" || { reason=authority.correction-attribution-missing; return 1; }
  grep -Eq '^correction_date=[0-9]{4}-[0-9]{2}-[0-9]{2}$' "$g5" || { reason=authority.correction-date-missing; return 1; }
  grep -Eq '^install_fix_owner_reply=.+$' "$g5" || { reason=authority.install-fix-reply-missing; return 1; }
  grep -Eq '^install_fix_owner_reply_attribution=owner$' "$g5" || { reason=authority.install-fix-attribution-missing; return 1; }
  grep -Eq '^install_fix_date=[0-9]{4}-[0-9]{2}-[0-9]{2}$' "$g5" || { reason=authority.install-fix-date-missing; return 1; }
  [ -f "$windows" ] && [ ! -L "$windows" ] || { reason=authority.runtime-window-missing; return 1; }
  latest=$(latest_window_record "$windows")
  printf '%s\n' "$latest" | grep -Eq '^decision=approved$' || { reason=authority.runtime-window-not-approved; return 1; }
  printf '%s\n' "$latest" | grep -Eq '^hosted_runs=1$' || { reason=authority.runtime-window-scope; return 1; }
  # The 2026-12-17 Linux PR-CI owner decision supersedes the one-shot hosted-window model. When the
  # G5 record points at that decision, the consumed-window requirement is replaced by the new
  # record's binding (which carries the same owner attribution and a fresh workflow hash). Without
  # the pointer the old one-window gate still applies.
  if [ -n "$(g5_superseded_by "$g5")" ]; then
    linux_pr_ci_check "$(g5_superseded_by "$g5")" || return 1
  else
    printf '%s\n' "$latest" | grep -Eq '^hosted_consumed=no$' || { reason=authority.runtime-window-consumed; return 1; }
  fi
  grep -Eq '^correction_owner_reply=.+$' "$windows" || { reason=authority.runtime-window-correction-missing; return 1; }
  printf '%s\n' "$latest" | grep -Eq '^install_fix_owner_reply=.+$' || { reason=authority.runtime-window-install-fix-missing; return 1; }
  g5_seq=$(sed -n 's/^runtime_window_sequence=//p' "$g5")
  win_seq=$(printf '%s\n' "$latest" | sed -n 's/^window_sequence=//p')
  case "$g5_seq:$win_seq" in
    :*|*:|*[!0-9:]*) reason=authority.window-sequence-mismatch; return 1 ;;
  esac
  [ "$g5_seq" = "$win_seq" ] || { reason=authority.window-sequence-mismatch; return 1; }
  reason=""
  return 0
}

# Print the decision file named by the G5 record's runtime_window_superseded_by field, if any.
g5_superseded_by() {  # G5
  sed -n 's/^runtime_window_superseded_by=//p' "$1"
}

# The Linux PR-CI decision that supersedes the one-shot hosted-window model. It is bound to the
# current required workflow bytes and to the same repository, owner and pin set.
linux_pr_ci_check() {
  local file=${1:-docs/decisions/G5-linux-pr-ci-2026-12-17.md} workflow_sha actual
  [ -f "$file" ] && [ ! -L "$file" ] || { reason=authority.linux-pr-missing; return 1; }
  workflow_sha=$(shasum -a 256 "$WORKFLOW" | awk '{ print $1 }') || { reason=authority.workflow-hash; return 1; }
  for actual in \
    'format=phase4-g5-linux-pr-ci-v1' \
    'decision=approved' \
    'repository=szTheory/superfriendo' \
    "workflow=$WORKFLOW" \
    "workflow_sha256=$workflow_sha" \
    'runner_label=ubuntu-24.04' \
    'runner_arch=X64' \
    'required_context=CI required' \
    'pr_ci=linux-only' \
    'platform_gate=weekly-on-main-change' \
    'release_publish=owner-gated' \
    'shard_count=3' \
    'required_jobs=5' \
    'workflow_triggers=push-main,pull-request-main,workflow_dispatch' \
    'push_paths_ignore=none' \
    "checkout_action_sha=$CHECKOUT_SHA" \
    "upload_action_sha=$UPLOAD_SHA" \
    "download_action_sha=$DOWNLOAD_SHA" \
    "linux_llvm_manifest=$LINUX_LLVM_MANIFEST" \
    'wasmtime_linux_asset=wasmtime-v50.0.1-x86_64-linux.tar.xz' \
    "wasmtime_linux_asset_sha256=$WASMTIME_LINUX_SHA" \
    "kitware_key_fingerprint=$KITWARE_KEY_FPR" \
    'release_assets_file=checks/release-assets.expected' \
    'supersedes=runtime-window-one-shot-model'; do
    if ! record_field "$file" "${actual%%=*}" "${actual#*=}"; then
      reason=authority.linux-pr-scope-mismatch
      return 1
    fi
  done
  grep -Eq '^owner_reply=.+$' "$file" || { reason=authority.linux-pr-owner-reply; return 1; }
  grep -Eq '^owner_reply_attribution=owner$' "$file" || { reason=authority.linux-pr-owner-attribution; return 1; }
  grep -Eq '^decision_date=2026-12-17$' "$file" || { reason=authority.linux-pr-date; return 1; }
  reason=""
  return 0
}

# Hosted-candidate delta allowlist: paths that may differ from the locally qualified tree.
# Arguments are repo-relative paths; the first path outside the allowlist refuses.
delta_paths_allowed() {
  local path
  for path in "$@"; do
    case "$path" in
      .github/workflows/required.yml|.github/workflows/platform-gate.yml|.github/workflows/release.yml|checks/ci-workflow.sh|checks/ci-toolchain-linux.sha256|checks/release-assets.expected|checks/dag.tsv|scripts/classify-changes.sh|docs/checks.md|docs/decisions/G5-hosting.md|docs/decisions/G5-linux-pr-ci-2026-12-17.md|docs/decisions/G5-release-tag-trigger-2026-12-19.md|docs/decisions/phase4-runtime-windows.md|docs/decisions/phase4-hosted-probe-2026-12-01.md|docs/performance.md|docs/release.md|docs/release-notes/README.md) ;;
      .planning/*) ;;
      *) reason="authority.delta-out-of-scope:$path"; return 1 ;;
    esac
  done
  return 0
}

delta_check() {
  local g5=${1:-$G5} lq sc paths count
  lq=$(sed -n 's/^local_qualified_commit=//p' "$g5")
  sc=$(sed -n 's/^source_commit=//p' "$g5")
  printf '%s\n' "$lq" | grep -Eq '^[0-9a-f]{40}$' || { reason=authority.delta-ancestry; return 1; }
  printf '%s\n' "$sc" | grep -Eq '^[0-9a-f]{40}$' || { reason=authority.delta-ancestry; return 1; }
  git cat-file -e "$lq^{commit}" 2>/dev/null || { reason=authority.delta-ancestry; return 1; }
  git cat-file -e "$sc^{commit}" 2>/dev/null || { reason=authority.delta-ancestry; return 1; }
  git merge-base --is-ancestor "$lq" "$sc" 2>/dev/null || { reason=authority.delta-ancestry; return 1; }
  git merge-base --is-ancestor "$sc" HEAD 2>/dev/null || { reason=authority.delta-ancestry; return 1; }
  paths=$(git diff --name-only "$lq" HEAD) || { reason=authority.delta-ancestry; return 1; }
  count=0
  while IFS= read -r path; do
    [ -n "$path" ] || continue
    delta_paths_allowed "$path" || return 1
    count=$((count + 1))
  done <<EOP
$paths
EOP
  reason=""
  echo "ci-workflow: hosted candidate delta from $(printf '%s' "$lq" | cut -c1-12) is limited to $count allowed paths"
}

execution_guard() {
  authority_check "${1:-$G5}" "${2:-$WINDOWS}" || return 1
  reason=external-executor-unavailable
  return 1
}

collect_evidence() {
  local target=${1:-${CI_EVIDENCE_DIR:-}} base run_count run_dir result_file file identity_path identity_tree identity_src identity_found
  local shard=${3:-${CI_SHARD:-}} cmd shard_i shard_n identity_shard
  identity_tree=missing
  identity_found=yes
  [ -n "$target" ] || { reason=evidence.directory-unset; return 1; }
  case "$target" in /*) ;; *) reason=evidence.directory-not-absolute; return 1 ;; esac
  cmd=$REQUIRED_COMMAND
  shard_i=""; shard_n=""
  if [ -n "$shard" ]; then
    case "$shard" in */*) ;; *) reason="evidence.shard-field:$shard"; return 1 ;; esac
    case "$shard" in *[!0-9/]*|/*|*/) reason="evidence.shard-field:$shard"; return 1 ;; esac
    shard_i=${shard%%/*}; shard_n=${shard#*/}
    case "$shard_i" in ''|*[!0-9]*|0|0[0-9]*) reason="evidence.shard-field:$shard"; return 1 ;; esac
    case "$shard_n" in ''|*[!0-9]*|0|0[0-9]*) reason="evidence.shard-field:$shard"; return 1 ;; esac
    [ "$shard_i" -le "$shard_n" ] || { reason="evidence.shard-field:$shard"; return 1; }
    cmd=$(shard_command "$shard_i" "$shard_n")
  fi
  mkdir -p "$target" || { reason=evidence.directory-create; return 1; }
  base=${2:-build/check}
  [ -d "$base" ] || base=""
  {
    echo 'format=superfriendo-ci-hosted-evidence-v1'
    echo "run_id=${GITHUB_RUN_ID:-missing}"
    echo "run_attempt=${GITHUB_RUN_ATTEMPT:-missing}"
    echo "event=${GITHUB_EVENT_NAME:-missing}"
    echo "workflow=${GITHUB_WORKFLOW:-missing}"
    echo "job=${GITHUB_JOB:-missing}"
    echo "runner_os=${RUNNER_OS:-missing}"
    echo "runner_arch=${RUNNER_ARCH:-missing}"
    echo "source_commit=${GITHUB_SHA:-$(git rev-parse HEAD 2>/dev/null || echo missing)}"
    echo "checked_out_commit=$(git rev-parse HEAD 2>/dev/null || echo missing)"
    echo "job_status=${CI_JOB_STATUS:-missing}"
    echo "required_command=$cmd"
    echo 'required_invocations=1'
    echo 'hosted_evidence=yes'
    [ -z "$shard" ] || echo "shard=$shard"
  } > "$target/hosted.tsv" || { reason=evidence.manifest-write; return 1; }
  if [ -n "$base" ]; then
    mkdir -p "$target/required" || { reason=evidence.copy-directory; return 1; }
    run_count=0
    for run_dir in "$base"/*; do
      [ -d "$run_dir" ] || continue
      [ -f "$run_dir/results.tsv" ] || continue
      run_count=$((run_count + 1))
      result_file=$run_dir/results.tsv
      cp "$result_file" "$target/required/results.tsv" || { reason=evidence.copy-results; return 1; }
      for file in timing.txt reconcile.txt; do
        [ ! -f "$run_dir/$file" ] || cp "$run_dir/$file" "$target/required/$file" || { reason=evidence.copy-record; return 1; }
      done
      if [ -d "$run_dir/logs" ]; then
        cp -R "$run_dir/logs" "$target/required/logs" || { reason=evidence.copy-logs; return 1; }
      fi
    done
    # scripts/check.sh keeps results under the run directory, but checks/identity-validate.sh
    # writes the identity record one level up, next to work/ (the parent of CHECK_OUT). Only the
    # shard that owns identity-validate carries it (checks/dag.tsv `shard`); every other shard
    # records identity=absent and source_tree_sha256=missing and does not fail.
    identity_shard=1
    if [ -n "$shard" ]; then
      identity_shard=$(awk -F '\t' '$1 == "identity-validate" { print ($5 == "" ? 1 : $5) }' checks/dag.tsv)
      case "$identity_shard" in ''|*[!0-9]*) identity_shard=1 ;; esac
    fi
    identity_found=no
    if [ -z "$shard" ] || [ "$shard_i" = "$identity_shard" ]; then
      identity_src="$base/run-identity.txt"
      if [ -f "$identity_src" ] && [ ! -L "$identity_src" ]; then
        cp "$identity_src" "$target/required/run-identity.txt" || { reason=evidence.copy-identity; return 1; }
        identity_path="$target/required/run-identity.txt"
        identity_tree=$(sed -n 's/^source_tree_sha256=//p' "$identity_path")
        identity_found=yes
      fi
      [ "$run_count" -gt 0 ] || identity_found=yes
      if [ -n "$shard" ] && [ "$identity_found" = yes ]; then
        echo 'identity=present' >> "$target/hosted.tsv" || { reason=evidence.manifest-write; return 1; }
      fi
    else
      identity_found=yes
      echo 'identity=absent' >> "$target/hosted.tsv" || { reason=evidence.manifest-write; return 1; }
    fi
    echo "required_result_dirs=$run_count" >> "$target/hosted.tsv" || { reason=evidence.manifest-write; return 1; }
    echo "source_tree_sha256=${identity_tree:-missing}" >> "$target/hosted.tsv" || { reason=evidence.manifest-write; return 1; }
  else
    echo 'required_result_dirs=0' >> "$target/hosted.tsv" || { reason=evidence.manifest-write; return 1; }
    echo 'source_tree_sha256=missing' >> "$target/hosted.tsv" || { reason=evidence.manifest-write; return 1; }
  fi
  if [ -n "${CI_ENV_REPORT:-}" ] && [ -f "$CI_ENV_REPORT" ]; then
    # The Export step places the report inside the target; copying a file onto itself is not a copy.
    if [ ! "$CI_ENV_REPORT" -ef "$target/environment.tsv" ]; then
      cp "$CI_ENV_REPORT" "$target/environment.tsv" || { reason=evidence.copy-environment; return 1; }
    fi
  fi
  if [ "$identity_found" != yes ]; then
    reason=evidence.identity-source-missing
    return 1
  fi
  reason=""
  echo "ci-workflow: evidence staged at $target"
}

evidence_check() {
  local dir=${1:-} file rows expected actual id outcome exit_code row_reason started duration control actual_rows expected_id row_index
  local source_commit checked_out_commit source_tree identity_path identity_commit identity_tree run_complete current_tree expected_inventory run_id run_attempt event
  [ -n "$dir" ] && [ -d "$dir" ] || { reason=evidence.directory-missing; return 1; }
  file="$dir/hosted.tsv"
  [ -f "$file" ] && [ ! -L "$file" ] || { reason=evidence.manifest-missing; return 1; }
  record_field "$file" required_command "$REQUIRED_COMMAND" || { reason=evidence.command-mismatch; return 1; }
  record_field "$file" required_invocations 1 || { reason=evidence.invocation-count; return 1; }
  record_field "$file" hosted_evidence yes || { reason=evidence.not-hosted; return 1; }
  run_id=$(sed -n 's/^run_id=//p' "$file")
  run_attempt=$(sed -n 's/^run_attempt=//p' "$file")
  event=$(sed -n 's/^event=//p' "$file")
  printf '%s\n' "$run_id" | grep -Eq '^[0-9]+$' || { reason=evidence.run-id; return 1; }
  printf '%s\n' "$run_attempt" | grep -Eq '^[1-9][0-9]*$' || { reason=evidence.run-attempt; return 1; }
  case "$event" in push|pull_request|workflow_dispatch) ;; *) reason=evidence.event; return 1 ;; esac
  record_field "$file" run_id "$run_id" || { reason=evidence.run-id-count; return 1; }
  record_field "$file" run_attempt "$run_attempt" || { reason=evidence.run-attempt-count; return 1; }
  record_field "$file" event "$event" || { reason=evidence.event-count; return 1; }
  record_field "$file" workflow "$WORKFLOW_TITLE" || { reason=evidence.workflow-mismatch; return 1; }
  record_field "$file" job required || { reason=evidence.job-mismatch; return 1; }
  record_field "$file" runner_os macOS || { reason=evidence.runner-os; return 1; }
  record_field "$file" runner_arch ARM64 || { reason=evidence.runner-arch; return 1; }
  record_field "$file" job_status success || { reason=evidence.job-not-success; return 1; }
  record_field "$file" required_result_dirs 1 || { reason=evidence.result-dir-count; return 1; }
  source_commit=$(sed -n 's/^source_commit=//p' "$file")
  checked_out_commit=$(sed -n 's/^checked_out_commit=//p' "$file")
  source_tree=$(sed -n 's/^source_tree_sha256=//p' "$file")
  printf '%s\n' "$source_commit" | grep -Eq '^[0-9a-f]{40}$' || { reason=evidence.source-commit; return 1; }
  [ "$source_commit" = "$checked_out_commit" ] || { reason=evidence.checkout-commit-mismatch; return 1; }
  printf '%s\n' "$source_tree" | grep -Eq '^[0-9a-f]{64}$' || { reason=evidence.source-tree; return 1; }
  [ "$(git rev-parse HEAD 2>/dev/null)" = "$source_commit" ] || { reason=evidence.local-commit-mismatch; return 1; }
  file="$dir/required/results.tsv"
  [ -f "$file" ] && [ ! -L "$file" ] || { reason=evidence.results-missing; return 1; }
  awk -F '\t' '$1 ~ /^RUN-COMPLETE/ { n++ } END { if (n != 1) exit 1 }' "$file" || { reason=evidence.completion-missing-or-duplicate; return 1; }
  expected="$dir/.expected.$$"
  actual="$dir/.actual.$$"
  awk -F '\t' '$1 !~ /^#/ && $2 == "required" { print $1 }' checks/inventory.tsv > "$expected" || { reason=evidence.inventory-read; return 1; }
  awk -F '\t' 'NF == 8 && $1 !~ /^RUN-COMPLETE/ { print $2 "\t" $3 "\t" $4 "\t" $5 "\t" $8 }' "$file" > "$actual" || { rm -f "$expected" "$actual"; reason=evidence.results-read; return 1; }
  rows=$(wc -l < "$expected" | tr -d '[:space:]')
  [ "$rows" -gt 0 ] || { rm -f "$expected" "$actual"; reason=evidence.inventory-empty; return 1; }
  actual_rows=$(wc -l < "$actual" | tr -d '[:space:]')
  [ "$actual_rows" = "$rows" ] || { rm -f "$expected" "$actual"; reason=evidence.missing-or-duplicate-row; return 1; }
  run_complete=$(awk -F ' ' '$1 == "RUN-COMPLETE" { print $2 " " $3 }' "$file")
  [ "$run_complete" = "required=$rows passed=$rows" ] || { rm -f "$expected" "$actual"; reason=evidence.incomplete-run; return 1; }
  row_index=0
  while IFS="$TAB" read -r id outcome exit_code row_reason control; do
    expected_id=$(sed -n "$((row_index + 1))p" "$expected")
    if [ "$id" != "$expected_id" ]; then rm -f "$expected" "$actual"; reason=evidence.row-order-or-id; return 1; fi
    if [ "$outcome" != PASS ] || [ "$exit_code" != 0 ] || [ "$row_reason" != - ] || [ "$control" != PASS ]; then
      rm -f "$expected" "$actual"
      case "$row_reason:$exit_code" in
        E_SKIPPED:*|*:77) reason=evidence.row-skipped ;;
        E_CANCELLED:129|E_CANCELLED:130|E_CANCELLED:143) reason=evidence.row-cancelled ;;
        E_TIMEOUT:*) reason=evidence.row-timeout ;;
        *) reason=evidence.row-failed ;;
      esac
      return 1
    fi
    row_index=$((row_index + 1))
  done < "$actual"
  rm -f "$expected" "$actual"
  identity_path="$dir/required/run-identity.txt"
  [ -f "$identity_path" ] && [ ! -L "$identity_path" ] || { reason=evidence.identity-missing; return 1; }
  identity_commit=$(sed -n 's/^source_commit=//p' "$identity_path")
  identity_tree=$(sed -n 's/^source_tree_sha256=//p' "$identity_path")
  [ "$identity_commit" = "$source_commit" ] || { reason=evidence.identity-commit-mismatch; return 1; }
  [ "$identity_tree" = "$source_tree" ] || { reason=evidence.identity-tree-mismatch; return 1; }
  grep -Fxq 'worktree=clean' "$identity_path" || { reason=evidence.identity-worktree; return 1; }
  expected_inventory=$(shasum -a 256 checks/inventory.tsv | awk '{ print $1 }')
  grep -Fxq "check_inventory_sha256=$expected_inventory" "$identity_path" || { reason=evidence.identity-inventory; return 1; }
  current_tree=$(/bin/bash scripts/tree-hash.sh) || { reason=evidence.tree-hash; return 1; }
  current_tree=${current_tree%% *}
  [ "$current_tree" = "$source_tree" ] || { reason=evidence.source-tree-mismatch; return 1; }
  reason=""
  echo "ci-workflow: retained required evidence is complete ($rows rows, all controls passed)"
}

# Merged shard evidence: the union of the per-shard artifacts must cover the stable required
# inventory exactly once. Each artifact is one shard; the shard set is exactly {1/N..N/N}. This is
# enforced by --selftest and a manual audit, not by a CI step (neither job runs --evidence-check
# over both artifacts). A temp dir holds the derived assigned-id lists; it is removed on return.
evidence_check_merged() {
  local t
  t=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ci-merged.XXXXXX") || { reason=evidence.shard-temp; return 1; }
  if evidence_check_merged_inner "$t" "$@"; then
    rm -rf "$t"
    return 0
  fi
  rm -rf "$t"
  return 1
}

evidence_check_merged_inner() {
  local t=$1; shift
  local n=$# i j k dir file shard shard_i shard_n tree c
  local run_id run_attempt event workflow source_commit checked_out_commit
  local shared_run_id="" shared_run_attempt="" shared_event="" shared_workflow="" shared_commit="" shared_checkout=""
  local tok_shard tok_assigned tok_run tok_passed assigned_n rows passed aid pid pout pexit preason pctl
  local identity_count identity_i identity_shard idfile identity_commit identity_tree current_tree
  local -a dirs si sn commits trees
  i=0
  for dir in "$@"; do dirs[$i]=$dir; i=$((i+1)); done
  n=$i
  [ "$n" -gt 0 ] || { reason=evidence.shard-directory-missing; return 1; }

  # Pass 1: each artifact's manifest, shard shape and the fields every artifact must share.
  i=0
  while [ "$i" -lt "$n" ]; do
    dir=${dirs[$i]}
    [ -d "$dir" ] || { reason="evidence.shard-directory-missing:$dir"; return 1; }
    file="$dir/hosted.tsv"
    [ -f "$file" ] && [ ! -L "$file" ] || { reason="evidence.shard-manifest-missing:$dir"; return 1; }
    record_field "$file" hosted_evidence yes || { reason="evidence.shard-not-hosted:$dir"; return 1; }
    record_field "$file" required_invocations 1 || { reason="evidence.shard-invocation-count:$dir"; return 1; }
    record_field "$file" required_result_dirs 1 || { reason="evidence.shard-result-dir-count:$dir"; return 1; }
    record_field "$file" job_status success || { reason="evidence.shard-job-not-success:$dir"; return 1; }
    shard=$(sed -n 's/^shard=//p' "$file")
    printf '%s\n' "$shard" | grep -Eq '^[1-9][0-9]*/[1-9][0-9]*$' || { reason="evidence.shard-field:$dir:$shard"; return 1; }
    shard_i=${shard%%/*}; shard_n=${shard#*/}
    [ "$shard_i" -le "$shard_n" ] || { reason="evidence.shard-field:$dir:$shard"; return 1; }
    si[$i]=$shard_i; sn[$i]=$shard_n
    record_field "$file" job "$(shard_job_id "$shard_i")" || { reason="evidence.shard-job-mismatch:$dir"; return 1; }
    record_field "$file" required_command "$(shard_command "$shard_i" "$shard_n")" || { reason="evidence.shard-command-mismatch:$dir"; return 1; }
    run_id=$(sed -n 's/^run_id=//p' "$file")
    record_field "$file" run_id "$run_id" || { reason="evidence.shard-manifest-field:$dir:run_id"; return 1; }
    run_attempt=$(sed -n 's/^run_attempt=//p' "$file")
    record_field "$file" run_attempt "$run_attempt" || { reason="evidence.shard-manifest-field:$dir:run_attempt"; return 1; }
    event=$(sed -n 's/^event=//p' "$file")
    record_field "$file" event "$event" || { reason="evidence.shard-manifest-field:$dir:event"; return 1; }
    workflow=$(sed -n 's/^workflow=//p' "$file")
    record_field "$file" workflow "$workflow" || { reason="evidence.shard-manifest-field:$dir:workflow"; return 1; }
    source_commit=$(sed -n 's/^source_commit=//p' "$file")
    record_field "$file" source_commit "$source_commit" || { reason="evidence.shard-manifest-field:$dir:source_commit"; return 1; }
    checked_out_commit=$(sed -n 's/^checked_out_commit=//p' "$file")
    record_field "$file" checked_out_commit "$checked_out_commit" || { reason="evidence.shard-manifest-field:$dir:checked_out_commit"; return 1; }
    tree=$(sed -n 's/^source_tree_sha256=//p' "$file")
    record_field "$file" source_tree_sha256 "$tree" || { reason="evidence.shard-manifest-field:$dir:source_tree_sha256"; return 1; }
    printf '%s\n' "$run_id" | grep -Eq '^[0-9]+$' || { reason="evidence.shard-run-id:$dir"; return 1; }
    printf '%s\n' "$run_attempt" | grep -Eq '^[1-9][0-9]*$' || { reason="evidence.shard-run-attempt:$dir"; return 1; }
    case "$event" in push|pull_request|workflow_dispatch) ;; *) reason="evidence.shard-event:$dir"; return 1 ;; esac
    printf '%s\n' "$source_commit" | grep -Eq '^[0-9a-f]{40}$' || { reason="evidence.shard-source-commit:$dir"; return 1; }
    [ "$source_commit" = "$checked_out_commit" ] || { reason="evidence.shard-checkout-mismatch:$dir"; return 1; }
    commits[$i]=$source_commit
    trees[$i]=$tree
    if [ "$i" -eq 0 ]; then
      shared_run_id=$run_id; shared_run_attempt=$run_attempt; shared_event=$event
      shared_workflow=$workflow; shared_commit=$source_commit; shared_checkout=$checked_out_commit
    else
      [ "$run_id" = "$shared_run_id" ] || { reason="evidence.shard-run-id-mismatch:$dir"; return 1; }
      [ "$run_attempt" = "$shared_run_attempt" ] || { reason="evidence.shard-run-attempt-mismatch:$dir"; return 1; }
      [ "$event" = "$shared_event" ] || { reason="evidence.shard-event-mismatch:$dir"; return 1; }
      [ "$workflow" = "$shared_workflow" ] || { reason="evidence.shard-workflow-mismatch:$dir"; return 1; }
      [ "$source_commit" = "$shared_commit" ] || { reason="evidence.shard-commit-mismatch:$dir"; return 1; }
      [ "$checked_out_commit" = "$shared_checkout" ] || { reason="evidence.shard-checkout-mismatch:$dir"; return 1; }
    fi
    i=$((i+1))
  done

  # The denominator is the same for every artifact and the shard set is exactly {1/N..N/N}.
  shard_n=${sn[0]}
  i=0
  while [ "$i" -lt "$n" ]; do
    [ "${sn[$i]}" = "$shard_n" ] || { reason="evidence.shard-set:mixed-denominator"; return 1; }
    i=$((i+1))
  done
  [ "$n" -eq "$shard_n" ] || { reason="evidence.shard-set:artifacts=$n/want=$shard_n"; return 1; }
  k=1
  while [ "$k" -le "$shard_n" ]; do
    c=0; i=0
    while [ "$i" -lt "$n" ]; do [ "${si[$i]}" = "$k" ] && c=$((c+1)); i=$((i+1)); done
    [ "$c" -eq 1 ] || { reason="evidence.shard-set:shard=$k/count=$c"; return 1; }
    k=$((k+1))
  done

  # Assigned required ids per shard from the dag `shard` column; the union is the required inventory.
  awk -F '\t' 'NR==FNR { if ($1 != "id" && $1 !~ /^#/ && NF) sh[$1] = ($5 == "" ? 1 : $5); next }
    $1 != "id" && $1 !~ /^#/ && NF && $2 == "required" { print $1 "\t" (($1 in sh) ? sh[$1] : 1) }' \
    checks/dag.tsv checks/inventory.tsv > "$t/inv-shards.tsv" || { reason=evidence.shard-inventory-read; return 1; }
  awk -F '\t' -v n="$shard_n" '$2 < 1 || $2 > n { print $1 }' "$t/inv-shards.tsv" > "$t/out-of-range"
  [ ! -s "$t/out-of-range" ] || { reason="evidence.shard-union:out-of-range"; return 1; }
  k=1
  while [ "$k" -le "$shard_n" ]; do
    awk -F '\t' -v k="$k" '$2 == k { print $1 }' "$t/inv-shards.tsv" > "$t/assigned.$k"
    k=$((k+1))
  done
  cat "$t"/assigned.* > "$t/assigned.all"
  sort "$t/assigned.all" | uniq -d > "$t/dups"
  [ ! -s "$t/dups" ] || { reason="evidence.shard-union:duplicate-assignment"; return 1; }
  [ "$(grep -c . "$t/assigned.all")" -eq "$(grep -c . "$t/inv-shards.tsv")" ] || { reason="evidence.shard-union:coverage"; return 1; }
  awk -F '\t' '{ print $1 }' "$t/inv-shards.tsv" | sort > "$t/required.ids"

  # Pass 2: each artifact's results cover its assigned ids once and PASS; any other row is a
  # required producer re-run and must PASS; the RUN-COMPLETE counts must match the observed rows.
  i=0
  while [ "$i" -lt "$n" ]; do
    dir=${dirs[$i]}; k=${si[$i]}
    file="$dir/required/results.tsv"
    [ -f "$file" ] && [ ! -L "$file" ] || { reason="evidence.shard-results-missing:$dir"; return 1; }
    [ "$(awk -F ' ' '$1 == "RUN-COMPLETE" { c++ } END { print c + 0 }' "$file")" -eq 1 ] || { reason="evidence.shard-completion:$dir"; return 1; }
    read -r tok_shard tok_assigned tok_run tok_passed <<EOR
$(awk -F ' ' '$1 == "RUN-COMPLETE" { print $2, $3, $4, $5; exit }' "$file")
EOR
    [ "$tok_shard" = "shard=$k/$shard_n" ] || { reason="evidence.shard-completion-shard:$dir"; return 1; }
    assigned_n=$(grep -c . "$t/assigned.$k")
    [ "$tok_assigned" = "assigned=$assigned_n" ] || { reason="evidence.shard-assigned-count:$dir"; return 1; }
    rows=$(awk -F '\t' 'NF == 8 && $1 !~ /^RUN-COMPLETE/ && $1 !~ /^#/ { n++ } END { print n + 0 }' "$file")
    passed=$(awk -F '\t' 'NF == 8 && $1 !~ /^RUN-COMPLETE/ && $1 !~ /^#/ && $3 == "PASS" { n++ } END { print n + 0 }' "$file")
    [ "$tok_run" = "run=$rows" ] || { reason="evidence.shard-run-count:$dir"; return 1; }
    [ "$tok_passed" = "passed=$passed" ] || { reason="evidence.shard-passed-count:$dir"; return 1; }
    [ "$passed" -eq "$rows" ] || { reason="evidence.shard-row-failed:$dir"; return 1; }
    while IFS= read -r aid; do
      [ -n "$aid" ] || continue
      [ "$(awk -F '\t' -v id="$aid" 'NF == 8 && $2 == id { n++ } END { print n + 0 }' "$file")" -eq 1 ] || { reason="evidence.shard-row-missing:$dir:$aid"; return 1; }
      [ "$(awk -F '\t' -v id="$aid" 'NF == 8 && $2 == id && $3 == "PASS" && $4 == 0 && $5 == "-" && $8 == "PASS" { print 1 }' "$file")" = 1 ] || { reason="evidence.shard-row-failed:$dir:$aid"; return 1; }
    done < "$t/assigned.$k"
    awk -F '\t' -v af="$t/assigned.$k" 'BEGIN { while ((getline l < af) > 0) a[l] = 1 }
      NF == 8 && $1 !~ /^RUN-COMPLETE/ && $1 !~ /^#/ && !($2 in a) { print $2 "\t" $3 "\t" $4 "\t" $5 "\t" $8 }' "$file" > "$t/producers.$i"
    while IFS="$TAB" read -r pid pout pexit preason pctl; do
      [ -n "$pid" ] || continue
      grep -qxF "$pid" "$t/required.ids" || { reason="evidence.shard-row-unlisted:$dir:$pid"; return 1; }
      { [ "$pout" = PASS ] && [ "$pexit" = 0 ] && [ "$preason" = - ] && [ "$pctl" = PASS ]; } || { reason="evidence.shard-producer-failed:$dir:$pid"; return 1; }
    done < "$t/producers.$i"
    i=$((i+1))
  done

  # Exactly one artifact carries run-identity.txt, on the shard that owns identity-validate. It must
  # name every artifact's commit and the current tree; an artifact that states a tree must match it.
  identity_count=0; identity_i=0
  i=0
  while [ "$i" -lt "$n" ]; do
    dir=${dirs[$i]}
    if [ -f "$dir/required/run-identity.txt" ] && [ ! -L "$dir/required/run-identity.txt" ]; then
      identity_count=$((identity_count+1)); identity_i=$i
    fi
    i=$((i+1))
  done
  [ "$identity_count" -ne 0 ] || { reason="evidence.shard-identity-missing"; return 1; }
  [ "$identity_count" -eq 1 ] || { reason="evidence.shard-identity-duplicate"; return 1; }
  identity_shard=$(awk -F '\t' '$1 == "identity-validate" { print ($5 == "" ? 1 : $5) }' checks/dag.tsv)
  case "$identity_shard" in ''|*[!0-9]*) identity_shard=1 ;; esac
  [ "${si[$identity_i]}" = "$identity_shard" ] || { reason="evidence.shard-identity-source"; return 1; }
  idfile="${dirs[$identity_i]}/required/run-identity.txt"
  identity_commit=$(sed -n 's/^source_commit=//p' "$idfile")
  identity_tree=$(sed -n 's/^source_tree_sha256=//p' "$idfile")
  printf '%s\n' "$identity_commit" | grep -Eq '^[0-9a-f]{40}$' || { reason="evidence.shard-identity-commit"; return 1; }
  printf '%s\n' "$identity_tree" | grep -Eq '^[0-9a-f]{64}$' || { reason="evidence.shard-identity-tree"; return 1; }
  grep -Fxq 'worktree=clean' "$idfile" || { reason="evidence.shard-identity-worktree"; return 1; }
  [ "$(shasum -a 256 checks/inventory.tsv | awk '{ print $1 }')" = "$(sed -n 's/^check_inventory_sha256=//p' "$idfile")" ] || { reason="evidence.shard-identity-inventory"; return 1; }
  [ "$identity_commit" = "$shared_commit" ] || { reason="evidence.shard-identity-commit-mismatch"; return 1; }
  i=0
  while [ "$i" -lt "$n" ]; do
    [ "${commits[$i]}" = "$identity_commit" ] || { reason="evidence.shard-identity-commit-mismatch:${dirs[$i]}"; return 1; }
    if [ "${trees[$i]}" != "missing" ] && [ "${trees[$i]}" != "$identity_tree" ]; then
      reason="evidence.shard-identity-tree-mismatch:${dirs[$i]}"; return 1
    fi
    i=$((i+1))
  done
  current_tree=$(/bin/bash scripts/tree-hash.sh) || { reason=evidence.shard-current-tree; return 1; }
  current_tree=${current_tree%% *}
  [ "$current_tree" = "$identity_tree" ] || { reason="evidence.shard-identity-current-tree"; return 1; }
  reason=""
  echo "ci-workflow: retained shard evidence is complete ($n shards, union covers the required inventory once)"
}

# Dispatch: one unsharded artifact keeps the exact-coverage check; two or more (or one artifact
# that declares shard=) go through the merged union check.
evidence_check_all() {
  local n=$EVIDENCE_COUNT first
  [ "$n" -gt 0 ] || { reason=evidence.directory-missing; return 1; }
  first=${EVIDENCE_DIRS[0]}
  if [ "$n" -gt 1 ]; then
    # More than one artifact is always the shard union; a non-shard artifact here is refused.
    evidence_check_merged "${EVIDENCE_DIRS[@]}"
  elif [ -f "$first/hosted.tsv" ] && grep -q '^shard=' "$first/hosted.tsv" 2>/dev/null; then
    evidence_check_merged "$first"
  else
    evidence_check "$first"
  fi
}

write_review_report() {
  local dir=${1:-build/check/ci-workflow}
  mkdir -p "$dir" || { reason=review-report-directory; return 1; }
  workflow_check_all || { echo "FAIL-REASON: ci.$reason" >&2; return 1; }
  {
    echo 'format=superfriendo-ci-review-v1'
    echo "workflow_sha256=$(shasum -a 256 "$WORKFLOW" | awk '{ print $1 }')"
    echo "platform_workflow_sha256=$(shasum -a 256 "$WORKFLOW_PLATFORM" | awk '{ print $1 }')"
    echo "release_workflow_sha256=$(shasum -a 256 "$WORKFLOW_RELEASE" | awk '{ print $1 }')"
    echo "inventory_sha256=$(shasum -a 256 checks/inventory.tsv | awk '{ print $1 }')"
    echo "required_command_1=$REQUIRED_COMMAND_1"
    echo "required_command_2=$REQUIRED_COMMAND_2"
    echo "required_command_3=$REQUIRED_COMMAND_3"
    echo 'required_command_count=3'
    echo 'job_count=5'
    echo 'classify_job=classify'
    echo 'aggregator_job=ci-required'
    echo 'aggregator_name=CI required'
    echo 'runner=ubuntu-24.04'
    echo 'platform_runners=macos-15,windows-latest'
    echo 'contents_permission=read'
    echo "checkout_action_sha=$CHECKOUT_SHA"
    echo "upload_action_sha=$UPLOAD_SHA"
    echo "download_action_sha=$DOWNLOAD_SHA"
    echo "linux_llvm_manifest=$LINUX_LLVM_MANIFEST"
    echo "wasmtime_linux_asset_sha256=$WASMTIME_LINUX_SHA"
    echo "kitware_key_fingerprint=$KITWARE_KEY_FPR"
    echo "llvm21_formula_ref=$LLVM_FORMULA_REF"
    echo "llvm21_formula_sha256=$LLVM_FORMULA_SHA"
    echo "llvm21_bottle_sha256=$LLVM_BOTTLE_SHA"
    echo "wasmtime_version=$WASMTIME_VERSION"
    echo "wasmtime_asset_sha256=$WASMTIME_SHA"
    echo 'release_assets_file=checks/release-assets.expected'
    echo 'release_publish=owner-gated'
    echo "lane_target_seconds=$LANE_TARGET_SECONDS"
    echo 'lane_target_enforcement=reported-not-enforced'
    echo "lane_step_timeout_minutes=$LANE_STEP_TIMEOUT_MINUTES"
    echo "light_lane_step_timeout_minutes=$LIGHT_LANE_STEP_TIMEOUT_MINUTES"
    echo "job_timeout_minutes=$MAX_JOB_MINUTES"
    echo "artifact_retention_days=$ARTIFACT_RETENTION_DAYS"
    echo 'selection=all-required-in-inventory-order'
    echo 'local_report=configuration-only'
    echo 'hosted_execution=none'
    echo 'runtime_qualification=none'
    echo 'external_write=none'
  } > "$dir/configuration.tsv" || { reason=review-report-write; return 1; }
  echo "ci-workflow: configuration-only review report at $dir/configuration.tsv"
}

# Print FILE with NEW_LINE added after every line equal to ANCHOR_EXACT.
insert_after() {
  awk -v anchor="$2" -v added="$3" '{ print } $0 == anchor { print added }' "$1"
}

# Print FILE with the first line equal to LINE_EXACT moved to just before the first line equal
# to BEFORE_EXACT (two passes over the same file).
move_line_before() {
  awk -v moved="$2" -v target="$3" '
    NR == FNR { if (!from && $0 == moved) from = NR; if (!to && $0 == target) to = NR; next }
    FNR == from { next }
    FNR == to { print moved }
    { print }
  ' "$1" "$1"
}

# Run workflow_check on a scratch copy; it must refuse with a pin or order reason.
expect_llvm_refusal() {
  workflow_check "$2" >/dev/null 2>&1 && { fail "selftest-$1-passed"; return 1; }
  case "$reason" in workflow.line-count:*|workflow.fragment-count:*|workflow.llvm-order:*) return 0 ;; esac
  fail "selftest-$1-reason"
  return 1
}

# Build a directory shaped like the output of scripts/check.sh: work/, the sentinel, one run
# directory with results, timing, reconcile and logs, and the identity record at the base
# (the parent of work/, where checks/identity-validate.sh writes it).
# Args: BASE TREE COMMIT.
make_layout() {
  local base=$1 tree=$2 commit=$3 run=20261202T000000Z-1
  mkdir -p "$base/work" "$base/$run/logs" || return 1
  : > "$base/.superfriendo-check-out"
  make_fixture "$base/$run/results.tsv" || return 1
  echo 'fixture timing' > "$base/$run/timing.txt"
  echo 'fixture reconcile' > "$base/$run/reconcile.txt"
  echo 'fixture log' > "$base/$run/logs/row.log"
  {
    echo 'format=superfriendo-run-identity-v1'
    echo "source_commit=$commit"
    echo "source_tree_sha256=$tree"
    echo 'worktree=clean'
    echo "check_inventory_sha256=$(shasum -a 256 checks/inventory.tsv | awk '{ print $1 }')"
  } > "$base/run-identity.txt"
}

# The collector depends on where the real runner and the identity row write their files. Pin the
# source fragments that define that layout; a changed fragment must be reviewed against the
# collector. Args: CHECK_SH IDENTITY_SH.
layout_check() {
  [ "$(count_contains 'RESULTS="$RUND/results.tsv"' "$1")" -eq 1 ] || { reason=layout.results-path; return 1; }
  [ "$(count_contains 'CHECK_OUT="$OUT/work"' "$1")" -eq 1 ] || { reason=layout.check-out; return 1; }
  [ "$(count_contains 'OUT=$(dirname "$CHECK_OUT")' "$2")" -eq 1 ] || { reason=layout.identity-out; return 1; }
  [ "$(count_contains 'REC="$OUT/run-identity.txt"' "$2")" -eq 1 ] || { reason=layout.identity-record; return 1; }
  reason=""
}

make_fixture() {
  local dest=$1
  awk -F '\t' '$1 !~ /^#/ && $2 == "required" { printf "fixture\t%s\tPASS\t0\t-\t0\t0\tPASS\n", $1; n++ } END { printf "RUN-COMPLETE required=%d passed=%d\n", n, n }' checks/inventory.tsv > "$dest"
}

# Build one shard's results.tsv from the real dag plan: every SELECTED row PASS, then the honest
# shard RUN-COMPLETE line. The assigned and run counts come from the plan, not from the fixture.
make_shard_results() {  # DEST K N
  local dest=$1 k=$2 n=$3 plan assigned run
  plan=$(awk -v mode=plan -v lane=required -v inv=checks/inventory.tsv -v shard="$k" -v shards="$n" -f scripts/lib/dag.awk checks/dag.tsv) || return 1
  case "$plan" in *"DAG E_"*) return 1 ;; esac
  assigned=$(printf '%s\n' "$plan" | awk -F '\037' '$5 == 1 { n++ } END { print n + 0 }')
  run=$(printf '%s\n' "$plan" | awk -F '\037' '$4 == 1 { n++ } END { print n + 0 }')
  {
    printf '%s\n' "$plan" | awk -F '\037' '$4 == 1 { printf "fixture\t%s\tPASS\t0\t-\t0\t0\tPASS\n", $1 }'
    printf 'RUN-COMPLETE shard=%s/%s assigned=%s run=%s passed=%s\n' "$k" "$n" "$assigned" "$run" "$run"
  } > "$dest"
}

# Build a directory shaped like one shard's scripts/check.sh output. Only the shard that owns
# identity-validate writes the identity record (IDENTITY=no for every other shard).
make_shard_layout() {  # BASE K N TREE COMMIT [IDENTITY]
  local base=$1 k=$2 n=$3 tree=$4 commit=$5 ident=${6:-yes}
  local run="20261202T000000Z-$k"
  mkdir -p "$base/work" "$base/$run/logs" || return 1
  : > "$base/.superfriendo-check-out"
  make_shard_results "$base/$run/results.tsv" "$k" "$n" || return 1
  echo 'fixture timing' > "$base/$run/timing.txt"
  echo 'fixture reconcile' > "$base/$run/reconcile.txt"
  echo 'fixture log' > "$base/$run/logs/row.log"
  if [ "$ident" = yes ]; then
    {
      echo 'format=superfriendo-run-identity-v1'
      echo "source_commit=$commit"
      echo "source_tree_sha256=$tree"
      echo 'worktree=clean'
      echo "check_inventory_sha256=$(shasum -a 256 checks/inventory.tsv | awk '{ print $1 }')"
    } > "$base/run-identity.txt"
  fi
}

selftest() {
  local temp fixture expected_rows row_count exact_equal above result first_id first_line source_tree collect_head
  SELFTEST_TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ci-selftest.XXXXXX") || { fail selftest-temp; return 1; }
  temp=$SELFTEST_TMP
  trap 'if [ -n "$SELFTEST_TMP" ]; then rm -rf "$SELFTEST_TMP"; fi' EXIT HUP INT TERM
  workflow_check "$WORKFLOW" || { echo "FAIL-REASON: ci.$reason" >&2; return 1; }
  platform_gate_check "$WORKFLOW_PLATFORM" || { echo "FAIL-REASON: ci.$reason" >&2; return 1; }
  release_check "$WORKFLOW_RELEASE" || { echo "FAIL-REASON: ci.$reason" >&2; return 1; }
  actionlint_check "$WORKFLOW" || { echo "FAIL-REASON: ci.$reason" >&2; return 1; }
  actionlint_check "$WORKFLOW_PLATFORM" || { echo "FAIL-REASON: ci.$reason" >&2; return 1; }
  actionlint_check "$WORKFLOW_RELEASE" || { echo "FAIL-REASON: ci.$reason" >&2; return 1; }
  timeout_allowed 240 "$LANE_TARGET_SECONDS" || { fail timeout-equality; return 1; }
  if timeout_allowed 241 "$LANE_TARGET_SECONDS"; then fail timeout-overrun; return 1; fi

  # required.yml: a duplicated lane command, a skipped job, a duplicated or removed job each refuse.
  awk -v command="        run: $REQUIRED_COMMAND_1" '{ print; if ($0 == command) print }' "$WORKFLOW" > "$temp/duplicate-command.yml"
  workflow_check "$temp/duplicate-command.yml" >/dev/null 2>&1 && { fail selftest-duplicate-command-passed; return 1; }
  case "$reason" in workflow.line-count:*) ;; *) fail selftest-duplicate-command-reason; return 1 ;; esac
  awk '/^  classify:$/ { print; print "    if: false"; next } { print }' "$WORKFLOW" > "$temp/skipped-job.yml"
  workflow_check "$temp/skipped-job.yml" >/dev/null 2>&1 && { fail selftest-skipped-job-passed; return 1; }
  [ "$reason" = workflow.if-count:10 ] || { fail selftest-skipped-job-reason; return 1; }
  awk '/^  classify:$/ { print; print "  extra:"; next } { print }' "$WORKFLOW" > "$temp/duplicate-job.yml"
  workflow_check "$temp/duplicate-job.yml" >/dev/null 2>&1 && { fail selftest-duplicate-job-passed; return 1; }
  [ "$reason" = workflow.job-count:6 ] || { fail selftest-duplicate-job-reason; return 1; }
  awk '/^  required-shard-3:$/ { skip = 1; next } skip && /^  [^ ]/ { skip = 0 } skip { next } { print }' "$WORKFLOW" > "$temp/missing-job.yml"
  workflow_check "$temp/missing-job.yml" >/dev/null 2>&1 && { fail selftest-missing-job-passed; return 1; }
  [ "$reason" = workflow.job-count:4 ] || { fail selftest-missing-job-reason; return 1; }
  # A wrong or missing --shard refuses.
  sed 's#--shard 1/3#--shard 2/3#g' "$WORKFLOW" > "$temp/wrong-shard.yml"
  workflow_check "$temp/wrong-shard.yml" >/dev/null 2>&1 && { fail selftest-wrong-shard-passed; return 1; }
  case "$reason" in workflow.line-count:*|workflow.fragment-count:*) ;; *) fail selftest-wrong-shard-reason; return 1 ;; esac
  sed 's#--require-clean --shard 1/3#--require-clean#' "$WORKFLOW" > "$temp/missing-shard.yml"
  workflow_check "$temp/missing-shard.yml" >/dev/null 2>&1 && { fail selftest-missing-shard-passed; return 1; }
  case "$reason" in workflow.line-count:*|workflow.fragment-count:*) ;; *) fail selftest-missing-shard-reason; return 1 ;; esac
  # Permissions, triggers and path filters.
  awk '/^  contents: read$/ { print; print "  actions: read"; next } { print }' "$WORKFLOW" > "$temp/expanded-permissions.yml"
  workflow_check "$temp/expanded-permissions.yml" >/dev/null 2>&1 && { fail selftest-expanded-permissions-passed; return 1; }
  [ "$reason" = workflow.permission-count:2 ] || { fail selftest-expanded-permissions-reason; return 1; }
  awk '/^  workflow_dispatch:$/ { print "  workflow_call:" } { print }' "$WORKFLOW" > "$temp/extra-trigger.yml"
  workflow_check "$temp/extra-trigger.yml" >/dev/null 2>&1 && { fail selftest-extra-trigger-passed; return 1; }
  [ "$reason" = workflow.event-block ] || { fail selftest-extra-trigger-reason; return 1; }
  sed 's/branches: \[main\]/branches: [*]/' "$WORKFLOW" > "$temp/widened-trigger.yml"
  workflow_check "$temp/widened-trigger.yml" >/dev/null 2>&1 && { fail selftest-widened-trigger-passed; return 1; }
  [ "$reason" = workflow.event-block ] || { fail selftest-widened-trigger-reason; return 1; }
  awk '/^    branches: \[main\]$/ { n++; print; if (n == 1) print "    paths: [\"src/**\"]"; next } { print }' "$WORKFLOW" > "$temp/added-paths.yml"
  workflow_check "$temp/added-paths.yml" >/dev/null 2>&1 && { fail selftest-added-paths-passed; return 1; }
  case "$reason" in workflow.forbidden:paths:*|workflow.event-block) ;; *) fail selftest-added-paths-reason; return 1 ;; esac
  sed 's#^  cancel-in-progress: true$#  cancel-in-progress: false#' "$WORKFLOW" > "$temp/concurrency-cancel-off.yml"
  workflow_check "$temp/concurrency-cancel-off.yml" >/dev/null 2>&1 && { fail selftest-concurrency-cancel-passed; return 1; }
  case "$reason" in workflow.concurrency:*) ;; *) fail selftest-concurrency-cancel-reason; return 1 ;; esac
  sed 's#^  group: required-.*$#  group: required-branch#' "$WORKFLOW" > "$temp/concurrency-group-changed.yml"
  workflow_check "$temp/concurrency-group-changed.yml" >/dev/null 2>&1 && { fail selftest-concurrency-group-passed; return 1; }
  case "$reason" in workflow.concurrency:*) ;; *) fail selftest-concurrency-group-reason; return 1 ;; esac
  # Pinned action SHAs and the pinned Linux toolchain.
  sed "s/$CHECKOUT_SHA/0000000000000000000000000000000000000000/" "$WORKFLOW" > "$temp/wrong-checkout-pin.yml"
  workflow_check "$temp/wrong-checkout-pin.yml" >/dev/null 2>&1 && { fail selftest-wrong-checkout-pin-passed; return 1; }
  case "$reason" in workflow.line-count:*) ;; *) fail selftest-wrong-checkout-pin-reason; return 1 ;; esac
  sed "s/$UPLOAD_SHA/0000000000000000000000000000000000000000/" "$WORKFLOW" > "$temp/wrong-upload-pin.yml"
  workflow_check "$temp/wrong-upload-pin.yml" >/dev/null 2>&1 && { fail selftest-wrong-upload-pin-passed; return 1; }
  case "$reason" in workflow.line-count:*) ;; *) fail selftest-wrong-upload-pin-reason; return 1 ;; esac
  sed 's#manifest=checks/ci-toolchain-linux.sha256#manifest=checks/other.sha256#' "$WORKFLOW" > "$temp/wrong-llvm-manifest.yml"
  workflow_check "$temp/wrong-llvm-manifest.yml" >/dev/null 2>&1 && { fail selftest-wrong-llvm-manifest-passed; return 1; }
  case "$reason" in workflow.fragment-count:*) ;; *) fail selftest-wrong-llvm-manifest-reason; return 1 ;; esac
  sed "s/$WASMTIME_LINUX_SHA/0000000000000000000000000000000000000000000000000000000000000000/" "$WORKFLOW" > "$temp/wrong-wasmtime-pin.yml"
  workflow_check "$temp/wrong-wasmtime-pin.yml" >/dev/null 2>&1 && { fail selftest-wrong-wasmtime-pin-passed; return 1; }
  case "$reason" in workflow.fragment-count:*) ;; *) fail selftest-wrong-wasmtime-pin-reason; return 1 ;; esac
  # Enforced step caps: old four-minute value, 21 minutes and swapped caps each refuse.
  awk '/^      - name: Run the required lane \(shard 1 of 3\)$/ { lane=1 } lane && $0 == "        timeout-minutes: 20" { print "        timeout-minutes: 4"; lane=0; next } { print }' "$WORKFLOW" > "$temp/lane-old-cap.yml"
  workflow_check "$temp/lane-old-cap.yml" >/dev/null 2>&1 && { fail selftest-lane-old-cap-passed; return 1; }
  case "$reason" in workflow.line-count:*|workflow.step-timeout:*) ;; *) fail selftest-lane-old-cap-reason; return 1 ;; esac
  awk '/^      - name: Run the required lane \(shard 1 of 3\)$/ { lane=1 } lane && $0 == "        timeout-minutes: 20" { print "        timeout-minutes: 21"; lane=0; next } { print }' "$WORKFLOW" > "$temp/lane-cap-21.yml"
  workflow_check "$temp/lane-cap-21.yml" >/dev/null 2>&1 && { fail selftest-lane-cap-21-passed; return 1; }
  case "$reason" in workflow.line-count:*|workflow.step-timeout:*) ;; *) fail selftest-lane-cap-21-reason; return 1 ;; esac
  awk '
    /^      - name: Install the pinned Wasmtime release$/ { wc++; if (wc == 1) wasm = 1 }
    /^      - name: Run the required lane \(shard 1 of 3\)$/ { lane=1 }
    wasm && $0 == "        timeout-minutes: 2" { print "        timeout-minutes: 20"; wasm=0; next }
    lane && $0 == "        timeout-minutes: 20" { print "        timeout-minutes: 2"; lane=0; next }
    { print }' "$WORKFLOW" > "$temp/swapped-caps.yml"
  workflow_check "$temp/swapped-caps.yml" >/dev/null 2>&1 && { fail selftest-swapped-caps-passed; return 1; }
  case "$reason" in workflow.line-count:*|workflow.step-timeout:*) ;; *) fail selftest-swapped-caps-reason; return 1 ;; esac
  # Job-level runner context (the defect GitHub rejected with HTTP 422).
  awk '{ print } /^      PURITY_LLVM: / { print "      WASMTIME: ${{ runner.temp }}/wasmtime/wasmtime" }' "$WORKFLOW" > "$temp/job-runner-context.yml"
  workflow_check "$temp/job-runner-context.yml" >/dev/null 2>&1 && { fail selftest-job-runner-context-passed; return 1; }
  case "$reason" in workflow.job-level-runner-context:*) ;; *) fail selftest-job-runner-context-reason; return 1 ;; esac
  if command -v actionlint >/dev/null 2>&1; then
    actionlint_check "$temp/job-runner-context.yml" >/dev/null 2>&1 && { fail selftest-actionlint-defect-passed; return 1; }
    [ "$reason" = workflow.actionlint-failed ] || { fail selftest-actionlint-defect-reason; return 1; }
  else
    echo "ci-workflow: NOTICE actionlint not installed; actionlint negative control SKIPPED" >&2
  fi
  # Export step order and body.
  awk -v step="      - name: $EXPORT_STEP_NAME" '
    $0 == step { print "      - name: Moved earlier"; print; next }
    { print }' "$WORKFLOW" > "$temp/export-moved.yml"
  workflow_check "$temp/export-moved.yml" >/dev/null 2>&1 && { fail selftest-export-moved-passed; return 1; }
  case "$reason" in workflow.step-order:*) ;; *) fail selftest-export-moved-reason; return 1 ;; esac
  awk -v step="      - name: $EXPORT_STEP_NAME" '
    $0 == step { skip = 1; next }
    skip && /^      - name:/ { skip = 0 }
    skip { next }
    { print }' "$WORKFLOW" > "$temp/export-deleted.yml"
  workflow_check "$temp/export-deleted.yml" >/dev/null 2>&1 && { fail selftest-export-deleted-passed; return 1; }
  case "$reason" in workflow.step-order:*|workflow.export-step:*|workflow.fragment-count:*|workflow.line-count:*) ;; *) fail selftest-export-deleted-reason; return 1 ;; esac
  sed 's#RUNNER_TEMP/wasmtime/wasmtime#RUNNER_TEMP/wasmtime/other#' "$WORKFLOW" > "$temp/export-altered.yml"
  workflow_check "$temp/export-altered.yml" >/dev/null 2>&1 && { fail selftest-export-altered-passed; return 1; }
  case "$reason" in workflow.export-step:*) ;; *) fail selftest-export-altered-reason; return 1 ;; esac
  # The classifier, the light-shard exclusion and the aggregator each have a control.
  sed '/      code: \${{ steps.classify.outputs.code }}/d' "$WORKFLOW" > "$temp/no-classify-output.yml"
  workflow_check "$temp/no-classify-output.yml" >/dev/null 2>&1 && { fail selftest-no-classify-output-passed; return 1; }
  case "$reason" in workflow.block-fragment:*|workflow.block-line:*) ;; *) fail selftest-no-classify-output-reason; return 1 ;; esac
  awk '/^  required-shard-3:$/ { print; print "    steps:"; print "      - name: Install the pinned LLVM 21 toolchain"; next } { print }' "$WORKFLOW" > "$temp/shard3-installs.yml"
  workflow_check "$temp/shard3-installs.yml" >/dev/null 2>&1 && { fail selftest-shard3-installs-passed; return 1; }
  case "$reason" in workflow.block-fragment:*|workflow.block-line:*|workflow.step-order:*) ;; *) fail selftest-shard3-installs-reason; return 1 ;; esac
  awk '/^  required-shard-1:$/ { injob = 1; print; next } injob && /^    needs: classify$/ { injob = 0; next } injob && /^  [^ ]/ { injob = 0 } { print }' "$WORKFLOW" > "$temp/shard1-no-needs.yml"
  workflow_check "$temp/shard1-no-needs.yml" >/dev/null 2>&1 && { fail selftest-shard1-no-needs-passed; return 1; }
  case "$reason" in workflow.block-line:*) ;; *) fail selftest-shard1-no-needs-reason; return 1 ;; esac
  sed '/SHARD3: \${{ needs.required-shard-3.result }}/d' "$WORKFLOW" > "$temp/aggregator-weak.yml"
  workflow_check "$temp/aggregator-weak.yml" >/dev/null 2>&1 && { fail selftest-aggregator-weak-passed; return 1; }
  case "$reason" in workflow.block-fragment:*) ;; *) fail selftest-aggregator-weak-reason; return 1 ;; esac
  awk '/^jobs:$/ { print; print "  # continue-on-error: true"; next } { print }' "$WORKFLOW" > "$temp/forbidden-token.yml"
  workflow_check "$temp/forbidden-token.yml" >/dev/null 2>&1 && { fail selftest-forbidden-token-passed; return 1; }
  case "$reason" in workflow.forbidden:*) ;; *) fail selftest-forbidden-token-reason; return 1 ;; esac
  SUPERFRIENDO_REQUIRE_ACTIONLINT=0 actionlint_check "$WORKFLOW" /nonexistent/actionlint 2>"$temp/actionlint-notice.txt" || { fail selftest-actionlint-missing-default; return 1; }
  grep -q 'NOTICE actionlint not installed' "$temp/actionlint-notice.txt" || { fail selftest-actionlint-missing-notice; return 1; }
  SUPERFRIENDO_REQUIRE_ACTIONLINT=1 actionlint_check "$WORKFLOW" /nonexistent/actionlint 2>/dev/null && { fail selftest-actionlint-required-passed; return 1; }
  [ "$reason" = workflow.actionlint-missing ] || { fail selftest-actionlint-required-reason; return 1; }
  step_cap_covers_target "$LANE_STEP_TIMEOUT_MINUTES" || { fail selftest-step-cap-20; return 1; }
  step_cap_covers_target 4 || { fail selftest-step-cap-4; return 1; }
  if step_cap_covers_target 3; then fail selftest-step-cap-3-passed; return 1; fi
  if step_cap_covers_target ''; then fail selftest-step-cap-empty-passed; return 1; fi

  # platform-gate.yml: the guard, the read-only permissions and the non-required Windows probe.
  awk '/^  macos:$/ { injob = 1; print; next } injob && /^    needs: guard$/ { injob = 0; next } injob && /^  [^ ]/ { injob = 0 } { print }' "$WORKFLOW_PLATFORM" > "$temp/platform-no-guard-needs.yml"
  platform_gate_check "$temp/platform-no-guard-needs.yml" >/dev/null 2>&1 && { fail selftest-platform-guard-passed; return 1; }
  case "$reason" in workflow.block-line:*) ;; *) fail selftest-platform-guard-reason; return 1 ;; esac
  awk '/^  contents: read$/ { print; print "  contents: write"; next } { print }' "$WORKFLOW_PLATFORM" > "$temp/platform-write.yml"
  platform_gate_check "$temp/platform-write.yml" >/dev/null 2>&1 && { fail selftest-platform-write-passed; return 1; }
  case "$reason" in workflow.forbidden:*) ;; *) fail selftest-platform-write-reason; return 1 ;; esac
  sed '/^  schedule:$/d; /^    - cron:/d' "$WORKFLOW_PLATFORM" > "$temp/platform-no-schedule.yml"
  platform_gate_check "$temp/platform-no-schedule.yml" >/dev/null 2>&1 && { fail selftest-platform-no-schedule-passed; return 1; }
  case "$reason" in workflow.line-count:*) ;; *) fail selftest-platform-no-schedule-reason; return 1 ;; esac
  sed 's#Windows compile probe (not a required lane)#Windows required lane#' "$WORKFLOW_PLATFORM" > "$temp/platform-windows-required.yml"
  platform_gate_check "$temp/platform-windows-required.yml" >/dev/null 2>&1 && { fail selftest-platform-windows-required-passed; return 1; }
  case "$reason" in workflow.block-fragment:*) ;; *) fail selftest-platform-windows-required-reason; return 1 ;; esac
  sed '/gh run list --workflow platform-gate.yml/d' "$WORKFLOW_PLATFORM" > "$temp/platform-no-guard-run.yml"
  platform_gate_check "$temp/platform-no-guard-run.yml" >/dev/null 2>&1 && { fail selftest-platform-no-guard-run-passed; return 1; }
  case "$reason" in workflow.block-fragment:*) ;; *) fail selftest-platform-no-guard-run-reason; return 1 ;; esac

  # release.yml: publish depends on every platform, verifies checksums, asserts the asset list,
  # is owner-gated and is the only job with a write permission.
  awk '/^  publish:$/ { injob = 1; print; next } injob && /^    needs: \[preflight, linux, macos, windows\]$/ { injob = 0; next } injob && /^  [^ ]/ { injob = 0 } { print }' "$WORKFLOW_RELEASE" > "$temp/release-no-needs.yml"
  release_check "$temp/release-no-needs.yml" >/dev/null 2>&1 && { fail selftest-release-needs-passed; return 1; }
  case "$reason" in workflow.block-line:*) ;; *) fail selftest-release-needs-reason; return 1 ;; esac
  sed 's#^    if: always()$#    if: success()#' "$WORKFLOW_RELEASE" > "$temp/release-no-always.yml"
  release_check "$temp/release-no-always.yml" >/dev/null 2>&1 && { fail selftest-release-always-passed; return 1; }
  case "$reason" in workflow.block-line:*) ;; *) fail selftest-release-always-reason; return 1 ;; esac
  awk '/^jobs:$/ { print; print "  # token: ${{ secrets.TOKEN }}"; next } { print }' "$WORKFLOW_RELEASE" > "$temp/release-secret.yml"
  release_check "$temp/release-secret.yml" >/dev/null 2>&1 && { fail selftest-release-secret-passed; return 1; }
  case "$reason" in release.forbidden:*) ;; *) fail selftest-release-secret-reason; return 1 ;; esac
  sed '/vars.RELEASE_OWNER_APPROVED/d' "$WORKFLOW_RELEASE" > "$temp/release-no-owner-gate.yml"
  release_check "$temp/release-no-owner-gate.yml" >/dev/null 2>&1 && { fail selftest-release-owner-gate-passed; return 1; }
  case "$reason" in workflow.block-fragment:*) ;; *) fail selftest-release-owner-gate-reason; return 1 ;; esac
  awk '/^  linux:$/ { injob = 1; print; next } injob && /^    runs-on:/ { print "    permissions:"; print "      contents: write"; injob = 0 } { print }' "$WORKFLOW_RELEASE" > "$temp/release-write-linux.yml"
  release_check "$temp/release-write-linux.yml" >/dev/null 2>&1 && { fail selftest-release-write-linux-passed; return 1; }
  case "$reason" in release.write-permission-count:*) ;; *) fail selftest-release-write-linux-reason; return 1 ;; esac
  sed 's#--prerelease --verify-tag#--verify-tag#' "$WORKFLOW_RELEASE" > "$temp/release-no-prerelease.yml"
  release_check "$temp/release-no-prerelease.yml" >/dev/null 2>&1 && { fail selftest-release-prerelease-passed; return 1; }
  case "$reason" in workflow.block-fragment:*) ;; *) fail selftest-release-prerelease-reason; return 1 ;; esac
  # A commented-out or duplicated trigger line, a removed preflight, a removed notes file and a
  # wrong needs list each refuse with their own token family.
  awk -v line="    tags: ['v*']" '$0 == line { print "    # tags: ['v*']"; next } { print }' "$WORKFLOW_RELEASE" > "$temp/release-tag-commented.yml"
  release_check "$temp/release-tag-commented.yml" >/dev/null 2>&1 && { fail selftest-release-tag-commented-passed; return 1; }
  case "$reason" in workflow.line-count:*) ;; *) fail selftest-release-tag-commented-reason; return 1 ;; esac
  awk -v line="    tags: ['v*']" '$0 == line { print; print "    # tags: ['v*']"; next } { print }' "$WORKFLOW_RELEASE" > "$temp/release-tag-duplicate.yml"
  release_check "$temp/release-tag-duplicate.yml" >/dev/null 2>&1 && { fail selftest-release-tag-duplicate-passed; return 1; }
  case "$reason" in workflow.fragment-count:*) ;; *) fail selftest-release-tag-duplicate-reason; return 1 ;; esac
  awk '/^  preflight:$/ { skip = 1; next } skip && /^  [^ ]/ { skip = 0 } skip { next } { print }' "$WORKFLOW_RELEASE" > "$temp/release-no-preflight.yml"
  release_check "$temp/release-no-preflight.yml" >/dev/null 2>&1 && { fail selftest-release-no-preflight-passed; return 1; }
  case "$reason" in release.job-count:*|workflow.line-count:*) ;; *) fail selftest-release-no-preflight-reason; return 1 ;; esac
  awk '{ gsub(/--notes-file "docs\/release-notes\/\$TAG\.md" /, ""); print }' "$WORKFLOW_RELEASE" > "$temp/release-no-notes.yml"
  release_check "$temp/release-no-notes.yml" >/dev/null 2>&1 && { fail selftest-release-no-notes-passed; return 1; }
  case "$reason" in workflow.block-fragment:*) ;; *) fail selftest-release-no-notes-reason; return 1 ;; esac
  awk -v line="    needs: [preflight, linux, macos, windows]" '$0 == line { print "    needs: [linux, macos, windows]"; next } { print }' "$WORKFLOW_RELEASE" > "$temp/release-wrong-needs.yml"
  release_check "$temp/release-wrong-needs.yml" >/dev/null 2>&1 && { fail selftest-release-wrong-needs-passed; return 1; }
  case "$reason" in workflow.block-line:*) ;; *) fail selftest-release-wrong-needs-reason; return 1 ;; esac
  # Each new safety pin has a negative control: removing the property must turn release_check red.
  awk '/^  linux:$/ { injob = 1; print; next } injob && /^    needs: preflight$/ { injob = 0; next } injob && /^  [^ ]/ { injob = 0 } { print }' "$WORKFLOW_RELEASE" > "$temp/release-linux-no-needs.yml"
  release_check "$temp/release-linux-no-needs.yml" >/dev/null 2>&1 && { fail selftest-release-linux-needs-passed; return 1; }
  case "$reason" in workflow.block-line:*) ;; *) fail selftest-release-linux-needs-reason; return 1 ;; esac
  awk '$0 == "            v*) ;;" { next } { print }' "$WORKFLOW_RELEASE" > "$temp/release-no-vprefix.yml"
  release_check "$temp/release-no-vprefix.yml" >/dev/null 2>&1 && { fail selftest-release-no-vprefix-passed; return 1; }
  case "$reason" in workflow.block-line:*) ;; *) fail selftest-release-no-vprefix-reason; return 1 ;; esac
  sed '/characters outside \[0-9A-Za-z._-\]/d' "$WORKFLOW_RELEASE" > "$temp/release-no-charset.yml"
  release_check "$temp/release-no-charset.yml" >/dev/null 2>&1 && { fail selftest-release-no-charset-passed; return 1; }
  case "$reason" in workflow.block-fragment:*) ;; *) fail selftest-release-no-charset-reason; return 1 ;; esac
  sed '/the release lookup failed unexpectedly/d' "$WORKFLOW_RELEASE" > "$temp/release-no-failclosed.yml"
  release_check "$temp/release-no-failclosed.yml" >/dev/null 2>&1 && { fail selftest-release-no-failclosed-passed; return 1; }
  case "$reason" in workflow.block-fragment:*) ;; *) fail selftest-release-no-failclosed-reason; return 1 ;; esac
  awk '/^          persist-credentials: false$/ { n++; if (n == 1) next } { print }' "$WORKFLOW_RELEASE" > "$temp/release-no-persist.yml"
  release_check "$temp/release-no-persist.yml" >/dev/null 2>&1 && { fail selftest-release-no-persist-passed; return 1; }
  case "$reason" in workflow.line-count:*) ;; *) fail selftest-release-no-persist-reason; return 1 ;; esac
  awk '/^jobs:$/ { print; print "  # paths: [\"src/**\"]"; next } { print }' "$WORKFLOW_RELEASE" > "$temp/release-paths.yml"
  release_check "$temp/release-paths.yml" >/dev/null 2>&1 && { fail selftest-release-paths-passed; return 1; }
  case "$reason" in release.forbidden:paths:*) ;; *) fail selftest-release-paths-reason; return 1 ;; esac
  mkdir -p "$temp/authority"
  {
    echo 'decision=approved'
    echo 'repository=szTheory/superfriendo'
    echo 'visibility=private'
    echo 'default_branch=main'
    echo "workflow=$WORKFLOW"
    echo "workflow_sha256=$(shasum -a 256 "$WORKFLOW" | awk '{ print $1 }')"
    echo "checkout_action_sha=$CHECKOUT_SHA"
    echo "upload_action_sha=$UPLOAD_SHA"
    echo 'runner_label=ubuntu-24.04'
    echo 'runner_arch=X64'
    echo 'max_job_minutes=35'
    echo 'max_required_step_minutes=20'
    echo 'lane_target_seconds=240'
    echo 'lane_target_enforcement=reported-not-enforced'
    echo 'amended_max_run_cost_usd=1.55'
    echo 'max_runs=one'
    echo 'workflow_triggers=push-main,pull-request-main,workflow_dispatch'
    echo 'push_paths_ignore=none'
    echo 'concurrency=per-ref-cancel-in-progress'
    echo 'repository_actions=disabled-until-runtime-window'
    echo 'enable_actions=after-window-approval'
    echo 'repeat_run_spend=owner-accepted-per-trigger'
    echo 'account_billing=unknown-accepted'
    echo 'artifact_retention_days=7'
    echo 'core_mutants_row_timeout_seconds=900'
    echo 'required_jobs=5'
    echo 'shard_count=3'
    echo 'core_mutants_b_row_timeout_seconds=900'
    echo 'shard_assignment=core-mutants:1,core-mutants-b:2,light-lane:3'
    echo 'pr_ci=linux-only'
    echo 'required_context=CI required'
    echo 'platform_gate=weekly-on-main-change'
    echo 'release_publish=owner-gated'
    echo 'light_lane_shard=3'
    echo "linux_llvm_manifest=$LINUX_LLVM_MANIFEST"
    echo 'wasmtime_linux_asset=wasmtime-v50.0.1-x86_64-linux.tar.xz'
    echo "wasmtime_linux_asset_sha256=$WASMTIME_LINUX_SHA"
    echo "kitware_key_fingerprint=$KITWARE_KEY_FPR"
    echo 'release_assets_file=checks/release-assets.expected'
    echo "llvm_formula_ref=$LLVM_FORMULA_REF"
    echo "llvm_formula_sha256=$LLVM_FORMULA_SHA"
    echo "llvm_bottle_sha256=$LLVM_BOTTLE_SHA"
    echo 'llvm_download_ceiling_bytes=1073741824'
    echo 'llvm_installed_ceiling_bytes=4294967296'
    echo 'llvm_license=Apache-2.0 WITH LLVM-exception'
    echo 'wasmtime_version=50.0.1'
    echo 'wasmtime_asset=wasmtime-v50.0.1-aarch64-macos.tar.xz'
    echo "wasmtime_asset_sha256=$WASMTIME_SHA"
    echo 'wasmtime_download_ceiling_bytes=67108864'
    echo 'wasmtime_installed_ceiling_bytes=134217728'
    echo 'wasmtime_license=Apache-2.0 WITH LLVM-exception'
    echo 'repository_creation=approved'
    echo 'source_upload=approved'
    echo 'hosted_execution=window-gated'
    echo 'public_visibility=not-authorized'
    echo 'project_license=unselected'  # frozen approval-time literal, see the G10 note above
    echo 'source_commit=1111111111111111111111111111111111111111'
    echo 'source_tree_sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa'
    echo 'owner_reply=synthetic selftest fixture only'
    echo 'owner_reply_attribution=owner'
    echo 'decision_date=2026-11-12'
    echo 'local_qualified_commit=2222222222222222222222222222222222222222'
    echo 'amendment_owner_reply=synthetic selftest fixture only'
    echo 'amendment_owner_reply_attribution=owner'
    echo 'amendment_date=2026-12-01'
    echo 'correction_owner_reply=synthetic selftest fixture only'
    echo 'correction_owner_reply_attribution=owner'
    echo 'correction_date=2026-12-01'
    echo 'prior_candidate_result=dispatch-rejected-http-422-no-run-no-compute'
    echo 'prior_hosted_run_result=run-46765782584-failed-llvm-install-lane-not-run'
    echo 'prior_hosted_run_result_2=run-46772683523-failed-llvm-size-check-lane-not-run'
    echo 'installed_size_method=du-sk-cellar-llvm@21-no-dereference'
    echo 'prior_hosted_run_result_3=run-46786464626-lane-pass-collector-failed-evidence-incomplete'
    echo 'evidence_identity_source=build-check-run-identity-txt-copied-to-required'
    echo 'install_method=local-tap-superfriendo-local-trusted-no-git-fully-qualified'
    echo 'hosted_total_spend_cap_usd=5'
    echo 'runtime_window_sequence=2'
    echo 'install_fix_owner_reply=synthetic selftest fixture only'
    echo 'install_fix_owner_reply_attribution=owner'
    echo 'install_fix_date=2026-12-01'
  } > "$temp/authority/g5.tsv"
  {
    echo 'window_sequence=2'
    echo 'decision=approved'
    echo 'hosted_runs=1'
    echo 'hosted_consumed=no'
    echo 'correction_owner_reply=synthetic selftest fixture only'
    echo 'install_fix_owner_reply=synthetic selftest fixture only'
  } > "$temp/authority/windows.tsv"
  authority_check "$temp/authority/g5.tsv" "$temp/authority/windows.tsv" || { echo "FAIL-REASON: ci.selftest-authority-positive:$reason" >&2; return 1; }
  sed 's/^max_required_step_minutes=.*/max_required_step_minutes=4/' "$temp/authority/g5.tsv" > "$temp/authority/g5-old-step.tsv"
  if authority_check "$temp/authority/g5-old-step.tsv" "$temp/authority/windows.tsv"; then fail selftest-old-step-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-old-step-reason; return 1; }
  sed 's/^local_qualified_commit=.*/local_qualified_commit=not-a-commit/' "$temp/authority/g5.tsv" > "$temp/authority/g5-bad-lq.tsv"
  if authority_check "$temp/authority/g5-bad-lq.tsv" "$temp/authority/windows.tsv"; then fail selftest-bad-lq-passed; return 1; fi
  [ "$reason" = authority.local-qualified-unbound ] || { fail selftest-bad-lq-reason; return 1; }
  sed '/^correction_owner_reply=/d' "$temp/authority/g5.tsv" > "$temp/authority/g5-no-correction.tsv"
  if authority_check "$temp/authority/g5-no-correction.tsv" "$temp/authority/windows.tsv"; then fail selftest-no-correction-passed; return 1; fi
  [ "$reason" = authority.correction-reply-missing ] || { fail selftest-no-correction-reason; return 1; }
  sed 's/^prior_candidate_result=.*/prior_candidate_result=ran-successfully/' "$temp/authority/g5.tsv" > "$temp/authority/g5-prior.tsv"
  if authority_check "$temp/authority/g5-prior.tsv" "$temp/authority/windows.tsv"; then fail selftest-prior-result-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-prior-result-reason; return 1; }
  sed '/^correction_owner_reply=/d' "$temp/authority/windows.tsv" > "$temp/authority/windows-no-correction.tsv"
  if authority_check "$temp/authority/g5.tsv" "$temp/authority/windows-no-correction.tsv"; then fail selftest-window-no-correction-passed; return 1; fi
  [ "$reason" = authority.runtime-window-correction-missing ] || { fail selftest-window-no-correction-reason; return 1; }
  sed '/^install_fix_owner_reply=/d' "$temp/authority/windows.tsv" > "$temp/authority/windows-no-fix.tsv"
  if authority_check "$temp/authority/g5.tsv" "$temp/authority/windows-no-fix.tsv"; then fail selftest-window-no-fix-passed; return 1; fi
  [ "$reason" = authority.runtime-window-install-fix-missing ] || { fail selftest-window-no-fix-reason; return 1; }
  sed '/^install_fix_owner_reply=/d' "$temp/authority/g5.tsv" > "$temp/authority/g5-no-fix.tsv"
  if authority_check "$temp/authority/g5-no-fix.tsv" "$temp/authority/windows.tsv"; then fail selftest-g5-no-fix-passed; return 1; fi
  [ "$reason" = authority.install-fix-reply-missing ] || { fail selftest-g5-no-fix-reason; return 1; }
  sed 's/^prior_hosted_run_result=.*/prior_hosted_run_result=ran-successfully/' "$temp/authority/g5.tsv" > "$temp/authority/g5-prior-hosted.tsv"
  if authority_check "$temp/authority/g5-prior-hosted.tsv" "$temp/authority/windows.tsv"; then fail selftest-prior-hosted-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-prior-hosted-reason; return 1; }
  sed 's/^prior_hosted_run_result_2=.*/prior_hosted_run_result_2=ran-successfully/' "$temp/authority/g5.tsv" > "$temp/authority/g5-prior-hosted-2.tsv"
  if authority_check "$temp/authority/g5-prior-hosted-2.tsv" "$temp/authority/windows.tsv"; then fail selftest-prior-hosted-2-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-prior-hosted-2-reason; return 1; }
  sed 's/^installed_size_method=.*/installed_size_method=du-skL-cellar-llvm@21-dereference/' "$temp/authority/g5.tsv" > "$temp/authority/g5-size-method.tsv"
  if authority_check "$temp/authority/g5-size-method.tsv" "$temp/authority/windows.tsv"; then fail selftest-size-method-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-size-method-reason; return 1; }
  sed 's/^prior_hosted_run_result_3=.*/prior_hosted_run_result_3=ran-successfully/' "$temp/authority/g5.tsv" > "$temp/authority/g5-prior-hosted-3.tsv"
  if authority_check "$temp/authority/g5-prior-hosted-3.tsv" "$temp/authority/windows.tsv"; then fail selftest-prior-hosted-3-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-prior-hosted-3-reason; return 1; }
  sed 's/^evidence_identity_source=.*/evidence_identity_source=run-directory/' "$temp/authority/g5.tsv" > "$temp/authority/g5-identity-source.tsv"
  if authority_check "$temp/authority/g5-identity-source.tsv" "$temp/authority/windows.tsv"; then fail selftest-identity-source-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-identity-source-reason; return 1; }
  sed 's/^push_paths_ignore=.*/push_paths_ignore=.planning/' "$temp/authority/g5.tsv" > "$temp/authority/g5-paths-ignore.tsv"
  if authority_check "$temp/authority/g5-paths-ignore.tsv" "$temp/authority/windows.tsv"; then fail selftest-paths-ignore-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-paths-ignore-reason; return 1; }
  sed 's/^concurrency=.*/concurrency=global-cancel-in-progress/' "$temp/authority/g5.tsv" > "$temp/authority/g5-concurrency.tsv"
  if authority_check "$temp/authority/g5-concurrency.tsv" "$temp/authority/windows.tsv"; then fail selftest-concurrency-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-concurrency-reason; return 1; }
  sed 's/^core_mutants_row_timeout_seconds=.*/core_mutants_row_timeout_seconds=600/' "$temp/authority/g5.tsv" > "$temp/authority/g5-mutants-timeout.tsv"
  if authority_check "$temp/authority/g5-mutants-timeout.tsv" "$temp/authority/windows.tsv"; then fail selftest-mutants-timeout-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-mutants-timeout-reason; return 1; }
  # Shard fields: each new required_jobs/shard_count/core_mutants_b_row_timeout_seconds/
  # shard_assignment line has a drift control.
  for drift in \
    'required_jobs=3' \
    'shard_count=1' \
    'core_mutants_b_row_timeout_seconds=600' \
    'shard_assignment=core-mutants:1'; do
    key=${drift%%=*}
    sed "s/^$key=.*/$drift/" "$temp/authority/g5.tsv" > "$temp/authority/g5-shard-$key.tsv"
    if authority_check "$temp/authority/g5-shard-$key.tsv" "$temp/authority/windows.tsv"; then fail "selftest-shard-$key-passed"; return 1; fi
    [ "$reason" = authority.g5-scope-mismatch ] || { fail "selftest-shard-$key-reason"; return 1; }
  done
  sed 's/^runtime_window_sequence=.*/runtime_window_sequence=1/' "$temp/authority/g5.tsv" > "$temp/authority/g5-seq1.tsv"
  if authority_check "$temp/authority/g5-seq1.tsv" "$temp/authority/windows.tsv"; then fail selftest-seq-mismatch-passed; return 1; fi
  [ "$reason" = authority.window-sequence-mismatch ] || { fail selftest-seq-mismatch-reason; return 1; }
  sed '/^runtime_window_sequence=/d' "$temp/authority/g5.tsv" > "$temp/authority/g5-noseq.tsv"
  if authority_check "$temp/authority/g5-noseq.tsv" "$temp/authority/windows.tsv"; then fail selftest-seq-missing-passed; return 1; fi
  [ "$reason" = authority.window-sequence-mismatch ] || { fail selftest-seq-missing-reason; return 1; }
  # Two-record window history: the highest sequence is authoritative.
  {
    echo 'format=phase4-hosted-window-v1'
    echo 'window_sequence=1'
    echo 'decision=approved'
    echo 'hosted_runs=1'
    echo 'hosted_consumed=yes'
    echo 'correction_owner_reply=synthetic selftest fixture only'
    echo '```'
    echo 'prose between records'
    echo '```text'
    echo 'format=phase4-hosted-window-v1'
    echo 'window_sequence=2'
    echo 'decision=approved'
    echo 'hosted_runs=1'
    echo 'hosted_consumed=no'
    echo 'install_fix_owner_reply=synthetic selftest fixture only'
    echo '```'
  } > "$temp/authority/windows-two.tsv"
  authority_check "$temp/authority/g5.tsv" "$temp/authority/windows-two.tsv" || { echo "FAIL-REASON: ci.selftest-two-window-positive:$reason" >&2; return 1; }
  sed '/^hosted_consumed=no$/s/no/yes/' "$temp/authority/windows-two.tsv" > "$temp/authority/windows-two-consumed.tsv"
  if authority_check "$temp/authority/g5.tsv" "$temp/authority/windows-two-consumed.tsv"; then fail selftest-two-window-consumed-passed; return 1; fi
  [ "$reason" = authority.runtime-window-consumed ] || { fail selftest-two-window-consumed-reason; return 1; }
  awk '$0 == "window_sequence=2" { next } { print }' "$temp/authority/windows-two.tsv" > "$temp/authority/windows-two-noseq.tsv"
  if authority_check "$temp/authority/g5.tsv" "$temp/authority/windows-two-noseq.tsv"; then fail selftest-two-window-noseq-passed; return 1; fi
  [ "$reason" = authority.runtime-window-consumed ] || { fail selftest-two-window-noseq-reason; return 1; }
  # Prepared-not-approved latest window: an earlier approved record must not leak into the latest one.
  {
    echo 'format=phase4-hosted-window-v1'
    echo 'window_sequence=2'
    echo 'decision=approved'
    echo 'hosted_runs=1'
    echo 'hosted_consumed=yes'
    echo 'correction_owner_reply=synthetic selftest fixture only'
    echo 'install_fix_owner_reply=synthetic selftest fixture only'
    echo '```'
    echo 'prose between records'
    echo '```text'
    echo 'format=phase4-hosted-window-v1'
    echo 'window_sequence=3'
    echo 'decision=prepared-not-approved'
    echo 'hosted_runs=1'
    echo 'hosted_consumed=no'
    echo 'install_fix_owner_reply=pending-owner-decision'
    echo '```'
  } > "$temp/authority/windows-prepared.tsv"
  sed 's/^runtime_window_sequence=.*/runtime_window_sequence=3/' "$temp/authority/g5.tsv" > "$temp/authority/g5-seq3.tsv"
  if authority_check "$temp/authority/g5-seq3.tsv" "$temp/authority/windows-prepared.tsv"; then fail selftest-prepared-window-passed; return 1; fi
  [ "$reason" = authority.runtime-window-not-approved ] || { fail selftest-prepared-window-reason; return 1; }
  delta_paths_allowed .github/workflows/required.yml checks/ci-workflow.sh docs/decisions/G5-hosting.md docs/decisions/G5-release-tag-trigger-2026-12-19.md docs/release.md docs/release-notes/README.md docs/decisions/phase4-runtime-windows.md docs/decisions/phase4-hosted-probe-2026-12-01.md docs/performance.md .planning/STATE.md || { echo "FAIL-REASON: ci.selftest-delta-allowed:$reason" >&2; return 1; }
  for above in src/core.c checks/inventory.tsv scripts/check.sh .github/workflows/other.yml .planning-x/file docs/decisions/other.md; do
    if delta_paths_allowed "$above"; then fail selftest-delta-out-of-scope-passed; return 1; fi
    case "$reason" in authority.delta-out-of-scope:*) ;; *) fail selftest-delta-out-of-scope-reason; return 1 ;; esac
  done

  sed 's/^llvm_license=.*/llvm_license=GPL-3.0-only/' "$temp/authority/g5.tsv" > "$temp/authority/g5-wrong-license.tsv"
  if execution_guard "$temp/authority/g5-wrong-license.tsv" "$temp/authority/windows.tsv"; then fail selftest-wrong-license-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-wrong-license-reason; return 1; }
  sed 's/^wasmtime_license=.*/wasmtime_license=GPL-3.0-only/' "$temp/authority/g5.tsv" > "$temp/authority/g5-wrong-wasmtime-license.tsv"
  if execution_guard "$temp/authority/g5-wrong-wasmtime-license.tsv" "$temp/authority/windows.tsv"; then fail selftest-wrong-wasmtime-license-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-wrong-wasmtime-license-reason; return 1; }
  if execution_guard "$temp/missing-g5.tsv" "$temp/authority/windows.tsv"; then fail selftest-missing-authority-passed; return 1; fi
  [ "$reason" = authority.g5-missing ] || { fail selftest-missing-authority-reason; return 1; }
  if execution_guard "$temp/authority/g5.tsv" "$temp/missing-window.tsv"; then fail selftest-missing-window-passed; return 1; fi
  [ "$reason" = authority.runtime-window-missing ] || { fail selftest-missing-window-reason; return 1; }
  sed 's#^repository=szTheory/superfriendo$#repository=szTheory/wrong#' "$temp/authority/g5.tsv" > "$temp/authority/g5-mismatch.tsv"
  if execution_guard "$temp/authority/g5-mismatch.tsv" "$temp/authority/windows.tsv"; then fail selftest-scope-mismatch-passed; return 1; fi
  [ "$reason" = authority.g5-scope-mismatch ] || { fail selftest-scope-mismatch-reason; return 1; }
  sed 's/^hosted_consumed=no$/hosted_consumed=yes/' "$temp/authority/windows.tsv" > "$temp/authority/windows-consumed.tsv"
  if execution_guard "$temp/authority/g5.tsv" "$temp/authority/windows-consumed.tsv"; then fail selftest-consumed-window-passed; return 1; fi
  [ "$reason" = authority.runtime-window-consumed ] || { fail selftest-consumed-window-reason; return 1; }
  if execution_guard "$temp/authority/g5.tsv" "$temp/authority/windows.tsv"; then fail selftest-executor-guard-passed; return 1; fi
  [ "$reason" = external-executor-unavailable ] || { fail selftest-executor-guard-reason; return 1; }

  # The 2026-12-17 Linux PR-CI decision supersedes the one-shot window: a consumed window no
  # longer refuses, but the new record must carry the owner attribution and the current hash.
  {
    echo 'format=phase4-g5-linux-pr-ci-v1'
    echo 'decision=approved'
    echo 'repository=szTheory/superfriendo'
    echo "workflow=$WORKFLOW"
    echo "workflow_sha256=$(shasum -a 256 "$WORKFLOW" | awk '{ print $1 }')"
    echo 'runner_label=ubuntu-24.04'
    echo 'runner_arch=X64'
    echo 'required_context=CI required'
    echo 'pr_ci=linux-only'
    echo 'platform_gate=weekly-on-main-change'
    echo 'release_publish=owner-gated'
    echo 'shard_count=3'
    echo 'required_jobs=5'
    echo 'workflow_triggers=push-main,pull-request-main,workflow_dispatch'
    echo 'push_paths_ignore=none'
    echo "checkout_action_sha=$CHECKOUT_SHA"
    echo "upload_action_sha=$UPLOAD_SHA"
    echo "download_action_sha=$DOWNLOAD_SHA"
    echo "linux_llvm_manifest=$LINUX_LLVM_MANIFEST"
    echo 'wasmtime_linux_asset=wasmtime-v50.0.1-x86_64-linux.tar.xz'
    echo "wasmtime_linux_asset_sha256=$WASMTIME_LINUX_SHA"
    echo "kitware_key_fingerprint=$KITWARE_KEY_FPR"
    echo 'release_assets_file=checks/release-assets.expected'
    echo 'supersedes=runtime-window-one-shot-model'
    echo 'owner_reply=synthetic selftest fixture only'
    echo 'owner_reply_attribution=owner'
    echo 'decision_date=2026-12-17'
  } > "$temp/authority/linux-pr.tsv"
  cp "$temp/authority/g5.tsv" "$temp/authority/g5-superseded.tsv"
  printf '%s\n' "runtime_window_superseded_by=$temp/authority/linux-pr.tsv" >> "$temp/authority/g5-superseded.tsv"
  authority_check "$temp/authority/g5-superseded.tsv" "$temp/authority/windows-consumed.tsv" || { echo "FAIL-REASON: ci.selftest-supersede-positive:$reason" >&2; return 1; }
  sed '/^supersedes=/d' "$temp/authority/linux-pr.tsv" > "$temp/authority/linux-pr-no-supersedes.tsv"
  cp "$temp/authority/g5.tsv" "$temp/authority/g5-superseded-no.tsv"
  printf '%s\n' "runtime_window_superseded_by=$temp/authority/linux-pr-no-supersedes.tsv" >> "$temp/authority/g5-superseded-no.tsv"
  if authority_check "$temp/authority/g5-superseded-no.tsv" "$temp/authority/windows.tsv"; then fail selftest-supersede-no-flag-passed; return 1; fi
  [ "$reason" = authority.linux-pr-scope-mismatch ] || { fail selftest-supersede-no-flag-reason; return 1; }
  sed 's/^owner_reply_attribution=owner$/owner_reply_attribution=agent/' "$temp/authority/linux-pr.tsv" > "$temp/authority/linux-pr-bad-owner.tsv"
  cp "$temp/authority/g5.tsv" "$temp/authority/g5-superseded-bad-owner.tsv"
  printf '%s\n' "runtime_window_superseded_by=$temp/authority/linux-pr-bad-owner.tsv" >> "$temp/authority/g5-superseded-bad-owner.tsv"
  if authority_check "$temp/authority/g5-superseded-bad-owner.tsv" "$temp/authority/windows.tsv"; then fail selftest-supersede-bad-owner-passed; return 1; fi
  [ "$reason" = authority.linux-pr-owner-attribution ] || { fail selftest-supersede-bad-owner-reason; return 1; }
  cp "$temp/authority/g5.tsv" "$temp/authority/g5-superseded-missing.tsv"
  printf '%s\n' "runtime_window_superseded_by=$temp/authority/no-such-decision.tsv" >> "$temp/authority/g5-superseded-missing.tsv"
  if authority_check "$temp/authority/g5-superseded-missing.tsv" "$temp/authority/windows.tsv"; then fail selftest-supersede-missing-passed; return 1; fi
  [ "$reason" = authority.linux-pr-missing ] || { fail selftest-supersede-missing-reason; return 1; }

  make_fixture "$temp/results.tsv" || { fail selftest-fixture; return 1; }
  source_tree=$(/bin/bash scripts/tree-hash.sh) || { fail selftest-tree-hash; return 1; }
  source_tree=${source_tree%% *}
  printf '%s\n' "$source_tree" | grep -Eq '^[0-9a-f]{64}$' || { fail selftest-tree-shape; return 1; }
  mkdir -p "$temp/evidence/required"
  cp "$temp/results.tsv" "$temp/evidence/required/results.tsv"
  {
    echo 'run_id=12345'
    echo 'run_attempt=1'
    echo 'event=workflow_dispatch'
    echo "workflow=$WORKFLOW_TITLE"
    echo 'job=required'
    echo 'job_status=success'
    echo 'runner_os=macOS'
    echo 'runner_arch=ARM64'
    echo "source_commit=$(git rev-parse HEAD)"
    echo "checked_out_commit=$(git rev-parse HEAD)"
    echo "source_tree_sha256=$source_tree"
    echo 'required_command=/bin/bash scripts/check.sh --lane required --require-clean'
    echo 'required_invocations=1'
    echo 'hosted_evidence=yes'
    echo 'required_result_dirs=1'
  } > "$temp/evidence/hosted.tsv"
  {
    echo 'format=superfriendo-run-identity-v1'
    echo "source_commit=$(git rev-parse HEAD)"
    echo "source_tree_sha256=$source_tree"
    echo 'worktree=clean'
    echo "check_inventory_sha256=$(shasum -a 256 checks/inventory.tsv | awk '{ print $1 }')"
  } > "$temp/evidence/required/run-identity.txt"
  evidence_check "$temp/evidence" >/dev/null || { echo "FAIL-REASON: ci.selftest-clean-evidence:$reason" >&2; return 1; }

  # Missing, duplicate, reordered, skipped, cancelled and failed rows each refuse distinctly.
  sed 's/^job_status=success$/job_status=cancelled/' "$temp/evidence/hosted.tsv" > "$temp/hosted-cancelled.tsv"
  cp "$temp/evidence/hosted.tsv" "$temp/saved-hosted.tsv"
  cp "$temp/hosted-cancelled.tsv" "$temp/evidence/hosted.tsv"
  evidence_check "$temp/evidence" >/dev/null 2>&1 && { fail selftest-cancelled-job-passed; return 1; }
  [ "$reason" = evidence.job-not-success ] || { fail selftest-cancelled-job-reason; return 1; }
  cp "$temp/saved-hosted.tsv" "$temp/evidence/hosted.tsv"
  cp "$temp/results.tsv" "$temp/saved.tsv"
  sed '1d' "$temp/saved.tsv" > "$temp/evidence/required/results.tsv"
  if evidence_check "$temp/evidence"; then fail selftest-missing-passed; return 1; fi
  cp "$temp/saved.tsv" "$temp/evidence/required/results.tsv"
  awk -F '\t' 'NR == 1 { first=$0; next } NR == 2 { second=$0; print second; print first; next } { print }' "$temp/saved.tsv" > "$temp/evidence/required/results.tsv"
  if evidence_check "$temp/evidence"; then fail selftest-reordered-passed; return 1; fi
  cp "$temp/saved.tsv" "$temp/evidence/required/results.tsv"
  first_id=$(awk -F '\t' 'NR == 1 { print $2 }' "$temp/saved.tsv")
  awk -F '\t' -v OFS='\t' -v id="$first_id" '$2 == id { $3="FAIL"; $4="77"; $5="E_SKIPPED"; $8="FAIL" } { print }' "$temp/saved.tsv" > "$temp/evidence/required/results.tsv"
  evidence_check "$temp/evidence" >/dev/null 2>&1 && { fail selftest-skipped-passed; return 1; }
  [ "$reason" = evidence.row-skipped ] || { fail selftest-skipped-reason; return 1; }
  awk -F '\t' -v OFS='\t' -v id="$first_id" '$2 == id { $3="FAIL"; $4="130"; $5="E_CANCELLED"; $8="FAIL" } { print }' "$temp/saved.tsv" > "$temp/evidence/required/results.tsv"
  evidence_check "$temp/evidence" >/dev/null 2>&1 && { fail selftest-cancelled-passed; return 1; }
  [ "$reason" = evidence.row-cancelled ] || { fail selftest-cancelled-reason; return 1; }
  awk -F '\t' -v OFS='\t' -v id="$first_id" '$2 == id { $3="FAIL"; $4="1"; $5="fixture.failure"; $8="FAIL" } { print }' "$temp/saved.tsv" > "$temp/evidence/required/results.tsv"
  evidence_check "$temp/evidence" >/dev/null 2>&1 && { fail selftest-failed-row-passed; return 1; }
  [ "$reason" = evidence.row-failed ] || { fail selftest-failed-row-reason; return 1; }
  cp "$temp/saved.tsv" "$temp/evidence/required/results.tsv"
  first_line=$(sed -n '1p' "$temp/saved.tsv")
  { cat "$temp/saved.tsv" | sed -n '1p'; printf '%s\n' "$first_line"; cat "$temp/saved.tsv" | sed -n '2,$p'; } > "$temp/evidence/required/results.tsv"
  if evidence_check "$temp/evidence"; then fail selftest-duplicate-passed; return 1; fi

  # Evidence collector against a layout shaped like scripts/check.sh output (the hosted run
  # 46786464626 failed here: a file copied onto itself, and an identity read from the wrong place).
  collect_head=$(git rev-parse HEAD)
  export GITHUB_RUN_ID=424242 GITHUB_RUN_ATTEMPT=1 GITHUB_EVENT_NAME=workflow_dispatch
  export GITHUB_WORKFLOW="$WORKFLOW_TITLE" GITHUB_JOB=required RUNNER_OS=macOS RUNNER_ARCH=ARM64
  export GITHUB_SHA="$collect_head" CI_JOB_STATUS=success
  make_layout "$temp/layout" "$source_tree" "$collect_head" || { fail selftest-layout; return 1; }
  # 1. The environment report lives inside the target (exactly as the Export step sets it).
  mkdir -p "$temp/c1"
  printf 'k\tv\n' > "$temp/c1/environment.tsv"
  cp "$temp/c1/environment.tsv" "$temp/c1-env-before.tsv"
  CI_ENV_REPORT="$temp/c1/environment.tsv"; export CI_ENV_REPORT
  collect_evidence "$temp/c1" "$temp/layout" >/dev/null 2>&1 || { echo "FAIL-REASON: ci.selftest-collect-self-copy:$reason" >&2; return 1; }
  cmp -s "$temp/c1/environment.tsv" "$temp/c1-env-before.tsv" || { fail selftest-collect-self-copy-bytes; return 1; }
  # 2. A report outside the target is still copied; the real identity location is used.
  printf 'outside\tenv\n' > "$temp/outside-env.tsv"
  CI_ENV_REPORT="$temp/outside-env.tsv"; export CI_ENV_REPORT
  collect_evidence "$temp/c2" "$temp/layout" >/dev/null 2>&1 || { echo "FAIL-REASON: ci.selftest-collect-outside:$reason" >&2; return 1; }
  cmp -s "$temp/outside-env.tsv" "$temp/c2/environment.tsv" || { fail selftest-collect-outside-env-bytes; return 1; }
  cmp -s "$temp/layout/run-identity.txt" "$temp/c2/required/run-identity.txt" || { fail selftest-collect-identity-not-copied; return 1; }
  grep -Fxq "source_tree_sha256=$source_tree" "$temp/c2/hosted.tsv" || { fail selftest-collect-identity-tree-missing; return 1; }
  # 3. Results with no identity at the real location refuse explicitly and never claim a tree.
  cp -R "$temp/layout" "$temp/layout-noid"
  rm -f "$temp/layout-noid/run-identity.txt"
  collect_evidence "$temp/c3" "$temp/layout-noid" >/dev/null 2>&1 && { fail selftest-collect-no-identity-passed; return 1; }
  [ "$reason" = evidence.identity-source-missing ] || { fail selftest-collect-no-identity-reason; return 1; }
  grep -Fxq 'source_tree_sha256=missing' "$temp/c3/hosted.tsv" || { fail selftest-collect-no-identity-manifest; return 1; }
  evidence_check "$temp/c3" >/dev/null 2>&1 && { fail selftest-collect-no-identity-check-passed; return 1; }
  # 4. A symlinked identity refuses.
  cp -R "$temp/layout" "$temp/layout-link"
  rm -f "$temp/layout-link/run-identity.txt"
  ln -s "$temp/layout/run-identity.txt" "$temp/layout-link/run-identity.txt"
  collect_evidence "$temp/c4" "$temp/layout-link" >/dev/null 2>&1 && { fail selftest-collect-symlink-passed; return 1; }
  [ "$reason" = evidence.identity-source-missing ] || { fail selftest-collect-symlink-reason; return 1; }
  # 5. A decoy identity inside the run directory (a location nothing writes) does not count.
  cp -R "$temp/layout" "$temp/layout-decoy"
  cp "$temp/layout/run-identity.txt" "$temp/layout-decoy/20261202T000000Z-1/run-identity.txt"
  rm -f "$temp/layout-decoy/run-identity.txt"
  collect_evidence "$temp/c5" "$temp/layout-decoy" >/dev/null 2>&1 && { fail selftest-collect-decoy-passed; return 1; }
  [ "$reason" = evidence.identity-source-missing ] || { fail selftest-collect-decoy-reason; return 1; }
  # 6. End to end: collect with the report inside the target, then the checker passes.
  mkdir -p "$temp/c6"
  printf 'k\tv\n' > "$temp/c6/environment.tsv"
  CI_ENV_REPORT="$temp/c6/environment.tsv"; export CI_ENV_REPORT
  collect_evidence "$temp/c6" "$temp/layout" >/dev/null 2>&1 || { echo "FAIL-REASON: ci.selftest-collect-e2e-collect:$reason" >&2; return 1; }
  evidence_check "$temp/c6" >/dev/null 2>&1 || { echo "FAIL-REASON: ci.selftest-collect-e2e-check:$reason" >&2; return 1; }
  # 7. End-to-end refusals: hosted commit, identity commit and current tree each refuse distinctly.
  GITHUB_SHA=0000000000000000000000000000000000000001
  collect_evidence "$temp/c7" "$temp/layout" >/dev/null 2>&1 || { fail selftest-collect-commit-collect; return 1; }
  GITHUB_SHA="$collect_head"
  evidence_check "$temp/c7" >/dev/null 2>&1 && { fail selftest-collect-commit-passed; return 1; }
  [ "$reason" = evidence.checkout-commit-mismatch ] || { fail selftest-collect-commit-reason; return 1; }
  make_layout "$temp/layout-idcommit" "$source_tree" 0000000000000000000000000000000000000002 || { fail selftest-layout; return 1; }
  collect_evidence "$temp/c8" "$temp/layout-idcommit" >/dev/null 2>&1 || { fail selftest-collect-idcommit-collect; return 1; }
  evidence_check "$temp/c8" >/dev/null 2>&1 && { fail selftest-collect-idcommit-passed; return 1; }
  [ "$reason" = evidence.identity-commit-mismatch ] || { fail selftest-collect-idcommit-reason; return 1; }
  make_layout "$temp/layout-idtree" 1111111111111111111111111111111111111111111111111111111111111111 "$collect_head" || { fail selftest-layout; return 1; }
  collect_evidence "$temp/c9" "$temp/layout-idtree" >/dev/null 2>&1 || { fail selftest-collect-idtree-collect; return 1; }
  evidence_check "$temp/c9" >/dev/null 2>&1 && { fail selftest-collect-idtree-passed; return 1; }
  [ "$reason" = evidence.source-tree-mismatch ] || { fail selftest-collect-idtree-reason; return 1; }
  # 8. Shard mode: shard 1 owns the identity record (identity=present, the tree) and names its
  #    shard command; shard 2 has no identity and records identity=absent without failing.
  GITHUB_JOB=required-shard-1
  collect_evidence "$temp/s1" "$temp/layout" 1/3 >/dev/null 2>&1 || { echo "FAIL-REASON: ci.selftest-collect-shard1:$reason" >&2; return 1; }
  grep -Fxq 'shard=1/3' "$temp/s1/hosted.tsv" || { fail selftest-collect-shard1-field; return 1; }
  grep -Fxq "required_command=$REQUIRED_COMMAND_1" "$temp/s1/hosted.tsv" || { fail selftest-collect-shard1-command; return 1; }
  grep -Fxq 'identity=present' "$temp/s1/hosted.tsv" || { fail selftest-collect-shard1-identity; return 1; }
  grep -Fxq "source_tree_sha256=$source_tree" "$temp/s1/hosted.tsv" || { fail selftest-collect-shard1-tree; return 1; }
  cp -R "$temp/layout" "$temp/layout-noid2"
  rm -f "$temp/layout-noid2/run-identity.txt"
  GITHUB_JOB=required-shard-2
  collect_evidence "$temp/s2" "$temp/layout-noid2" 2/3 >/dev/null 2>&1 || { echo "FAIL-REASON: ci.selftest-collect-shard2:$reason" >&2; return 1; }
  grep -Fxq 'shard=2/3' "$temp/s2/hosted.tsv" || { fail selftest-collect-shard2-field; return 1; }
  grep -Fxq "required_command=$REQUIRED_COMMAND_2" "$temp/s2/hosted.tsv" || { fail selftest-collect-shard2-command; return 1; }
  grep -Fxq 'identity=absent' "$temp/s2/hosted.tsv" || { fail selftest-collect-shard2-identity; return 1; }
  grep -Fxq 'source_tree_sha256=missing' "$temp/s2/hosted.tsv" || { fail selftest-collect-shard2-tree; return 1; }
  GITHUB_JOB=required-shard-3
  collect_evidence "$temp/s3" "$temp/layout-noid2" 3/3 >/dev/null 2>&1 || { echo "FAIL-REASON: ci.selftest-collect-shard3:$reason" >&2; return 1; }
  grep -Fxq 'shard=3/3' "$temp/s3/hosted.tsv" || { fail selftest-collect-shard3-field; return 1; }
  grep -Fxq "required_command=$REQUIRED_COMMAND_3" "$temp/s3/hosted.tsv" || { fail selftest-collect-shard3-command; return 1; }
  grep -Fxq 'identity=absent' "$temp/s3/hosted.tsv" || { fail selftest-collect-shard3-identity; return 1; }
  grep -Fxq 'source_tree_sha256=missing' "$temp/s3/hosted.tsv" || { fail selftest-collect-shard3-tree; return 1; }
  # 9. Merged three-shard evidence: the three artifacts together cover the required inventory
  #    exactly once, and each refusal below is a distinct negative control.
  make_shard_layout "$temp/shard1" 1 3 "$source_tree" "$collect_head" yes || { fail selftest-shard-layout; return 1; }
  make_shard_layout "$temp/shard2" 2 3 "$source_tree" "$collect_head" no || { fail selftest-shard-layout; return 1; }
  make_shard_layout "$temp/shard3" 3 3 "$source_tree" "$collect_head" no || { fail selftest-shard-layout; return 1; }
  GITHUB_JOB=required-shard-1
  collect_evidence "$temp/ev1" "$temp/shard1" 1/3 >/dev/null 2>&1 || { echo "FAIL-REASON: ci.selftest-shard-collect1:$reason" >&2; return 1; }
  GITHUB_JOB=required-shard-2
  collect_evidence "$temp/ev2" "$temp/shard2" 2/3 >/dev/null 2>&1 || { echo "FAIL-REASON: ci.selftest-shard-collect2:$reason" >&2; return 1; }
  GITHUB_JOB=required-shard-3
  collect_evidence "$temp/ev3" "$temp/shard3" 3/3 >/dev/null 2>&1 || { echo "FAIL-REASON: ci.selftest-shard-collect3:$reason" >&2; return 1; }
  evidence_check_merged "$temp/ev1" "$temp/ev2" "$temp/ev3" >/dev/null || { echo "FAIL-REASON: ci.selftest-shard-positive:$reason" >&2; return 1; }
  # The --evidence-check dispatch accepts a set of shard artifacts and routes to the union check.
  EVIDENCE_DIRS=("$temp/ev1" "$temp/ev2" "$temp/ev3"); EVIDENCE_COUNT=3
  evidence_check_all >/dev/null || { echo "FAIL-REASON: ci.selftest-shard-dispatch:$reason" >&2; return 1; }
  # a missing shard artifact
  evidence_check_merged "$temp/ev1" "$temp/ev2" >/dev/null 2>&1 && { fail selftest-shard-missing-artifact-passed; return 1; }
  case "$reason" in evidence.shard-set:*) ;; *) fail selftest-shard-missing-artifact-reason; return 1 ;; esac
  # a row missing from its assigned shard artifact (drop core-mutants-b and keep the counts honest)
  cp -R "$temp/ev2" "$temp/ev2-missing"
  awk -F '\t' '
    /^RUN-COMPLETE/ { next }
    $2 == "core-mutants-b" { next }
    { print }
    END { print "RUN-COMPLETE shard=2/3 assigned=1 run=2 passed=2" }
  ' "$temp/ev2/required/results.tsv" > "$temp/ev2-missing/required/results.tmp"
  mv "$temp/ev2-missing/required/results.tmp" "$temp/ev2-missing/required/results.tsv"
  evidence_check_merged "$temp/ev1" "$temp/ev2-missing" "$temp/ev3" >/dev/null 2>&1 && { fail selftest-shard-missing-row-passed; return 1; }
  case "$reason" in evidence.shard-row-missing:*|evidence.shard-run-count:*|evidence.shard-passed-count:*) ;; *) fail selftest-shard-missing-row-reason; return 1 ;; esac
  # a failed producer re-run (s0-source is a producer in shard 2, not assigned there)
  cp -R "$temp/ev2" "$temp/ev2-producer"
  rows=$(awk -F '\t' 'NF == 8 && $1 !~ /^RUN-COMPLETE/ && $1 !~ /^#/ { n++ } END { print n + 0 }' "$temp/ev2/required/results.tsv")
  awk -F '\t' -v OFS='\t' -v run="$rows" '
    /^RUN-COMPLETE/ { print "RUN-COMPLETE shard=2/3 assigned=1 run=" run " passed=" (run - 1); next }
    $2 == "s0-source" { $3="FAIL"; $4="1"; $5="fixture.failure"; $8="FAIL" }
    { print }
  ' "$temp/ev2/required/results.tsv" > "$temp/ev2-producer/required/results.tsv"
  evidence_check_merged "$temp/ev1" "$temp/ev2-producer" "$temp/ev3" >/dev/null 2>&1 && { fail selftest-shard-producer-passed; return 1; }
  case "$reason" in evidence.shard-row-failed:*|evidence.shard-producer-failed:*) ;; *) fail selftest-shard-producer-reason; return 1 ;; esac
  # a missing identity record
  cp -R "$temp/ev1" "$temp/ev1-noid"
  rm -f "$temp/ev1-noid/required/run-identity.txt"
  evidence_check_merged "$temp/ev1-noid" "$temp/ev2" "$temp/ev3" >/dev/null 2>&1 && { fail selftest-shard-noid-passed; return 1; }
  [ "$reason" = evidence.shard-identity-missing ] || { fail selftest-shard-noid-reason; return 1; }
  # a duplicated identity record
  cp -R "$temp/ev2" "$temp/ev2-dup"
  cp "$temp/ev1/required/run-identity.txt" "$temp/ev2-dup/required/run-identity.txt"
  evidence_check_merged "$temp/ev1" "$temp/ev2-dup" "$temp/ev3" >/dev/null 2>&1 && { fail selftest-shard-dup-identity-passed; return 1; }
  [ "$reason" = evidence.shard-identity-duplicate ] || { fail selftest-shard-dup-identity-reason; return 1; }
  # mismatched shard identities (the identity names a commit no artifact shares)
  cp -R "$temp/ev1" "$temp/ev1-mismatch"
  sed 's/^source_commit=.*/source_commit=3333333333333333333333333333333333333333/' \
    "$temp/ev1/required/run-identity.txt" > "$temp/ev1-mismatch/required/identity.tmp"
  mv "$temp/ev1-mismatch/required/identity.tmp" "$temp/ev1-mismatch/required/run-identity.txt"
  evidence_check_merged "$temp/ev1-mismatch" "$temp/ev2" "$temp/ev3" >/dev/null 2>&1 && { fail selftest-shard-identity-mismatch-passed; return 1; }
  case "$reason" in evidence.shard-identity-commit-mismatch*) ;; *) fail selftest-shard-identity-mismatch-reason; return 1 ;; esac
  unset GITHUB_RUN_ID GITHUB_RUN_ATTEMPT GITHUB_EVENT_NAME GITHUB_WORKFLOW GITHUB_JOB RUNNER_OS RUNNER_ARCH GITHUB_SHA CI_JOB_STATUS CI_ENV_REPORT

  # Layout pins: the runner and the identity row still write where the collector reads. A mutated
  # copy of each pinned fragment must be refused with a layout reason.
  layout_check scripts/check.sh checks/identity-validate.sh || { echo "FAIL-REASON: ci.selftest-$reason" >&2; return 1; }
  sed 's/CHECK_OUT="\$OUT\/work"/CHECK_OUT="$OUT\/wrk"/' scripts/check.sh > "$temp/check-mutated.sh"
  layout_check "$temp/check-mutated.sh" checks/identity-validate.sh && { fail selftest-layout-check-out-mutation-passed; return 1; }
  [ "$reason" = layout.check-out ] || { fail selftest-layout-check-out-mutation-reason; return 1; }
  sed 's/REC="\$OUT\/run-identity.txt"/REC="$OUT\/work\/run-identity.txt"/' checks/identity-validate.sh > "$temp/identity-mutated.sh"
  layout_check scripts/check.sh "$temp/identity-mutated.sh" && { fail selftest-layout-identity-mutation-passed; return 1; }
  [ "$reason" = layout.identity-record ] || { fail selftest-layout-identity-mutation-reason; return 1; }

  echo 'ci-workflow: workflow authority, command/job/permission pins, timeout and retained-evidence controls pass'
  echo 'ci-workflow: no required lane, acquisition, upload, repository write or hosted run executed'
  write_review_report || return 1
}

MODE=""
EVIDENCE_DIR="${CI_EVIDENCE_DIR:-}"
SHARD_ARG="${CI_SHARD:-}"
EVIDENCE_DIRS=() EVIDENCE_COUNT=0
while [ $# -gt 0 ]; do
  case "$1" in
    --selftest|--authority-check|--execute-approved|--evidence-check|--collect-evidence)
      [ -z "$MODE" ] || usage; MODE=$1; shift ;;
    --evidence-dir)
      [ $# -ge 2 ] || usage
      EVIDENCE_DIRS[$EVIDENCE_COUNT]=$2; EVIDENCE_COUNT=$((EVIDENCE_COUNT + 1)); EVIDENCE_DIR=$2; shift 2 ;;
    --shard) [ $# -ge 2 ] || usage; SHARD_ARG=$2; shift 2 ;;
    *) usage ;;
  esac
done
if [ "$EVIDENCE_COUNT" -eq 0 ] && [ -n "$EVIDENCE_DIR" ]; then EVIDENCE_DIRS[0]="$EVIDENCE_DIR"; EVIDENCE_COUNT=1; fi
case "$MODE" in
  --selftest) selftest ;;
  --authority-check)
    if authority_check; then
      if [ -n "$(g5_superseded_by "$G5")" ]; then
        # The superseding decision replaces the one-shot hosted-candidate delta check with its own
        # workflow-hash, pin and owner binding (already validated by linux_pr_ci_check).
        echo 'ci-workflow: authority records match the current Linux PR-CI decision'
      elif delta_check; then
        echo 'ci-workflow: authority records match the local proposal'
      else
        echo "FAIL-REASON: ci.$reason" >&2; exit 1
      fi
    else
      echo "FAIL-REASON: ci.$reason" >&2; exit 1
    fi
    ;;
  --execute-approved)
    # This local proposal deliberately has no network dispatcher. Approval is still
    # required, and a separate reviewed executor must exist before external effects.
    execution_guard || { echo "FAIL-REASON: ci.$reason" >&2; exit 1; }
    exit 1
    ;;
  --evidence-check)
    if evidence_check_all; then exit 0; else echo "FAIL-REASON: ci.$reason" >&2; exit 1; fi
    ;;
  --collect-evidence)
    if collect_evidence "$EVIDENCE_DIR" "" "$SHARD_ARG"; then exit 0; else echo "FAIL-REASON: ci.$reason" >&2; exit 1; fi
    ;;
  *) usage ;;
esac
