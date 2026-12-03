status: confirmed
decision: milestone-3-close-owner-batch
owner_reply_date: 2026-12-03
owner_reply: "Yeah, fan out, follow your recommendations. We need to close this out properly. And if it's something that we're truly blocked on and need to move it to a future milestone or rescope or whatever, do that. But I need to make sure we have, you know, the milestone properly, cleanly closed out, the work tree clean, and all that stuff."
owner_reply_attribution: owner-direct
context: given in reply to a message that quoted the four items below

# Milestone 3 close owner batch (2026-12-03)

The owner's words above approve exactly these four items, and nothing else.

1. Define Phases 10-12 as planning milestone 3 (m3), with its own audit (`.planning/m3-MILESTONE-AUDIT.md`) and snapshot (`.planning/milestones/m3-ROADMAP.md`, `m3-REQUIREMENTS.md`). Labels: m1 = Phases 1-5, m2 = Phases 6-9, m3 = Phases 10-12. A planning label is not a software version.
2. Set `git.create_tag` to `false` in `.planning/config.json`. No tags are authorised; none exists.
3. Delete the dead remote `probe` branch. Done by the main session before this record; tip was `568da21` (3 commits adding `.github/workflows/probe.yml`). All probe results are already recorded in `docs/decisions/phase4-hosted-probe-2026-12-01.md`; no results are lost.
4. Move anything truly blocked to a future milestone, or rescope it, with the blocker, the deciding party and the next action recorded. Moving or rescoping resolves no gate.

## Not covered
G6, G7, G10, G11; LFU-04 resolution; tags; release; hosted runs or Actions; any WASM or throughput window; the G3-class DSP/SPC700 fixture decision; the PAL source gate; facade-name review. The standing local-lane approval (`docs/decisions/standing-local-lane-approval-2026-12-02.md`) ends with the close of Phase 12, which this closes.
The way to unblock the blocked items is `docs/decisions/owner-decision-packet-g6-g7-g10-g11.md`.
