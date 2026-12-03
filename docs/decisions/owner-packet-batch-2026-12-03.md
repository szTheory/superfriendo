status: confirmed
decision: owner-packet-batch-d1-d7
owner_reply_date: 2026-12-03
owner_reply: "follow ur recs . oh weird why did we upload this as xkq did we not have a proper name at one point"
owner_reply_attribution: owner-direct
context: reply to a message that quoted the packet's batch D1-D7 (docs/decisions/owner-decision-packet-g6-g7-g10-g11.md); under docs/decisions/approval-rule-and-phase10-12-2026-12-02.md "follow ur recs" approves exactly the quoted recommendations and nothing else

# Owner packet batch D1-D7 (2026-12-03)

The owner's words above approve exactly the seven quoted recommendations below. Nothing else is approved.

## Decisions recorded

| # | Gate / item | Decision as approved |
|---|-------------|----------------------|
| D1 | G10 licence | **Apache-2.0**, chosen on its merits (patent grant, fit with an embeddable core). Local files only; nothing is published. MIT is the recorded fallback. It is not inherited from libfuturo. Add NOTICE and provenance as needed. |
| D2 | G11 name | Keep `xkq` identifiers and "Superfriendo" internal-only. The owner runs USPTO, EUIPO and WIPO searches before any public step. The first public text carries a "not affiliated with or endorsed by Nintendo" notice. |
| D3 | G7 visibility | Stay private. Public only after the packet's named checklist (section 6 of the packet) plus a separate owner yes. |
| D4 | G6 sibling-repo authority | Scratch only, no libfuturo or sibling commit. Re-ask after D1-D3 close. |
| D5 | DSP/SPC700 fixture class | blargg SPC test ROMs are local-fetch-only behind a pinned ledger row; never vendored, never in CI, never public. Preflight and report first. spctest and hardware capture stay deferred. |
| D6 | PAL (REG-01) | Stays stopped. |
| D7 | Next direction | No native or browser host yet. A dependency-free PPM/WAV file-output tool first, then re-ask. |

## What this does NOT authorise

- No public release, public repository, publication of the licence text or of the name, registry upload, domain purchase or trademark filing. Visibility stays private (G7) and the name stays internal (G11).
- No tag (`create_tag` stays `false`), no push by this record, no Actions or hosted run, no WASM or throughput window.
- No libfuturo or sibling-repository write (G6).
- No ROM bytes in the repository or CI (D5), and no engineering on D5 or D7 yet (see ROADMAP "Future milestone (not started)").

## Provisional status and unverified facts

**D1 and D2 were provisional until the owner or counsel checked them before anything went public.** Update 2026-12-03 (owner-direct): the owner picked Apache-2.0 (D1) themselves ("pick apache for license"); counsel review not obtained (`docs/decisions/github-settings-and-actions-2026-12-03.md`). D2 is unchanged. This record is not legal advice; counsel is recommended before any public or commercial release.

The following facts were marked unverified in the packet and **remain unverified**: the GNU licence-list statement on Apache-2.0 compatibility; the licences of bsnes, ares, snes9x and the comparable projects; the dormant GitHub user `superfriendo`, the `superfriendo.com` registration and the RDAP, registry and package-name availability results (researcher-reported, not re-run); the `xkq` collisions beyond ADR 0001's own probe; every trademark register (USPTO, EUIPO TMview, WIPO Global Brand Database were **not searched** by anyone); the Nintendo-marks reading (nominative use is a general statement, unverified for this project); whether GitHub-hosted `macos-15` is free for public repositories and the fork-PR approval settings; the blargg ROM licences (see the D5 preflight record). Only the Apache-2.0 text itself was verified, against a primary source, and only for byte identity of the licence file (`docs/decisions/G10-licence.md`); that verification says nothing about whether Apache-2.0 is the right legal choice for the owner.

The owner's reply authorises the choice of Apache-2.0 for local files. The copyright-holder line in NOTICE is deliberately generic ("the xkq project owner") because the owner has not stated a legal name or year; the owner should replace it before any public step.

## The owner's question: why "xkq"?

"xkq" is the neutral identifier prefix chosen by the owner in ADR 0001 (2026-11-09, `docs/adr/0001-neutral-identifier-prefix.md`, reply `xkq-derived`): a coined three-letter token with no dictionary meaning that contains none of the working name's roots, so exported symbols, packages and files never carry the brand. "Superfriendo" is the working name, not trademark-cleared (G11). The private repository `szTheory/xkq` was named to match the prefix. Renaming the repository is possible and is not recommended before G11 is resolved, because the repository name, the identifiers and the working name are three separate decisions and only the last one is open.

## Follow-ups made under this record

- `.planning/ROADMAP.md` Gate Register rows G6, G7, G10, G11 updated; D5 and D7 engineering listed as next actions in "Future milestone (not started)".
- `LICENSE` (Apache-2.0 text, verbatim) and `NOTICE` added; provenance and hash verification in `docs/decisions/G10-licence.md`.
- D5 read-only preflight findings: `docs/decisions/D5-blargg-preflight-2026-12-03.md`.
