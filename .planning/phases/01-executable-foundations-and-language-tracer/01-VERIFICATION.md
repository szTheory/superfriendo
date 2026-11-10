---
phase: 01-executable-foundations-and-language-tracer
verified: 2026-11-10T02:40:00Z
status: passed
score: 5/5 must-haves verified
covered_files:
  - c/core/l0_core.c
  - c/facade/facade.c
  - checks/inventory.tsv
  - include/xkq/xkq.h
  - scripts/check.sh
covered_digest: "v4:sha256:ffbea8751b68be3a875aaaad2bd83d03bfe6fec9af6a45902abd6690c7e4ad59"
behavior_unverified: 0
overrides_applied: 0
---

# Phase 1: Executable Foundations and Language Tracer Verification Report

**Phase Goal:** The developer can run one canonical command that builds and exercises an original L0 diagnostic end to end (host-free core skeleton, C-callable facade, relocated C consumer) with negative controls, a run identity record, a fixture ledger and claim records. The tracer evidence lets the owner confirm the implementation language before any CPU code is written.
**Verified:** 2026-11-10T02:40:00Z (repository HEAD 75b9845, working tree dirty only by the untracked orchestrator file `.planning/state.json`)
**Status:** passed (with warnings, none blocking)
**Re-verification:** No, initial verification

## Goal Achievement

I ran `scripts/check.sh --lane required` myself: `CHECK RESULT: PASS (26/26 required, 26 controls, lane=required) run=20261110T022207Z-4612`, 1:21 wall. I then mutated a scratch `git clone --local` of the repo (nothing in the real tree was modified) to see whether the checks actually fail, and I re-ran the libfuturo gate 2a C17 spike myself.

### Observable Truths (ROADMAP success criteria)

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | Canonical command runs exactly the inventoried required checks, exits non-zero on any failure; removing/skipping/cancelling a required check fails visibly | VERIFIED | Own run: 26/26 rows, 26 controls, exit 0. Mutation: deleted the `refusal-twin` row from `checks/inventory.tsv` in a scratch clone, so `scripts/check.sh` reported `FAIL inventory-lint ... inventory.removed-without-tombstone`, `FAIL claim-check ... claim.evidence-unknown`, `FAIL identity-validate`, and `RECONCILE E_ORPHAN refusal-twin.sh`. Skip and cancel paths are exercised by the `checker-selftest` row, which passed together with its own control. `checks/inventory.ids` is the append-only baseline, so a row cannot be dropped without a tombstone (WR-03 fix). Rows in other lanes print `NOT RUN BY THIS COMMAND` so they stay visible. |
| 2 | Original L0 diagnostic, generated from in-repo source with recorded toolchain, runs from fresh state and a timestamped-event recording through core, facade and a relocated C consumer; progress, video, audio reported separately; no-input, wrong-input and impossible-expectation controls fail as expected | VERIFIED | `scripts/gen-l0.sh` writes the 32-byte content from `fixtures/l0/diag-l0.spec`; the ledger row carries `build_cmd`, `tool.bash` and the source hash and `gen-l0-repro` passed. The recording `fixtures/l0/good.xkqr` has `at=N port=P state=S` events and a fixed seed. Real C17 core (`c/core/l0_core.c`, 270 lines, no libc, no heap), facade (`c/facade/facade.c`, 190 lines, allocator hooks, status mapping) and consumer (`consumer/replay.c`, 448 lines). `build-relocate` (relocated prefix, ASan and UBSan), `l0-replay` (20 hand-derived assertions), `consumer-ctest` (39 inventoried tests, `checks/tests.expected`) all passed. The identity record carries `digest.progress`, `digest.video` and `digest.audio` as three separate values. `fixtures/l0/controls.txt` defines `no-input`, `wrong-input`, `shift1`, `bad-progress`, `bad-pixel`, `bad-audio` with hand-derived failure sets; `l0-controls` passed (each must exit 1 with exactly the listed assertion ids) and its own control passed. |
| 3 | Every run writes an identity record binding results to source/build/fixture/profile; a foreign-revision artifact cannot satisfy the check; ledger records source, build steps, hash, license, redistribution for every fixture; a check fails on any unledgered binary; no commercial ROM etc. present | VERIFIED | `build/check/run-identity.txt` from my run holds `source_commit`, `source_tree_sha256`, artifact sha256 of header, plain lib and consumer, per-fixture sha256, `fixture_ledger_sha256`, `profile_id`, `seed`, tool ids and every check's PASS. `identity-validate` checks stale, build-id, artifact, path-leak, not-last, summary-lint and claim-worktree, and its control (consumer rebuilt with a wrong build id) must fail with `identity.build-id`; `identity-determinism` shows the record is reproducible. `fixtures/LEDGER.tsv` has 6 rows with source, source_rev, build_cmd, toolchain, license (`unselected`), redistribution (`repo-internal`), approval, hashes. Mutations in the scratch clone: an unledgered file under `fixtures/` failed `check-ledger` with `ledger.unlisted`; a 64 KiB file with a valid-looking LoROM header failed `check-rights` with `rights.rom-header tier=pair`; a planted AWS-style secret failed with `rights.secret`. The rights check also ran over history (`--history`) clean and the detector self-test (`rights-detectors`) passed. |
| 4 | A check enforces core purity and fails on a deliberate violation; unsupported content/profile refused with a clear error, session unchanged; L0 claim record names profile, rung (L0-L6 defined), not-tested list; check rejects unqualified "works"/"accurate" | VERIFIED | Mutations: added a mutable `static unsigned` global to the core, so `core-purity` failed with `purity.section __DATA,__bss ... not on the section allowlist` for Mach-O and ELF; added `#include <stdio.h>` and `fopen`, which failed with `purity.compile` plus a banned-token note. `core-purity-mutations` and `wasm-core-object` (wasm32 object with no imports) passed, and `facade-imports` ratchets the facade. Refusal: `refusal-twin` and `consumer-ctest` (contract refusal tests; `xkq_create` returns `XKQ_UNSUPPORTED` for an unknown profile, `xkq_load` validates before allocating) passed. Claims: `claims/l0-harness-001.claim` has profile `diagnostic-only`, rung `L0`, 5 `not_tested=` lines and 8 evidence ids; `claims/RUNGS.md` defines L0-L6; `profiles/diagnostic-only.profile` has `owner_confirmed=no`. `claim-lint` mutation: setting the claim statement to "the emulator works and is accurate" failed with `lint.banned`; a README line with "cycle-accurate ... 100%" failed with `lint.banned term=100%`. |
| 5 | Neutral prefix recorded before any ABI symbol/package/extension/magic exists; language decision record presents relocated-consumer, allocation-failure injection, gate 2a spike and toolchain cost; owner confirms the language, or record is blocked | VERIFIED | `docs/adr/0001-neutral-identifier-prefix.md` and `docs/identifiers.tsv` were added in commit e9556b6 (15:35), before `include/xkq/xkq.h` and `c/core` (0a807cf, 15:51) and before the first `.xkqr` recording (ad04c58, 16:01). `LANGUAGE-DECISION.md` has `status=confirmed`, `owner_reply=confirm-c17`, `owner_decision=confirm-c17 2026-11-09`, `recommended=C17`, `evidence_complete=yes`; the owner reply is recorded verbatim as an option id with the note that no free-text rationale was supplied. Its section (b) lists relocated-consumer, allocation-failure injection (create and load ordinals), gate 2a spike and toolchain cost. The record is machine-checked by `language-record` (passed, with a control for moved thresholds). The tracer evidence is real: my required run exercised `build-relocate` and `alloc-injection`; I re-ran `scripts/libfuturo-spike.sh --impl c --route imported` (from a scratch clone, libfuturo owner checkout fingerprint unchanged) and reproduced `libfuturo_check_exit=0`, `route_built=yes`, `hook_probe_ctest_exit=0`, `cmake_lines_added=7`, `network_fetches_new=0`, `toolchain_required=none` (wall 313.5 s under load). Rust spike files `build/spike/libfuturo-rust-{imported,corrosion}.txt` exist. The Rust skeleton is deleted (`rs/` is not tracked), the Rust inventory rows are `retired` tombstones, and the `xkq-core` Rust dir does not exist. The G2 owner confirmation itself is a human act recorded in the file; I cannot independently confirm it beyond the record and your note. |

**Score:** 5/5 truths verified (0 present, behavior-unverified)

### Required Artifacts

| Artifact | Expected | Status | Details |
|----------|----------|--------|---------|
| `scripts/check.sh`, `checks/inventory.tsv`, `checks/inventory.ids` | Canonical command, single inventory, append-only id baseline | VERIFIED | 201-line runner, 26 required rows plus scheduled/measured/retired/planned rows; reconciliation proven by mutation. |
| `c/core/l0_core.{c,h}` | Host-free core | VERIFIED | Fixed-size caller-provided state, no libc or heap; purity check and mutations pass. |
| `c/facade/facade.c`, `include/xkq/xkq.h` | C-callable facade | VERIFIED | Allocator hooks, 7 status codes, size-query read calls; 14 `xkq_*` entry names. |
| `consumer/*.c`, `consumer/tests` | Relocated C consumer, replay, recording parser | VERIFIED | Built from a moved prefix under ASan and UBSan; 39 inventoried tests. |
| `fixtures/LEDGER.tsv`, `fixtures/l0/*` | Fixture ledger and original fixtures | VERIFIED | 6 rows, hashes match, third-party rows disabled. |
| `claims/l0-harness-001.claim`, `claims/RUNGS.md`, `profiles/diagnostic-only.profile` | Claim record, rungs, profile skeleton | VERIFIED | See truth 4. |
| `docs/adr/0001-...md`, `docs/identifiers.tsv` | Prefix ADR and registry | VERIFIED | 19 registry rows; `check-names` passes. |
| `.planning/phases/01-.../LANGUAGE-DECISION.md` | Language decision record | VERIFIED | `status=confirmed`; see warnings for stale prose. |

### Key Link Verification

| From | To | Via | Status | Details |
|------|----|-----|--------|---------|
| `scripts/check.sh` | `checks/inventory.tsv` | single inventory read; reconcile awk | WIRED | Row removal reconciles as `E_ORPHAN`. |
| Recording -> consumer -> facade -> core | digests in identity record | `xkq-replay` from relocated prefix | WIRED | `l0-replay` plus `identity-validate` compare the build id of the relocated consumer with the recomputed tree hash. |
| `claim-check` | this run's results | `CHECK_RESULTS` | WIRED | Row removal made `claim-check` fail with `claim.evidence-unknown`. |
| `language-record` | pinned thresholds commit | `thresholds_commit=59548e92...` | WIRED | Row passes with control `record.thresholds-changed`. |

### Data-Flow Trace (Level 4)

| Artifact | Data Variable | Source | Produces Real Data | Status |
|----------|---------------|--------|--------------------|--------|
| `xkq-replay` | progress/video/audio digests | core state advanced by recorded events | Yes, three distinct hand-derived expected tables (`expect-good.txt`) | FLOWING |
| `run-identity.txt` | artifact and fixture hashes | recomputed on disk by `identity.sh` | Yes | FLOWING |

### Behavioral Spot-Checks

| Behavior | Command | Result | Status |
|----------|---------|--------|--------|
| Required lane passes | `scripts/check.sh --lane required` | 26/26, 26 controls, exit 0 | PASS |
| Row removal fails | scratch clone, delete row, run check | `inventory.removed-without-tombstone`, `RECONCILE` | PASS |
| Purity violation fails | scratch clone, add global / `stdio.h` | `purity.section`, `purity.compile` | PASS |
| Unledgered binary fails | scratch clone, add file under `fixtures/` | `ledger.unlisted` | PASS |
| ROM-shaped file fails | scratch clone, add LoROM-header file | `rights.rom-header` | PASS |
| Secret fails | scratch clone, add AWS-style key | `rights.secret` | PASS |
| Over-claim fails | scratch clone, edit claim statement and README | `lint.banned` | PASS |
| gate 2a C17 spike | `bash scripts/libfuturo-spike.sh --impl c --route imported` | exit 0, hook probe ctest exit 0, 7 CMake lines | PASS |

### Probe Execution

Step 7c: no `probe-*.sh` scripts exist or are declared; the inventoried check rows were executed through `scripts/check.sh` above. Not applicable.

### Requirements Coverage

All 14 IDs from the ROADMAP Phase 1 line appear in PLAN frontmatter and in REQUIREMENTS.md; no Phase 1 requirement in the traceability table is missing from a plan (FND-05 and FND-06 map to Phase 4, FIX-03 to Phase 2, PRF-01 to Phase 3; none orphaned).

| Requirement | Source Plan | Description | Status | Evidence |
|-------------|-------------|-------------|--------|----------|
| FND-01 | 01-03 | One canonical command | SATISFIED | `scripts/check.sh` run passes; exit codes 0/1/2/3 documented in `docs/checks.md`. |
| FND-02 | 01-03 | Exact inventory; missing/skipped/cancelled fails | SATISFIED | Row-removal mutation; `checker-selftest`; `inventory-lint`. |
| FND-03 | 01-03, 01-07 | Negative control per check | SATISFIED | 26 controls in the run; WR-04 fix rejects `no-control:` on required rows; D-21 controls for replay. |
| FND-04 | 01-12 | Identity record, stale artifacts cannot satisfy | SATISFIED | `run-identity.txt`; `identity-validate` and `identity-determinism` pass with controls. |
| FND-07 | 01-01, 01-11 | Neutral prefix chosen before first symbol/package/extension/magic | SATISFIED (with warning) | ADR commit precedes first symbol; every ABI symbol, macro, package, extension, magic carries `xkq`; working name appears only in `AGENTS.md` and `README.md` (allowed prose). Warning W1: the registry is not complete. |
| FND-08 | 01-02, 01-13..01-17 | Language decision recorded with tracer evidence and owner confirmation | SATISFIED | `LANGUAGE-DECISION.md` `status=confirmed` (`confirm-c17`); evidence reproduced. Warning W2 on stale prose. |
| FIX-01 | 01-10 | Ledger for every fixture | SATISFIED | 6-row ledger, enforced both ways by `check-ledger`. |
| FIX-02 | 01-04, 01-06, 01-10 | Original, generated diagnostics with recorded toolchain | SATISFIED | `scripts/gen-l0.sh`, ledger `build_cmd` and `toolchain`, `gen-l0-repro`. |
| FIX-04 | 01-10 | No commercial ROMs, saves, credentials, protected firmware | SATISFIED | `check-rights` (tree and history) and `rights-detectors` pass; mutations caught ROM header and secret. WR-05 is a related open item (see W3). |
| PRF-02 | 01-11, 01-12 | Claims name profile, rung, not-tested; no unqualified label | SATISFIED | Claim file, `claim-lint`, `claim-check`; mutations caught. |
| PRF-03 | 01-11 | Rungs defined, each claim cites its rung | SATISFIED | `claims/RUNGS.md` L0-L6; rung inflation rule in `claim-check`. |
| PRF-04 | 01-08, 01-11 | Refusal of unsupported content/profile, session unchanged | SATISFIED | `refusal-twin` row with control `refusal.state-changed`; contract tests. |
| COR-01 | 01-04, 01-08, 01-09 | Core has no file/clock/device/thread/global access | SATISFIED | `core-purity` on Mach-O, ELF, wasm32 plus mutations; mutation run confirmed detection. |
| RUN-02 | 01-05, 01-06, 01-07 | Timestamped-event recording from fresh state | SATISFIED | Strict parser, `xkq-replay`, every refusal an inventoried test; WR-01/WR-02 fixes in tree. |

Coverage note: requirement checkboxes in `.planning/REQUIREMENTS.md` still read Pending; I did not change them (per instructions).

### Anti-Patterns Found

| File | Line | Pattern | Severity | Impact |
|------|------|---------|----------|--------|
| (none) | - | `TBD`/`FIXME`/`XXX` grep over `c include consumer checks scripts docs README.md claims profiles tests` | none | Clean. |

### Human Verification Required

None. The G2 owner decision is already given and recorded (`confirm-c17`). Open owner decision carried from review: WR-05 (below). It is a decision, not a verification item.

### Warnings (non-blocking, not gaps)

- **W1 - FND-07 registry completeness (carry-over, judged).** `docs/identifiers.tsv` has 19 rows and the ADR calls it "authoritative for every later path and identifier", but names that exist in the tree are not registered: the `xkq-contract` test binary, `XKQ_*` CMake cache variables and environment variables, recording refusal ids, check tokens. All of them carry the `xkq` prefix and `check-names` passes (it checks symbols, header ids, package layout, magic and brand leakage, not those categories). FND-07's requirement text (a neutral prefix chosen before the first ABI symbol, package id, file extension and save magic, and used for them) is met in substance, so I count it SATISFIED. The registry's own claim to completeness is not met and nothing enforces it; the Phase 2 or Phase 4 planner should either extend the registry and the check or soften the ADR sentence.
- **W2 - stale and contradictory prose in `LANGUAGE-DECISION.md`.** Section (e) still ends "No trigger fires: the recommendation stays Rust." while the verdict box (T1 fires) says C17, and the closing "Judgement" paragraph still says `status=proposed until then` and that the dual-core exception stays open until plan 01-17, although the header says `status=confirmed` and (g) says the exception ended. `language-record` does not catch this. The machine-readable keys are correct, so FND-08 is met; the prose should be tidied so the owner's decision record does not contradict itself.
- **W3 - WR-05 left open (owner decision, as you said).** `.gitignore` line 15 is still `id_*`, so a source file or fixture named `id_*` is invisible to git, the tree hash and the rights/ledger scans. The pattern is part of the pinned 15-line denylist in `checks/check-rights.sh`; narrowing it needs the owner. It does not affect any Phase 1 truth today (no such file exists), but it is a hole in the FIX-04 and FND-04 guards that the owner should close or accept.
- **W4 - dirty-tree runs are not citable.** My run printed `worktree=dirty (not citable: worktree dirty)` because the untracked `.planning/state.json` enters the tree hash. `scripts/check.sh --require-clean` would refuse here. Commit or ignore that file before citing a run as milestone evidence.
- **W5 - C17 spike evidence file is untracked and was absent.** `build/spike/libfuturo-c-imported.txt`, cited in `LANGUAGE-DECISION.md`, was not present in `build/spike/` of the main checkout (the directory is git-ignored; only the Rust spike files remained). I regenerated it in a scratch clone and the numbers match the record (7 lines, 0 fetches, exit 0), but the record points at a file that a fresh checkout does not have. This is inherent to citing ignored build output.
- **W6 - G1 reply interpretation.** `docs/decisions/G1-toolchain.md` records `follow ur recs` resolved to `accept` through the orchestrator's recommendation; the file says so itself. Informational only, since G1 is superseded in effect by the C17 decision and `.toolchain/` is unused.
- **Info items carried from `01-REVIEW-DISPOSITION.md` (IN-01..IN-06)** remain open and are not Phase 1 gaps. IN-01 (dead Rust residue: `scripts/lib/rust-env.sh`, `rust` branches, `tracer-rust` lane name) is visible in the tree after the G2 deletion.

### Gaps Summary

No gaps. All five roadmap success criteria hold in the codebase and under independent execution and mutation. The required lane passes 26/26 with 26 controls, the planted failures I introduced (removed row, purity violation, unledgered binary, ROM-shaped file, secret, over-claim) were all caught, and the libfuturo gate 2a C17 spike reproduces. Phase 2 may start on the C17 language decision. The warnings above are cleanup and owner decisions, not blockers.

---

_Verified: 2026-11-10T02:40:00Z_
_Verifier: Claude (gsd-verifier)_
