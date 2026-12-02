# Phase 6 independent verification (2026-12-01 session, read-only on source)

Method: goal-backward from ROADMAP Phase 6 SC1-3 and PPU-01, PPU-02, FIX-05. 06-VERIFICATION.md was read only after the checks below.
No scripts/check.sh lane was run. Nothing committed. A scratch clone under the session scratchpad was used for core-tests and for
manual mutation probes (source in the repo was not touched).

## Verdict
Phase 6 is substantively achieved as a LOCAL, MODEL-LEVEL result. 06-VERIFICATION.md is mostly accurate. Status: **human_needed / gaps (warnings only, no blockers)**:
SC1's L4 evidence could not be re-run here (cc65 absent), SC1's wording deviates from the roadmap (owner-approved), and two evidence-strength weaknesses were found.

## Checks run
| Check | Result |
|-------|--------|
| checks/core-tests.sh (main working tree) | exit 2 ENV: `submodule or directory entry unsupported: .claude/worktrees/agent-a262e34e07efa5667/` (untracked agent worktree breaks the identity/fixture walk; environmental, but it will also block scripts/check.sh until that directory is removed or ignored) |
| checks/core-tests.sh (fresh `git clone` of HEAD) | PASS: 155 cases match checks/core-tests.expected, none skipped |
| checks/core-tests.sh --control (clone) | inventory control fires (`coretest.inventory`) as designed |
| checks/check-ledger.sh | clean, 34 rows |
| checks/claim-lint.sh | clean (allow-escapes=0) |
| checks/check-rights.sh --history | clean (559 files, 1304 blobs; 4 reviewed false-positive dispositions) |
| checks/inventory-lint.sh | ok |
| checks/scenario-build.sh --offline and --control | pass; control rejects stale expectation (`scenario.expected-stale`) |
| checks/scenario-replay.sh | NOT RUN: `.tools/cc65-2.19` absent (exit 2, "cc65.not-installed"); not installed per instructions |
| checks/claim-check.sh | NOT RUN meaningfully: needs a lane results.tsv (ENV exit 2) |

## Success criteria
**SC1 (scenario replay, semantic assertions, digests, L4 claim with not-tested list): PARTIAL, unverified here.**
- Exists: fixtures/scenario/{frog-hop.s,assets.spec,inputs.spec,expected-*.expect/.wram,rom.sha256}, tools/scenario-model.c, scripts/build-scenario.sh, checks/scenario-replay.sh with six distinct negative controls (wrong WRAM, wrong pixel, dropped input, bad field, missing semantic assertion, changed ROM). Expectations are derived from tools/scenario-model.c and hand arithmetic, not emulator output; the offline derivation check passes. Assertions are semantic (WRAM words, pixel colours), digests are labelled repeatability only. Good.
- Could not re-execute the replay (no cc65). The L4 claim `claims/owner-local/scenario-frog-hop-001.claim` is `status=current` yet is, by its own text, not citable until an owner-local lane run passes. No lane run has happened. Treat SC1 as locally evidenced by the previous agent, not independently reproduced.
- Roadmap SC1 says "the candidate is a Castle Platformer NTSC rebuild". Delivered scenario is original "Frog Hop"; owner batch 2 item 2 (docs/decisions/phase6-7-owner-batch-2-2026-12-02.md) approved this and the claim states "not Castle Platformer". Labelling is honest. ROADMAP.md SC1 text still names Castle Platformer and was not amended: WARNING, amend or add an override entry so the contract and the deliverable agree.
- Claim wording: "model-derived WRAM values" are derived by the same author model that the core is designed against (tools/scenario-model.c encodes the same frame/NMI timing rules as the core); the 23 pixels are the independent leg. The claim does admit the model basis. No accuracy/compatibility over-claim found.

**SC2 (BG modes 0/1, OBJ, scroll, CGRAM/VRAM, HDMA, NMI/IRQ; mid-scanline writes timestamped with diagnostics + negative controls): MET at model level, with caveats.**
- 16 `ppu.*` cases in core-tests.expected (write-log, irq-raster, muldiv, mode1-bg, scroll, obj*, hdma*), nearly all containing in-test negative controls (input-mutated or wrong-expectation).
- Mid-scanline: writes are timestamped (line, horizontal) and effective from the next line boundary by a stated model rule; in-line effects are explicitly "not tested". The scenario itself uses no HDMA and no IRQ, so "as the scenario requires" is vacuous for those; they are covered only by the in-test diagnostics. The "mid-scanline ... covered" half of SC2 is met only as logging, not as behaviour. Stated honestly in claims/ppu-model-001.claim.
- Mode 0 is only the older zero-scroll BG1 path.
- WEAKNESS (WARNING): no mutants for the new c/core/sys.c PPU/HDMA/muldiv code were added to checks/mutants.tsv (mutants cover only bus.inc, cpu_*.inc, power_on.inc, plus one file); controls are input-mutation only. I probed three manual mutants in the clone: vofs mask 0x3FF->0x1FF caught (`ppu.scroll`); OBJ line limit 32->33 caught (`ppu.obj-limit`); **HDMA line-counter mask 0x7F->0x3F SURVIVED** (all 155 cases passed), so line counts 64..127 are untested although the claim says "line counter and repeat bit". Small gap; add a case with a count >= 0x40 and register mutants for sys.c.
- No required-lane rows added for Phase 6 (scenario rows are scheduled/owner-local), so no new unrealistic required-lane timeouts from Phase 6. Phase 7 added four required rows (spc700-vectors 240 s, apu-tests 120, dsp-tests 120, apu-purity 120) while checks/lane-budget.tsv still caps the required lane at 150 s idle: outside Phase 6, but the lane-budget interplay is unverified and needs a measured lane window.
- Inventory rows added by Phase 6 (cc65-pin, scenario-expected, scenario-build, scenario-replay) all carry a `--control` column and a reason token; inventory-lint passes. Timeouts 60/60/300/300 (06-VERIFICATION says replay takes ~16 s; 300 is loose, harmless).

**SC3 / FIX-05 (L3 citation needs authored expected-result note): MET.** checks/claim-check.sh contains `claim.l3-no-expected-note` with a sweep case (`l3-without-note`) and a positive control; commit 887a5b3. Could not run claim-check main mode (needs lane results). No live L3 claim exists, so the rule is evidenced by synthetic sweep only.

## Requirements
| Req | Verdict |
|-----|---------|
| PPU-01 | Satisfied locally as modelled behaviour (core-tests green in clean clone; weakness above). |
| PPU-02 | Locally satisfied, NOT reproduced by me (cc65 absent) and not lane-confirmed; claim not yet citable. |
| FIX-05 | Satisfied (synthetic sweep evidence). |

## Rights / claims review
- check-rights --history clean; generated art/tables are original (tools/gen-scenario-*.c), ledger rows present for every scenario fixture (`fixtures/LEDGER.tsv` rows 29-40, owner/original basis, license "unselected"); the ROM is generated-build-only, never committed. cc65 is an external pinned tool with licence-basis record. No third-party Castle Platformer bytes in the repo.
- No unqualified "works/accurate/compatible" labels found by claim-lint. Claims state not-tested lists; ppu-model-001 is L0 model wording.
- Tests that are hash-only: none found for the scenario (semantic WRAM + pixel assertions); digests are explicitly repeatability only.

## Gaps / recommended actions
1. (Warning) Install pinned cc65 and run scenario-replay + --control (and an owner-local lane window) to confirm SC1; until then the L4 claim must not be cited.
2. (Warning) Amend ROADMAP SC1 or record an override for the Castle Platformer to Frog Hop substitution.
3. (Warning) Surviving HDMA counter-width mutant; add a counter >= 0x40 case and register sys.c mutants in checks/mutants.tsv.
4. (Warning, environmental) Untracked `.claude/worktrees/` makes core-tests/identity checks exit 2 in the main tree; clean up before any lane run.
5. (Info) wasm/native replay equality for the scenario not attempted; mid-line PPU effects, windows, colour math, mode 7 remain not-tested by claim.
