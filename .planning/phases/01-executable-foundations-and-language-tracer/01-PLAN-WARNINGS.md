# Phase 01 — Plan Check Warnings (accepted at the max-iterations gate)

Status: the plans passed the checker with **0 blockers** on round 4 (after 3 revision iterations plus 1 developer-approved guided revision). The developer chose "Proceed, record warnings" on 2026-11-09. The items below were left open. **Executors fix each one in the task that touches it, and the verifier should check they were handled.**

## Warnings

| # | Plan(s) | Gap | One-line fix |
|---|---------|-----|--------------|
| W1 | 01-03, 01-09, 01-10, 01-12, 01-13, 01-14 | Helper and check scripts (`tree-hash.sh`, `run-row.sh`, `purity.sh`, `ledger.sh`, `identity.sh`, `libfuturo-spike.sh`, `rust-env.sh`) do not state `#!/bin/bash` on line 1, but `bash32-compat` (01-03) asserts it for `scripts/*.sh`, `scripts/lib/*.sh` and `checks/*.sh`. The first lane run after each is added would fail `bash32.construct`. | Write `#!/bin/bash` as line 1 of every such script (state it once in the 01-03 interface contract). |
| W2 | 01-15 | The `unsafe-block` and `static-mut` mutation controls expect token `rust.unsafe`, but no `rust-purity.sh` step emits it; `forbid(unsafe_code)`/E0133 surfaces as `rust.core-wasm`, so both controls report `mutations.undetected`. | Map `unsafe_code`/E0133 build diagnostics to `rust.unsafe`, or change the expected token. |
| W3 | 01-11 | The claim-lint skip for lines starting `> owner: ` or `owner_reply=` applies in all of `docs/**` and README, so `> owner: this build is cycle-accurate` passes. D-40 excludes only `.planning/` and commit/PR text. | Limit the skip to owner-reply blocks in `docs/decisions` and `docs/adr/0001`, or route other lines through `claim-lint-allow` with a reason. |
| W4 | 01-10 | No positive control for D-26 exemption (f): a ROM-shaped original whose sha256 matches a ledger row must pass `check-rights` and fail without the row. The `ledgered-generated` case contains no binary. | Add the ledgered/unledgered ROM-shaped pair to the `rights-detectors` cases. |
| W5 | 01-16 | `--control-verdict` for the threshold evaluator is not an inventory row, so the lane never runs `record.verdict-inconsistent` (FND-03). | Register `language-verdict` as a second required row after `language-record`; counts become 27 pre-G2 and 26 after confirm-rust. |
| W6 | 01-11, 01-13, 01-15, 01-17 | A Rust-impl required run (01-13 exports `XKQ_CORE_IMPL=rust` for T7) fails `check-names` `names.symbol` before G2 if the staticlib exports non-prefixed globals, because `names-runtime.allow` appears only in the 01-17 confirm-rust branch. | Add the allowance in 01-14 or 01-15 and cite it in 01-13. |
| W7 | 01-03, 01-04, 01-05, 01-06, 01-07, 01-10, 01-11, 01-14 | Files per plan at or above 10 (01-14 has 14, 01-04 has 12, 01-06 has 11). Advisory. | Add size notes for 01-03, 01-07, 01-10; split 01-10 only if the executor finds it over budget. |

## Info items

- I-1 01-02 and 01-03 rely on 01-01's `.gitignore` edits with no `depends_on` (documented in prose).
- I-2 01-09 acceptance permits `memmove` and `bzero` entries not actually imported; seed `memcpy` and `memset` only.
- I-3 01-14 verify passes a relative `CHECK_OUT` while `rust-env.sh` refuses relative target dirs; absolutize `CHECK_OUT` once in `check.sh` and `build-relocate.sh`.
- I-4 01-11 `claim-check` control must substitute an inventoried id (e.g. `wasm-digest`) or it fails with `claim.evidence-unknown`.
- I-5 01-17 confirm-c17 edit list omits `rust-env.sh`, the rust-env lines in `check.sh`, the `tool.rustc` branch in `identity.sh` and the `--impl rust` path in `measure-tracer.sh`.
- I-6 01-16: an unevaluated trigger (gate 2a unmeasured) leaves `recommended=Rust` with only `confidence=low`; consider `recommended=pending`.

## Other notes for the owner

- `01-CONTEXT.md` D-21 had a missing colon after its bold label; a one-character fix was applied with the developer's permission so the decision-coverage gate can parse it.
- The plans default to prefix `xkq`; the 01-01 checkpoint asks the owner to confirm or choose another, and lists amendments AMD-01/AMD-02 and deviations DEV-01..03 for acknowledgement.
- Gate G1 (Rust toolchain acquisition) and G2 (language confirmation) are non-auto-selectable owner checkpoints, even with `auto_advance: true`.
