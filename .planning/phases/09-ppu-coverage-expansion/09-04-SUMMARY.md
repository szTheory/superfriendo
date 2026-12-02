---
phase: 09-ppu-coverage-expansion
plan: "04"
subsystem: fixtures
tags: [prism-pad, fixtures, generators, ledger]
requires: []
provides:
  - fixtures/prism-pad/{assets.spec,consts.inc,inputs.spec}
  - scripts/gen-prism-assets.sh (9009-byte blob, byte-identical twice)
affects: [09-05, 09-06, 09-07]
key-files:
  created:
    - fixtures/prism-pad/assets.spec
    - fixtures/prism-pad/consts.inc
    - fixtures/prism-pad/inputs.spec
    - tools/gen-prism-art.c
    - tools/gen-prism-tables.c
    - scripts/gen-prism-assets.sh
  modified:
    - fixtures/LEDGER.tsv
decisions:
  - "Spec `hdma LINES BANDS BASE`: the third field is the data base (128), not a mask."
metrics:
  tasks: 2
  commits: 2
  files: 7
status: complete
actuals:
  tokens: 45000
  tasks: 2
  commits: 2
plan_head_before: 27a805c
plan_head_after: ac9f7f4
---

# Phase 9 Plan 04: Prism Pad spec and asset generators Summary

Original Prism Pad authoring contract (palette, five BG tiles, five mode 7 characters, map rules, stage constants, WRAM map, input script) committed as ledgered text, with two C17 generators and `scripts/gen-prism-assets.sh` producing a reproducible 9009-byte blob checked by `check-ledger`.

## Commits
- c486a43: spec files and three committed ledger rows
- ac9f7f4: generators, blob script, generated ledger row `prism-assets`

## Verification
- Byte probes (written first, red before the generators existed): palette word 1 = 0x095E, bg1 map words, bg2 entry, m7 map (1,1) = 4, m7 character 1 pixels 9/1, HDMA bytes, 4bpp tile plane bytes: all pass.
- Controls exit 1 naming the spec line: 7-row tile, pal index 16, component 32, m7map ROWS 35, repeated hdma line. Ledger-mode bad identity and spec-seam refusals exit 2.
- Blob 9009 bytes, identical across two runs; `check-ledger` clean (38 rows); claim-lint, inventory-lint, bash32-compat, check-names, `check-rights --history` all pass.
- `grep -c prism- fixtures/LEDGER.tsv` = 4; working-name grep over fixtures/tools/scripts = 0; no Frog Hop file changed.

## Deviations from Plan
- [Plan wording wrong] The plan's behaviour note on HDMA bytes ("byte 47 ... byte 48 ... k = 23 is 0x97 at byte 47+?") was self-flagged as muddled. Re-derived by hand: pairs at offsets 2k, 2k+1, so band 23 is bytes 46-47 = 09 97 and byte 48 = 00. The probe uses that; the layout is as the contract says.
- The probe/control script lives in the session scratchpad, not the repo (the plan lists no file for it); the controls are recorded here and in the commit message. Anyone wanting them in CI can fold them into plan 09-07.
- STATE.md/ROADMAP.md not updated (concurrent executor owns shared state files; orchestrator to reconcile).

## Known Stubs
None.

## Self-Check: PASSED
