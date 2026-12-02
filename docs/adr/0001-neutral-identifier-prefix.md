# ADR 0001: Neutral identifier prefix

## Status

Accepted, 2026-11-09. Decided by the owner at the blocking-human checkpoint of plan 01-01 (Task 2). Nothing was auto-selected. The owner's reply, quoted verbatim (selections made in the orchestrator's question dialog: prefix option `xkq-derived`; deviations option "ack all five"):

> owner: xkq-derived
> owner: amendments: ack
> owner: deviations: ack

This ADR is written before the first exported symbol, package identifier, file extension, save magic or recording magic exists (FND-07, D-28).

## Criterion

From D-28: the prefix is a coined token of 3 to 4 ASCII letters with no dictionary meaning. It contains none of the working name's roots, and none of the tokens `super`, `snes`, `sfc`, `famicom`, `nintendo` or `friend`. It is collision-free on the probed registries. It is never shown to end users. Collision-free is not name clearance: it only has to survive any outcome of gate G11, which stays open.

## Probe summary

Raw results are in `docs/adr/0001-prefix-probe.txt` (probed 2026-11-09 with curl and gh). Network access was used only for that probe, never inside a check.

| Candidate | crates.io | npm | npm scope | PyPI | Homebrew formula / cask | GitHub repo names (cap 50) | Lexical |
|---|---|---|---|---|---|---|---|
| `zvk` | free | free | 20 packages under `@zvk/` | free | free / free | 48 matches (Vulkan wrappers; RISC-V vector-crypto projects) | pass |
| `xkq` | free | free | free | free | free / free | 50 matches (personal accounts, profile repos, a wiki-pages repo, an iOS QR view) | pass |
| `vqz` | free | free | free | free | free / free | 50 matches (placeholder-named personal repos, a company page) | pass |

GitHub code search is fuzzy rather than literal-token: `xkq_` and `XKQ_` returned identical hit lists (Fortran sources, awesome lists, text data). No inspected hit was a C or Rust symbol prefix or macro named `xkq`. Counts equal to the search cap mean "at least that many".

Reading of the results: `zvk` carries a taken npm scope, Vulkan wrapper repositories and RISC-V `Zvk` macro names, which is a plausible symbol clash with a Vulkan renderer in one process. `xkq` shows no package, scope or library collision on any registry; its GitHub repo-name matches are personal accounts. This is a name-based probe over public registries. It is not exhaustive and it is not legal clearance.

## Decision

The prefix is `xkq`, with every magic and domain string derived from it (option `xkq-derived`). The identifier registry is `docs/identifiers.tsv`; it is authoritative for every later path and identifier.

## Derivation rule

With prefix `p` and its uppercase form `P`, shown for `xkq`:

| Item | Rule | Value |
|---|---|---|
| Content magic | `P` + `L0`, NUL-padded to 8 bytes | `XKQL0\0\0\0` (hex `584b514c30000000`) |
| Recording first line | `P` + `R 1` | `XKQR 1` |
| Recording extension | `.pr` | `.xkqr` |
| Save magic | `P` + `S` + version byte | `XKQS` + version byte (active since plan 11-01: header of the experimental `xkq-save-v1` snapshot) |
| Save extension | `.ps` | `.xkqs` (active since plan 11-01) |
| Digest domains | `p-progress-v0\0`, `p-video-v0\0`, `p-audio-v0\0` | `xkq-progress-v0\0`, `xkq-video-v0\0`, `xkq-audio-v0\0` |
| Identity format id | `p-run-identity-v1` | `xkq-run-identity-v1` |
| Header | `include/p/p.h` | `include/xkq/xkq.h` |
| Symbols and macros | `p_*`, `P_*` | `xkq_*`, `XKQ_*` |
| Library | `libp.a` | `libxkq.a` |
| CMake package | `p` | `xkq` |
| Test consumer binary | `p-replay` | `xkq-replay` |
| Runner (Phase 4, reserved) | `p-run` | `xkq-run` |

Grammar and layout of the content, recording and digest formats are unchanged from D-15, D-18 and D-19; only the literal strings change. The registry-magic test required by D-28 therefore needs no special case.

## Deviations

CONTEXT.md is not edited. Each row departs from the literal text of a locked decision and is resolved by the owner's reply above; the acknowledgement lines are in `docs/decisions/phase1-deviations.md`.

| Id | Locked text | Handling | Resolution |
|---|---|---|---|
| DEV-01 | D-28 provisional prefix `zvk` | Re-probed; `zvk` collides; `xkq` selected | Resolved, ack=yes |
| DEV-02 | D-15 `SFL0`, D-18 `SFREC 1`, D-19 `sf-video-v0\0` | All derived from the prefix; grammar unchanged | Resolved, ack=yes |
| DEV-03 | D-26 (a) one-line denylist as the first `.gitignore` line | One pattern per line, as the first block | Resolved, ack=yes |

The two D-34 signature amendments (AMD-01 profile id at create, AMD-02 seed at load) are recorded in the same deviations file with ack=yes; plan 01-04 applies them.

## Consequences

- Reversible only until the first consumer. After plan 01-04 the prefix appears in the header path, every exported symbol, the CMake package and the identity format, and after plan 01-05 in the first line of every committed recording. A rename then touches all of them and rewrites every recording.
- Collision-free is not cleared. Name clearance (G11) is separate and stays open; this ADR claims no affiliation and no clearance for any name.
- The target platform is described only descriptively in plain text; no registry value embeds the working name, its roots or the platform brand tokens (D-42).
- Later checks (`check-names`, the consumer magic tests) read `docs/identifiers.tsv` rather than carrying their own copies of these strings.
