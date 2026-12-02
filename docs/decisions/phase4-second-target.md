format=phase4-second-target-proposal-v1
decision=approved
owner_reply=What do you recommend? I mean, I don't see any reason not to. i guess maybe nows an opportunity to consider what is best DX for this both with/without docker or whatever? but yes u can proceed
prior_owner_reply=Yes, we can follow your recommendations. What's the next command I would run after clearing context?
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
license_source_basis_sha256=a2ba455d6cf27fd9b55a03d5a5dcc6f2b91d29a7ca0e548bc352fcdc4ebf2b10
archive_notice_inspection=inspection-required-before-install
archive_notice_review_status=reviewed
archive_notice_review_archive_sha256=055c3dc2766772c38e71a05d353e35c322c7b2c6458a36a26a836f9808a550f8
archive_notice_review_inventory_sha256=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
archive_notice_review_inventory_entries=0
archive_notice_review_source_basis_sha256=a2ba455d6cf27fd9b55a03d5a5dcc6f2b91d29a7ca0e548bc352fcdc4ebf2b10
archive_notice_review_outcome=matched
archive_notice_review_unexpected=none
archive_notice_review_attribution=executor-direct
archive_notice_review_date=2026-11-12
replay_status=passed
replay_evidence=build/evidence/phase04-wasi-replay/run.cZ8Va0/evidence/evidence.tsv
replay_evidence_retention=missing-after-canonical-output-cleanup; no replay rerun is authorized
replay_source_commit=916906f8f2a8a5c716a81aa97c98db92a5ffbd4b
replay_source_tree_sha256=bd362c742f1a5571de2b92494f2879a9488d49c085a80a86a9f49e026984919c
archive_footprint=installed_allocated_bytes:525709312; installer peak check passed at <=2147483648 bytes; exact staged peak not logged
runtime_version=installed Wasmtime 50.0.1
sdk_clang_version=20.1.8-wasi-sdk (LLVM 87f0227cb60147a26a1eeb4fb06e3b505e9c7261)
sdk_wasm_ld_version=LLD 20.1.8 (LLVM 87f0227cb60147a26a1eeb4fb06e3b505e9c7261)
scenario_window_status=consumed-passed; see docs/decisions/phase8-9-owner-batch-2026-12-02.md (Frog Hop short.xkqr, commit 3c063a6, 2026-12-02; no further window authorized)
execution_window=one original S0 native/WASI semantic replay after separate 04-06 precondition; no full lane or throughput window

# Phase 4 second-target tool proposal

## Recommendation and current status

**Status: the owner confirmed the corrected license basis and the exact SDK was
installed locally on 2026-11-12.** Archive size and SHA-256 match; the installed
tree was verified against the archive manifest. The archive has 12,817 members
and no `LICENSE`, `NOTICE`, `COPYING` or `COPYRIGHT` files. The owner's
follow-up reply is recorded above. The installer enforced the 2-GiB peak
ceiling; the installed tree occupies 525,709,312 allocated bytes. SDK preflight
confirmed the compiler, linker and sysroot. Plan 04-06 completed one bounded
native/WASI installed-runner replay; the original S0 semantic assertions and
progress, video, audio and descriptor bytes matched. Exact evidence is linked
above. The concrete second target is `wasm32-wasip1`, using the existing C17 core, facade,
`xkq-run` parser and installed Wasmtime 50.0.1. The current machine has native
Apple clang, Homebrew LLVM 21 and the project-local wasi-sdk compiler, linker
and sysroot. Native object import checks remain a separate control; this
proposal does not turn object-only evidence into an executable replay claim.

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
- Enforced a **2 GiB peak disk ceiling** for the staged archive plus
  extraction. The installer measured under the ceiling before promotion; the
  installed tree occupies 525,709,312 allocated bytes by `du -sk`. The exact
  transient peak value was not retained in the installer output.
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
2.0/LLVM-exception text. The table now records those terms. The owner confirmed
proceeding under the corrected basis on 2026-11-12. The updated source-basis
hash and exact follow-up reply are recorded above; the earlier approval reply
is retained in `prior_owner_reply`. This does not select the Superfriendo
project license or approve SDK redistribution.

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
assembly recipe. The owner confirmed the corrected source basis. The inspection
receipt above binds the archive hash, actual notice inventory hash and count,
and confirmed source-basis hash. This receipt is inspection evidence; it does
not select a project license or authorize SDK redistribution.

Safe internal compiler/binutils aliases are retained and resolved inside the
owned SDK root. Escaping, cyclic, missing or excessive-depth link chains,
hardlinks, special files, duplicate paths and oversized archives are refused.
After extraction, the full tree must match the archive's path/content/link
manifest. The retained pinned archive is rechecked against the saved manifest
and installed tree before SDK tools can run, including during CMake toolchain
selection. A pending, declined or inconsistent record cannot execute SDK files
even if an executable exists at the expected path.

## CMake and replay path

## Developer workflow recommendation

Keep the project-local pinned SDK and ordinary CMake invocation as the
canonical developer path. It matches the exact v27 macOS archive reviewed
above, keeps installation/removal inside `.tools`, and does not require Docker
for the emulator or its consumers. wasi-sdk also publishes a Docker image with
the SDK, CMake and Ninja; upstream documents building against a mounted source
tree. A Docker path would be a useful optional convenience for contributors who
already use containers, but it should pin an image digest that matches the
approved SDK version. This review did not verify a v27 image digest; the
currently surfaced package tags include newer releases, so do not substitute a
mutable `latest` image for this pin. See the [upstream Docker guidance](https://github.com/WebAssembly/wasi-sdk)
and [container package versions](https://github.com/WebAssembly/wasi-sdk/pkgs/container/wasi-sdk).

Recommendation: keep Docker optional and defer adding wrapper scripts until a
contributor or CI need demonstrates value. If that need appears, preserve the
same CMake toolchain, SDK identity, workload and output checks in both paths so
Docker changes tool provisioning only.

The toolchain file requires the exact local SDK path and `wasm32-wasip1`, sets
the SDK clang, linker, sysroot and CMake's static-library `try_compile` mode.
It does not download tools or execute a target. The target-only CMake platform
requires CMake 3.31 or newer; native project's existing CMake floor is unchanged.
The existing core's `-mgeneral-regs-only` stays native-only; the WASI build uses
the same core import restrictions and the same runner/parser/facade sources.

With the SDK installed, the concrete build entrypoint is:

```sh
cmake -S . -B build/wasm-s0 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/wasm32-wasip1.cmake \
  -DXKQ_WASI_SDK="$PWD/.tools/wasi-sdk-27.0"
```

Plan 04-06 ran one original source-generated S0 workload on the native and WASI
installed runners. Each target satisfied guest semantic assertions and produced
separate progress, raw video, raw audio and descriptor evidence before the
three digests and raw observations were compared. Wasmtime received only the
copied input tree and a fresh output directory. Both packages used CMake Release
mode; the WASI runner reserves a 1-MiB stack for bounded PATH_MAX package-path
validation recursion. Wasmtime enforced 1B fuel, a 30-second guest timeout and
64-MiB total memory. This single replay is not a throughput sample, full
required-lane run, hosted CI run, hardware-accuracy test or release claim.
See [the 04-06 execution summary](../../.planning/phases/04-headless-runner-and-installed-artifact-proof/04-06-SUMMARY.md)
for the recorded historical result. The canonical output cleanup removed the
previous evidence file; only the remaining input copies under
`build/evidence/phase04-wasi-replay/run.cZ8Va0/` are present. No replay rerun is
authorized by the consumed Phase 4 window.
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
for exact limits and logs. The original acquisition approval, corrected-basis
confirmation, archive inspection and successful local installation are recorded
above. The bounded 04-06 executable replay has now passed; this review does not
close Phase 4 or renew the full-lane, throughput or hosted-CI windows.

SDK preparation logs are retained under the ignored
`build/evidence/phase04-wasi-prep/` directory. The replay's evidence file is no
longer available after canonical output cleanup; only partial input copies
remain under `build/evidence/phase04-wasi-replay/run.cZ8Va0/`. Since this
decision was recorded, the separately approved local required lane and three
throughput samples have run; see
[`04-RUNTIME.md`](../../.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md)
for their results. No WASI replay rerun is authorized, and hosted CI has not run.

## Original owner decision — 2026-11-12

The owner approved both concrete recommendations presented immediately before
the original reply, retained in `prior_owner_reply`: observer-only Phase4 audio
coverage and this exact isolated SDK acquisition. Scope includes this pinned
113649205-byte archive, project-local path, 2GiB peak cap, no global PATH or
automatic updates, preserving/reconciling actual SDK notices, and leaving the
project license unselected. Full validation, performance and hosted CI windows
remain gated.

## Corrected license-basis confirmation — 2026-11-12

The owner confirmed proceeding with the exact local-only SDK after learning the
corrected pinned source-license basis. The verbatim reply is recorded in
`owner_reply` at the top of this file. It also requests a DX comparison of
local and Docker-based workflows. This confirms the source-basis update and
previously scoped local installation only; it does not select a project license,
authorize SDK redistribution, or renew any full-lane, throughput or hosted-CI
window. The separate bounded 04-06 plan authority governed the one local replay,
which passed as recorded above; no additional target-run window is implied.
