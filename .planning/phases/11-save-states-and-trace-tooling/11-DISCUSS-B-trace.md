# Phase 11 discuss, lens B: trace and diff tooling (DBG-01)

Status: recommendation, not a decision. Evidence read: AGENTS.md, ROADMAP Phase 11, approval doc, consumer/replay.c header and
output_begin, include/xkq/xkq.h, c/core/sys.h (trace struct, write_state), c/core/bus.inc, checks/inventory.tsv, checks/mutants.tsv.

## What already exists (no core change needed)
- Runner emits per advance: progress.tsv (index, master_clock, frames, events_applied, latch_xor, scratch_lo/hi, audio_samples_total,
  time_consumed), video.raw, audio.s16le, streams.tsv, and three SHA-256 digests (xkq-progress-v0 etc.). A digest says "differs", never where.
- Core already has: a 32-record bus trace ring `xkq_core_trace` {t_start, w0 addr24|pins, w1 value|driven|src, cost, stall} (sys.h:181-187,
  XKQ_TRACE_RECORDS 32), `trace_count`, `trace_fold` (FNV-1a over all records), sticky `trace_overflow`, `xkq_core_debug_trace_mark`,
  `xkq_core_cpu_write_state` (CPU regs, LE), `xkq_core_sys_write_state` (explicit machine serialization that excludes trace storage).
- None of that is reachable from the facade/runner today (grep: write_state is used only inside c/core). xkq_advance is target-based and
  instruction-atomic with overshoot, so `advance(1)` executes exactly one instruction (S0 only; L0 has no CPU, trace is S0-only).

## Recommended design: recompute in the consumer, two read-only facade debug entries, zero core change
- Hook placement: NOT a callback table (violates core purity: function pointers are banned in codegen note, sys.h:12; also costs hot path).
  NOT facade-side logic. The consumer single-steps with `xkq_advance(m, 1, &p)` in a dedicated `--trace` mode and reads state after each step.
  Normal replay path is untouched, so no performance cost; trace mode is slow by design and bounded.
- Facade additions (experimental ABI, header text states ownership): `xkq_debug_read_trace(m, rec*, cap, *n, *overflow)` copies and
  marks the ring (wraps debug_trace_mark); `xkq_debug_write_state(m, buf, cap, *needed)` wraps xkq_core_sys_write_state (STA-01 needs the
  same serializer; share one entry with lens A). S0 only, otherwise UNSUPPORTED. Both read-only; no allocation; add to checks/facade-imports.allow.
- Core purity: checks/core-purity.sh judges compiled c/core objects; since c/core is unchanged it stays green. If lens A adds a core
  snapshot reader, that is its own purity row.
- Per-step record (one text line): step, clock, accesses, PC24 (K:PC), A,X,Y,S,D,DB,P,E, n_bus (records this step), step_fold
  (FNV over this step's records, recomputed in the consumer), ovf flag; plus every N steps (default 256) and at each frame a
  `state_sha256` line from xkq_debug_write_state (SHA-256 helper already in consumer/sha256.c). A step with >32 records (DMA/block move)
  sets ovf=1 rather than silently truncating; the diff compares ovf too.
- Optional `--trace-bus`: expand each step into its bus records (w0,w1,cost,stall as hex) for fine diffs; off by default.

## File format: `xkq-trace-v0`, text TSV
- Line 1 `xkq-trace-v0`, line 2 identity (content/recording/profile sha256 as in streams.tsv, trace-options, domain string registered like
  xkq-progress-v0 in the identifier registry), line 3 column header. Text, LF, fixed-width lowercase hex, no timestamps/paths/pids: byte-identical
  for the same inputs; written to a stage file then renamed (same output_context pattern as progress.tsv). Version bump = new header string; diff
  refuses unequal headers (REFUSED: trace.version).
- Bounded: `--trace-max-steps N` (default 100000, hard ceiling 2000000); at the cap the writer stops and appends `end\tcapped`; a run that
  exceeds the cap without a flag refuses with `REFUSED: trace.cap` before writing. ~110 bytes/line gives about 11 MB default, 220 MB ceiling.
- `--trace-from-clock C` lets a restored run's trace align with the tail of a straight-through trace (see snapshot use).

## Diff tool: `consumer/trace_diff.c` -> `xkq-trace-diff` (C17, no deps, bash-3.2-safe check wrapper)
- `xkq-trace-diff A B [--align-clock]`: stream-compares line by line, prints `DIVERGE step=S clock=C field=NAME a=.. b=..` with the first
  differing field in column order (first field of the first differing line), exit 1; identical -> `SAME lines=N` exit 0; header/version/identity
  mismatch or malformed line -> `REFUSED: trace.*` exit 2. Unequal length is a divergence with field=`eof`. Never prints more than one divergence.
- `xkq-trace-diff --bytes A.bin B.bin`: first differing offset of two raw state dumps (`--dump-state-at STEP` in trace mode), so a snapshot
  divergence reports a byte offset in the write_state layout, mapped to a field name via a checked-in layout table owned by lens A.
- Snapshot debugging aid: trace straight-through to N, snapshot at K, restore, trace K..N, diff with `--align-clock`. A state_sha256 mismatch
  with equal CPU/bus columns means non-CPU state missing from the snapshot (PPU/APU/DMA field), then use `--bytes`.

## Check rows (required lane unless noted)
- `trace-determinism` L0: run `--trace` twice on a small original S0 scenario for 20000 steps; byte-identical; diff exit 0. Budget target
  under 5 s; add a checks/lane-budget.tsv row at measured time, not guessed.
- `trace-diff` L0, control `--control` (FAIL-REASON trace.diff-missed): (1) plant: copy trace, change one hex digit in line K field `A`; require exit 1
  with exactly `step=K field=A`; (2) real divergence: same content with a recording whose first input is one clock later; require first divergence at
  the expected step/field `latch_xor` or `events_applied`, derived by hand before running; (3) truncated copy gives field=eof; (4) wrong header gives exit 2.
- `trace-snapshot-roundtrip`: owned jointly with STA-01 (depends on lens A); consumes trace-diff as the failure locator.
- Unit-test C cases for line parser (embedded in the same row, expectation file hand-derived).
- Scheduled lane (row exists from Phase 10): extend fuzz-parsers.sh with the trace parser (diff tool reading hostile files); control already style-matched.

## Mutants (declare failing sets by hand, as mutants.tsv does)
trace_diff.c: ignore-last-column; report-second-divergence; eof-treated-equal; version-header-ignored; align-off-by-one. Runner trace writer:
step_fold-omits-stall; ovf-flag-dropped; clock-from-previous-step; cap-silently-truncates. Each must be killed by exactly its declared case
in trace-diff/trace-determinism. Core mutants: none added (core unchanged).

## not_tested lines (claims must carry these)
- Trace content is not compared to hardware or another emulator; it is a repeatability/debugging artifact, no accuracy or cycle-accuracy claim.
- Native-vs-WASI trace equality: not_tested until an owner WASM window on an exact hash (approval doc: WASM windows asked separately).
- Mid-instruction (between bus cycles) and PPU/APU/DSP internal state per step: not traced (state_sha256 only at intervals/frames).
- Traces of L0; traces of content other than original in-repo scenarios; large-trace (cap ceiling) behavior; Windows/Linux.
- Trace of a crashed/faulted core beyond the sticky fault record.

## Risks
- Single-step runner may perturb accounting: advance(1) must equal advance(N) in progress/state; add a check (single-step run's final progress
  and state_sha256 equal the normal replay's). If they differ, that is a finding (the trace would not describe the real run).
- Facade debug entries widen the experimental ABI and the libfuturo seam; keep them in a clearly named `xkq_debug_*` group, not in the installed-consumer
  promise. Ring of 32 loses records on DMA-heavy steps (ovf flag mitigates; raising XKQ_TRACE_RECORDS is a core change, avoid).
- Trace size/time in required lane; cap and 20000-step default keep it small. Hex-text comparison avoids endian ambiguity.

## Owner decisions needed (all reversible; recommend defaults)
1. Accept two `xkq_debug_*` facade entries (experimental ABI addition). Rec: yes.
2. Text TSV v0 vs binary. Rec: text; revisit only if the cap bites.
3. Single-step consumer recomputation vs core callback. Rec: consumer (purity, perf).
4. Share one write_state facade entry with STA-01; confirm lens A agrees. No new dependency, toolchain pin or fixture is needed; WASI trace run is a later separate window.
