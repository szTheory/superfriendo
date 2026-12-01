---
phase: quick-261201-pgn
plan: 01
status: complete
requirements: [FND-05, FND-06]
commits: 3
---

# Quick 261201-pgn: Hosted probe track, bottle-claim correction, local probe branch

Recorded the owner's "approve" of the hosted probe track, corrected the overstated claim about run 46765782584, and prepared a local, unpushed `probe` branch with an unbound install-only workflow (variant A, local tap).

- Decision record: `docs/decisions/phase4-hosted-probe-2026-12-01.md` (4 dispatches, $5 cap, probe-branch trigger, main protection, stop condition, conditional single full-lane run only after a probe passes plus separate port and re-binding steps, variant ladder A/B/C).
- Corrected claim: the log shows `llvm@21.rb: OK` at 23:01:59.53, then `Invalid tap name: '/users'` at 23:02:00.40 (0.87 s later), no bottle checksum line, so the bottle was not reached. The failing command is not named (no xtrace); `brew --cache --force-bottle` with a path is most likely, `brew install --force-bottle --formula` with a path possible, both unconfirmed. Corrected in 04-CI-REVIEW.md, 04-RUNTIME.md, phase4-runtime-windows.md (that one sentence only), STATE.md and 261201-p2g-SUMMARY.md.
- Log re-read (read-only `gh run view --log`) matched the planner's facts.

## Commits

- main docs: 60b66f4
- probe branch tip: c31c0dd (`git rev-list --count main..probe` = 1; adds only `.github/workflows/probe.yml`; not pushed, no upstream)
- main summary and STATE row: this commit (see git log)

## Verification exit codes

- actionlint probe.yml 0; actionlint required.yml 0
- checks/claim-lint.sh 0; checks/inventory-lint.sh 0; checks/ci-workflow.sh --selftest (XKQ_REQUIRE_ACTIONLINT=1) 0
- checks/check-rights.sh --history: 0 on main, 0 on probe tip
- Brew flags confirmed offline from `brew help`: `brew tap-new --no-git`, `brew --cache --force-bottle`, `brew install --force-bottle --formula` all accepted.

## Deviations

- The agent proposal in the decision record is a faithful summary of the plan's terms, not a verbatim quote, because the original proposal text was in the task brief and not available to the executor. The record says so.
- In probe.yml the anonymous GHCR token fetch is placed after the xtrace-enabled tap block (so no token is in scope under xtrace); the plan listed the token step before the tap block.
- The plan file itself was untracked and was committed with the docs commit.
- The first docs commit was amended once to reword a correction sentence so it does not contain the literal phrase the plan's verify grep forbids.

## Non-actions

No push, no Actions enable, no dispatch, no GitHub write. required.yml, checks/ci-workflow.sh and G5-hosting.md unchanged. FND-05 and FND-06 stay Pending. Next step: owner-gated push of branch `probe` (Actions enabled per dispatch only).

## Self-Check: PASSED
