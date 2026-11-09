---
phase: 01-executable-foundations-and-language-tracer
plan: 12
subsystem: verification-harness
tags: [identity-record, staleness, reproducible-build, require-clean, claim-summary, bash32]

requires:
  - phase: 01-executable-foundations-and-language-tracer
    provides: canonical runner and tree hash (01-03), reproducible-build knobs and consumer build_id (01-04), L0 replay digests (01-06), fixture ledger (01-10), claim-check and claim-lint (01-11)
provides:
  - scripts/lib/identity.sh (identity_write, identity_claims_in_lane, identity_rung_name, identity_hash)
  - checks/identity-validate.sh, the last required row; writes build/check/run-identity.txt and rejects a stale or foreign artifact
  - checks/identity-determinism.sh, two real runs give byte-identical records
  - scripts/check.sh --require-clean and CHECK_WORKTREE / CHECK_REQUIRE_CLEAN
  - claim-check writes claim-summary.txt; the runner prints it before the CHECK RESULT line (D-42)
affects: [01-13, 01-14, any plan that cites a claim or adds an artifact to the record]

tech-stack:
  added: []
  patterns:
    - "The record's tree hash is the one taken at run start (CHECK_TREE_SHA256); the validator recomputes it at the end, so a mid-run edit is a real comparison, not a tautology"
    - "A value the writer cannot read is written as `missing`; the validator, not the writer, decides whether that is a failure"
    - "The determinism row drives the real runner on a mini inventory plus a mini checks dir of symlinks derived by awk from the mini rows (E_ORPHAN scans every top-level checks/*.sh)"

key-files:
  created:
    - scripts/lib/identity.sh
    - checks/identity-validate.sh
    - checks/identity-determinism.sh
  modified:
    - scripts/check.sh
    - checks/claim-check.sh
    - checks/inventory.tsv
    - docs/checks.md

key-decisions:
  - "Task 1 ships the record and the five staleness checks; the claim lines, claim summary, summary lint and claim-worktree check arrive in Task 3, so every task commit leaves the full required lane green"
  - "In a lane without claim-check the record carries `claim_summary=not-in-lane` and no claim lines (a claim line would imply a passed claim-check)"
  - "claim-check and identity_write take the worktree value from CHECK_WORKTREE (same tree-hash call as the run), falling back to scripts/tree-hash.sh when run standalone"
  - "tool.sha256 records the tool name (`sha256sum` or `shasum -a 256`), not its path, so no host path enters the record"
  - "The determinism comparison is by key first and then by cmp, so a byte difference that no key explains is still reported"

patterns-established:
  - "identity-validate prints one `VALIDATE CHECK ok|fail` line per check and always runs every check before the FAIL-REASON of the first failing one"

requirements-completed: [FND-04, PRF-02]

duration: ~60min
completed: 2026-11-09
status: complete
actuals:
  tokens: 10000
  tasks: 3
  commits: 3
commits: 3
plan_head_before: e81a7646d2308e301680c4db6e983257b095843b
plan_head_after: a103df969e933c93ff7e22648241b24458292f50
---

# Phase 1 Plan 12: Run identity record Summary

**Every run writes a sorted, timestamp-free identity record that binds results to the exact tree, artifacts, fixtures, profile and claims, a consumer built for another tree is rejected with identity.build-id, and two real runs on one tree produce byte-identical records.**

## Accomplishments

- **Task 1 (tracer, 1553b6f).** `scripts/lib/identity.sh` writes `build/check/run-identity.txt`: `format=xkq-run-identity-v1` first (read from `docs/identifiers.tsv`), then the rest `LC_ALL=C` sorted: `source_commit`, `worktree`, `source_tree_sha256`, the `tool.*` strings, `profile_id`, `seed`, `seed_source`, `power_on_policy`, `check_inventory_sha256`, `check.ID=OUTCOME` per executed row, `fixture_ledger_sha256`, `fixture.ID.sha256`, `recording.good.sha256`, the three `artifact.*.sha256` keys and the three `digest.*` keys (the last four groups read from the l0-replay log and the artifacts under `CHECK_OUT`). `checks/identity-validate.sh` recomputes the tree hash (`identity.stale`), runs the consumer on the good recording and compares its `build_id=` with the first 16 hex of the recomputed hash (`identity.build-id`), re-hashes the three artifacts (`identity.artifact`), greps the record for the working directory, the home directory and `/Users/` (`identity.path-leak`) and requires itself to be the last row of the lane (`identity.not-last`). `--consumer PATH` overrides the consumer; `--control` rebuilds the consumer from the moved prefix with `-DXKQ_BUILD_ID=0000000000000000`, validates into a temp record and must fail with `identity.build-id` after the other four checks printed `ok`. Registered as the last required row after `claim-check` (timeout 120). Full lane: `PASS (24/24 required, 24 controls)`.
- **Task 2 (c2c94e1).** `checks/identity-determinism.sh` builds a mini inventory from the real rows `gen-l0-repro`, `build-relocate`, `l0-replay`, `identity-validate`, a mini checks dir of symlinks to exactly the scripts those rows reference (derived with awk), runs the real runner twice into two out dirs and compares the records: `IDENTITY identical keys=35`, no `RECONCILE` line in either run. No artifact differed between the two runs, so no extra reproducibility fix was needed beyond the plan 01-04 knobs. `--control` calls `identity_write` twice with one row marked FAIL in the second results file and reports `identity.nondeterministic`. `scripts/check.sh --require-clean` prints `REQUIRE-CLEAN: worktree dirty` and exits 2 before any row runs on a dirty tree, otherwise exports `CHECK_REQUIRE_CLEAN=1` (else `0`). `docs/checks.md` documents the record, the flag and the D-09 reconciliation (D-09 forbids per-check filters; D-12 adds the test seam, D-24 adds `--require-clean`). Registered before `claim-lint` (timeout 300; it takes about 15 to 22 s).
- **Task 3 (a103df9).** `claim-check` writes `build/check/work/claim-summary.txt` after a clean pass: `claim ID rung=Lk/NAME profile=P worktree=clean|dirty` (plus ` (not citable: worktree dirty)` when dirty), one `  not tested:` line per entry and `claims: 1 (L0 x1); no hardware profile confirmed`. The record gains `claim=ID rung=L0/diagnostic profile=diagnostic-only not_tested=5 claim_sha256=... source_tree_sha256=... worktree=...` per claim, or `claim_summary=not-in-lane` in a lane without claim-check. identity-validate lints the summary with `claim-lint --file` (`identity.summary-lint`, `identity.summary-missing`) and fails `identity.claim-worktree` when record, summary and recomputed state disagree or a dirty claim meets `CHECK_REQUIRE_CLEAN=1`. The runner prints the summary right before the `CHECK RESULT:` line and never a bare works line.

## Verification

- `scripts/check.sh --lane required`: `CHECK RESULT: PASS (25/25 required, 25 controls, lane=required)`, last row identity-validate, summary lines printed (also on the dirty tree, with the not-citable suffix).
- After committing, `scripts/check.sh --require-clean` exits 0; the claim line, the record's `worktree=` key and the claim summary all read `clean`.
- `checks/identity-validate.sh --control` exits 1 with `FAIL-REASON: identity.build-id`; a manual run with a forged `CHECK_TREE_SHA256` fails `identity.stale`; a dirty tree with `CHECK_REQUIRE_CLEAN=1` fails `identity.claim-worktree`.
- `checks/identity-determinism.sh` prints `IDENTITY identical keys=35`; `--control` exits 1 with `identity.nondeterministic`.
- `scripts/check.sh` is 186 lines (limit 300).

## Deviations from Plan

### Interpretation

**1. [Interpretation] Staged Task 3 pieces.** The plan puts the summary lint and claim-worktree check in Task 3 but Task 1's verify needs a green full lane, so those pieces were committed in Task 3, as the plan's task list implies. Task 1 as committed has no claim keys in the record.

**2. [Interpretation] `claim_summary=not-in-lane` replaces claim lines in a lane without claim-check.** The plan only requires the key in mini lanes; omitting claim lines there avoids a claim line that implies a passed claim-check.

**3. [Rule 2 - Missing critical] Extra checks and tokens.** `claim-worktree` is also a `VALIDATE` line (the plan lists six names); `identity.summary-missing` also fails `claim-worktree` (no summary to compare with). The path-leak scan also covers `claim-summary.txt` and `CHECK_OUT` (T-01-28 names the claim summary).

**4. [Interpretation] `--require-clean` is checked after the out dir is wiped,** because the tree hash is computed right after the wipe (plan 01-03 order); the dirty exit leaves an empty `build/check`.

No locked decision changed. No auto-fix attempts were needed.

## New names added (for registry and names reconciliation; no registry row edited)

- Check ids: `identity-validate`, `identity-determinism`.
- Tokens: `identity.stale`, `identity.build-id`, `identity.artifact`, `identity.path-leak`, `identity.not-last`, `identity.nondeterministic`, `identity.mini-run`, `identity.summary-lint`, `identity.summary-missing`, `identity.claim-worktree`.
- Flags: `scripts/check.sh --require-clean`; `identity-validate.sh --consumer PATH`, `--control`; `identity-determinism.sh --control`.
- Env: `CHECK_WORKTREE`, `CHECK_REQUIRE_CLEAN` (exported by the runner). Output lines: `IDENTITY identical keys=N`, `IDENTITY differs KEY`, `IDENTITY differs (bytes)`, `VALIDATE CHECK ok|fail`, `REQUIRE-CLEAN: worktree dirty`.
- Record keys as listed in `docs/checks.md`; files `build/check/run-identity.txt`, `build/check/work/claim-summary.txt`.

## Registry gaps still open (not edited here)

`docs/identifiers.tsv` is not in this plan's `files_modified`, and `checks/check-names.sh` still reports `NAMES ok` (it was not weakened or exempted). Gaps carried from earlier summaries that remain unregistered, for the owner of the registry: the consumer binary `xkq-contract` (01-04, 01-08; only `xkq-replay` has a `consumer_binary` row), the CMake cache variables `XKQ_CONTENT`, `XKQ_GOOD_RECORDING`, `XKQ_POISON_PROBE`, `XKQ_BUILD_ID`, the env `XKQ_SRC_ROOT`, `XKQ_POISON_PROBE`, `PURITY_LLVM`, `PURITY_OBJDUMP`, the recording refusal ids `recording.*`, and the check tokens of plans 01-05 to 01-11 and this plan. The registry holds prefix, magics, domains, extensions and binary names only, so none of these tokens fail the names check today.

## Notes for later plans

- `tool.rustc`, `tool.cargo` and the manifest hash are for plan 01-14 to add to `identity_write` (edge E-06).
- `source_tree_sha256` covers `.planning/`, so a documentation commit changes the identity (research Pitfall 8, accepted); cite milestone evidence from a `--require-clean` re-run.
- Row margins on a loaded machine (load average about 10 here): identity-validate 3 to 4 s of 120 s, identity-determinism 15 to 22 s of 300 s; the pre-existing `checker-selftest` took 15 to 22 s of 120 s.

## Known Stubs

None.

## Threat Flags

None beyond the plan's threat model. T-01-27 (tree hash recomputed at the end, build_id compared, artifacts re-hashed, foreign-build-id control), T-01-28 (no path, user name, home or timestamp; self-grep; prefix maps) and T-01-29 (the record never hashes itself) are implemented and exercised.

## Self-Check: PASSED

- FOUND: scripts/lib/identity.sh, checks/identity-validate.sh, checks/identity-determinism.sh, docs/checks.md edits, checks/claim-check.sh edits
- FOUND commits: 1553b6f, c2c94e1, a103df9 (ancestors of HEAD)
- STATE.md and ROADMAP.md were not modified; `build/` removed.
