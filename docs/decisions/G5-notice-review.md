# G5 notice review: LLVM 21.1.8 bottle and Wasmtime 50.0.1 archive

Review date: 2026-12-01 (quick task 261201-l8w). Read-only: public pages were
fetched; nothing was downloaded, installed or executed, and neither the LLVM
bottle nor the Wasmtime archive was fetched. `docs/decisions/G5-hosting.md`,
its `source_commit`/tree/binding fields and `.github/workflows/required.yml`
are referenced read-only and unchanged. The owner still decides installation
authority; this note does not grant it and makes no redistribution claim.

Use boundary (from G5-hosting.md): both artifacts are ephemeral CI tools on the
hosted runner, never uploaded as project artifacts, never redistributed with the
emulator and not added to the source tree.

## LLVM 21.1.8 (Homebrew `llvm@21` bottle)

Sources consulted:

| Source | What it established |
|--------|---------------------|
| `https://raw.githubusercontent.com/Homebrew/homebrew-core/dd6e54abecf3241795c49082ca071e041e9dbf47/Formula/l/llvm@21.rb` | File SHA-256 is `2ba944ba...39ff`, equal to the pinned `llvm_formula_sha256`. Source URL is `llvm-project-21.1.8.src.tar.xz`. Declared license `"Apache-2.0" => { with: "LLVM-exception" }`. Bottle `arm64_sequoia` SHA-256 is `63d776e3...e9c3`, equal to the pinned `llvm_bottle_sha256`. Runtime dependency `zstd`; build-only `cmake`, `ninja`, `python@3.15`; `uses_from_macos` `libedit` and `libffi`; `keg_only :versioned_formula`. |
| `https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-21.1.8/llvm/LICENSE.TXT` | The project is under Apache License v2.0 with LLVM Exceptions. A section "Software from third parties included in the LLVM Project" states that such code lives in separate directory trees with their own `LICENSE`/`LICENSE.txt` or carries terms at the top of each file, and a "Legacy LLVM License" section (University of Illinois/NCSA) is present. The file does not enumerate the third-party components. |

License expression: `Apache-2.0 WITH LLVM-exception` (matches `llvm_license`
in the G5 binding block).

Not verifiable without downloading the bottle:
- The actual installed file list and which third-party-licensed subtrees
  (those with their own LICENSE files inside the llvm-project source) are
  compiled into the bottle's binaries and libraries.
- Whether the bottle ships a notice file beyond the top-level LICENSE.TXT.
- The bottle's real compressed and installed sizes (also stated unmeasured in G5-hosting.md).
- Which `libedit`/`libffi`/`zstd` copies are linked from the runner image and their notices; these are runner-image or system packages, not part of the bottle.
- Python dependency notices: `python@3.15` is listed as build/test only and is not expected in the installed bottle, but this was not checked against the bottle contents.

## Wasmtime 50.0.1 (`wasmtime-v50.0.1-aarch64-macos.tar.xz`)

Sources consulted:

| Source | What it established |
|--------|---------------------|
| `https://api.github.com/repos/bytecodealliance/wasmtime/releases/tags/v50.0.1` | Tag `v50.0.1`, not draft, not prerelease. Asset `wasmtime-v50.0.1-aarch64-macos.tar.xz` size 9,463,036 bytes, digest `sha256:960e5216...0c65c8`, equal to the pinned `wasmtime_asset_sha256`. A separate `...-c-api.tar.xz` asset exists and is not used. |
| `https://raw.githubusercontent.com/bytecodealliance/wasmtime/v50.0.1/LICENSE` | Apache License 2.0 text with the `--- LLVM Exceptions to the Apache 2.0 License ----` section, i.e. `Apache-2.0 WITH LLVM-exception` (matches `wasmtime_license`). |
| `https://raw.githubusercontent.com/bytecodealliance/wasmtime/v50.0.1/deny.toml` | The repository enforces a cargo-deny license allow-list: Apache-2.0 WITH LLVM-exception, Apache-2.0, BSD-3-Clause, ISC, MIT, MPL-2.0, Zlib, Unicode-3.0, CDLA-Permissive-2.0, plus a clarification for `ring` (MIT AND ISC AND OpenSSL). This is the upstream dependency-license posture for the source tree. |

Not verifiable without downloading the archive:
- Whether the release tarball contains a bundled third-party notice file or only the top-level LICENSE and README; the archive listing was not inspected.
- That the shipped binary's dependency set equals the cargo-deny-checked set (the allow-list applies to the workspace graph; the release build's exact feature set and targets were not reproduced). The `deny.toml` graph targets listed do not include aarch64-apple-darwin; a macOS-specific dependency is therefore not covered by that check by construction.
- Attribution obligations of the permissive licenses above (MIT, BSD-3-Clause, ISC, MPL-2.0 file-level terms) for any redistribution; none is proposed.

## Verdicts

| Artifact | Verdict |
|----------|---------|
| LLVM 21.1.8 bottle | `reviewed-with-open-items` for ephemeral CI use: formula, license field and both pinned hashes verified against public metadata; the bottle's actual notice inventory is not verifiable without downloading it. |
| Wasmtime 50.0.1 archive | `reviewed-with-open-items` for ephemeral CI use: asset digest, size and license verified; archive contents and macOS-target dependency notices unverified. |

Both are acceptable inputs for the owner to weigh for an ephemeral, non-redistributed
CI use; neither verdict clears redistribution, upload or inclusion in a package. The
open items can only be closed by downloading and listing the artifacts, which needs
the owner's installation authority and has not been done.
