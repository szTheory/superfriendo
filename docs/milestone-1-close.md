# Planning milestone 1 close record (candidate: Phases 1-5)

Planning milestone 1 is a planning label. It is not a software version. No tag, version string or release is created or targeted by this record (REL-02).

## State at close

- Candidate commit for this record: the commit that adds this file (see `git log -1 -- docs/milestone-1-close.md`).
- Open pull requests: none. `gh pr list --repo szTheory/xkq --state open` (read-only; the repository was then named `szTheory/xkq`, since renamed to `szTheory/superfriendo` by the owner on 2026-12-03) returned `[]` on 2026-12-01. Nothing was pushed, enabled or dispatched in Phase 5.
- Canonical required lane (`scripts/check.sh --lane required`): NOT run for Phase 5. Local lane windows need the owner's one-line yes bound to the frozen candidate (`docs/decisions/phase4-owner-batch-2026-12-01.md`). The last recorded pass is Phase 4: PASS 42/42 at `5278d4bd54dc` (04-RUNTIME.md). Phase 5 added docs and one non-check script and no inventory row, but a Phase 5 lane pass is unrecorded. "main green" is therefore evidenced only by the Phase 4 pass plus these Phase 5 preflights, run standalone and passing on 2026-12-01: `checks/bash32-compat.sh`, `checks/check-names.sh`, `checks/claim-lint.sh`, `checks/check-rights.sh`.
- What the milestone delivered: harness and canonical command, CPU vectors, S0 diagnostics on an original LoROM fixture, an installed relocatable package proven through a moved consumer, and a libfuturo gap list. It makes no playable, compatibility or hardware-accuracy claim.

## Phase 5 results

- LFU-01..03: `docs/libfuturo-proof/RESULT.md` and `GAP-LIST.md`. Non-qualifying scratch proof; owner libfuturo checkout fingerprint unchanged. Through `lf_*` only, raw audio is byte-identical and raw video is identical after a documented lossless inverse mapping; the runner's progress and video observation digests are not reproducible through `lf_*` and are recorded as a contract-change gap (observation), not worked around.
- PPU-03: `docs/decisions/PPU-03-apu-handshake.md`. Source reading finds no APU port access in the candidate scenario; the Phase 6 before Phase 7 order stays and G9 is not forced earlier. This is a recommendation to the owner from static reading, not a decision.

## Blocking gates (none resolved here)

| Gate | Owner | Next action |
|---|---|---|
| G6 sibling-repo authority (LFU-04) | owner | Decide whether any committed libfuturo change or adoption is wanted; the observation gap is the first candidate trigger. Until then no libfuturo commit. |
| G7 repo visibility | owner | Decide public or private; a qualified libfuturo route needs a public pinned origin. |
| G10 license | owner | Select a license before any copying of third-party code, public repo or release. |
| G11 name/trademark clearance | owner | Clear "Superfriendo" before any public repo, binary, domain or package name. |
| G8 scenario fixture approval | owner | Per-fixture approval before scenario sources or assets enter the repo (Phase 6). |
| G9 SPC700 IPL stance | owner | Choose before Phase 7 (PPU-03 does not move it earlier). |
| Phase 5 local lane window | owner | One-line yes on the frozen candidate if a recorded Phase 5 lane pass is wanted. |

Release: not targeted. License, visibility and trademark gates are open, so no exact tested artifact can be released.

## Phase 5 lane result (2026-12-02)

Owner approved one local lane window ("yes"). `/bin/bash scripts/check.sh --lane required --require-clean --out build/check-p5` on the clean tree at d1c80b8: `CHECK RESULT: PASS (42/42 required, 42 controls, lane=required)`, 74 s wall, run 20261202T024218Z-56070. Local evidence only (ignored `build/evidence/phase5-lane/lane.log`); not a qualified runtime window and not a hosted run. This closes REL-01. No tag, version or release is targeted.
