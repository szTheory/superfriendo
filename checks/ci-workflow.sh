#!/bin/bash
# Static policy, authority and retained-evidence checks for the hosted required path.
set -u
LC_ALL=C; export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

WORKFLOW=.github/workflows/required.yml
WORKFLOW_NAME_A=Super
WORKFLOW_NAME_B=friend
WORKFLOW_TITLE="${WORKFLOW_NAME_A}${WORKFLOW_NAME_B}o required checks"
G5=docs/decisions/G5-hosting.md
WINDOWS=docs/decisions/phase4-runtime-windows.md
CHECKOUT_SHA=3d3c42e5aac5ba805825da76410c181273ba90b1
UPLOAD_SHA=cf430e030ddbb5b0abf93d22962f4752f3646cd9
LLVM_FORMULA_REF=dd6e54abecf3241795c49082ca071e041e9dbf47
LLVM_FORMULA_SHA=2ba944badd13923d5403ecd413fb9e53513363c748905299ed331557b80b39ff
LLVM_BOTTLE_SHA=63d776e3c1865f647b9c3df8dba8ef2ab024f6f045a07b7f1cdf5af6e0d0e9c3
WASMTIME_SHA=960e5216c7ebd7e9b45e6561d15821b8b801b7d54aee28c7b91921aeb30c65c8
WASMTIME_VERSION='wasmtime 50.0.1 (c307ec81d 2026-10-29)'
WASMTIME_URL='https://github.com/bytecodealliance/wasmtime/releases/download/v50.0.1/wasmtime-v50.0.1-aarch64-macos.tar.xz'
REQUIRED_COMMAND='/bin/bash scripts/check.sh --lane required --require-clean'
LANE_TARGET_SECONDS=240
LANE_STEP_TIMEOUT_MINUTES=20
LLVM_STEP_TIMEOUT_MINUTES=10
WASMTIME_STEP_TIMEOUT_MINUTES=2
MAX_JOB_MINUTES=35
ARTIFACT_RETENTION_DAYS=7
CONCURRENCY_GROUP='  group: required-${{ github.workflow }}-${{ github.ref }}'
CONCURRENCY_CANCEL='  cancel-in-progress: true'
reason=""
SELFTEST_TMP=""
TAB=$(printf '\t')

fail() {
  reason=$1
  echo "FAIL-REASON: ci.$reason" >&2
  return 1
}

usage() {
  echo "usage: ci-workflow.sh --selftest | --authority-check | --execute-approved | --evidence-check [--evidence-dir DIR] | --collect-evidence [--evidence-dir DIR]" >&2
  exit 2
}

count_exact() {
  awk -v wanted="$1" '$0 == wanted { n++ } END { print n + 0 }' "$2"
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

# Print the first step-level timeout-minutes value inside the named step (empty if none).
step_timeout() {
  awk -v step="      - name: $2" '
    $0 == step { inside = 1; next }
    inside && /^      - name:/ { exit }
    inside && /^        timeout-minutes:/ { sub(/^        timeout-minutes: */, ""); print; exit }
  ' "$1"
}

step_timeout_pin() {
  local observed
  observed=$(step_timeout "$1" "$2")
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
# runner-context expression found before the "steps:" line (empty when none).
job_header_runner_expression() {
  awk '
    /^    steps:$/ { exit }
    /[$][{][{][^}]*runner[.[]/ { print NR; exit }
  ' "$1"
}

# Print the run body of the export step with the ten-space indent removed.
export_step_body() {
  awk -v step="      - name: $EXPORT_STEP_NAME" '
    $0 == step { inside = 1; next }
    inside && /^      - name:/ { exit }
    inside && /^        run: [|]$/ { body = 1; next }
    inside && body { sub(/^          /, ""); print }
  ' "$1"
}

# Execute the export step body against a scratch RUNNER_TEMP and GITHUB_ENV and require the
# exact three expected lines in order.
export_step_check() {
  local file=$1 scratch body_file expected_file rc=0
  scratch=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ci-export.XXXXXX") || { reason="workflow.export-step:scratch"; return 1; }
  body_file=$scratch/body.sh
  expected_file=$scratch/expected
  export_step_body "$file" > "$body_file"
  if [ ! -s "$body_file" ]; then
    rm -rf "$scratch"
    reason="workflow.export-step:no-body"
    return 1
  fi
  {
    echo "WASMTIME=$scratch/rt/wasmtime/wasmtime"
    echo "CI_EVIDENCE_DIR=$scratch/rt/ci-required-evidence"
    echo "CI_ENV_REPORT=$scratch/rt/ci-required-evidence/environment.tsv"
  } > "$expected_file"
  : > "$scratch/genv"
  if ! env -i PATH=/usr/bin:/bin RUNNER_TEMP="$scratch/rt" GITHUB_ENV="$scratch/genv" /bin/bash -c "$(cat "$body_file")" >/dev/null 2>&1; then
    rc=1
    reason="workflow.export-step:body-failed"
  elif ! cmp -s "$scratch/genv" "$expected_file"; then
    rc=1
    reason="workflow.export-step:env-mismatch"
  fi
  rm -rf "$scratch"
  return "$rc"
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
  local file=$1 count pos_permissions pos_concurrency pos_jobs value
  count=$(awk '$0 == "concurrency:" { n++ } END { print n + 0 }' "$file")
  [ "$count" -eq 1 ] || { reason="workflow.concurrency:block"; return 1; }
  count=$(awk -v wanted="$CONCURRENCY_GROUP" '$0 == wanted { n++ } END { print n + 0 }' "$file")
  [ "$count" -eq 1 ] || { reason="workflow.concurrency:group"; return 1; }
  count=$(awk -v wanted="$CONCURRENCY_CANCEL" '$0 == wanted { n++ } END { print n + 0 }' "$file")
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

workflow_check() {
  local file=${1:-$WORKFLOW} line forbidden job_count permission_count if_count
  local actual_events expected_events export_line wasmtime_line
  [ -f "$file" ] && [ ! -L "$file" ] || { reason=workflow_missing; return 1; }
  expect_exact "name: $WORKFLOW_TITLE" "$file" 1 || return 1
  expect_exact 'permissions:' "$file" 1 || return 1
  expect_exact '  contents: read' "$file" 1 || return 1
  expect_exact 'jobs:' "$file" 1 || return 1
  expect_exact '  required:' "$file" 1 || return 1
  expect_exact '    name: Canonical required lane' "$file" 1 || return 1
  expect_exact '    runs-on: macos-15' "$file" 1 || return 1
  expect_exact "    timeout-minutes: $MAX_JOB_MINUTES" "$file" 1 || return 1
  expect_exact "        timeout-minutes: $LLVM_STEP_TIMEOUT_MINUTES" "$file" 1 || return 1
  expect_exact "        timeout-minutes: $LANE_STEP_TIMEOUT_MINUTES" "$file" 1 || return 1
  expect_exact "        timeout-minutes: $WASMTIME_STEP_TIMEOUT_MINUTES" "$file" 1 || return 1
  expect_exact '        timeout-minutes: 4' "$file" 0 || return 1
  expect_exact '    timeout-minutes: 20' "$file" 0 || return 1
  step_timeout_pin "$file" 'Install the pinned LLVM 21 bottle' "$LLVM_STEP_TIMEOUT_MINUTES" || return 1
  step_timeout_pin "$file" 'Install the pinned Wasmtime release' "$WASMTIME_STEP_TIMEOUT_MINUTES" || return 1
  step_timeout_pin "$file" 'Run the required lane once' "$LANE_STEP_TIMEOUT_MINUTES" || return 1
  line=$(job_header_runner_expression "$file")
  [ -z "$line" ] || { reason="workflow.job-level-runner-context:$line"; return 1; }
  line=$(first_step_name "$file")
  [ "$line" = "$EXPORT_STEP_NAME" ] || { reason="workflow.step-order:$line"; return 1; }
  export_line=$(step_line "$file" "$EXPORT_STEP_NAME")
  wasmtime_line=$(step_line "$file" "$WASMTIME_STEP_NAME")
  { [ -n "$export_line" ] && [ -n "$wasmtime_line" ] && [ "$export_line" -lt "$wasmtime_line" ]; } || { reason="workflow.step-order:export-not-before-wasmtime"; return 1; }
  expect_contains '>> "$GITHUB_ENV"' "$file" 3 || return 1
  export_step_check "$file" || return 1
  expect_exact "        run: $REQUIRED_COMMAND" "$file" 1 || return 1
  expect_exact "        uses: actions/checkout@$CHECKOUT_SHA" "$file" 1 || return 1
  expect_exact "        uses: actions/upload-artifact@$UPLOAD_SHA" "$file" 1 || return 1
  expect_exact '          persist-credentials: false' "$file" 1 || return 1
  expect_exact '          fetch-depth: 0' "$file" 1 || return 1
  expect_exact '          retention-days: 7' "$file" 1 || return 1
  expect_exact '          if-no-files-found: error' "$file" 1 || return 1
  expect_exact '        if: always()' "$file" 2 || return 1
  if_count=$(count_contains 'if:' "$file")
  [ "$if_count" -eq 2 ] || { reason="workflow.if-count:$if_count"; return 1; }
  expect_contains 'actions/checkout@' "$file" 1 || return 1
  expect_contains 'actions/upload-artifact@' "$file" 1 || return 1
  expect_contains 'PURITY_LLVM: /opt/homebrew/opt/llvm@21/bin' "$file" 1 || return 1
  expect_contains "$LLVM_FORMULA_REF/Formula/l/llvm@21.rb" "$file" 1 || return 1
  expect_contains "$LLVM_FORMULA_SHA" "$file" 1 || return 1
  expect_contains "$LLVM_BOTTLE_SHA" "$file" 2 || return 1
  expect_contains "$WASMTIME_URL" "$file" 1 || return 1
  expect_contains "$WASMTIME_SHA" "$file" 1 || return 1
  expect_contains "$WASMTIME_VERSION" "$file" 1 || return 1
  expect_contains 'HOMEBREW_NO_AUTO_UPDATE: "1"' "$file" 1 || return 1
  expect_contains 'brew list --versions zstd' "$file" 1 || return 1
  expect_contains 'brew install --force-bottle' "$file" 1 || return 1
  # Local trusted tap install path proven by hosted probe 2 (run 46769920283).
  expect_exact '          brew tap-new --no-git superfriendo/local' "$file" 1 || return 1
  expect_exact '          brew trust superfriendo/local' "$file" 1 || return 1
  expect_exact '          tap_dir=$(brew --repository superfriendo/local)' "$file" 1 || return 1
  expect_exact '          mkdir -p "$tap_dir/Formula"' "$file" 1 || return 1
  expect_exact '          cp "$formula_path" "$tap_dir/Formula/llvm@21.rb"' "$file" 1 || return 1
  expect_exact '          formula_ref=superfriendo/local/llvm@21' "$file" 1 || return 1
  expect_exact '          bottle_cache=$(brew --cache --force-bottle "$formula_ref")' "$file" 1 || return 1
  expect_exact '          brew install --force-bottle --formula "$formula_ref"' "$file" 1 || return 1
  expect_contains 'brew tap' "$file" 1 || return 1
  expect_contains 'brew trust' "$file" 1 || return 1
  expect_contains 'brew --cache' "$file" 1 || return 1
  expect_contains 'brew --repository' "$file" 1 || return 1
  expect_contains 'brew extract' "$file" 0 || return 1
  expect_contains 'formula_path' "$file" 4 || return 1
  expect_contains '"$formula_ref"' "$file" 2 || return 1
  expect_contains 'pull_header' "$file" 4 || return 1
  expect_contains 'LLVM-STEP:' "$file" 3 || return 1
  expect_contains 'du -sk /opt/homebrew/Cellar/llvm@21 |' "$file" 1 || return 1
  # Installed disk usage is measured WITHOUT following symlinks (the dereferencing form
  # counted 5,221,488 KB against a real 1,598,436 KB in hosted run 46772683523).
  expect_exact '          installed_kb=$(/usr/bin/du -sk /opt/homebrew/Cellar/llvm@21 | /usr/bin/awk '"'"'{ print $1 }'"'"')' "$file" 1 || return 1
  expect_exact '          case "$installed_kb" in '"''"'|*[!0-9]*) echo "ENV: cannot measure the pinned LLVM installation size" >&2; exit 2 ;; esac' "$file" 1 || return 1
  expect_contains 'du -skL /opt/homebrew' "$file" 0 || return 1
  expect_contains 'du -skL' "$file" 1 || return 1
  expect_contains '/usr/bin/du ' "$file" 2 || return 1
  expect_contains 'du -sk -L' "$file" 0 || return 1
  expect_contains '--dereference' "$file" 0 || return 1
  expect_contains '/opt/homebrew/Cellar/llvm@21/' "$file" 0 || return 1
  expect_contains 'case "$installed_kb" in' "$file" 1 || return 1
  expect_exact '          set -eu' "$file" 3 || return 1
  expect_contains 'set -' "$file" 3 || return 1
  expect_contains 'xtrace' "$file" 0 || return 1
  expect_contains '--verbose' "$file" 0 || return 1
  expect_contains '--trace' "$file" 0 || return 1
  llvm_order_check "$file" || return 1
  expect_contains '--proto-redir' "$file" 4 || return 1
  expect_contains '--disable' "$file" 4 || return 1
  expect_contains '--retry 0' "$file" 4 || return 1
  expect_contains 'ci-environment.sh --check' "$file" 1 || return 1
  expect_contains 'ci-workflow.sh --collect-evidence' "$file" 1 || return 1
  expect_contains 'ci-required-evidence' "$file" 4 || return 1
  expect_contains 'CI_JOB_STATUS: ${{ job.status }}' "$file" 1 || return 1
  job_count=$(awk '/^jobs:$/ { inside=1; next } inside && /^[^ ]/ { inside=0 } inside && /^  [^ ]+:$/ { n++ } END { print n + 0 }' "$file")
  [ "$job_count" -eq 1 ] || { reason="workflow.job-count:$job_count"; return 1; }
  permission_count=$(awk '/^permissions:$/ { inside=1; next } inside && /^[^ ]/ { inside=0 } inside && /^  [a-z_]+: (read|write|none)$/ { n++ } END { print n + 0 }' "$file")
  [ "$permission_count" -eq 1 ] || { reason="workflow.permission-count:$permission_count"; return 1; }

  for forbidden in \
    'pull_request_target' 'workflow_run' 'schedule:' 'release:' 'secrets.' \
    'write-all' 'contents: write' 'packages: write' 'id-token: write' \
    'actions/cache' 'cache:' 'strategy:' 'container:' 'services:' \
    'self-hosted' 'continue-on-error:' '|| true'; do
    if grep -Fq "$forbidden" "$file"; then
      reason="workflow.forbidden:$forbidden"
      return 1
    fi
  done

  # Compare the complete trigger block so extra events and widened filters refuse.
  actual_events=$(sed -n '/^on:$/,/^permissions:$/p' "$file" | sed '$d')
  expected_events=$(cat <<'EOF'
on:
  push:
    branches: [main]
    paths-ignore:
      - '.planning'
      - '.planning/**'
  pull_request:
    branches: [main]
    paths-ignore:
      - '.planning'
      - '.planning/**'
  workflow_dispatch:

EOF
)
  if [ "$actual_events" != "$expected_events" ]; then
    reason=workflow.event-block
    return 1
  fi
  concurrency_check "$file" || return 1
  rm -f "${TMPDIR:-/tmp}/superfriendo-ci-events.$$"
  reason=""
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
    'runner_label=macos-15' \
    'runner_arch=ARM64' \
    'max_job_minutes=35' \
    'max_required_step_minutes=20' \
    'lane_target_seconds=240' \
    'lane_target_enforcement=reported-not-enforced' \
    'amended_max_run_cost_usd=1.55' \
    'max_runs=one' \
    'workflow_triggers=push-main,pull-request-main,workflow_dispatch' \
    'push_paths_ignore=.planning,.planning/**' \
    'concurrency=per-ref-cancel-in-progress' \
    'repository_actions=disabled-until-runtime-window' \
    'enable_actions=after-window-approval' \
    'repeat_run_spend=owner-accepted-per-trigger' \
    'account_billing=unknown-accepted' \
    'artifact_retention_days=7' \
    'core_mutants_row_timeout_seconds=900' \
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
  printf '%s\n' "$latest" | grep -Eq '^hosted_consumed=no$' || { reason=authority.runtime-window-consumed; return 1; }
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

# Hosted-candidate delta allowlist: paths that may differ from the locally qualified tree.
# Arguments are repo-relative paths; the first path outside the allowlist refuses.
delta_paths_allowed() {
  local path
  for path in "$@"; do
    case "$path" in
      .github/workflows/required.yml|checks/ci-workflow.sh|docs/decisions/G5-hosting.md|docs/decisions/phase4-runtime-windows.md|docs/decisions/phase4-hosted-probe-2026-12-01.md|docs/performance.md) ;;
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
  identity_tree=missing
  identity_found=yes
  [ -n "$target" ] || { reason=evidence.directory-unset; return 1; }
  case "$target" in /*) ;; *) reason=evidence.directory-not-absolute; return 1 ;; esac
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
    echo "required_command=$REQUIRED_COMMAND"
    echo 'required_invocations=1'
    echo 'hosted_evidence=yes'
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
    # writes the identity record one level up, next to work/ (the parent of CHECK_OUT). The
    # selftest pins both source lines. No identity there means the evidence cannot name its tree.
    identity_found=no
    identity_src="$base/run-identity.txt"
    if [ -f "$identity_src" ] && [ ! -L "$identity_src" ]; then
      cp "$identity_src" "$target/required/run-identity.txt" || { reason=evidence.copy-identity; return 1; }
      identity_path="$target/required/run-identity.txt"
      identity_tree=$(sed -n 's/^source_tree_sha256=//p' "$identity_path")
      identity_found=yes
    fi
    [ "$run_count" -gt 0 ] || identity_found=yes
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

write_review_report() {
  local dir=${1:-build/check/ci-workflow}
  mkdir -p "$dir" || { reason=review-report-directory; return 1; }
  workflow_check "$WORKFLOW" || { echo "FAIL-REASON: ci.$reason" >&2; return 1; }
  {
    echo 'format=superfriendo-ci-review-v1'
    echo "workflow_sha256=$(shasum -a 256 "$WORKFLOW" | awk '{ print $1 }')"
    echo "inventory_sha256=$(shasum -a 256 checks/inventory.tsv | awk '{ print $1 }')"
    echo "required_command=$REQUIRED_COMMAND"
    echo 'required_command_count=1'
    echo 'job_count=1'
    echo 'runner=macos-15'
    echo 'contents_permission=read'
    echo "checkout_action_sha=$CHECKOUT_SHA"
    echo "upload_action_sha=$UPLOAD_SHA"
    echo "llvm21_formula_ref=$LLVM_FORMULA_REF"
    echo "llvm21_formula_sha256=$LLVM_FORMULA_SHA"
    echo "llvm21_bottle_sha256=$LLVM_BOTTLE_SHA"
    echo "wasmtime_version=$WASMTIME_VERSION"
    echo "wasmtime_asset_sha256=$WASMTIME_SHA"
    echo "lane_target_seconds=$LANE_TARGET_SECONDS"
    echo 'lane_target_enforcement=reported-not-enforced'
    echo "lane_step_timeout_minutes=$LANE_STEP_TIMEOUT_MINUTES"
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

selftest() {
  local temp fixture expected_rows row_count exact_equal above result first_id first_line source_tree collect_head
  SELFTEST_TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ci-selftest.XXXXXX") || { fail selftest-temp; return 1; }
  temp=$SELFTEST_TMP
  trap 'if [ -n "$SELFTEST_TMP" ]; then rm -rf "$SELFTEST_TMP"; fi' EXIT HUP INT TERM
  workflow_check "$WORKFLOW" || { echo "FAIL-REASON: ci.$reason" >&2; return 1; }
  actionlint_check "$WORKFLOW" || { echo "FAIL-REASON: ci.$reason" >&2; return 1; }
  timeout_allowed 240 "$LANE_TARGET_SECONDS" || { fail timeout-equality; return 1; }
  if timeout_allowed 241 "$LANE_TARGET_SECONDS"; then fail timeout-overrun; return 1; fi

  awk -v command="        run: $REQUIRED_COMMAND" '{ print; if ($0 == command) print }' "$WORKFLOW" > "$temp/duplicate-command.yml"
  workflow_check "$temp/duplicate-command.yml" >/dev/null 2>&1 && { fail selftest-duplicate-command-passed; return 1; }
  case "$reason" in workflow.line-count:*) ;; *) fail selftest-duplicate-command-reason; return 1 ;; esac
  awk '/^  required:$/ { print; print "    if: false"; next } { print }' "$WORKFLOW" > "$temp/skipped-job.yml"
  workflow_check "$temp/skipped-job.yml" >/dev/null 2>&1 && { fail selftest-skipped-job-passed; return 1; }
  [ "$reason" = workflow.if-count:3 ] || { fail selftest-skipped-job-reason; return 1; }
  awk '/^  required:$/ { print; print "  extra:"; next } { print }' "$WORKFLOW" > "$temp/duplicate-job.yml"
  workflow_check "$temp/duplicate-job.yml" >/dev/null 2>&1 && { fail selftest-duplicate-job-passed; return 1; }
  [ "$reason" = workflow.job-count:2 ] || { fail selftest-duplicate-job-reason; return 1; }
  awk '/^  contents: read$/ { print; print "  actions: read"; next } { print }' "$WORKFLOW" > "$temp/expanded-permissions.yml"
  workflow_check "$temp/expanded-permissions.yml" >/dev/null 2>&1 && { fail selftest-expanded-permissions-passed; return 1; }
  [ "$reason" = workflow.permission-count:2 ] || { fail selftest-expanded-permissions-reason; return 1; }
  awk '/^  workflow_dispatch:$/ { print "  workflow_call:" } { print }' "$WORKFLOW" > "$temp/extra-trigger.yml"
  workflow_check "$temp/extra-trigger.yml" >/dev/null 2>&1 && { fail selftest-extra-trigger-passed; return 1; }
  [ "$reason" = workflow.event-block ] || { fail selftest-extra-trigger-reason; return 1; }
  sed 's/branches: \[main\]/branches: [\*]/' "$WORKFLOW" > "$temp/widened-trigger.yml"
  workflow_check "$temp/widened-trigger.yml" >/dev/null 2>&1 && { fail selftest-widened-trigger-passed; return 1; }
  [ "$reason" = workflow.event-block ] || { fail selftest-widened-trigger-reason; return 1; }
  # Trigger-filter and concurrency controls: a removed paths-ignore, a filter widened to **,
  # a disabled cancel and a changed group must each refuse with their own reason.
  awk '
    /^    paths-ignore:$/ { skip = 1; next }
    skip && /^      - / { next }
    { skip = 0; print }' "$WORKFLOW" > "$temp/no-paths-ignore.yml"
  workflow_check "$temp/no-paths-ignore.yml" >/dev/null 2>&1 && { fail selftest-no-paths-ignore-passed; return 1; }
  [ "$reason" = workflow.event-block ] || { fail selftest-no-paths-ignore-reason; return 1; }
  sed "s#      - '\.planning/\*\*'#      - '**'#" "$WORKFLOW" > "$temp/widened-paths-ignore.yml"
  workflow_check "$temp/widened-paths-ignore.yml" >/dev/null 2>&1 && { fail selftest-widened-paths-ignore-passed; return 1; }
  [ "$reason" = workflow.event-block ] || { fail selftest-widened-paths-ignore-reason; return 1; }
  sed 's#^  cancel-in-progress: true$#  cancel-in-progress: false#' "$WORKFLOW" > "$temp/concurrency-cancel-off.yml"
  workflow_check "$temp/concurrency-cancel-off.yml" >/dev/null 2>&1 && { fail selftest-concurrency-cancel-passed; return 1; }
  case "$reason" in workflow.concurrency:*) ;; *) fail selftest-concurrency-cancel-reason; return 1 ;; esac
  sed 's#^  group: required-.*$#  group: required-branch#' "$WORKFLOW" > "$temp/concurrency-group-changed.yml"
  workflow_check "$temp/concurrency-group-changed.yml" >/dev/null 2>&1 && { fail selftest-concurrency-group-passed; return 1; }
  case "$reason" in workflow.concurrency:*) ;; *) fail selftest-concurrency-group-reason; return 1 ;; esac
  sed "s/$CHECKOUT_SHA/0000000000000000000000000000000000000000/" "$WORKFLOW" > "$temp/wrong-checkout-pin.yml"
  workflow_check "$temp/wrong-checkout-pin.yml" >/dev/null 2>&1 && { fail selftest-wrong-checkout-pin-passed; return 1; }
  case "$reason" in workflow.line-count:*) ;; *) fail selftest-wrong-checkout-pin-reason; return 1 ;; esac
  sed "s/$UPLOAD_SHA/0000000000000000000000000000000000000000/" "$WORKFLOW" > "$temp/wrong-upload-pin.yml"
  workflow_check "$temp/wrong-upload-pin.yml" >/dev/null 2>&1 && { fail selftest-wrong-upload-pin-passed; return 1; }
  case "$reason" in workflow.line-count:*) ;; *) fail selftest-wrong-upload-pin-reason; return 1 ;; esac
  sed "s/$LLVM_BOTTLE_SHA/0000000000000000000000000000000000000000000000000000000000000000/" "$WORKFLOW" > "$temp/wrong-llvm-pin.yml"
  workflow_check "$temp/wrong-llvm-pin.yml" >/dev/null 2>&1 && { fail selftest-wrong-llvm-pin-passed; return 1; }
  case "$reason" in workflow.fragment-count:*) ;; *) fail selftest-wrong-llvm-pin-reason; return 1 ;; esac
  sed "s/$WASMTIME_SHA/0000000000000000000000000000000000000000000000000000000000000000/" "$WORKFLOW" > "$temp/wrong-wasmtime-pin.yml"
  workflow_check "$temp/wrong-wasmtime-pin.yml" >/dev/null 2>&1 && { fail selftest-wrong-wasmtime-pin-passed; return 1; }
  case "$reason" in workflow.fragment-count:*) ;; *) fail selftest-wrong-wasmtime-pin-reason; return 1 ;; esac

  # Enforced step caps: old four-minute value, 11 minutes and swapped caps each refuse.
  awk '/^      - name: Run the required lane once$/ { lane=1 } lane && $0 == "        timeout-minutes: 20" { print "        timeout-minutes: 4"; lane=0; next } { print }' "$WORKFLOW" > "$temp/lane-old-cap.yml"
  workflow_check "$temp/lane-old-cap.yml" >/dev/null 2>&1 && { fail selftest-lane-old-cap-passed; return 1; }
  case "$reason" in workflow.line-count:*|workflow.step-timeout:*) ;; *) fail selftest-lane-old-cap-reason; return 1 ;; esac
  awk '/^      - name: Run the required lane once$/ { lane=1 } lane && $0 == "        timeout-minutes: 20" { print "        timeout-minutes: 21"; lane=0; next } { print }' "$WORKFLOW" > "$temp/lane-cap-11.yml"
  workflow_check "$temp/lane-cap-11.yml" >/dev/null 2>&1 && { fail selftest-lane-cap-11-passed; return 1; }
  case "$reason" in workflow.line-count:*|workflow.step-timeout:*) ;; *) fail selftest-lane-cap-11-reason; return 1 ;; esac
  awk '
    /^      - name: Install the pinned Wasmtime release$/ { wasm=1 }
    /^      - name: Run the required lane once$/ { lane=1 }
    wasm && $0 == "        timeout-minutes: 2" { print "        timeout-minutes: 20"; wasm=0; next }
    lane && $0 == "        timeout-minutes: 20" { print "        timeout-minutes: 2"; lane=0; next }
    { print }' "$WORKFLOW" > "$temp/swapped-caps.yml"
  workflow_check "$temp/swapped-caps.yml" >/dev/null 2>&1 && { fail selftest-swapped-caps-passed; return 1; }
  case "$reason" in workflow.step-timeout:*) ;; *) fail selftest-swapped-caps-reason; return 1 ;; esac
  # Job-level runner context (the defect GitHub rejected with HTTP 422), export-step pins and
  # the actionlint gate each refuse their own negative control.
  awk '{ print } /^      PURITY_LLVM: / { print "      WASMTIME: ${{ runner.temp }}/wasmtime/wasmtime" }' "$WORKFLOW" > "$temp/job-runner-context.yml"
  workflow_check "$temp/job-runner-context.yml" >/dev/null 2>&1 && { fail selftest-job-runner-context-passed; return 1; }
  case "$reason" in workflow.job-level-runner-context:*) ;; *) fail selftest-job-runner-context-reason; return 1 ;; esac
  awk '{ print } /^      PURITY_LLVM: / { print "      WASMTIME: ${{runner.temp}}/wasmtime/wasmtime" }' "$WORKFLOW" > "$temp/job-runner-context-nospace.yml"
  workflow_check "$temp/job-runner-context-nospace.yml" >/dev/null 2>&1 && { fail selftest-job-runner-nospace-passed; return 1; }
  case "$reason" in workflow.job-level-runner-context:*) ;; *) fail selftest-job-runner-nospace-reason; return 1 ;; esac
  if command -v actionlint >/dev/null 2>&1; then
    actionlint_check "$temp/job-runner-context.yml" >/dev/null 2>&1 && { fail selftest-actionlint-defect-passed; return 1; }
    [ "$reason" = workflow.actionlint-failed ] || { fail selftest-actionlint-defect-reason; return 1; }
  else
    echo "ci-workflow: NOTICE actionlint not installed; actionlint negative control SKIPPED" >&2
  fi
  awk -v step="      - name: $EXPORT_STEP_NAME" -v validate="      - name: Validate the host toolchain" '
    $0 == step { grab = 1; buf = $0 "\n"; next }
    grab && /^      - name:/ { grab = 0 }
    grab { buf = buf $0 "\n"; next }
    $0 == validate { printf "%s", buf }
    { print }' "$WORKFLOW" > "$temp/export-moved.yml"
  workflow_check "$temp/export-moved.yml" >/dev/null 2>&1 && { fail selftest-export-moved-passed; return 1; }
  case "$reason" in workflow.step-order:*) ;; *) fail selftest-export-moved-reason; return 1 ;; esac
  awk -v step="      - name: $EXPORT_STEP_NAME" '
    $0 == step { skip = 1; next }
    skip && /^      - name:/ { skip = 0 }
    skip { next }
    { print }' "$WORKFLOW" > "$temp/export-deleted.yml"
  workflow_check "$temp/export-deleted.yml" >/dev/null 2>&1 && { fail selftest-export-deleted-passed; return 1; }
  case "$reason" in workflow.step-order:*|workflow.export-step:*) ;; *) fail selftest-export-deleted-reason; return 1 ;; esac
  sed 's#RUNNER_TEMP/wasmtime/wasmtime#RUNNER_TEMP/wasmtime/other#' "$WORKFLOW" > "$temp/export-altered.yml"
  workflow_check "$temp/export-altered.yml" >/dev/null 2>&1 && { fail selftest-export-altered-passed; return 1; }
  case "$reason" in workflow.export-step:*) ;; *) fail selftest-export-altered-reason; return 1 ;; esac
  SUPERFRIENDO_REQUIRE_ACTIONLINT=0 actionlint_check "$WORKFLOW" /nonexistent/actionlint 2>"$temp/actionlint-notice.txt" || { fail selftest-actionlint-missing-default; return 1; }
  grep -q 'NOTICE actionlint not installed' "$temp/actionlint-notice.txt" || { fail selftest-actionlint-missing-notice; return 1; }
  SUPERFRIENDO_REQUIRE_ACTIONLINT=1 actionlint_check "$WORKFLOW" /nonexistent/actionlint 2>/dev/null && { fail selftest-actionlint-required-passed; return 1; }
  [ "$reason" = workflow.actionlint-missing ] || { fail selftest-actionlint-required-reason; return 1; }
  step_cap_covers_target "$LANE_STEP_TIMEOUT_MINUTES" || { fail selftest-step-cap-20; return 1; }
  step_cap_covers_target 4 || { fail selftest-step-cap-4; return 1; }
  if step_cap_covers_target 3; then fail selftest-step-cap-3-passed; return 1; fi
  if step_cap_covers_target ''; then fail selftest-step-cap-empty-passed; return 1; fi

  # Local-tap LLVM install controls: each regression of the proven install path must refuse.
  sed 's/--formula "\$formula_ref"/--formula "$formula_path"/' "$WORKFLOW" > "$temp/llvm-path-install.yml"
  expect_llvm_refusal llvm-path-install "$temp/llvm-path-install.yml" || return 1
  sed 's/^          brew trust superfriendo\/local$/          brew trust other\/tap/' "$WORKFLOW" > "$temp/llvm-trust-other.yml"
  expect_llvm_refusal llvm-trust-other "$temp/llvm-trust-other.yml" || return 1
  insert_after "$WORKFLOW" '          brew trust superfriendo/local' '          brew trust other/tap' > "$temp/llvm-trust-extra.yml"
  expect_llvm_refusal llvm-trust-extra "$temp/llvm-trust-extra.yml" || return 1
  sed '/^          brew trust superfriendo\/local$/d' "$WORKFLOW" > "$temp/llvm-trust-missing.yml"
  expect_llvm_refusal llvm-trust-missing "$temp/llvm-trust-missing.yml" || return 1
  sed 's/brew tap-new --no-git superfriendo\/local/brew tap-new superfriendo\/local/' "$WORKFLOW" > "$temp/llvm-tap-git.yml"
  expect_llvm_refusal llvm-tap-git "$temp/llvm-tap-git.yml" || return 1
  move_line_before "$WORKFLOW" '          brew trust superfriendo/local' '          brew tap-new --no-git superfriendo/local' > "$temp/llvm-trust-first.yml"
  expect_llvm_refusal llvm-trust-first "$temp/llvm-trust-first.yml" || return 1
  move_line_before "$WORKFLOW" '          brew tap-new --no-git superfriendo/local' '          formula_path="$RUNNER_TEMP/llvm@21.rb"' > "$temp/llvm-tap-before-digest.yml"
  expect_llvm_refusal llvm-tap-before-digest "$temp/llvm-tap-before-digest.yml" || return 1
  sed 's/^          set -eu$/          set -eux/' "$WORKFLOW" > "$temp/llvm-eux.yml"
  expect_llvm_refusal llvm-eux "$temp/llvm-eux.yml" || return 1
  insert_after "$WORKFLOW" '          brew trust superfriendo/local' '          set -x' > "$temp/llvm-xtrace.yml"
  expect_llvm_refusal llvm-xtrace "$temp/llvm-xtrace.yml" || return 1
  insert_after "$WORKFLOW" '            --output "$bottle_cache"' '          echo "$pull_header"' > "$temp/llvm-token-echo.yml"
  expect_llvm_refusal llvm-token-echo "$temp/llvm-token-echo.yml" || return 1
  sed 's#Cellar/llvm@21 |#Cellar/llvm@21/21.1.8 |#' "$WORKFLOW" > "$temp/llvm-old-du.yml"
  expect_llvm_refusal llvm-old-du "$temp/llvm-old-du.yml" || return 1
  sed '/^          case "\$installed_kb" in/d' "$WORKFLOW" > "$temp/llvm-no-guard.yml"
  expect_llvm_refusal llvm-no-guard "$temp/llvm-no-guard.yml" || return 1
  # Installed-size measurement controls: no symlink dereferencing, the right directory, a guard that aborts.
  sed 's#/usr/bin/du -sk /opt/homebrew/Cellar/llvm@21 |#/usr/bin/du -skL /opt/homebrew/Cellar/llvm@21 |#' "$WORKFLOW" > "$temp/llvm-du-deref.yml"
  expect_llvm_refusal llvm-du-deref "$temp/llvm-du-deref.yml" || return 1
  sed 's#/usr/bin/du -sk /opt/homebrew/Cellar/llvm@21 |#/usr/bin/du -sk -L /opt/homebrew/Cellar/llvm@21 |#' "$WORKFLOW" > "$temp/llvm-du-deref-split.yml"
  expect_llvm_refusal llvm-du-deref-split "$temp/llvm-du-deref-split.yml" || return 1
  sed 's#/usr/bin/du -sk /opt/homebrew/Cellar/llvm@21 |#/usr/bin/du -sk /opt/homebrew/Cellar/llvm@18 |#' "$WORKFLOW" > "$temp/llvm-du-other-dir.yml"
  expect_llvm_refusal llvm-du-other-dir "$temp/llvm-du-other-dir.yml" || return 1
  sed 's#/usr/bin/du -sk /opt/homebrew/Cellar/llvm@21 |#/usr/bin/du -sk /opt/homebrew/Cellar |#' "$WORKFLOW" > "$temp/llvm-du-parent-dir.yml"
  expect_llvm_refusal llvm-du-parent-dir "$temp/llvm-du-parent-dir.yml" || return 1
  sed '/^          case "\$installed_kb" in/s/exit 2/exit 0/' "$WORKFLOW" > "$temp/llvm-guard-no-abort.yml"
  expect_llvm_refusal llvm-guard-no-abort "$temp/llvm-guard-no-abort.yml" || return 1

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
    echo 'runner_label=macos-15'
    echo 'runner_arch=ARM64'
    echo 'max_job_minutes=35'
    echo 'max_required_step_minutes=20'
    echo 'lane_target_seconds=240'
    echo 'lane_target_enforcement=reported-not-enforced'
    echo 'amended_max_run_cost_usd=1.55'
    echo 'max_runs=one'
    echo 'workflow_triggers=push-main,pull-request-main,workflow_dispatch'
    echo 'push_paths_ignore=.planning,.planning/**'
    echo 'concurrency=per-ref-cancel-in-progress'
    echo 'repository_actions=disabled-until-runtime-window'
    echo 'enable_actions=after-window-approval'
    echo 'repeat_run_spend=owner-accepted-per-trigger'
    echo 'account_billing=unknown-accepted'
    echo 'artifact_retention_days=7'
    echo 'core_mutants_row_timeout_seconds=900'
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
  delta_paths_allowed .github/workflows/required.yml checks/ci-workflow.sh docs/decisions/G5-hosting.md docs/decisions/phase4-runtime-windows.md docs/decisions/phase4-hosted-probe-2026-12-01.md docs/performance.md .planning/STATE.md || { echo "FAIL-REASON: ci.selftest-delta-allowed:$reason" >&2; return 1; }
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
while [ $# -gt 0 ]; do
  case "$1" in
    --selftest|--authority-check|--execute-approved|--evidence-check|--collect-evidence)
      [ -z "$MODE" ] || usage; MODE=$1; shift ;;
    --evidence-dir) [ $# -ge 2 ] || usage; EVIDENCE_DIR=$2; shift 2 ;;
    *) usage ;;
  esac
done
case "$MODE" in
  --selftest) selftest ;;
  --authority-check)
    if authority_check && delta_check; then echo 'ci-workflow: authority records match the local proposal'; else echo "FAIL-REASON: ci.$reason" >&2; exit 1; fi
    ;;
  --execute-approved)
    # This local proposal deliberately has no network dispatcher. Approval is still
    # required, and a separate reviewed executor must exist before external effects.
    execution_guard || { echo "FAIL-REASON: ci.$reason" >&2; exit 1; }
    exit 1
    ;;
  --evidence-check)
    if evidence_check "$EVIDENCE_DIR"; then exit 0; else echo "FAIL-REASON: ci.$reason" >&2; exit 1; fi
    ;;
  --collect-evidence)
    if collect_evidence "$EVIDENCE_DIR"; then exit 0; else echo "FAIL-REASON: ci.$reason" >&2; exit 1; fi
    ;;
  *) usage ;;
esac
