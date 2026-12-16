status: preflight-findings
decision: D5-blargg-spc-test-roms-preflight
date: 2026-12-03
authority: docs/decisions/owner-packet-batch-2026-12-03.md (D5)
scope: read-only metadata checks only; no ROM bytes were downloaded, no file was added to the repository or CI, no engineering was done

# D5 preflight: blargg SPC test ROMs (2026-12-03)

The owner approved (D5) local-fetch-only use of the four blargg SPC test ROMs behind a pinned ledger row, never vendored, never in CI or public, "preflight and report first". This is that report. It writes no ledger row and makes no claim.

## What was checked

Only HTTP metadata and text files from the public GitLab API and raw endpoints of `https://gitlab.com/higan/snes-test-roms` (project id 11754321, public, default branch `master`). HEAD requests on the file API return the repository's own `x-gitlab-content-sha256`, `x-gitlab-size` and `x-gitlab-blob-id` headers, so the pins below come from the primary host without fetching ROM bytes. The pinned raw URL form answered HTTP 200 to a HEAD request with the expected `content-length` (checked for `spc_timer.sfc` only).

## Candidate pins (primary-source hashes, bytes not fetched)

All four files were last changed in commit `257ea295fde0f12af7e66b3d1a3e6bb23af64bcf` (2019-04-11, "More test ROMs from nesdev."). The `master` tip at check time was `74d232e21825ee8ac347244484676de45b95d256` (2026-11-23), so the pin below is the file's last-change commit, not the tip.

| File | Bytes | SHA-256 (from `x-gitlab-content-sha256`) | Git blob id |
|------|-------|-------------------------------------------|-------------|
| `blargg-spc-6/spc_timer.sfc` | 67584 | `f4799b994a91d78689073f4e31c3668ae46c100abd78177b9f4813506d6c9629` | `eced17e85865422a9a899529d5c44d5db2b30e14` |
| `blargg-spc-6/spc_mem_access_times.sfc` | 69632 | `53dc8005959d54ccfc95b8d4222e1d51d21e3d9f3491058320f105edc1a4454a` | `0dc2a99a673fb788e0bd0a104dee63eeea78a882` |
| `blargg-spc-6/spc_smp.sfc` | 137216 | `2ed302c5b989675d4ab6b40001fd5166ac4c6e0188a6b1b6df878e4608999c03` | `f2b47ba91c3379ffe2957cadbffb45c9b1735620` |
| `blargg-spc-6/spc_dsp6.sfc` | 489472 | `b12038f865536a33003c9887e6f86fcbcb526b7f1766526ab30cb74b7380aa9a` | `7213908982a093242a6f0f268a640c18e74df8e2` |

Raw URL form: `https://gitlab.com/higan/snes-test-roms/-/raw/257ea295fde0f12af7e66b3d1a3e6bb23af64bcf/blargg-spc-6/<file>`. These hashes are the host's statement; a later fetch must still recompute SHA-256 locally and compare. A matching hash proves identity, not permission.

## Licence and rights findings

- The GitLab project reports `license: null`; there is no `LICENSE` file at the repository root or in `blargg-spc-6/` (both raw URLs return HTTP 404). The directory holds the four `.sfc` files and a `README.md`.
- The README names the source as blargg's "long-lost" work-in-progress ROMs, found by byuu and posted by qwertymodo on the nesdev forum (https://forums.nesdev.com/viewtopic.php?f=12&t=18005). It grants no licence. The forum thread was not read here.
- Conclusion: **licence unverified; treat as all rights reserved and not redistributable.** This agrees with the packet and with `.planning/research/FEATURES.md`. It is why the owner's approval is local-fetch-only. A ledger row for these ROMs must say `redistribution=denied` (or `unknown`), carry `storage=fetched-pinned`, and the approval must be this decision file chain; it cannot satisfy the third-party `permitted` rule of `checks/check-ledger.sh`, so the row cannot be a normal vendored third-party row and the ledger vocabulary needs a deliberate, reviewed extension before any row is written. That is part of the engineering task, not done here.
- The README itself says the tests are work-in-progress and that passing them "is not a proof of correctness"; any claim therefore stays at most "independent test-ROM pass on the named profile", with the IPL-fidelity line, never hardware equivalence.

## Engineering risks seen without fetching bytes

- None of the four sizes is a multiple of 32 KiB (67584 = 66 KiB, 69632 = 68 KiB, 137216 = 134 KiB, 489472 = 478 KiB). `diag-s0-nonpow2` shows the repository's loader refuses non-power-of-two images by design; whether these images are accepted, need a header or size rule, or need a copier-header strip is **unverified** and must be checked by reading the header only when the owner-run fetch happens.
- They are 65816 ROMs that upload to the SMP, so they need the PPU, CPU and an upload-compatible clean-room IPL (unverified, as in the packet). How they report results (screen versus memory) is unverified.
- Network access is used only in this preflight. A future fetch must be an owner-run, explicitly requested step into an ignored directory, never part of `scripts/check.sh` or CI.

## Verdict

The preflight does not block D5. It supplies primary-source SHA-256 pins, shows no licence grant (so local-fetch-only is the correct ceiling), and names the open engineering questions. Next action (not started): see ROADMAP "Future milestone (not started)", row "Hardware-accurate DSP/SPC700".

## Superseded (2026-12-16)

The engineering-risk bullet above records the 2026-12-03 state and is kept verbatim. Phase 55 (SIZE-01) changed the loader: a size that is the sum of exactly two distinct powers of two is now admitted under the `docs/cart-map-sources.md` row 7b two-part mirror rule, and a size needing three or more powers refuses `snes.size-unsupported-shape`. The loader no longer refuses a non-power-of-two image by design, so the question that bullet leaves open is answered for the shape rule; the four blargg sizes (66, 68, 134 and 478 KiB) are not two-power sums and still refuse `snes.size-unsupported-shape`, and whether any of them is otherwise admissible remains unverified. This is an annotation of the dated record, not a rewrite of it.
