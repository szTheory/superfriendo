---
status: proposed
decision: none-recorded
decided: not-decided
scope: owner decision packet for G6, G7, G10, G11 plus three product decision points (D5 DSP/SPC700 evidence, D6 PAL, D7 next direction)
prepared: 2026-12-03
base_commit: a3666a2
---

# Owner decision packet: G6, G7, G10, G11, and three product decisions

**This packet resolves nothing.** It records no owner decision. Every gate stays
open and every default below stays in force until the owner replies in a later
message. "Recommended" is the agent's proposal, not authority. Reading,
quoting or acting on a "follow ur recs" reply is the only way any of it becomes
a decision, and that reply is then recorded in its own decision file by a later
task (see "How a reply is recorded").

Not legal advice. Licence selection and trademark clearance should be checked
with counsel if the owner intends a public or commercial release.

## 1. The batch at a glance

| # | Decision | Recommended answer (one line) | Opens |
|---|----------|-------------------------------|-------|
| D1 | G10 licence | Apache-2.0, chosen on its merits, local files only, nothing published | LICENSE file, ledger/CI literal updates |
| D2 | G11 name | Keep `xkq` identifiers and "Superfriendo" internal-only; self-serve knockout search at the public gate | A pre-public checklist item |
| D3 | G7 visibility | Stay private; public only after a named checklist and a separate one-line yes | A checklist and local read-only scans |
| D4 | G6 sibling-repo authority | Scratch only, no libfuturo or sibling commit; re-ask after D1-D3 close | Nothing new |
| D5 | DSP/SPC700 fixture class | Local-fetch-only blargg SPC test ROMs behind a pin and an owner-run lane; spctest stays deferred; no hardware ask | A per-fixture ledger task |
| D6 | PAL (REG-01) | Keep stopped | Nothing |
| D7 | Next direction | Neither native nor browser host yet; build the dependency-free PPM/WAV file-output tool first, then re-ask | One small quick task |

The seven are mutually consistent: D1 to D3 are decided in order and leave the
repository private; D4 follows them; D5 to D7 need no gate in D1 to D4 because
they stay local and private.

## 2. Dependency order and what stays unchanged if the owner says nothing

```
G10 licence  -->  G11 knockout + disclaimer  -->  G7 checklist + owner flip  -->  G6 libfuturo commit (also needs libfuturo-side consent)
   (D1)                 (D2)                            (D3)                               (D4)
```

- G10 first: public code with no licence grants nothing, and every ledger row
  for original files says `license=unselected`.
- G11 before G7: `.planning/ROADMAP.md` Gate Register says G11 is needed
  "before any public repo, binary, domain or package name".
- G7 before G6: libfuturo's own probes FetchContent-clone a hard-coded public
  origin at a full commit pin and refuse overrides
  (`/Users/jon/projects/libfuturo/cmake/MuhtariProbe.cmake`, read-only); a
  private origin cannot satisfy that. Libfuturo's own `AGENTS.md` and
  `.planning/WORKFLOW.md` also say standing authorisations do not extend to
  sibling-repository writes, so G6 is gated from both sides.
- D5, D6 and D7 are independent of the chain.

If the owner says nothing: the repository stays private
(`szTheory/xkq`, Actions disabled); no licence is selected (48 original ledger
rows stay `license=unselected redistribution=repo-internal`); the working name
stays internal; no libfuturo commit (`docs/decisions/phase6-7-owner-batch-2026-12-02.md`:
"no libfuturo commit; the repository stays private"); LFU-04 stays Pending;
PAL stays stopped (`docs/decisions/phase12-pal-source-gate-2026-12-02.md`);
no spctest, no blargg fetch, no hardware capture; no host work. Phases 6 to 9
need none of these (`.planning/ROADMAP.md`: "No G6, G7, G10, G11").

## 3. Facts that apply to every item

Local, read this session:

- Rights policy (`AGENTS.md`): no commercial ROMs, private saves, credentials
  or protected firmware in source or public CI; "a matching hash proves
  identity, not permission". Do not import libfuturo's licence by default.
- Vendored third-party bytes (`fixtures/LEDGER.tsv`): SingleStepTests 65816
  sample and manifest (MIT, rows `ssts65816-sample`, `ssts65816-manifest`,
  source_rev `307c63f5`), SingleStepTests spc700 sample, manifest and licence
  (`MIT-SingleStepTests`, source_rev `67d15f49`, licence text at
  `fixtures/third-party/ssts-spc700/LICENSE`, copyright "2024 SingleStepTests").
  All carry `redistribution=permitted` bound to `docs/decisions/G3-*.md`.
  cc65 is a build-time tool only with no committed bytes. LLVM and Wasmtime are
  ephemeral CI tools, review verdict `reviewed-with-open-items`
  (`docs/decisions/G5-notice-review.md`), no redistribution claim.
- MIT condition (SPDX, fetched 2026-12-03, https://spdx.org/licenses/MIT.html):
  the copyright and permission notice "shall be included in all copies or
  substantial portions of the Software". Redistributing the vector files
  therefore needs their licence text to travel with them; the repo already
  carries it, but there is no top-level third-party inventory yet.
- Claim honesty: claims are bound to a named profile and evidence rung; the
  libfuturo proof is labelled NON-QUALIFYING
  (`docs/libfuturo-proof/RESULT.md`).
- Hosted CI: `.github/workflows/required.yml` has `permissions: contents: read`,
  no secrets, no `pull_request_target`; hosted windows need a fresh owner
  approval each time (`docs/decisions/G5-hosting.md`).

Verification status of external facts is marked per section: **verified** means
fetched from the primary source this session; **unverified** means recalled or
reported by a researcher without a fetch.

## 4. D1 - G10: licence

**What is decided and why now or not now.** The licence of Superfriendo's own
original code, fixtures, docs and tools. Nothing forces it today (everything is
repo-internal). It is cheap now: the owner is the only contributor, so choosing
and later changing is a one-person decision, and the unselected state is
spreading (48 ledger rows, `project_license=unselected` literals in
`checks/ci-workflow.sh` and `scripts/wasm-toolchain.sh`, three "Licence:
pending G10" headers). It blocks G7, any release, and a qualified libfuturo
route.

**Options.**

| Option | Pros | Cons / consequences here |
|--------|------|--------------------------|
| Apache-2.0 | Express patent grant; embeds in Apache-2.0 libfuturo with no friction; defined contribution terms | NOTICE mechanics; not GPLv2-only compatible (GPLv3-compatible, per the GNU list, page fetch rate-limited this session, **unverified here**); is the very licence AGENTS.md says not to import *by default*, so it must be an explicit choice |
| MIT | Shortest; same terms as the vendored vectors; compatible with Apache hosts | No express patent grant; anyone may close a fork |
| ISC / 0BSD / Zlib | Minimal; Zlib and 0BSD ask nothing in binaries | No patent grant; less recognised by corporate reviewers |
| MPL-2.0 | File-level copyleft with patent grant | Harder for static embedding; some hosts refuse it |
| LGPL-3.0 | Library copyleft | Static C core and WASM make relink obligations awkward; hard for libfuturo |
| GPL-3.0 | Strongest against closed forks | Every host must be GPL-3-compatible; contradicts embeddability and the libfuturo route |
| Stay unselected | Zero commitment | Public code with no licence grants no permission; G7 and release stay blocked |

Comparable projects (all **unverified** from memory; STACK.md also says the
bsnes, ares and snes9x licences "were not established"): the accuracy lineage
is a mix of GPL-family and permissive licences, and Mesen2 is GPL-3.0 and
archived (as recorded in `.claude/CLAUDE.md` STACK, tagged verified there).
Lesson that is safe regardless: a copyleft emulator core cannot be embedded in a
permissive host without the host adopting it, which is the opposite of this
project's "small adapters, host independent" goal. Another lesson: copying code
from any of them is out of scope per PROJECT.md whatever their licence.

**Unlocks.** Any permissive choice unlocks D3's checklist and, later, a libfuturo
route without licence friction. It does not publish anything.

**Recommended: Apache-2.0**, recorded as chosen on its merits (patent grant,
libfuturo fit), with libfuturo's licence not inherited. Reason: this is an
embeddable core that touches hardware-adjacent technique, so the patent grant
is real value, and relicensing is free only while the owner is the sole
contributor. **Fallback if the owner prefers least ceremony: MIT.**
Strongest argument against: choosing the licence AGENTS.md warns about looks
like exactly the default it forbids, nothing is published yet, and a permissive
grant is irreversible for any copy later distributed; waiting until G7 loses
nothing. Reply wording must therefore state the choice is deliberate.

**Owner reply (one line):**
`G10: choose Apache-2.0 on its merits (not inherited from libfuturo); local files only, nothing published.`

**Immediately after (agent, GSD quick, local commits only).**
1. Add `LICENSE` (canonical Apache-2.0 text) and `docs/decisions/G10-licence.md`
   with the owner reply recorded verbatim.
2. Update `fixtures/LEDGER.tsv`: license `unselected` to `Apache-2.0` for the
   original rows; keep `redistribution=repo-internal` (that column is about
   redistribution, not licence); leave third-party rows untouched. Note
   `checks/check-ledger.sh` applies the licence vocabulary only to third-party
   rows, so no checker change should be needed (researcher read; **re-confirm**
   before editing).
3. Update the `project_license=unselected` / `license_review_ack` literals in
   `checks/ci-workflow.sh` and `scripts/wasm-toolchain.sh`; leave the synthetic
   rows in `checks/rights-detectors.sh`.
4. Replace the three "pending G10" headers; add SPDX headers only if the owner
   wants them.
5. Update ROADMAP G10 row and PROJECT Open Decisions; run the canonical check.

## 5. D2 - G11: name and trademark

**What is decided and why now or not now.** Whether and when "Superfriendo"
becomes a public name. The gate only bites at the first public repo, binary,
domain or package name; nothing is public, and exported identifiers are already
neutral `xkq` (`docs/identifiers.tsv`; `checks/check-names.sh` keeps the brand
out of exported identifiers). Name selection is not clearance
(`.planning/PROJECT.md`).

**Research (2026-12-03, by a read-only researcher; none of it is a clearance).**
- The name contains no Nintendo, Famicom, NES or "Super NES" mark; it shares
  only the generic word "Super". Descriptive use ("a Super Nintendo
  Entertainment System emulator") follows the nominative pattern; putting a
  Nintendo mark in the product name is the high-risk case. Nintendo's public
  pages say it owns its marks and treats unauthorised emulation as
  piracy-enabling (https://en-americas-support.nintendo.com/app/answers/detail/a_id/55888/p/171,
  https://www.nintendo.com/en-gb/Legal-information/Nintendo-s-Intellectual-Property-Enforcement-Program/Nintendo-s-Intellectual-Property-Enforcement-Program-732261.html).
  No fan-project emulator guideline was found; absence is not permission.
  Doctrinal statements are general and **unverified** for this project.
- Availability (reported, not independently re-run): GitHub repo search "superfriendo"
  0 hits, but a dormant GitHub user `superfriendo` exists (2018); superfriendo.com
  registered (since 2022-05-27); .org and .dev looked unregistered via RDAP
  (unconfirmed); crates.io, npm, PyPI names free; the `xkq` prefix has GitHub
  user/org collisions but is only an internal prefix.
- **No trademark register was searched**: tmsearch.uspto.gov is a JavaScript app
  the researcher could not query, and EUIPO was not checked. The owner can
  self-serve USPTO, EUIPO TMview and WIPO Global Brand Database searches
  (software and games classes) and should consult counsel before a public or
  commercial release.

**Options.**
| Option | Pros | Cons |
|--------|------|------|
| A. Keep `xkq` and the working name internal; decide at the public gate | Free, fully reversible, matches current technical enforcement | Decision concentrates at release time |
| B. Self-serve knockout now, then publish as Superfriendo with disclaimer | Early evidence | .com taken, a dormant GitHub user holds the handle; a knockout is not clearance |
| C. Pick a new name before any public step | Avoids "Super" association and taken handles | Churn; name is the owner's choice |

**Unlocks.** A keeps D3 and D1 moving at no cost; B and C only matter at the
public gate.

**Recommended: A with a recorded trigger.** Keep neutral identifiers and the
working name internal; the owner runs the three register searches (or counsel
does) before the first public repo, binary, domain or package name; the first
public text includes a "not affiliated with or endorsed by Nintendo" notice and
uses no Nintendo logos, art, ROM titles, BIOS or firmware. Do not buy domains
or register names now. Strongest argument against: the name is already partly
compromised (.com taken, handle taken), so deciding now is cheaper than at
release.

**Owner reply (one line):**
`G11: keep xkq identifiers and "Superfriendo" internal-only; run the register searches and re-check before any public repo, binary, domain or package name.`

**Immediately after.** Add a short evidence note with the availability facts and
the disclaimer wording; add a "re-run knockout, counsel check" line to the G7
checklist; leave `checks/check-names.sh` unchanged; no purchases or
registrations.

## 6. D3 - G7: repository visibility

**What is decided and why now or not now.** Whether and under what conditions
`szTheory/xkq` may become public. A qualified libfuturo route needs a public
pinned origin; release and native-host distribution also need visibility. Not
urgent: nothing currently blocked needs it.

**What public would expose (read-only counts from a researcher).** 747 commits
on main and a pushed `probe` branch, one author, 45 MB `.git`, 731 tracked
files; 6.2 MB of `.planning/`; owner home paths in 88 tracked files (outside
`.planning/`: `.claude/CLAUDE.md`, `scripts/libfuturo-adapter-proof.sh`,
`scripts/libfuturo-spike.sh`); the private sibling's name in about 90 files; the
`xkq` identifier in about 461 files and "superfriendo" in about 69. The
`--history` rights scan was *not* run for this packet by the researcher; it is
run in step 3 below.

**Hosted CI on a public repo.** The workflow already uses a read-only token and
no secrets. GitHub documents standard hosted runners as free for public
repos (https://docs.github.com/en/billing/concepts/product-billing/github-actions),
but whether that covers `macos-15` was **not verified**, and fork-PR approval
settings were **not re-verified**. Public exposure lets anyone trigger runs; the
current private exposure is the owner's own per-run spend.

**Options.**
| Option | Pros | Cons / consequences |
|--------|------|---------------------|
| 1. Stay private | Nothing to clean; claims stay honest | No qualified route, release or distribution |
| 2. Public later, after a named checklist | Reversible until the flip; keeps every rights stop | Delays LFU-04 |
| 3. Public now | None that outweigh the cost | Publishes an unlicensed repo (D1), an unchecked name (D2), unreviewed history and vendored MIT vectors with no inventory |
| 4. Public via fresh-history export | Drops owner paths, planning noise, probe history | Breaks commit-hash evidence cited by claims and decision records |

**Unlocks.** Option 2 eventually unlocks the libfuturo qualified route
(LFU-04), a release and native-host distribution, each still needing D1 and D2.

**Recommended: Option 2.** Record "private until a named checklist is done":
(a) D1 licence recorded; (b) D2 knockout and disclaimer; (c)
`/bin/bash checks/check-rights.sh --history` clean plus an owner reading of path
and sibling references, with scrub versus fresh-history decided only if the scan
or reading fails; (d) a top-level third-party NOTICE listing the MIT vectors
with their licence texts; (e) a public-repo Actions policy (read-only token,
no `pull_request_target`, fork approval, spend); (f) secret scanning and branch
protection; then (g) the owner flips visibility with a separate one-line yes.
Strongest argument against: it may stall LFU-04 for no reason, and the history
scan costs nothing, so leaks are found earliest by running it now. The agent
will run the scan early (step 3 below) without changing visibility.

**Owner reply (one line):**
`G7: stay private; plan public only via the named checklist, and I will give a separate yes to flip visibility.`

**Immediately after (no push, no visibility change).** Write the checklist as a
decision record; run `/bin/bash checks/check-rights.sh --history` (local,
read-only); inventory owner paths and sibling references with a scrub proposal;
draft `THIRD_PARTY`/NOTICE; update the ROADMAP G7 row.

## 7. D4 - G6: sibling-repo authority (LFU-04)

**What is decided and why now or not now.** Whether the agent may make a
committed change in libfuturo or another sibling repo. A minimal commit would
be a dispatcher entry (`src/libfuturo_internal.h` plus an adapter file), a
profile document modelled on `docs/muhtari-profile.md`, and a pinned CMake probe
modelled on `cmake/MuhtariProbe.cmake` (FetchContent, hard-coded public origin,
full commit pin, overrides refused). Not now: the scratch proof already gives
byte-identical raw audio, raw video after a lossless RGB24 mapping, 5 of 9
progress columns, 25 passing controls and `libfuturo_files_edited=0`
(`docs/libfuturo-proof/RESULT.md`); gap row 6 shows the observation set (events
applied, latch, scratch, guest report, the three replay digests) cannot be
carried through `lf_*`, so the headless runner stays the reference regardless.

**Options.**
| Option | Pros | Cons / consequences |
|--------|------|---------------------|
| A. Scratch only, no commit; re-ask after D1-D3 | Zero rights, CI or licence exposure; matches the 2026-12-02 decision | No qualified route yet |
| B. Pre-authorise one reviewed minimal commit later, conditional on G7/G10/G11 | Records a path without acting | A promise that may never be used; libfuturo-side consent still needed |
| C. Authorise now | None safe | No public origin exists; would put an unlicensed, unnamed project into a public Apache-2.0 sibling |
| D. Retire the libfuturo route | Removes a dependency and LFU-04 | Discards LFU-01..03 value prematurely |

**Recommended: A.** Researcher recommended B; the agent recommends A because a
conditional authorisation is still an advance acceptance of a new risk, and
AGENTS.md says never to silently accept one. The cost of A is only that the
owner is asked again once D1 to D3 close, which is one line. Strongest argument
against: if the repo never goes public, both A and B are dead text and D would
be cleaner.

**Owner reply (one line):**
`G6: scratch only for now, no libfuturo or sibling commit; ask me again after G10, G11 and G7 are decided.`

**Immediately after.** Nothing to do. Keep LFU-04 Pending with the wording
"deferred until G7, G10, G11"; make no sibling write.

## 8. D5 - G3-class fixture decision for exact-hardware-behaviour S-DSP / SPC700

**What is decided and why now or not now.** Which independent, rights-cleared
evidence source may move the DSP and SMP claims above their current rungs
(apu-spc700-001 at L1 from the SingleStepTests sample; apu-dsp-001 and
apu-integrated-001 at L0 with hand-derived oracles; DSP interpolation is an
original cubic B-spline, not the hardware Gaussian table; every audio claim
carries "IPL fidelity", `docs/claims-report.md`). ROADMAP Phase 7 says
quirks that match real hardware need a G3-class fixture decision first. Cheap to
decide, not urgent.

**Options (researcher; licence statements marked).**
- spctest (gilyon/snes-tests): MIT (reported verified via the GitHub API,
  https://github.com/gilyon/snes-tests). Covers SPC700 opcodes only (no timing,
  timers, ports or DSP), so it adds little over the vectors already vendored.
  Already deferred.
- blargg spc_dsp6, spc_smp, spc_timer, spc_mem_access_times
  (https://gitlab.com/higan/snes-test-roms/-/tree/master/blargg-spc-6):
  **no licence file found: treat as unverified and not redistributable.** The
  only public tests touching DSP, timers and access times; described by their
  own notes as work in progress. They are 65816 ROMs that upload to the SMP, so
  they need the PPU, the 65816 and a clean-room IPL that is upload-compatible
  (**unverified**); how they report results (on screen versus memory) is
  **unverified**.
- higan snes-test-roms collection: no top-level licence; pointer list only.
- undisbeliever test ROMs: zlib (reported), mostly PPU/DMA, `bass` licence
  unknown; still deferred.
- SPC captures: copyrighted game music, excluded by the rights policy.
  bsnes/higan/ares DSP docs and Anomie/fullsnes: facts only, not independent
  evidence.
- Hardware capture of an original program: the only route to a hardware rung,
  owner-only, blocking-human, costs and gear unchecked.

**Honest claim ceiling.** An independent test-ROM semantic pass can support at
most "independent test-ROM pass on the named profile", not hardware
equivalence. An audio hash compared with another emulator is repeatability, not
hardware proof. Only a hardware measurement on a named console, region and
revision reaches a hardware rung.

**Recommended.** Approve one narrow permission: *local-fetch only* of the four
blargg ROMs: no vendoring, no CI, no public use, fetched into an ignored
directory, with a ledger row recording exact source URL, sha256 and
"licence unverified, runtime fetch only"; any claim citing them states that and
the IPL-fidelity line. spctest, undisbeliever and hardware capture stay
deferred and are not requested. Strongest argument against: the ROMs may not
run or report usefully on the model, and the licence is unknown, so the claim
is not reproducible by others; the cheaper alternative is more original SPC
programs with hand-derived oracles, which stays at L0. The agent therefore
does the cheap preflight below first and reports before any engineering.

**Cheap preflight before any long work.** Fetch to an ignored directory, record
sha256 and size, inspect the header, and confirm from the 65816 side that the
ROM reaches the SMP upload step against the clean-room IPL. Do not run anything
on the DSP until the CPU boots the ROM to that step. Low-hanging first targets:
`spc_timer` and `spc_mem_access_times`, which address gaps already named in
apu-integrated-001.

**Owner reply (one line):**
`D5: allow local-fetch-only of the four blargg SPC test ROMs behind a pinned ledger row (never vendored, never in CI or public); keep spctest and hardware capture deferred.`

**Immediately after.** Quick task: preflight and report; only if it passes,
write the ledger row and a new claim with the IPL-fidelity line; ask nothing
else.

## 9. D6 - PAL (REG-01)

**What is decided and why now or not now.** Whether to accept community sources
for a diagnostic-only PAL slice. It stopped at the Phase 12 source gate because
the only primary source (Nintendo SNES Development Manual Book I) gives the
`$213F` bit 4 flag and NTSC counts only
(`docs/decisions/phase12-pal-source-gate-2026-12-02.md`). Nothing waits on it;
CRT-01 and CRT-02 already used the lane budget.

**Facts.** snes.nesdev.org/wiki/Timing (CC0 footer, read by a researcher) gives
21.281370 MHz, 312 lines, 425,568 clocks per frame and a 1368-clock long line,
but does not label the PAL figures hardware-verified; fullsnes and the
superfamicom wiki licences are **unverified**; no hardware-verified PAL timing
ROM was found; any fixture would be an original diagnostic.

**Options.**
| Option | Pros | Cons |
|--------|------|------|
| A. Keep stopped | Zero cost, zero claim risk | REG-01 unmet |
| B. Model-assumption slice (documented constants, original `$213F` diagnostic, PAL/NTSC pair) | Forces region parameterisation early; NTSC bytes stay identical | About 6 new mutants, lane and mutant-ceiling ruling needed; PAL stays a community-sourced model; amends the owner-set source stop |
| C. Docs-only constants table | Nearly free, prepares B | Nothing executable |

Claim ceiling for B: L0, diagnostic-only, "model-assumption PAL timing, not
hardware tested", with 239-line mode, interlace/long line, DRAM refresh, audio
ratio, any PAL game and any console revision listed in `not_tested`.

**Recommended: A (keep stopped).** No consumer needs PAL, the lane margin is
thin, and B would amend a stop the owner set. Strongest argument against:
retrofitting region parameterisation gets more expensive (the line count is
used in about 10 places in `c/core/sys.c` and `snap.inc`, researcher count).

**Owner reply (one line):**
`D6: keep PAL stopped; revisit only if a PAL consumer or hardware access appears.`

**Immediately after.** Nothing.

## 10. D7 - next product direction

**What is decided and why now or not now.** Native playable host (HST-01),
browser target (HST-02), or neither. Both are unscheduled v2 items; AGENTS.md
says design the consumer boundary from a real host use case. `xkq-run` already
writes `video.raw`, `audio.s16le` and `streams.tsv` (`docs/runner.md`), so a
dependency-free viewer is a small step. The only WASM evidence is one WASI
replay under wasmtime, a determinism control, not a browser claim
(`docs/evidence/phase11-wasm-window-digest.md`).

**Options.**
| Option | Pros | Cons |
|--------|------|------|
| A. Native host: SDL3 | See and hear it; real input pacing | Large dependency tree (zlib licence, **unverified here**), vendoring needs a pin, hash and notice; runs a GUI on the owner's shared machine; against the owner's copy-paste-over-dep taste |
| A'. Native host: minimal AppKit/Metal, about 300-500 lines, no dependency | Flat tree; libfuturo has an AppKit consumer to read for facts | macOS only; second implementation of what libfuturo has; focus use |
| B. Browser | Easiest to share later | Highest toolchain cost (no `emcc` locally), AudioWorklet timing, Playwright plus browser download, makes a promise |
| C. Neither | Lowest risk; fits Core Value | Owner has nothing to look at |
| C+. File-output tool: raw video to PPM, raw audio to WAV, about 150 lines of C, zero dependencies | See and hear output without a GUI or a dependency; no focus theft; exercises format bugs early | Shows only L0 diagnostic content for now |
| libretro adapter | Any frontend could host it | Second boundary beside the C facade and libfuturo; naming and licence questions (**unverified**); later |

**Claim ceiling.** A host raises no accuracy claim; rendered L0 output is not
playability or compatibility. A host must take only caller-supplied content and
never bundle ROMs. Any distributed binary needs D1 and D2; a public demo needs
D3.

**Recommended: C+ first, then re-ask.** Build the dependency-free PPM/WAV
file-output tool as one background quick task; no SDL3, no browser, no libretro
now; if interactivity is later wanted prefer the minimal AppKit host over SDL3.
Strongest argument against: there is little worth seeing yet and a one-line
converter over `video.raw` may suffice; neither would then be the honest answer.

**Owner reply (one line):**
`D7: no native or browser host yet; build the dependency-free PPM/WAV file-output tool first and ask me again after.`

**Immediately after (background, no GUI).** Preflight: confirm `video.raw`
format and dimensions from `streams.tsv`; copy-paste helpers with provenance,
test vectors and a deliberately wrong header negative control; run against an
existing recording; record the claim ceiling (rendered L0 diagnostic output).

## 11. Cross-cutting checks, bottlenecks, low-hanging fruit

Cheap checks to run before any long process:
- `/bin/bash checks/check-rights.sh --history` (local, read-only) before any G7
  work; attributable false positives are dispositioned by exact blob hash,
  path, line and literal (AGENTS.md).
- `/bin/bash checks/check-ledger.sh` after any ledger edit; `/bin/bash
  checks/inventory-lint.sh` and `/bin/bash checks/claim-lint.sh` after any doc
  edit.
- grep the 88 files with owner home paths and the sibling references once, to
  size a scrub before choosing scrub versus fresh-history export.
- D1 edit surface is small and enumerated (48 ledger rows, two literal
  files, three headers); re-confirm the ledger vocabulary rule before editing.

Bottlenecks: D4 is blocked by three upstream decisions and by libfuturo-side
consent; D5 depends on a clean-room IPL being upload-compatible, unverified; lane
and mutant-ceiling margin is thin (relevant to D6 option B).

Low-hanging fruit: the `--history` scan and NOTICE draft cost nothing and
shorten D3; D7's PPM/WAV tool is about 150 lines with no dependency.

## 12. Not asking for now

Browser or WASM claim and Playwright; SDL3 or any host dependency; libretro;
PAL implementation; spctest; the undisbeliever ROMs; hardware capture and any
physical observation; firmware or coprocessor rights; hosted-run window 4 or any
GitHub Actions run; making any repository public or renaming `szTheory/xkq`;
publishing to crates.io, npm, Homebrew or any registry; buying domains;
trademark registration; any libfuturo or sibling edit; API/ABI promises.

## 13. How a reply is recorded

The owner's reply words are the only authority. A "follow ur recs" reply
approves exactly the seven one-line answers above, each separately quotable,
and nothing else. The next task records each in its own decision file with the
verbatim reply, updates the ROADMAP gate rows, and leaves any gate the owner did
not answer open.

## 14. Sources and verification status

Verified this session: SPDX MIT page (https://spdx.org/licenses/MIT.html);
local repository files cited above.
Fetch failed or not attempted (marked unverified): GNU licence list
(https://www.gnu.org/licenses/license-list.html, HTTP 429), SPDX pages for
Apache-2.0 and others (https://spdx.org/licenses/Apache-2.0.html), Apache
patent clause (https://www.apache.org/licenses/LICENSE-2.0.txt section 3),
https://choosealicense.com/licenses/, USPTO/EUIPO/WIPO registers, GitHub
Actions macOS public-repo pricing, bsnes/ares/snes9x licences, blargg ROM
licences, SDL3 licence.
Researcher-reported and not re-run: GitHub/RDAP/registry availability, gilyon
and undisbeliever licences, snes.nesdev.org timing figures.
