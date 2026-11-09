---
phase: 01-executable-foundations-and-language-tracer
plan: 11
subsystem: claims
tags: [claims, rungs, lint, names, prefix, bash, awk]

requires:
  - phase: 01-executable-foundations-and-language-tracer
    provides: canonical runner and inventory (01-02, 01-03), registry and ADR (01-01), L0 slice and its checks (01-04..01-10)
provides:
  - claims/RUNGS.md with seven evidence kinds, the citation rule and the lint limits
  - claims/l0-harness-001.claim, the Phase 1 diagnostic-only L0 claim
  - profiles/diagnostic-only.profile with the reserved PRF-01 field names
  - checks/claim-check.sh, structural check against this run's passed evidence, with a seven-case runtime sweep
  - checks/claim-lint.sh with good and bad corpora, scoped over claims, README and docs
  - checks/check-names.sh, prefix and working-name enforcement
  - README.md with the descriptive platform wording and the non-affiliation line
affects: [01-12 registry and identity record, any plan that adds docs or claims]

actuals:
  tokens: 33000
  tasks: 3
  commits: 3
plan_head_before: cc13dee3a31674560cec42cc14a4de2c20a920bc
plan_head_after: e4a505194ddba57292aced19a3b3464ed0d73762
commits: 3

tech-stack:
  added: []
  patterns:
    - "A claim's evidence is read from the runner's own results.tsv (CHECK_RESULTS), so only checks that passed in the same run can back a claim"
    - "Sweep and corpus mutations are built at run time from the LIVE claim and live corpora; no committed bad-claim file"
    - "Lint matching: lower-case, collapse every run of non [a-z0-9%] characters to one space, match with a space on each side (word-bounded without BSD grep \\b)"
    - "check-names reads every expected value from docs/identifiers.tsv and derives the rest from the ADR derivation rule"

key-files:
  created:
    - claims/RUNGS.md
    - claims/l0-harness-001.claim
    - profiles/diagnostic-only.profile
    - checks/claim-check.sh
    - checks/claim-lint.sh
    - checks/check-names.sh
    - tests/lint/bad/cases.txt
    - tests/lint/good/cases.txt
    - README.md
  modified:
    - checks/inventory.tsv

key-decisions:
  - "Lint is one awk program (lowercase, space-normalise, padded-phrase match) instead of BSD grep -Ei; same semantics, one process, and `imperfect` does not match `perfect`"
  - "Corpus layout is one phrase per LINE in two files (the plan's stated reason is the first # comment line of both files); bad lines use three forms: plain phrase, statement=TEXT, noverb=TEXT"
  - "Corpus mode also requires every lint pattern to be hit by at least one bad line and at least one noverb= line to be flagged, so deleting a pattern or its case is noticed"
  - "Fenced code blocks in markdown are skipped by the lint (stated in RUNGS.md limits), like backtick and double-quoted spans"
  - "check-names accepts the symbol with or without a leading underscore so it stays correct on platforms with no symbol underscore"
  - "claim-lint row timeout is 60 s and check-names 60 s (plan said 30 s) for margin on a loaded machine"

patterns-established:
  - "Every finding is `PATH TOKEN DETAIL` sorted under LC_ALL=C, then FAIL-REASON of the first; a defect does not cascade into extra tokens, so a sweep case can demand exactly one token"

requirements-completed: [PRF-02, PRF-03, PRF-04, FND-07]

duration: ~45min
completed: 2026-11-09
status: complete
---

# Phase 1 Plan 11: Claims, lint and names check Summary

**The L0 claim is checked against evidence that passed in the same run, over-claim wording is rejected in claims, README and docs by a self-testing lint, and every identifier is checked against the registry prefix with the working name kept out.**

## Accomplishments

- **Task 1 (tracer, 766ece0).** `claims/RUNGS.md` defines L0 diagnostic, L1 vectors, L2 suite, L3 register-rom, L4 replay, L5 owner-local and L6 hardware as evidence kinds (L2 and L3 unordered), each with admissible evidence and forbidden over-claim, the citation rule and the lint limits. `claims/l0-harness-001.claim` is `profile=diagnostic-only`, `rung=L0`, cites eight inventory checks, carries five `not_tested` lines and a statement of about 160 ASCII characters with the verbs reports and produces. `profiles/diagnostic-only.profile` has `owner_confirmed=no`, `profile_scoped_claims=none` and eight reserved `unset` fields. `checks/claim-check.sh` prints `CLAIM l0-harness-001 rung=L0 profile=diagnostic-only not_tested=5`, then runs the sweep: all seven cases print `SWEEP NAME rejected TOKEN` with exactly the declared token (missing-rung, empty-not-tested, unknown-evidence, rung-above, rung-unordered, no-evidence, unconfirmed-profile). `--control` cites an inventory check with no PASS record and must fail with `claim.evidence-not-passed`. The row is registered as the last required row.
- **Task 2 (0750223).** `checks/claim-lint.sh` lints `statement=` and `not_tested=` lines of claims, README.md, every file under docs/ and any `--file`. Output on the live tree: `LINT allow-escapes=0`, `LINT quoted-skipped=7` (the `> owner: ` and `owner_reply=` lines from plans 01-01 and 01-02), no hits; no existing doc needed rewording. `--corpus` runs 35 bad cases (all flagged) and 19 good cases (all clean). `--control` plants an always-banned phrase in the good corpus and fails with `lint.corpus-mismatch`. README.md carries the exact non-affiliation line, calls Superfriendo a working name with no clearance implied, and describes the platform only descriptively. Row `claim-lint` runs the scope lint and `--corpus`, placed before `claim-check`.
- **Task 3 (e4a5051).** `checks/check-names.sh` reports `NAMES ok symbols=19 header_ids=29`. It checks defined globals in the plain libxkq.a, public header functions, typedefs, struct tags, variables and macros, installed package paths, registry completeness and derivation, recording and content magics, the working name in tracked paths and files, and the ADR. Two consecutive runs are byte-identical. `--control` plants an unprefixed global and fails with `names.symbol` as the only token. A temp-repo probe (not committed) planted an unprefixed function, macro, typedef, struct tag, variable, a bad recording magic and a working-name leak and each was reported. Row `check-names` sits after `consumer-ctest`.
- Wave gate: `scripts/check.sh --lane required` prints `CHECK RESULT: PASS (23/23 required, 23 controls, lane=required)`.

## Task Commits

1. Task 1: `766ece0` feat(01-11): L0 claim, rungs, profile skeleton and structural claim-check
2. Task 2: `0750223` feat(01-11): claim-lint with good and bad corpora, and README wording
3. Task 3: `e4a5051` feat(01-11): check-names enforces the prefix registry and forbids working-name leaks

## Deviations from Plan

None that change behaviour. Differences in implementation detail, all within executor discretion:

- Lint uses one awk program with space-normalised phrase matching instead of BSD `grep -Ei` (same semantics, including `imperfect` not matching `perfect`).
- Corpus bad lines have three forms (plain, `statement=`, `noverb=`) so the verb rule has its own evidence; the corpus also demands that every pattern is hit.
- Row timeouts for `claim-lint` and `check-names` are 60 s instead of 30 s (orchestrator asked for generous margins).
- `claim-check` standalone (no `CHECK_RESULTS`) falls back to the newest `build/check/*/results.tsv` with a NOTE line; evidence in a real run still comes only from the runner's results.

## New names added (for plan 01-12 registry reconciliation)

- Tokens: `claim.malformed` (unknown or repeated key, bad rung/status/date, over-long or non-ASCII statement, id not equal to file name, empty file), `claim.no-claims` (no current claim), `claim.control-misfire`, `names.control-misfire` (a control that did not fail as designed). Plan tokens `claim.*`, `claims.fixture-not-rejected`, `lint.*`, `names.*` are used as specified.
- Check ids: `claim-check`, `claim-lint`, `check-names` (as planned).
- Flags: `claim-lint.sh --bad-file PATH --good-file PATH` (corpus path overrides, used by the control), `claim-check.sh --control`, `check-names.sh --control`.
- Env vars: none new (`CHECK_RESULTS`, `CHECK_INVENTORY`, `CHECK_OUT` are existing runner variables).
- Corpus line forms `statement=` and `noverb=`; escape syntax `claim-lint-allow: TERM -- REASON` as planned.
- Output lines: `LINT quoted-skipped=N`, `CORPUS MISMATCH ...`, `CORPUS bad|good cases=N ok=N`, `NAMES ok symbols=N header_ids=M`.

## Notes for plan 01-12

- `claim-check` is the last required row; append `identity-validate` after it. The printed claim summary line can be passed to the lint with `--file`.
- `claim-check` prints only `CLAIM id rung=Lk profile=P not_tested=N`; the D-42 end-of-run lines (`claims: 1 (L0 x1); no hardware profile confirmed`, the not-tested list) are left to the runner or identity plan.
- The `claims/RUNGS.md` file is not in lint scope (D-40 scope is `claims/*.claim`, README, docs); it was still written without unqualified labels.

## Known Stubs

None.

## Threat Flags

None. T-01-24 is mitigated (evidence read from this run's results.tsv, control proves it); T-01-26 mitigated by the lint, the brand-leak scan and the README line. T-01-25 residual stays as accepted (a profile file is plain text).

## Self-Check: PASSED

- FOUND: claims/RUNGS.md, claims/l0-harness-001.claim, profiles/diagnostic-only.profile, checks/claim-check.sh, checks/claim-lint.sh, checks/check-names.sh, tests/lint/bad/cases.txt, tests/lint/good/cases.txt, README.md
- FOUND commits: 766ece0, 0750223, e4a5051 (ancestors of HEAD)
- STATE.md and ROADMAP.md not modified (orchestrator owns them).
