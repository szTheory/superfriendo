status: confirmed
gate: G10
decision: approved
date: 2026-12-03
owner_reply: "follow ur recs"
owner_reply_attribution: owner-direct
decision_record: docs/decisions/owner-packet-batch-2026-12-03.md
licence: Apache-2.0
scope: licence choice; chosen by the owner 2026-12-03 (Apache-2.0); counsel review not obtained

# G10 licence: Apache-2.0 (2026-12-03)

Update 2026-12-03 (owner-direct, after the repository became public): "yeah pick apache for license". The owner confirmed Apache-2.0 (D1). Counsel was not consulted; no legal review was obtained. The "provisional" wording below is the state at the time of the original record and is superseded by this line; see `docs/decisions/github-settings-and-actions-2026-12-03.md`. The "chosen on its merits, not inherited from libfuturo" statement stands.

The owner approved the packet's D1: Apache-2.0, chosen on its merits (express patent grant, fit with an embeddable core), not inherited from libfuturo. MIT is the recorded fallback. This is not legal advice; counsel is recommended before any public or commercial release. No public release, repository visibility change, registry upload or tag is authorised by this decision.

## Files

| File | Role |
|------|------|
| `LICENSE` | the verbatim Apache License 2.0 text, with the unfilled appendix boilerplate exactly as published |
| `NOTICE` | minimal notice: neutral identifier, generic copyright holder line, provisional-licence statement, not-affiliated-with-Nintendo statement, pointers to the two third-party MIT vector sets that keep their own licences |

The copyright-holder line in `NOTICE` is generic ("the xkq project owner"); the owner has not given a legal name or year and none was invented. Replace it before any public step.

## Provenance and verification of the LICENSE text

- Source: https://www.apache.org/licenses/LICENSE-2.0.txt (the Apache Software Foundation's canonical file), fetched 2026-12-03. 11358 bytes.
- SHA-256 of that file and of `LICENSE`: `cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30`.
- Independent corroboration 1: the GitHub licence API (https://api.github.com/licenses/apache-2.0, `spdx_id` Apache-2.0) returns a body equal to the file after stripping the final newline only.
- Independent corroboration 2: the same SHA-256 is carried by the `LICENSE` file of the sibling repository libfuturo, read locally and read-only; nothing was copied from it and it was not modified.
- The SPDX list text (https://raw.githubusercontent.com/spdx/license-list-data/main/text/Apache-2.0.txt, sha256 `074e6e32...`) is the matching-text form without the header and appendix, so it is not byte-identical and was not used as the copy source.
- Enforcement: `checks/check-ledger.sh` pins the SHA-256, requires `NOTICE`, and refuses any original ledger row whose licence is not `Apache-2.0`; its `--control` mode proves a changed `LICENSE` and an `unselected` original row are each caught as the only finding.

The `LICENSE` file is the licence text itself, not a fixture or binary, so it has no row in `fixtures/LEDGER.tsv` (the ledger covers fixtures and assets); this record and the pinned hash in the checker are its provenance.

## Ledger and literals

- The 48 `original` rows of `fixtures/LEDGER.tsv` now say `license=Apache-2.0` (redistribution stays `repo-internal`: nothing is redistributed). Third-party rows are unchanged (MIT, MIT-SingleStepTests, owner-approved under G3).
- Two original files carrying a licence header (`fixtures/prism-pad/prism-pad.s`, `fixtures/scenario/frog-hop.s`) and seven tool sources changed their comment line only; the two ledger rows were re-hashed.
- Synthetic rows in `checks/rights-detectors.sh` keep `unselected` on purpose: they are detector controls in throw-away roots, not project state.

## Frozen approval-time literals (not current-state assertions)

`project_license=unselected` and `license_review_ack=acknowledged-unselected-project-license` remain in `checks/ci-workflow.sh`, `scripts/wasm-toolchain.sh`, `docs/decisions/G5-hosting.md` and `docs/decisions/phase4-second-target.md`. They are the exact lines of two owner-approved authority records (the G5 hosting approval of 2026-11-12 and the wasi-sdk approval of 2026-11-12), and the checkers compare the approved record to the exact scope the owner approved at that time. Rewriting them would falsify what the owner approved and would require editing the SHA-bound hosting record. The checker source now says so in a comment at each literal, and the project's current licence is asserted separately by `checks/check-ledger.sh` (above). `.github/workflows/required.yml` carries no licence literal and was not changed.

## Not changed

Visibility stays private, the name stays internal (G11), no tag, no push by this task, no hosted run.
