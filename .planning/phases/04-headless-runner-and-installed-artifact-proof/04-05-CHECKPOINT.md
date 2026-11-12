# 04-05 checkpoint — corrected WASI license basis needs owner decision

Updated 2026-11-12 after Phase 4 plan 04 was completed. Phase 4 remains in
progress; plan 04-05 has not completed.

## Current status

- Plans 04-01 through 04-04 are complete. Plan 04-05 preparation and its scoped
  guard review are complete; the archive acquisition task is stopped at a
  material license-basis mismatch.
- The exact approved archive was downloaded to the owned review stage. Its size
  is 113,649,205 bytes and SHA-256 is
  `055c3dc2766772c38e71a05d353e35c322c7b2c6458a36a26a836f9808a550f8`.
- Its 12,817 archive members contain no `LICENSE*`, `NOTICE*`, `COPYING*` or
  `COPYRIGHT*` files. The reviewed notice inventory is empty; its SHA-256 is
  `e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855`.
- Inspection found five `libclang_rt.builtins.a` members. The pinned LLVM
  `clang/LICENSE.TXT` includes a legacy University of Illinois/NCSA section;
  pinned `compiler-rt/LICENSE.TXT` identifies University of Illinois/NCSA and
  MIT dual licensing in addition to the Apache 2.0/LLVM-exception text. The
  corrected source basis is
  `docs/decisions/phase4-wasi-license-basis.tsv`, SHA-256
  `a2ba455d6cf27fd9b55a03d5a5dcc6f2b91d29a7ca0e548bc352fcdc4ebf2b10`.
- The acquisition approval on 2026-11-12 binds the earlier basis hash
  `ab527faedf367bd5092d90730e5f0ff469e895579de6e002a9fd1addfdf2afc2`. The
  mismatch requires owner confirmation under the plan's stop rule. No SDK was
  extracted, installed, promoted, or executed, and no engineering receipt was
  written. The project license remains unselected; SDK redistribution is not
  approved.

## Owner decision required

The owner acts next. Choose whether to proceed with the exact local SDK under
the corrected source basis, with the project license still unselected and the
SDK excluded from redistribution, or stop this SDK path. The original reply
approving the exact archive and path does not answer this newly discovered
license-basis change. After a proceed decision, update the approval record with
the new verbatim reply and corrected basis hash, then revalidate before
installing. If declined, clean only the installer-owned review stage and retain
the Phase 4 target blocker.

The pinned source references and exact archive review are documented in
`docs/decisions/phase4-second-target.md`. The previous owner approval remains
unaltered there. Full-lane, throughput, hosted-CI and target-run gates remain
unchanged; no authority for them is renewed here.

## Resume instructions

Resume `$gsd-autonomous --from 4` after the owner decision. Do not re-download
the archive. If proceeding, continue plan 04-05's exact acquisition workflow
only after the new record passes `scripts/wasm-toolchain.sh --approval-check`;
then perform the remaining owned-stage integrity, footprint, install and
preflight steps. Plan 04-06's one focused native/WASI replay remains gated on
the recorded 04-05 preconditions. If stopping, revert only the uncommitted
empty-notice code accommodation if it is no longer needed; preserve unrelated
changes.
