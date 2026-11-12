format=phase4-second-target-proposal-v1
decision=approved
owner_reply=Yes, we can follow your recommendations. What's the next command I would run after clearing context?
decision_date=2026-11-12
owner_reply_attribution=owner-direct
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
license_review_ack=acknowledged-unselected-project-license
license_source_basis_sha256=ab527faedf367bd5092d90730e5f0ff469a895579de6e002a9fd1addfdf2afc2
archive_notice_inspection=inspection-required-before-install
archive_notice_review_status=pending
archive_notice_review_archive_sha256=none
archive_notice_review_inventory_sha256=none
archive_notice_review_inventory_entries=none
archive_notice_review_source_basis_sha256=none
archive_notice_review_outcome=pending
archive_notice_review_unexpected=uninspected
archive_notice_review_attribution=pending
archive_notice_review_date=none
replay_status=not-executed
archive_footprint=unmeasured; 2-GiB ceiling includes staged archive and extracted files
runtime_version=installed Wasmtime 50.0.1
execution_window=one original S0 native/WASI semantic replay after separate 04-06 precondition; no full lane or throughput window

# Phase 4 second-target tool proposal

## Recommendation and current status

**Status: owner approved the exact archive acquisition on 2026-11-12.** The
archive has since been downloaded into the owned review stage and its size and
SHA-256 match. It has not been installed and no SDK tool has run. Inspection
found 12,817 members and no `LICENSE`, `NOTICE`, `COPYING` or `COPYRIGHT` files.
The source-license basis then revealed an omitted compiler-rt license option;
the prior approval must not be applied to the corrected basis until the owner
confirms it. The plan's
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
- Staging is isolated under `.tools/.wasi-sdk-27.0-review-pending`, with an
  ownership record bound to this exact approval and archive. A verified stage
  is retained for notice inspection and resumed without another download.
  Cleanup removes only the installer's owned stage; unrelated paths are refused.
- Keep the SDK out of source packages and the installed emulator package.
  Retain the archive's complete contents, including any upstream notices.

The exact archive contains no files named `LICENSE*`, `NOTICE*`, `COPYING*` or
`COPYRIGHT*`. Its notice inventory is therefore empty (SHA-256 of the empty
inventory, `e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855`,
zero entries). The tagged upstream README says release artifacts are assembled
from toolchain, sysroot and compiler-rt build tarballs; the pinned
[`merge-artifacts.sh`](https://github.com/WebAssembly/wasi-sdk/blob/wasi-sdk-27/ci/merge-artifacts.sh)
extracts those inputs and does not add license files. The authenticated asset
contains five `libclang_rt.builtins.a` members, so compiler-rt licensing applies
to bytes in this archive.

The earlier source-basis table omitted terms recorded in the exact pinned LLVM
license files. `clang/LICENSE.TXT` includes a legacy University of Illinois/NCSA
section, and `compiler-rt/LICENSE.TXT` says compiler-rt is dual-licensed under
University of Illinois/NCSA and MIT in addition to the LLVM project's Apache
2.0/LLVM-exception text. The table now records those terms. Its corrected hash
no longer matches `license_source_basis_sha256` in the owner's 2026-11-12
approval. Installation remains blocked until the owner confirms the corrected
basis or declines this SDK. The original owner reply and approval fields remain
unaltered; this discrepancy does not select the Superfriendo project license.

The project license remains unselected. This source review is not legal advice,
final redistribution clearance, or a claim that the archive carries the source
license texts. The SDK remains a local build tool and is not approved for
redistribution.

The archive inspector uses the already installed Python 3 (minimum 3.8), standard
library only; this host has Python 3.14.4. This local engineering helper parses
tar member types, link chains and file hashes without brittle verbose-tar text
parsing. It adds no package installation, pip dependency, emulator runtime
dependency or Git batching tool. Python acquisition is outside this proposal.

## Upstream source review

Source references were rechecked on 2026-11-12. The release's `wasi-sdk-27`
source tag points to root commit `fbdec30`; its submodules point to LLVM
`87f0227cb60147a26a1eeb4fb06e3b505e9c7261` and wasi-libc
`3f7eb4c7d6ede4dde3c4bffa6ed14e8d656fe93f`.

| Upstream source | Finding | Archive status |
|---|---|---|
| [wasi-sdk 27 release assets](https://github.com/WebAssembly/wasi-sdk/releases/expanded_assets/wasi-sdk-27) and [read-only release metadata](https://api.github.com/repos/WebAssembly/wasi-sdk/releases/tags/wasi-sdk-27) | Official asset metadata confirms filename, platform, exact byte size and SHA-256. | Exact hash and byte size verified locally; archive notice inventory is empty. |
| [wasi-sdk 27 LICENSE](https://raw.githubusercontent.com/WebAssembly/wasi-sdk/wasi-sdk-27/LICENSE) | Apache License 2.0 plus the LLVM exception text in that source file. | Source text reviewed; no copy is present in the archive. |
| [LLVM clang LICENSE.TXT at the SDK's pinned LLVM commit](https://raw.githubusercontent.com/llvm/llvm-project/87f0227cb60147a26a1eeb4fb06e3b505e9c7261/clang/LICENSE.TXT) and [compiler-rt LICENSE.TXT at the same commit](https://raw.githubusercontent.com/llvm/llvm-project/87f0227cb60147a26a1eeb4fb06e3b505e9c7261/compiler-rt/LICENSE.TXT) | Both state Apache License 2.0 with LLVM Exceptions. The clang file includes a legacy University of Illinois/NCSA section; compiler-rt states it is dual-licensed under University of Illinois/NCSA and MIT. | Source basis corrected after review; no copies are present in the archive. |
| [wasi-libc LICENSE at the SDK's pinned submodule commit](https://raw.githubusercontent.com/WebAssembly/wasi-libc/3f7eb4c7d6ede4dde3c4bffa6ed14e8d656fe93f/LICENSE) | wasi-libc is multi-licensed under Apache 2.0 with LLVM Exceptions, Apache 2.0 and MIT. It separately identifies dlmalloc (CC0), emmalloc (MIT), cloudlibc (BSD-2-Clause), musl (MIT) and musl-fts (BSD-3-Clause). | Source text reviewed; no copies are present in the archive. |

Before treating the install as complete, reconcile the archive's actual notice
inventory against the pinned source review above and the hashed
[source basis](phase4-wasi-license-basis.tsv). The verified archive inventory is
empty; source terms are derived from the pinned upstream files and release
assembly recipe. The source-basis amendment is under owner review, so no
engineering receipt has been written and the retained stage is not promoted.
Any later receipt must bind the archive hash, actual notice inventory hash and
count, and the confirmed source-basis hash. This receipt is inspection evidence;
it does not select a project license or authorize SDK redistribution.

Safe internal compiler/binutils aliases are retained and resolved inside the
owned SDK root. Escaping, cyclic, missing or excessive-depth link chains,
hardlinks, special files, duplicate paths and oversized archives are refused.
After extraction, the full tree must match the archive's path/content/link
manifest. The retained pinned archive is rechecked against the saved manifest
and installed tree before SDK tools can run, including during CMake toolchain
selection. A pending, declined or inconsistent record cannot execute SDK files
even if an executable exists at the expected path.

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

Independent review identified and verified corrections to the notice gate,
preflight execution gate and alias confinement, plus attributable preparation
controls. The final code passed static/synthetic plan checks, the copied-installer
transaction test, pending approval/install/CMake refusals and rights controls.
Focused independent re-review at 8afc7f4 returned SECURED with no open findings
in the prepared boundary; see
[the scoped review](../../.planning/phases/04-headless-runner-and-installed-artifact-proof/04-05-GUARD-REVIEW.md)
for exact limits and logs. The original acquisition approval and later archive
inspection are recorded above; extraction, installation, and tool execution
remain blocked on owner confirmation of the corrected source basis. The actual
footprint remains unmeasured, and this review does not close Phase 4.

Local command logs are retained under the ignored
`build/evidence/phase04-wasi-prep/` directory. The archive was acquired and
inspected in the owned stage; no SDK extraction/install, target replay, full
lane, throughput run or hosted CI window has occurred.

## Actual owner decision — 2026-11-12

The owner approved both concrete recommendations presented immediately before
this reply: observer-only Phase4 audio coverage and this exact isolated SDK
acquisition. The verbatim reply is preserved above. Scope includes this pinned
113649205-byte archive, project-local path, 2GiB peak cap, no global PATH or
automatic updates, preserving/reconciling actual SDK notices, and leaving the
project license unselected. No engineering notice receipt has been fabricated.
The owner requested a fresh-context resume command; actual acquisition resumes
there. Full validation, performance and hosted CI windows remain gated.
