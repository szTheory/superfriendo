status: confirmed
decision: approve-hosted-probe-track
owner_reply_date: 2026-12-01
owner_reply: approve
owner_reply_attribution: owner-direct
scope: hosted-probe-track-before-evidence-run
probe_workflow: .github/workflows/probe.yml
probe_branch: probe
max_probe_dispatches: 4
spend_cap_usd: 5
windows_granted: none-in-this-record-except-the-conditional-full-lane-run-below

# Phase 4 hosted probe track (2026-12-01)

## What the agent proposed and the owner approved

After hosted run 46765782584 failed at the LLVM install step, the agent proposed
a cheap probe track instead of spending the single full-lane window on each
install-fix guess. The agent's proposal, as recorded by the executor of quick
261201-pgn from the plan's terms (the original wording was carried in the task
brief, which is not stored in the repository, so this is a faithful summary and
not a verbatim quote): allow up to 4 short probe dispatches of an install-only
workflow on a dedicated `probe` branch, total hosted spend capped at $5, no
change to `main`, `required.yml`, `checks/ci-workflow.sh` or the G5 binding
fields until a probe passes, and a stop with a defer option for FND-05/FND-06 if
probes keep failing.

The owner replied with one word, verbatim: "approve". The agent reads that as
approval of that proposal and of nothing else.

## Terms

- `probe.yml` is a separate workflow with `on: push: branches: [probe]` only. A
  workflow file can be dispatched through the API only from the default branch,
  so the probe is triggered by pushing the dedicated `probe` branch. Pushes to
  `probe` do not trigger `required.yml`, which runs on push and pull_request to
  `main` and on workflow_dispatch.
- Each probe runs only the install steps (LLVM, Wasmtime, toolchain validation),
  about 1-4 macOS minutes.
- Maximum 4 probe dispatches in total. Total hosted spend is capped at $5 (listed
  rate $0.062 per started macOS minute; a listed rate, not a bill).
- Actions are enabled only per dispatch, then disabled and read back right after.
- No rerun of the same candidate: each retry is a new commit on `probe`.
- Every candidate is rights-scanned with `checks/check-rights.sh --history` on the
  exact payload before it is pushed.
- The probe branch carries exactly one added file relative to `main`.

## Main protection

`main` is never changed by a probe iteration. `required.yml`,
`checks/ci-workflow.sh` and the G5 binding fields stay untouched until a probe
passes. Pushing `probe` never pushes `main` or tags.

## Stop condition

If probes keep failing after 4, stop and bring the owner the option to defer
FND-05/FND-06 (they stay Pending until then). No fifth probe without a new owner
yes.

## Conditional grant

The owner's "approve" also covers the ONE full-lane evidence dispatch, but only
after (a) a probe passes, (b) the fix is ported to `required.yml` and the G5
re-binding is made, each as a separate recorded step with its own commit, and
(c) the full-lane candidate is rights-scanned and frozen. This record does not
itself amend G5 or the runtime windows record, and it does not reopen the
consumed hosted window of run 46765782584.

## Variant ladder for probe iterations

Implemented in the `probe.yml` header comment.

- **A (first dispatch).** Local tap created with `brew tap-new --no-git
  xkq/local`, formula copied to the tap's Formula directory, fully qualified name
  `xkq/local/llvm@21` for both `brew --cache --force-bottle` and `brew install
  --force-bottle`.
- **B (last resort).** `brew extract` of the pinned formula into the local tap.
  It needs a homebrew/core clone, which is not present in API mode; expected to
  cost minutes and may need an environment change. It is unproven whether any
  route exists without Homebrew developer mode.
- **C (if A fails because the tap must be a git repository).** Git-initialised
  local tap (`brew tap-new xkq/local`, then commit the formula into the tap with
  a throwaway identity), same fully qualified name.

The bottle always comes from the pinned GHCR blob sha256
63d776e3c1865f647b9c3df8dba8ef2ab024f6f045a07b7f1cdf5af6e0d0e9c3 placed at the
path `brew --cache --force-bottle` reports.

## Correction note

The run 46765782584 bottle download did not occur as previously documented. The
log shows the formula checksum line (`llvm@21.rb: OK` at 23:01:59.53), then
`Invalid tap name: '/users'` at 23:02:00.40 (0.87 s later), and no bottle
checksum line, so the bottle was not reached. The step has no xtrace, so the
failing command is not named: `brew --cache --force-bottle` with a path argument
is the most likely, `brew install --force-bottle --formula` with a path is
possible; both are unconfirmed.

## Addendum 2026-12-01: lane probe 3 (PREPARED, NOT APPROVED)

Probes used so far: 2 of at most 4 (run 46769712830 failed, run 46769920283
passed). The evidence run 46772683523 is not a probe; it failed at the installed-size
check of the LLVM step, one step past where the install-only probes stopped.

Probe 3 is a lane probe on branch `probe` (tree = the replacement candidate plus
`.github/workflows/probe.yml`). It runs the same install steps and then the lane
once with a 10-minute step cap, with diagnostics. It needs NEW owner approval
because the original grant said install-steps-only. The earlier statement that the
probe branch carries exactly one added file relative to `main` still holds
(relative to the candidate). A probe push is a fast-forward of remote `probe`
(`4e83ec7`) and never pushes `main`. The spend ceiling is about $1.55 and the same
candidate is never rerun. Nothing in this addendum has been executed.

## Gates left open

G6-G11 are untouched. FND-05 and FND-06 stay Pending.
