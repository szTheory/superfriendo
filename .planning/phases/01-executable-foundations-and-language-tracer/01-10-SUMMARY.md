---
phase: 01-executable-foundations-and-language-tracer
plan: 10
subsystem: testing
tags: [fixture-ledger, rights-guard, secret-scan, bash, tripwire]

requires:
  - phase: 01-executable-foundations-and-language-tracer
    provides: gen-l0 generator and spec (01-04..01-09), the canonical runner and inventory (01-02, 01-03)
provides:
  - fixtures/LEDGER.tsv with a row for every fixture and the generated diag-l0 content
  - checks/check-ledger.sh, bidirectional, with the D-27 third-party gate disabled by a constant
  - checks/check-rights.sh, detectors (a)-(f) over the working set and history, one primary finding per file
  - checks/rights-detectors.sh, 31 runtime temp-repo cases proving every detector and the ledger gate
  - checks/gitleaks-advisory.sh, scheduled advisory row
  - docs/rights-guard.md with the honest limits
affects: [01-11 claim lint (docs/** scope), 01-12 registry and identity record, any plan that adds a fixture]

actuals:
  tokens: 15000
  tasks: 3
  commits: 3
plan_head_before: 28e01045ea660ea64389c6323f5861917d632520
plan_head_after: aa4b458dfe612e339aecb6379e63f1c158fc2bb0

tech-stack:
  added: []
  patterns:
    - "Findings are `PATH TOKEN DETAIL`, sorted under LC_ALL=C, then `FAIL-REASON: TOKEN` of the first; summary lines (NOTE, LEDGER, RIGHTS) are never findings"
    - "Every negative control builds its own temp repo from one clean base template, so the planted item is the only finding"
    - "No process per small file: NUL test via read -d '', archive magic via read -n, nocasematch instead of tr"

key-files:
  created:
    - fixtures/LEDGER.tsv
    - scripts/lib/ledger.sh
    - checks/check-ledger.sh
    - checks/check-rights.sh
    - checks/rights-detectors.sh
    - checks/gitleaks-advisory.sh
    - docs/rights-guard.md
  modified:
    - checks/gen-l0-repro.sh
    - checks/inventory.tsv

key-decisions:
  - "Ledger has 16 columns: D-17's source and generator hashes are trailing source_sha256 and build_cmd_sha256"
  - "approval value n-a-original replaces D-25's n/a-original so it stays one token"
  - "Third-party rows are evaluated against D-27 first and the finding lists every failed condition, then the constant disables them"
  - "A ledger row may only hash a file inside git ls-files -c -o --exclude-standard, so check-ledger never reads an ignored local file"
  - "fixtures/licenses/* files need a ledger row only when binary (they are D-27 licence-text copies)"
  - "rights-detectors timeout is 300 s, not the plan's 180 s, because a starved low-priority process took 264 s wall for 6 s of CPU"

patterns-established:
  - "Rights tripwire precedence: rom-header > archive > denylisted-name > secret > embedded-bytes > suspicious-size"
  - "Synthetic ROM-shaped blobs come only from lcg_blob and put_u16le in scripts/lib/ledger.sh, built in temp dirs at check time"

requirements-completed: [FIX-01, FIX-02, FIX-04]

duration: 150min
completed: 2026-11-09
status: complete
---

# Phase 1 Plan 10: Fixture Ledger and Rights Guard Summary

**Bidirectional TSV fixture ledger with ledger-bound diag-l0 materialization, plus a two-tier ROM-header, archive, name, embedded-byte and secret tripwire over the working set and history, proven by 31 runtime temp-repo controls.**

## Performance

- **Duration:** about 150 min (much of it waiting on a loaded machine)
- **Tasks:** 3 of 3
- **Files:** 7 created, 2 modified
- **Required lane:** `scripts/check.sh --lane required` prints `CHECK RESULT: PASS (20/20 required, 20 controls, lane=required)`

## Accomplishments

- **Ledger (Task 1, tracer).** `fixtures/LEDGER.tsv` has the `diag-l0` row (generated-build-only, original, license unselected, redistribution repo-internal, approval n-a-original, spec and generator hashes) and one committed row for each of `l0/good.xkqr`, `l0/expect-good.txt`, `l0/controls.txt`, `l0/diag-l0.spec` and `sha256.vectors`. All five committed fixtures are text; there is no committed binary. `check-ledger` validates header, 16 columns, enums and path safety, rejects duplicate id or path, reports identical hashes on different paths as a NOTE, hashes committed rows, builds generated rows twice, and requires a row for every binary and every file under `fixtures/`. `gen-l0-repro` now requires the generated hash to equal the `diag-l0` row (`gen-l0.ledger-mismatch`) before materializing `CHECK_OUT/fixtures/diag-l0.bin`. The tracer gate (`gen-l0-repro`, `check-ledger`, control) passed before the expansion tasks.
- **Rights tripwire (Task 2).** `check-rights` runs detectors (a)-(f) over `git ls-files -z -c -o --exclude-standard` only and, with `--history`, over every blob from `git rev-list --objects --all` that is not already in the index. Header detector has `tier=pair` and `tier=confirmed`, copier-header strip, and the SNESdev non-power-of-two mirroring rule (cited in docs/rights-guard.md, page read 2026-11-09). One primary finding per file by the fixed precedence; suppressed hits are counted (`RIGHTS findings=N suppressed=M`) and never let a file pass. Findings print file, line and pattern id only. The live tree and its 113 history blobs scan clean.
- **Controls, advisory row, doc (Task 3).** `rights-detectors` runs 31 cases: five ROM-shaped cases plus a not-confirmed negative and a mirrored 48 KiB case, empty `.sfc` force-added, zip, 2 KiB size flag, hex array, all eight secret patterns, history, unledgered 16-byte binary (ledger.unlisted while check-rights stays clean), four third-party cases (pending, hash-only, all-correct-but-disabled, missing licence copy), duplicate id, duplicate path, identical-hash allowed, clean, ledgered-generated and bare-prefixes. `--control` plants nothing and must be reported missed. `gitleaks-advisory` is a scheduled row (`ADVISORY findings=0` on this repo). `docs/rights-guard.md` has `Detectors`, `Enforcement set` and `Limits` headings.

## Task Commits

1. **Task 1: ledger, check-ledger, ledger-bound materialization (tracer)** - `7d15f35`
2. **Task 2: check-rights tripwire** - `caf63a8`
3. **Task 3: detector controls, advisory row, doc** - `aa4b458`

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] rights-detectors timeout 300 s instead of 180 s**
- **Found during:** Task 3 verification
- **Issue:** On a loaded machine (load average about 10, the process niced) the script took 190 to 264 s wall for under 10 s of CPU, which would have timed out at 180 s. Unloaded it takes 5 s.
- **Fix:** inventory timeout 300; per-case cost cut by building one base repo and copying it, one grep pass instead of eight, and no process per small file.
- **Files modified:** checks/inventory.tsv, checks/check-rights.sh, scripts/lib/ledger.sh, checks/rights-detectors.sh
- **Commit:** aa4b458

**2. [Rule 2 - Missing critical] Extra tokens and rules beyond the plan's list** (all new names, see below): `ledger.schema` (malformed header, enum, path or `build_cmd`, T-01-23), `ledger.third-party-unapproved` (the enabled-and-failing branch, dead while the constant is 0), `ledger.control-misfire` and `rights.control-misfire` (a control that did not produce exactly its planted finding), `ledger.source-changed` also covers a generator or source that is outside the enforcement set. Files with control characters in a name are flagged `rights.denylisted-name`; symlinks are skipped, never followed (privacy prohibition).

**3. [Rule 2] `fixtures/licenses/*` exemption.** The plan requires a licence-text copy at `fixtures/licenses/ID.txt` and a row for every file under `fixtures/`; together these would force a row for the licence copy itself, which would be a second third-party finding. Licence copies need a row only when binary.

### Notes

- `fixtures/LEDGER.tsv` committed rows use `source=in-repo-original`, `toolchain=-` (free-text columns the plan left open).
- The history scan reports `rights.denylisted-name` for historical blobs too (a superset of the plan's (c), (d), (e)).
- `rights-detectors --control` runs only the planted-nothing case (not the whole suite) to keep the control cheap.
- During the first full-lane run two older rows (`facade-imports`, `poison-differential`, from plan 01-09 and earlier) failed with `E_CONTROL_WRONG_EXIT` at their 30 s and 60 s limits while the machine was starved; both pass alone, and the second full run passed 20/20 in about 60 s. Not changed here.

## New names added (for plan 01-12 to register; no locked registry row was edited)

- Check ids: `check-ledger`, `check-rights`, `rights-detectors` (required), `gitleaks-advisory` (scheduled)
- Tokens: `ledger.schema`, `ledger.duplicate`, `ledger.hash`, `ledger.nonrepro`, `ledger.source-changed`, `ledger.unlisted`, `ledger.third-party-disabled`, `ledger.third-party-unapproved`, `ledger.control-misfire`, `gen-l0.ledger-mismatch`, `rights.gitignore`, `rights.denylisted-name`, `rights.rom-header`, `rights.archive`, `rights.suspicious-size`, `rights.embedded-bytes`, `rights.secret`, `rights.history`, `rights.control-misfire`, `detectors.missed`
- Flags: `--root DIR`, `--ledger PATH`, `--history`, `--control`
- Constant: `THIRD_PARTY_ENABLED=0` in checks/check-ledger.sh
- Toolchain key carried by the ledger row: `tool.bash` (the identity record in 01-12 should provide it)
- Output line prefixes: `NOTE`, `LEDGER`, `RIGHTS`, `DETECTOR`, `DETECTORS`, `ADVISORY`
- Env vars: none new (cache variables: none)
- Functions in scripts/lib/ledger.sh: `ledger_sha256`, `ledger_rows`, `ledger_field`, `is_binary`, `lcg_blob`, `put_u16le`, `byte_sum`

## Known Stubs

None.

## Threat Flags

None beyond the plan's threat model. T-01-20 (tripwire, ledger, controls, limits doc), T-01-22 (no matched value is ever printed; gitleaks runs with `--redact` and only locations are echoed), T-01-23 (`build_cmd` must be an existing script path under `scripts/` or `checks/`, run into a temp dir) and T-01-45 (bare-prefix positive control; live tree and history scan clean) are mitigated as planned. T-01-21 stays accepted: an approval cell is forgeable text; documented in docs/rights-guard.md.

## Issues Encountered

- Cleanup note: no generated output is left in the worktree (`build/` is git-ignored and removed before return).

## Self-Check: PASSED

- Created files present: fixtures/LEDGER.tsv, scripts/lib/ledger.sh, checks/check-ledger.sh, checks/check-rights.sh, checks/rights-detectors.sh, checks/gitleaks-advisory.sh, docs/rights-guard.md
- Commits present on this branch: 7d15f35, caf63a8, aa4b458
- `scripts/check.sh --lane required`: PASS (20/20 required, 20 controls)
