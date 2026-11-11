---
phase: 03-s0-vertical-slice
reviewed: 2026-11-11T21:25:42Z
target_commit: b6f3dfc9793ecf7416a7e5d93a89e73e95eb84fc
finding_verified: WR-01
status: core_fix_verified_with_control_gap
---

# Phase 03 WR-01 Fix Verification

**Target:** `b6f3dfc9793ecf7416a7e5d93a89e73e95eb84fc` (`fix(03): WR-01 reject malformed audio observations`)

## Verdict

The WR-01 implementation fix is present and correct in the reviewed source: malformed audio shape is rejected before audio expectation state, digest state, or replay audio totals are updated. Both L0 and S0 flow through that observer and return on its error before those updates. The length comparison avoids multiplying the descriptor sample count, and a zero-sample chunk with a NULL payload is accepted without dereferencing it.

One test-reliability warning remains: the `zero-null` positive control does not prove that its NULL substitution was actually applied. The current code does perform the substitution, but the control can pass if a future change silently bypasses it.

## Verified behavior

- `consumer/expect.c:265-278` rejects a null descriptor, non-stereo channels, unsupported format, nonzero length with a null payload, partial stereo frames, and sample-count/byte-length mismatch before decoding. It derives `payload_samples = len / 4` after checking divisibility, compares the untrusted count directly, and checks counter overflow before mutating expectation state.
- For `samples == 0`, `len == 0`, and `data == NULL`, those checks pass, the decode loop does not execute, and the valid empty chunk is recorded. Nonzero samples with a null or empty payload fail the exact-length checks.
- `consumer/replay.c:605-618` runs S0-specific checks before the shared observer. Both profiles then call `expect_audio_chunk` at line 672 and return on error at lines 673-680. Digest updates at lines 682-687 and chunk/sample/byte totals at lines 689-691 occur only after that successful return.
- `checks/l0-replay.sh:41-70` invokes five malformed-shape mutations on every required L0 replay. Each requires exit 1 with its specific reason, exactly one failure line, and no digest or claimed assertion output. `l0-replay` is a required inventory row (`checks/inventory.tsv:33`).
- `checks/s0-replay.sh:232-264,266-281` exercises an empty S0 chunk and the `zero-null` invocation, then checks missing, truncated, and wrong-count rejection controls. `zero-null` is listed in the S0 inventory control set (`checks/inventory.tsv:46,48`), and `s0-replay` is required (`checks/inventory.tsv:50`).

## Remaining finding

### WR-01 verification warning: zero-null control can pass without injecting NULL

**Classification:** WARNING  
**File:** `consumer/replay.c:662-664`; `checks/s0-replay.sh:252-263`

**Issue:** The replay currently sets `audio_data = NULL` for the injected zero-sample chunk and sets `audio_mutation_applied`, but never verifies that the mutation flag was set. The shell control checks successful replay, the normal zero-chunk output, totals, and assertions; those same conditions hold for an ordinary zero-length chunk with its allocated non-NULL buffer. If the mutation dispatch or substitution is later bypassed, the named `zero-null` control can still pass while never testing the observer's NULL-payload behavior.

**Fix direction:** Make the consumer fail when the requested mutation was not applied and expose an explicit applied/observed marker only after confirming the observer received `data == NULL`, `len == 0`, and `samples == 0`. Require that marker in `run_zero_audio_chunk`; alternatively add a direct observer test that passes those exact arguments and asserts success.

## Evidence limitation

The fix report says focused checks passed, but no matching post-fix focused logs were retained in the checkout or `/tmp`. The retained `build/check/20261111T201229Z-22199` replay logs and their work artifacts predate the target commit, so they do not establish execution of this source revision. This verification therefore confirms the source and required check wiring; it does not independently confirm the fix report's runtime results. No checks were rerun in this verification pass.
