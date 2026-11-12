format=phase4-second-target-proposal-v1
decision=pending
owner_reply=none
decision_date=none
owner_reply_attribution=pending
approval_scope=archive-and-path-disk-only
archive_url=https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-27/wasi-sdk-27.0-arm64-macos.tar.gz
archive_sha256=055c3dc2766772c38e71a05d353e35c322c7b2c6458a36a26a836f9808a550f8
archive_bytes=113649205
install_path=.tools/wasi-sdk-27.0
disk_ceiling_bytes=2147483648
global_path_changes=none
automatic_updates=none
authorized_action=download-and-install-this-archive-only
target_execution_authority=not-granted
project_license=unselected
license_review_ack=pending
archive_notice_inspection=inspection-required-before-install
archive_footprint=unmeasured; 2-GiB ceiling includes staged archive and extracted files
runtime_version=installed Wasmtime 50.0.1
execution_window=one original S0 native/WASI semantic replay after separate 04-06 precondition; no full lane or throughput window

# Phase 4 second-target tool proposal

## Recommendation and current status

**Status: pending. No archive has been downloaded or installed.** The plan's
concrete second target is `wasm32-wasip1`, using the existing C17 core, facade,
`xkq-run` parser and installed Wasmtime 50.0.1. The current machine has native
Apple clang, Homebrew LLVM 21 and Wasmtime, but lacks the SDK WASI linker and
sysroot. Native object import checks remain a separate control; this proposal
does not turn object-only evidence into an executable replay claim.

The exact planned SDK archive is the official WebAssembly/wasi-sdk 27.0 arm64
macOS release. Its official release page identifies the exact asset and digest;
the read-only release API reports 113,649,205 bytes and the same SHA-256. The
archive download URL is pinned above. The proposal is deliberately fixed to the
plan's 27.0 artifact. It is not the latest release: the official release page
now lists newer versions through 34. This approval would not authorize changing
the version, platform or digest; a newer pin needs a fresh source/license review
and proposal.

## Local change and resource scope

- Install only under the repository-owned `.tools/wasi-sdk-27.0` directory.
- Transfer 113,649,205 bytes from the exact HTTPS release URL above.
- Enforce a proposed **2 GiB peak disk ceiling** for the staged archive plus
  extraction. This is a conservative limit, not a measured SDK footprint. The
  installer will check archive metadata before extraction and measure actual
  disk use before moving the SDK into place; the measured value remains unknown
  until an approved acquisition.
- No Homebrew operation, global PATH edit, shell profile edit, package-manager
  install, or automatic SDK update is part of this proposal.
- Removal is limited to the project-owned `.tools/wasi-sdk-27.0` directory.
  Staging cleanup removes only the installer's uniquely created staging
  directory.
- Keep the SDK out of source packages and the installed emulator package.
  Retain the archive's complete contents, including any upstream notices.

The SDK's archive license/notice files have **not** been inspected because the
archive has not been acquired. The upstream source review below identifies the
licenses and notices that must be reconciled with the archive before installation
is accepted. The project license remains unselected; this source review is not
project licensing advice, final redistribution clearance, or a claim that the
archive bytes contain every cited notice.

## Upstream source review

Source references were rechecked on 2026-11-12. The release's `wasi-sdk-27`
source tag points to root commit `fbdec30`; its submodules point to LLVM
`87f0227cb60147a26a1eeb4fb06e3b505e9c7261` and wasi-libc
`3f7eb4c7d6ede4dde3c4bffa6ed14e8d656fe93f`.

| Upstream source | Finding | Archive status |
|---|---|---|
| [wasi-sdk 27 release assets](https://github.com/WebAssembly/wasi-sdk/releases/expanded_assets/wasi-sdk-27) and [read-only release metadata](https://api.github.com/repos/WebAssembly/wasi-sdk/releases/tags/wasi-sdk-27) | Official asset metadata confirms filename, platform, exact byte size and SHA-256. | Metadata only; no archive bytes read. |
| [wasi-sdk 27 LICENSE](https://raw.githubusercontent.com/WebAssembly/wasi-sdk/wasi-sdk-27/LICENSE) | Apache License 2.0 plus the LLVM exception text in that source file. | Source text reviewed; archive copy uninspected. |
| [LLVM clang LICENSE.TXT at the SDK's pinned LLVM commit](https://raw.githubusercontent.com/llvm/llvm-project/87f0227cb60147a26a1eeb4fb06e3b505e9c7261/clang/LICENSE.TXT) and [compiler-rt LICENSE.TXT at the same commit](https://raw.githubusercontent.com/llvm/llvm-project/87f0227cb60147a26a1eeb4fb06e3b505e9c7261/compiler-rt/LICENSE.TXT) | Both identify Apache License 2.0 with LLVM Exceptions. | Source text reviewed; packaged notice placement uninspected. |
| [wasi-libc LICENSE at the SDK's pinned submodule commit](https://raw.githubusercontent.com/WebAssembly/wasi-libc/3f7eb4c7d6ede4dde3c4bffa6ed14e8d656fe93f/LICENSE) | wasi-libc is multi-licensed under Apache 2.0 with LLVM Exceptions, Apache 2.0 and MIT. It separately identifies dlmalloc (CC0), emmalloc (MIT), cloudlibc (BSD-2-Clause), musl (MIT) and musl-fts (BSD-3-Clause). | Source notice reviewed; archive copy and compiled sysroot notice set uninspected. |

Installation must preserve the SDK's top-level license file and every
`LICENSE*`, `NOTICE*` and `COPYING*` file present in the archive. Before treating
the install as complete, reconcile the archive's actual notice inventory against
the pinned source review above. The synthetic installer selftest rejects an
archive missing the top-level license; it does not pretend to prove the real
archive notice inventory.

## Proposed CMake and replay path

The toolchain file requires the exact local SDK path and `wasm32-wasip1`, sets
the SDK clang, linker, sysroot and CMake's static-library `try_compile` mode.
It does not download tools or execute a target. The target-only CMake platform
requires CMake 3.31 or newer; native project's existing CMake floor is unchanged.
The existing core's `-mgeneral-regs-only` stays native-only; the WASI build uses
the same core import restrictions and the same runner/parser/facade sources.

After the SDK is approved and installed, the concrete build entrypoint is:

```sh
cmake -S . -B build/wasm-s0 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/wasm32-wasip1.cmake \
  -DXKQ_WASI_SDK="$PWD/.tools/wasi-sdk-27.0"
```

The later 04-06 task owns one original source-generated S0 workload on the
native and WASI installed runners. Each target must satisfy the guest semantic
assertions and produce separate progress, raw video and raw audio evidence
before comparing observations. Wasmtime receives only the copied input tree
and a fresh output directory. That single replay is not a throughput sample,
full required-lane run, hosted CI run, hardware-accuracy test or release claim.
The existing confirmed profile remains a bounded software model with
`hardware_accuracy=model-not-qualified`, `profile_scoped_claims=none`, no IPL
execution, and no hardware/game/audio-accuracy claim.

## Authority record

Only an actual owner reply recorded in this file can set `decision=approved`.
The record must retain the verbatim reply, date and `owner_reply_attribution`,
confirm `approval_scope=archive-and-path-disk-only`, and leave the exact archive,
installation path, disk ceiling, no-global-change, no-update and no-target-run
fields unchanged. A pending or malformed record fails `--approval-check` and
`--install-approved` before `.tools` creation or network access.

The accepted Rust toolchain decision in [G1-toolchain.md](G1-toolchain.md) is a
historical Phase 1 choice and does not authorize this separate SDK acquisition.
The confirmed G4 profile decision in [G4-first-profile.md](G4-first-profile.md)
confirms only the bounded software model; it grants no tool acquisition or
execution authority.

## Preparation checks

Focused checks run on 2026-11-12 before any SDK acquisition:

- `bash scripts/wasm-toolchain.sh --plan-check` passed with the exact archive,
  digest, byte count, local path and 2-GiB ceiling above.
- `bash scripts/wasm-toolchain.sh --selftest-plan` passed using only tiny
  synthetic archives. It accepted a clean fixture and rejected bad digest,
  path traversal, symlink, hardlink, missing top-level license, over-limit
  footprint, absent authority, mismatched pin and mismatched license-review
  acknowledgment.
- With the record still pending, `--approval-check` and
  `--install-approved` both refused with `wasm.authority_pending`. A fake
  `curl` control confirmed the installer did not invoke network access or
  create `.tools`.
- `bash checks/wasm-replay.sh --plan-check` passed its static source-link and
  synthetic checks and reported
  `RUN-05=unverified replay_not_executed`. No CMake configure, compiler, SDK,
  Wasmtime replay or WASI target execution was performed.
- The read-only local preflight found Wasmtime 50.0.1 and Homebrew LLVM 21.1.8;
  it reported the LLVM `wasm-ld`, SDK clang, SDK `wasm-ld` and WASI sysroot
  missing. The real archive footprint remains unmeasured.
- `bash checks/check-rights.sh --history` was clean across 394 files and 946
  blobs, with four existing false-positive dispositions verified.
  `bash checks/rights-detectors.sh` passed all 35 controls with no missed
  findings.

The command logs are retained locally under the ignored
`build/evidence/phase04-wasi-prep/` directory; this summary records the
authority boundary and outcomes without treating synthetic controls as review
of the real SDK archive.
