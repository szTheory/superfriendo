---
status: confirmed
decision: pal-stopped-at-the-source-gate
decided: 2026-12-02
re_read: 2026-12-03
scope: REG-01 (PAL region profile), Phase 12 roadmap success criterion 3
---

# PAL stops at the source gate (Phase 12)

## Recorded reason (verbatim from 12-CONTEXT decision 9)

PAL stopped at the source gate. The Nintendo SNES Development Manual Book I (the only primary source available; PDF sha256 e3b2f00859e39422a36a989bb8b61ab22546a7b7b1b0badc63ec48da44708388) defines the $213F bit 4 NTSC/PAL flag but, as read by the Phase 12 discuss lens, gives no PAL scanline count, master clock or frame rate; it documents the 262-line NTSC frame only. The 312-line frame, the 1364-clock line and the 21.28137 MHz master clock are community statements (fullsnes, snes.nesdev.org, wiki.superfamicom.org), which does not meet the 'primary source' criterion, and no physical PAL observation is possible. REG-01 stays in v2. No PAL profile id, region value, registry row, claim or code is created.

## What the reason rests on, and who read it

- The manual's negative was first read by one reader, the Phase 12 discuss lens C (`12-DISCUSS-C-pal-evidence.md`), at PDF pages 137 ($213F, field `NTSC/PAL`, display method 0 NTSC, 1 PAL), 60 (non-interlace frame of 262 lines, 1/60 s) and 142 (V-count values 0 to 261, the counter resets every 262 lines). The adversarial pass (`12-ADVERSARIAL.md` P1) did not re-read it, and the fresh-context verifier could not (no fetch allowed; finding F-B1).
- Plan 12-08 closes that gap: on 2026-12-03 the executor downloaded the same PDF to a scratch directory outside the repository (URL already used by `docs/decisions/phase3-timing.md`), checked that its sha256 equals the value above, and extracted its text (240 pages). Pages 137, 60 and 142 say what lens C recorded. A search of the whole of Book I finds the word PAL only in the two lines of the $213F figure on page 137, and finds no 312, 313, 1364 or 21.28 anywhere. The negative therefore now rests on two readers of the same document, not one.
- Limits of that re-read: it is a text extraction of Book I only (Book II was not read; it is not a source for PAL timing constants in the references used by the project); the same executor family and tooling as lens C, so the independence is context freshness only; the document is a third-party-hosted copy whose identity is its hash, not the publisher. The community statements were not re-fetched.
- Gate rule satisfied: ROADMAP Phase 12 success criterion 3 (PAL is implemented only with a cited primary source for timing constants, otherwise the reason is recorded and PAL stops).

## Consequence

REG-01 stays in the deferred tier (v2). Nothing PAL was built: no profile id, no region value, no registry row, no claim, no check row and no code. The Phase 12 plans carry no dependency on PAL.

## Optional owner choice (not a blocker)

The owner may accept two cross-checked community sources as the basis of a diagnostic-only model-assumption slice for PAL (labelled `MODEL ASSUMPTION`, never a hardware statement). Default if no answer is given: PAL stays stopped. Nothing in the plan set waits on this.
