status: confirmed
decision: cc65-pinned-scenario-build-tool
gate: G-cc65
owner_reply_date: 2026-12-02
owner_reply: follow ur recs
owner_reply_attribution: owner-direct
authority_record: docs/decisions/phase6-7-owner-batch-2-2026-12-02.md
windows_granted: none-in-this-record

# G-cc65: cc65 (ca65/ld65) as a pinned external scenario-build tool

## Authority

The owner's batch 2 reply "follow ur recs" (2026-12-02, owner-direct) approved, as item 1:

> **cc65 as a pinned external scenario-build tool.** Pin `ca65`/`ld65` at an
> exact version and source hash, record the licence check, add a ledger or
> provenance entry, and use the repo's toolchain pin pattern (as for the
> wasi-sdk/WASM tools). `pcx2snes` and `python3-tmx` are replaced by small
> in-repo tools.

and, as item 2, original placeholder art and tables replacing every third-party visual asset (the scenario
is an original-asset variant and is NOT labelled "Castle Platformer" as a compatibility claim). This record
exercises exactly that and nothing else. It grants no run window, no hosted run and no claim.

## The pin

| Field | Value |
|-------|-------|
| Project | cc65 (`ca65` assembler, `ld65` linker), upstream release V2.19 (published 2020-11-20) |
| Tag commit | `555282497c3ecf8b313d87d5973093af19c35bd5` (upstream tag API) |
| Source | `https://github.com/cc65/cc65/archive/refs/tags/V2.19.tar.gz`, 2,284,735 bytes |
| Source sha256 | `157b8051aed7f534e5093471e734e7a95e509c577324099c3c81324ed9d0de77` |
| Licence | zlib-style (SPDX `Zlib`); member `cc65-2.19/LICENSE`, 808 bytes, sha256 `8e87ae93bbc45dbe3def75c8b20ba2905b052ddf766fe61d55b8e16a807d57f3` |
| Machine record | `docs/decisions/cc65-pin.tsv` (single source of truth) and `docs/decisions/cc65-license-basis.tsv` |
| Installer | `scripts/cc65-toolchain.sh` (`--install` is the only networked mode; `--verify` is offline) |
| Check | `checks/cc65-pin.sh` (offline; `--control` mutates the record five ways) |

Verification performed on 2026-12-02: the tarball was fetched twice from the URL above and both copies
hashed to the value shown; the licence member was extracted and hashed. No other byte was fetched.

Licence finding: Zlib permits use, alteration and redistribution of source and binaries; the build-time use
here ships no cc65 bytes in the repository (the tool is built locally into a git-ignored prefix), and ROMs it
produces carry no cc65 code (the scenario links no cc65 library). The notice stays in the prefix as
`LICENSE`. The repository licence (G10) remains undecided and is not affected.

## Honest identity

Two facts a reader would otherwise get wrong:

1. The upstream V2.19 tag still reports `V2.18` in `version.c`. The pinned build therefore passes an explicit
   `BUILD_ID=V2.19-sf-pin` so the binaries print `ca65 V2.18 - V2.19-sf-pin` (and the same for `ld65`).
   The explicit value also stops the upstream Makefile from running `git rev-parse` and embedding the host
   repository's commit in the binary.
2. A Homebrew `ca65` exists on the owner's machine (`/opt/homebrew/bin/ca65`, `ca65 V2.18 - N/A`). It is
   not the pinned tool and is never used: the scenario build resolves the compiler only through
   `scripts/cc65-toolchain.sh --print-bin`, which refuses unless the binaries under
   `.tools/cc65-2.19/bin` hash to the identity record written when they were built. The scenario build
   records those hashes; any `PATH` or `CA65`/`LD65` override that differs fails with
   `FAIL-REASON: cc65.binary-mismatch`.

Binaries are built by the local C compiler (recorded in the identity record), so their bytes are host
specific; the reproducibility claim is on the ROM that ca65/ld65 produce, not on the tool binaries.

## Scope boundary

- The tool builds the original scenario source only. It is not a dependency of the emulator core, the
  facade, the runner or the required lane.
- Checks that need the built tool run in the owner-local lane and say so; they exit 2 (never pass) when the
  pinned prefix is absent. The offline pin check is always runnable.
- The G8 audit's original-in-repo replacements for `pcx2snes`, `ucon64` and the python `tmx` module are
  the generators under `tools/gen-scenario-*.c`.
