# Phase 11 (Save States and Trace Tooling): independent verification

Verifier: fresh-context agent, brief `11-VERIFIER-BRIEF.md` only. Frozen candidate Y `ea2504ba3d39a5f8b9ef8b68fb46f7bb96e8bac8`, verified in the single-commit exclusion clone
(`.../scratchpad/xkq-verify.ayO1OV/clone`, commit `6c65b09`, tree sha256 `d9e44775ea832b93...`, equal to what `scripts/tree-hash.sh` prints there).

**Independence is context freshness only.** Same model family, same repository conventions, same checkers. I had not read the plans, summaries, discussion memos or earlier reports. It is not an
independent organisation, tool or hardware check. **The clone is ONE commit**, so `check-rights --history` scanned one commit and is not an independent review of history.

**Read, not reproduced:** the WASI half (never run, never runnable here: no wasi-sdk, no wasmtime), the lane timings and lane PASS counts (52/52, 135.42 s, 102.82 s, ceilings; they come from `docs/checks.md`
and git-ignored `build/` logs I do not have), any number sourced from `build/evidence` or `build/p11-08`, and `checks/claim-check.sh` against a real lane result (it needs `CHECK_RESULTS`; I only
ran it with a synthetic results file I wrote, which proves its structural and evidence rules, not that any row passed in a lane).

---

## PART A: findings from the clone alone (written before the withheld bundle was opened)

### A.1 Method

Goal-backward from the ROADMAP Phase 11 goal and three success criteria. For each, I looked for the weakest evidence and attacked it with (a) 88 mutants of my own, (b) wrong-expectation probes,
(c) hostile inputs built by hand, (d) reading the claims and the window printer critically. All builds ran in the background in copies of the clone (`w1`, `w2`) or in the clone itself; no tracked
file of the clone was left modified (`git status --porcelain` = 0 lines at the end; ignored `build/` grew). Nothing was committed, no lane or scheduled lane was run, nothing WASM was run, no
network, no sibling repository, no toolchain install.

Own mutant machinery (not the author's tables): for `c/core/snap.inc` I wrote a private `checks/mutants.tsv` of 55 rows in a copy (`w1`), set `EXPECT_MUTANTS=55`, declared every row as
`core=snap.crc32c-vector` on purpose (so every row reports `mismatch ... observed=<real set>` or `survived`), and ran the author's own `checks/core-mutants.sh` against it. For `consumer/trace.h`,
`consumer/replay.c` and `consumer/trace_diff.c` I applied one-line substitutions to a copy (`w2`) and ran the row that is meant to guard them (`trace-determinism.sh`, `snapshot-roundtrip.sh`,
`trace-diff.sh`), restoring the file after each. The scripts and logs are in the scratch directory `.../xkq-verify.ayO1OV/probe/` (`mk.py`, `mutrow.py`, `mutctl.py`, `wrong.py`, `wrong2.py`,
`mut1.log`, `mutrow.log`, `mutctl.log`, `wrong.log`, `wrong2.log`); the substance is persisted below.

### A.2 Verdict (Part A)

**Native half of STA-01 and DBG-01: the evidence is real, the checks run and fail for the right reasons, and I found no defect in the shipped native behaviour that makes a claim false.**
**Success criterion 1 as written in ROADMAP ("natively and under WASI") is NOT met for WASI** (prepared and rehearsed natively, never run; by design behind an owner window).
There are no blockers against the native claims. There are 10 warnings (W1 to W10): a set of surviving mutants that show test gaps (several in a bound a hostile input would meet), one real behavioural gap
(a lowered sidecar `next_event` is accepted and silently changes the resumed tail), and a window-ask that does not bind the run to the tree it names. Details below.

Counts: 88 own mutants; 64 detected, 24 survived. Of the 24 survivors, 7 are argued equivalent (re-derived below) and 17 are test gaps (6 in the core range table and header, 1 in the runner
resume gate, 3 in the trace writer boundaries, 7 in the diff tool).

### A.3 Checks run (in the clone, `/bin/bash`, exit codes recorded)

| Command | Result |
|---------|--------|
| `checks/core-tests.sh` (copy `w1`, same tree) | `225 cases match checks/core-tests.expected; none skipped` |
| `checks/core-mutants.sh --preflight` | `91 mutants, 1 survival control; source edits and expected cases verified`, exit 0 |
| `checks/core-mutants.sh` (full) | `core-mutants: 91 mutant(s) each detected by exactly its declared cases` |
| `checks/snapshot-roundtrip.sh` / `--control` | `SNAPSHOT-ROUNDTRIP ok points=4 (dma20 mid60 queued1 after100)` 8 s; control ends `FAIL-REASON: snapshot.roundtrip-differs` exit 1, 10 s |
| `checks/trace-determinism.sh` / `--control` | `TRACE-DETERMINISM ok steps=8783 chunks=82 hash_every=20` 7 s; control `FAIL-REASON: trace.determinism-differs` |
| `checks/trace-diff.sh` / `--control` | `scenarios: all 33 passed`, 8 tool mutants each failing exactly their declared set, `TRACE-DIFF ok`; control `FAIL-REASON: trace.diff-misses` |
| `claim-lint`, `inventory-lint`, `bash32-compat`, `check-names`, `facade-imports`, `check-rights --history` | all exit 0 (`RIGHTS clean files=589 blobs=0`, single commit) |
| `claims-report.sh --check` / `--control` | 15 claim sections match; control ends `claims.report-drift` after the four planted cases are rejected |
| `claim-check.sh` | `ENV: CHECK_RESULTS is unset ...` exit 2 (expected outside a lane); see A.8 for my synthetic-results probe |
| `fuzz-parsers.sh --target snapshot` / `--control --target snapshot` | `FUZZ-OK snap seed=20261202 iters=2000 accepted=664 refused=1336` 25 s; control 34 s, `FAIL-REASON: fuzz.planted-oob`, exit 1 |
| `fuzz-parsers.sh` / `--control` | `FUZZ-OK rec/header/facade` 18 s; control 21 s `fuzz.planted-oob` |
| `wasm-window-ask.sh --selftest` | `RESULT=wasm-window-ask-selftest-pass` |
| `wasm-replay.sh --snapshot-selftest --plan-check` | six PLAN lines, `RESULT=snapshot-plan-check-pass; ... nothing executed` |
| `wasm-replay.sh --snapshot-selftest --native-rehearsal` | all `PASS`, controls rejected, `RUN-05=snapshot-rehearsal-native-only; no WASM tool was invoked`, `LIMIT native rehearsal is not a WASM run and not portability evidence` |

Not run (forbidden): `scripts/check.sh` in any lane, `wasm-replay.sh --selftest` / `--scenario-selftest` / real `--snapshot-selftest`.

### A.4 Success criteria

| # | Criterion | Verdict | Evidence |
|---|-----------|---------|----------|
| 1a | Snapshot round-trips natively (snapshot + replay of the remainder equals straight-through) | VERIFIED (native, four capture points, one recording each) | `snapshot-roundtrip.sh` passes; 4 wrong-expectation probes and 3 shifted-offset probes (A.7) show it can fail; mutants P1 to P4, P8, P9 of the runner die in it |
| 1b | ... under WASI | NOT MET, PREPARED (owner window not approved, not run) | `--plan-check` and `--native-rehearsal` pass; the rehearsal runs the same native binary for both "invocations", so it proves staging, comparison and refusal logic only |
| 2 | Trace and diff tool report the first divergence, with a negative control | VERIFIED for the 33 scenarios and the control; the diff tool has 7 untested bounds (A.6 W5) | scenarios pass; wrong-expectation probes W2 to W4 each fail the right scenario |
| 3 | Claims state profile, rung and not_tested; no hardware claim | VERIFIED | both claims `profile=diagnostic-only rung=L0`, statements 177 and 152 bytes (limit 200), long caveat first in `not_tested`, scheduled rows not cited (`claim.evidence-not-passed` when I added one), WASI half and the all-zero-audio limit stated |

### A.5 Requirements

| Req | Status per brief | My reading |
|-----|------------------|-----------|
| STA-01 (narrowed) | Pending by design; native evidence done; WASI half pending | Native: satisfied by the evidence above. WASI: not satisfied and not claimed. Leave Pending until the owner window or an explicit re-narrowing; the row text already says that |
| DBG-01 (narrowed) | Pending by design | Satisfied natively (trace writer + diff tool + negative control). Interactive debugger deferred, not claimed |

### A.6 Gaps (severity B blocker, W warning, I info), each with evidence and fix

No B findings.

**W1. A lowered `next_event` in the sidecar is accepted and the resumed tail silently differs from straight-through.** (attack 7)
Evidence (my probe, `probe/sidecar.sh`): original PASS guest, recording `end=470000` with events at 1619 and 200000, `--snapshot-at 1`; sidecar says `next_event=1`. Editing it to `next_event=0`
and resuming: exit 0, `ASSERT-OK`, last progress row `345 470000 2 3 ...` against straight-through `345 470000 2 2 ...` (`events_applied` 3 against 2: the event at 1619 was queued twice).
Editing it to `next_event=2` is correctly refused (`REFUSED: resume.accumulator next_event`, because event 2 is beyond the lookahead). The gate `events_applied <= next_event <= events_applied+16`
(`consumer/replay.c:1789-1793`, `docs/runner.md:126`) cannot see a lowered value; the sidecar is unauthenticated (docs call it the identity record).
Fix: derive or cross-check `next_event == restored.events_applied + payload snes_input_count` (the snapshot already holds the queue count), and add a `snapshot-roundtrip --control` case for a tampered
`next_event`. The claim is not false (it speaks of runner-produced pairs), but `docs/runner.md` should say that the sidecar is not integrity protected beyond the three SHA-256 equalities.
Mutant evidence: P10 (`resume->next_event < restored.events_applied ||` replaced by `0 ||`) survives the row and the control.

**W2. Core snapshot validator: six survivors that are real test gaps.** (attack 1, 2, 3). From my 55-mutant sweep of `c/core/snap.inc` (author's `core-mutants.sh`, my table):
- `v-magic-3` (`if (i < 3u && bytes[i] != k_snap_magic[i])`, snap.inc:709): survived. A snapshot whose fourth magic byte is wrong, CRC recomputed, is accepted by the mutant and no case notices. Fix: one hostile case poking each magic byte.
- `v-hdrlen-ignored` (`snap_get32(bytes, SNAP_H_HEADER_LEN) != XKQ_SNAPSHOT_HEADER_BYTES ||` replaced by `0u ||`, snap.inc:712): survived. Fix: poke header_len, recrc, expect `snapshot.length`.
- `v-advanced-gt2` (`SNAP_H_ADVANCED > 1u` becomes `> 2u`, snap.inc:725): survived; an `advanced` of 2 on a clock-0 payload is accepted by the mutant (the following equality is false == false). Fix: a case with `advanced=2` on a clock-0 snapshot.
- `v-count-cap+1` (`count > XKQ_SNES_INPUT_QUEUE_CAP` becomes `+ 1u`, snap.inc:277): survived. The only row that touches this check (`scn_count`, tests/core/snap_cases.h:979-982) sets `count=17` on a full 16-event queue
  with increasing times, so the other loop checks refuse it for another reason (the refusal id is the shared `snapshot.field`). My hostile probe (`probe/h/hostile.c`, ASan+UBSan, CRC recomputed):
  16 queued events at the same clock, then `input_count=17`: clean build `REFUSED snapshot.field`; build with the mutant `ACCEPTED`, then `xkq_advance` returns status 5 (no sanitizer report). So the live bound is
  real and is not isolated by any case. Fix: make the row's other conditions hold (equal event times, `has_last=1`, `last_at` equal) so only the count bound can refuse.
- `v-queue-sorted` (`(i != 0u && event_at < previous)` replaced by `0`, snap.inc:295): survived. `scn_queue_order` (snap_cases.h:988-991) puts the second event before the first but the poked value also
  violates `previous != last_at`, which refuses first. A queue like `[5000, 9000, 7000]` with `last_at = 7000` would be refused only by the sort check, untested. The preflight (`sys.c`, `snes_events_preflight`) has the same check, so there is no drift, only an
  unexercised mirror row.
- `c-apu-wrflag-skip` (`c->dsp_wr_flag = src[at]` not committed, snap.inc:595): survived: no case checks that the committed `dsp_wr_flag` equals the payload. In practice `dsp_wr_flag` is always cleared at every
  boundary (`sys.c:481-485`), so every legal snapshot has 0, and the validator (range 0..1, snap.inc:370) accepts a boundary-impossible value 1 whose commit then triggers a masked DSP write on the next SPC step. Memory safe; the validator
  is laxer than the boundary invariant. Fix: require 0 in the validator (the way `snapshot.reserved` does) or add an identity row for it.

**W3. Trace writer boundaries survive (consumer/trace.h).** `trace-determinism.sh` does not kill: `T2` (`ovf` column `r >= 32` instead of `> 32`, trace.h:205), `T9` (`ovf_steps` count with `>=`, trace.h:203), `T6`
(`step > opt->cap` instead of `>=`, trace.h:153: the writer would write cap+1 steps). Only above-the-boundary and below-the-boundary cases exist; a step with exactly 32 records and a run of exactly `cap` steps are untested.
Both claims name these as untested ("the cap and ovf behaviour beyond the exercised cases"), so the claim wording is honest; the fix is two scenarios (a step with exactly 32 records through `g_trace_step_units`, and `--trace-cap N` where the run has exactly N steps).
`T10` (`c1 < c0 || d1 < d0` guard replaced by `0`, trace.h:174) is argued equivalent: it only fires if the core's counters run backwards.

**W4. Resume identity gates are guarded only by the `--control` mode.** Mutants P5 (`resume.snapshot-sha256` gate off), P6 (recording gate off), P7 (content gate off) all survive the default
`snapshot-roundtrip.sh` run and are all killed by `snapshot-roundtrip.sh --control` (`FAIL-REASON: snapshot.control-passed flip header without sidecar update`, `... recording ctl-time`, `... wrong-content layer 1`). This is fine as long as the lane always runs
the control (`inventory.tsv` has `control_cmd` for the row); I record it because the default run proves nothing about those gates.

**W5. `consumer/trace_diff.c`: seven survivors; its own header comment promises refusals no scenario tests.** My 12 tool mutants; the tool's own table has 8. Survivors:
- `D6` (`n >= TD_LINE_LIMIT` becomes `n > TD_LINE_LIMIT`, trace_diff.c:109): survives all 33 scenarios and the 8 tool mutants. **A line of exactly 8193 bytes then writes one byte past the static buffer**: I built the mutant standalone and fed it a trace
  whose fourth line is 8193 bytes: `ERROR: AddressSanitizer: global-buffer-overflow`; the clean tool prints `REFUSED: trace.syntax` for 8193 and 8194 and a column-count refusal for 8191 and 8192. The off-by-one is exactly the class the file's header ("Hostile input is meant to produce a REFUSED id, never a crash") exists to prevent, and no scenario sits on the boundary. Fix: scenarios with lines of 8192 and 8193 bytes.
- `D9` (last line without LF silently accepted, trace_diff.c:112): survives; the header says it is refused (clean tool does refuse, I confirmed: `nolf.trace line 20: ... no line feed`). Add the scenario.
- `D7` (33 records accepted, trace_diff.c:172): survives; the header says at most 32.
- `D3` (record `pin` sub-field compare removed, :241) and `D4` (`w1_other` removed, :253): survive; scenarios cover `addr` and `value` only. `has_value`, `driven`, `latch`, `cost`, `stall`, `t_start` sub-fields are likewise not mutant-guarded.
- `D10` (`ovf` column value check removed, :189) and `D11` (identity `=` check removed, :322): survive.
Also (I): a trace with no footer line compared with itself reports `SAME lines=16` (exit 0): I ran `nofooter.trace` against itself. The writer renames only complete files, so this needs a hostile input, but a truncated trace can pass as "same".
Also (I): two traces from different recordings that agree on every step column print `NOTE identity recording_sha256 differs` and then `SAME`, exit 0 (documented, tested as `shift-same`); a caller scripting on the exit status alone would read "no divergence".

**W6. Capture-point properties read the right words but a shifted offset still passes for one of them.** (attack 4) `snapshot-roundtrip.sh` computes properties from `sec_off X + k`. I shifted three offsets: dma `+4 -> +8` fails correctly, midframe dma_active `+4 -> +8` fails correctly (`snapshot.capture-point-empty`),
but the **queued** property (`pad_input + 8`, `snes_input_count`) shifted to `+12` (`snes_input_has_last`) **passes** (exit 0): `has_last == 1` satisfies `-ge 1`. The offset in the file is correct (131356 + 8 = 131364 = `SNAP_O_snes_input_count`), the preflight pins section starts and
`SNAP_O_*` macros, not the in-section word deltas, and the property is satisfied by a neighbouring field. Mitigation exists at core level (`snap.capture-queued-audible` asserts `snes_input_count == 3u` directly). Fix: require `count == 1` exactly (hand-derived in the row header), which `has_last` cannot satisfy by accident only if the count differs from 1; better, add the delta to the preflight that already reads `snap.inc`.

**W7. The window-ask printer does not bind the run to the tree it names.** (attack 12) `scripts/wasm-window-ask.sh` prints `HEAD` and `scripts/tree-hash.sh` of the clean tree, and I confirmed it refuses a tracked edit, an untracked file and a mode change (exit 2,
`REFUSED: tree.dirty`), prints a tree hash equal to `tree-hash.sh`, and is blind to ignored files (adding `build/ignored-probe.txt` leaves the ask byte-identical; `tree-hash.sh` excludes ignored files by design). But the command it prints, `checks/wasm-replay.sh --snapshot-selftest`, takes no expected-hash argument and
recomputes `RUN_TREE` at run time (`wasm-replay.sh:968-971`, stamped in the manifest only). I grepped the script for any approved-hash gate: none. If anything is committed between the ask and the window the run proceeds against a different tree and only the evidence file records it. The "frozen" property is orchestrator discipline, not a check.
Fix: accept `--expect-tree HASH` (or an env var) in the `--snapshot-selftest` mode and fail with `wasm.source-mismatch` before building. Also (I): the printed pins (`wasi-sdk-27.0`, `wasmtime 50.0.1 (c307ec81d 2026-10-29)`) are literals in the printer; its `--selftest` only checks that the printer prints its own literals. `scripts/wasm-toolchain.sh` pins `27.0` and checks `wasmtime 50.0.1 ` as a prefix, so the commit-hash part is not verified anywhere I could see.

**W8. Lane-budget ruling: the figure is inside the budget only by the measure chosen after the question was asked, and the margin is smaller than the recorded noise.** (attack 10) `docs/checks.md` (the 11-08 section) records "+40 s idle ... means the wall-clock delta against B0 (102.82 s)", resolving the 11-07 question; the sum of attributed row deltas is 44 s at 11-07 and 48 s at 11-08, which would fail. Final: 135.42 s against 102.82 s = +32.6 s, **7.4 s of margin**. Both ends are single samples (load 5.11 and 5.21), and the same candidate `05521f4` measured 152.97 s and 132.60 s in the 11-07 rows (a 20 s spread, with one run discarded as contended and one re-measure taken). CPU time (user) went from 303.6 s at 10-04 to 546.1 s at 11-08 (about +80 percent), which the wall-clock measure hides and which matters on a machine AGENTS.md calls shared. I cannot reproduce any of these numbers from the clone (read, not reproduced). It is an honest, disclosed ruling, but a margin below the noise is not a demonstration that the budget holds.

**W9. Claim-lint is a tripwire, not a guard against hardware wording.** I reworded the statement in a copy: `cycle-accurate`, `compatible with commercial games` and `works on every game` are flagged `lint.banned`; `matches real console save states`, `is faithful to the console` and `restores any game` pass the lint. The claims as shipped contain no such wording and the lint's own header documents its limit, so this is a note on residual risk, not a defect. The 200-byte limit is enforced by `claim-check.sh:125` (my 201+ byte widened statement gave `claim.malformed`), and `claims-report.sh --check` flags a one-word rewording as `claims.report-drift` (generated report must be regenerated), which is the intended behaviour.

**W10. Argued equivalents and why (re-derived, not taken from the table).**
- `v-content-size-ignored` (header content size unchecked): the content CRC-32C is still compared; a size mismatch with an equal CRC needs a CRC collision. Equivalent for any rights-clean input I can build.
- `v-enabled-gate-dropped`, `w-enabled-gate`, `w-rom-min` (restore/writer `snes_enabled` and ROM-minimum guards): unreachable through the facade (`xkq_restore` requires a loaded S0 machine; load rejects short or non-S0 content). Equivalent at the public boundary, not at the core API.
- `c-hdmares-skip` (HDMA reserved words not committed): validated to be zero (`SNAP_EXT_HDMA_RESERVED_AT`) and zero at init, so equivalent unless a used machine could hold nonzero reserved words, which no code path writes.
- `P11` (`p = restored;` reduced to three fields): `xkq_advance` overwrites the whole `xkq_progress`; equivalent.
- `T10`: see W3.

**I1. Housekeeping.** `ROADMAP.md` marks Phase 11 `Mode: mvp` with a goal that is not a User Story; the roadmap plan list shows 11-08 and 11-09 unchecked and "7/9 plans executed" although the 11-08 commits are in the log named by the brief. STA-01 and DBG-01 are Pending in
`REQUIREMENTS.md` lines 101, 102, 218, 219 (matching the brief). These are bookkeeping drifts, not evidence gaps.

**I2. Plain `--plan-check` is not byte-stable.** Two consecutive runs differ in two lines (`NOTICE_INVENTORY_PATH=.../xkq-wasi-plan.XXXXXX/clean.notices` and a synthetic digest derived from that temp path). The brief's claim that the plain output is unchanged cannot be checked byte-for-byte; the difference is the temp directory name, which is pre-existing behaviour of the old mode, not a Phase 11 change I can show.

### A.7 Wrong-expectation probes (each fails for the right reason)

| Probe | Edit | Result |
|-------|------|--------|
| W1 | `trace-determinism.sh` anchor step 3 record byte `00ff01a2` to `00ff01a3` | `trace.determinism-differs checks failed: anchor` |
| W2 | `trace-diff.sh` digit-clock expected `b=241` to `b=242` | `scenarios failed: digit-clock` |
| W3 | shift-diverge `a=1 b=0` swapped | `scenarios failed: shift-diverge` |
| W4 | shift-same `lines=16` to `17` | `scenarios failed: shift-same` |
| W5 | roundtrip dma property `snes_dma_active = 1` to `0` | `snapshot.capture-point-empty` |
| W6 | midframe `inidisp = 15` to `14` | `snapshot.capture-point-empty` |
| W7 | afterframe `audio_boundary_clock 98801` to `98802` | `snapshot.capture-point-empty` |
| W8 | core case `snap` DMA guest `dma == 3u` to `4u` | `coretest.trace.kind-relation line 2066` |
| V1 | shift dma_active read to channel word | `snapshot.capture-point-empty` |
| V2 | shift queued count read to `has_last` | PASSES (see W6) |
| V3 | shift midframe dma_active read | `snapshot.capture-point-empty` |

### A.8 Other probes

- **Hostile snapshots with CRC recomputed, restored then advanced under ASan+UBSan** (`probe/h/hostile.c`, built with the fuzz row's flags). Baseline accepted; `input_head=15 count=16` accepted and advanced; `input_count=17` refused. The read of `c/core/snap.inc` shows the OAM address (`0x3FF`) is guarded at the use sites (`sys.c:691-698, 1500`), `v_addr` is a `uint16_t` index into a 64 KiB RAM, `dsp_wr_addr` is masked `& 0x7F`, `ppu_log_count` is masked; I found no field outside the table that indexes memory. I did not exhaustively poke every field (the author's `snap.field-ranges` and the seeded fuzz do; both pass).
- **Fuzz control** (`--control --target snapshot`): five scenarios, all for the right reason (v_counter bound dropped aborts at `c/apu/dsp.c:104` `v_buf` read, index 12; fault refusal dropped gives `fuzz.noncanonical`; commit-before-validate gives `fuzz.refusal-mutates-state`; allowlist; reach gate fires at 100 iterations with `snapshot.version` unreached). A no-op plant is rejected (`plant()` / `fuzz.control-misapplied`, read in `fuzz-parsers.sh`, not mutated by me).
- **Claims:** a claim citing the scheduled row `fuzz-snapshot-parser` is refused (`claim.evidence-not-passed`) against a results file holding PASS for the 52 required rows (synthetic file, mine). A widened statement over 200 bytes is `claim.malformed`.
- **Window printer:** see W7. Clean selftest passes; tracked edit, untracked file and a `chmod +x` all give `REFUSED: tree.dirty` exit 2; an ignored file does not change the ask.
- **Resume honesty / identity gates:** a snapshot of another guest, a different recording or a flipped byte with the sidecar edited to match are covered by `--control` (`wrong-content layer 1`, `recording-mismatch`, `flipped-bytes` 5 regions: runner gate `resume.snapshot-sha256` then core `snapshot.crc`). I killed the three runner gates with `--control` only (W4).

### A.9 Anti-pattern scan

No `TBD`, `FIXME` or `XXX` in `c/core/snap.inc`, `consumer/replay.c` (snapshot parts), `consumer/trace.h`, `consumer/trace_diff.c`, `checks/*.sh` I read. (I did not run a full repository scan.)

### A.10 Recommended actions (Part A)

1. Add the missing hostile cases and fix W1 (derive `next_event` from the payload queue count; add a tampered-sidecar control). This is the only finding that changes behaviour rather than a test.
2. Add boundary scenarios for `trace_diff.c` (8192/8193 byte lines, no-LF last line, 33 records, pin and `w1_other` sub-fields, `ovf=2`), because the 8193-byte case is a memory-safety boundary.
3. Add `--expect-tree` to the WASI snapshot mode so the owner's approved hash is enforced by the command, not by procedure.
4. Keep STA-01 and DBG-01 Pending until the owner window (or an explicit re-narrowing); state in the closure that Success Criterion 1 is met natively only.
5. Restate the lane-budget result as "within the ceilings, inside the budget by the wall-clock measure with a margin smaller than run-to-run noise".

---

## PART B: comparison with the withheld bundle (written after Part A was on disk; Part A above is unchanged)

I opened the bundle after Part A. I read `11-CONTEXT.md`, `11-ADVERSARIAL.md`, `11-DISCUSS-A-snapshot.md` (the resume lines), `11-HANDOFF.md`, the plans and summaries for the points below, `11-09-PLAN.md`
(the triage plan that will consume this file), and `STATE.md`. I did not re-run anything after reading; no Part A statement was revised. (Note: my only edit to Part A after writing it was a count
typo, "11 warnings" to "10 warnings (W1 to W10)", made before I read any withheld content.)

### B.1 Confirmed (the earlier material saw it, and the code does what it says)

| My finding | Earlier statement | Reading |
|------------|-------------------|---------|
| Native round trip holds at four capture points; controls fail for their own reasons | 11-03 summary, 11-CONTEXT D3 | Confirmed by running |
| `core-mutants` 91 mutants each detected by exactly the declared set | 11-06 summary line 80, 11-08 lane record | Confirmed by a full run |
| A deleted loop is a wrong-reason mutant; mutate values | ADVERSARIAL 11 | The author's twelve rows do that; my 55 rows follow the same rule and every kill I saw was for a stated case set |
| Write/read omission on both sides cannot be seen by comparing serialisations; real guards are stream equality, `sizeof` pin and the exclusion list | ADVERSARIAL 9 | Confirmed: `snap.size-pin` pins 529744, and `omitted-field` plants INIDISP on both sides. My A.8 note (an unserialised field that fits struct padding would not move `sizeof`) is the residual of that design, stated by ADVERSARIAL 9 as "the real guard" |
| CRC-32C is accidental protection only; the runner SHA-256 sidecar carries identity | ADVERSARIAL 13, both claims, `docs/runner.md` | Confirmed; the claim wording is true and consistent |
| APU-side commit rows are not mutant-registered | `11-04-SUMMARY.md:77` ("the APU-side commit rows are stated as not tested rather than registered") | My `c-apu-wrflag-skip` survivor is this declared limit (the plan chose INIDISP over an APU field for K). Not new; the claim does not hide it |
| Trace writer and replay.c are guarded by controls, not mutants (DEV2-M7: the c/** table excludes consumer files) | both claims' last `not_tested`, 11-07 summary line 111 | Confirmed; my W3 and W4 are the consequence made concrete (3 boundary survivors in `trace.h`, identity gates killed only by `--control`) |
| The WASM window is not approved; Success Criterion 1 may close as "native done, WASI pending owner window" | CONTEXT 9, ADVERSARIAL 17, 11-09 truths | Confirmed. My verdict on SC1 matches the closure text the plan already requires |
| Claim statements 177 and 152 bytes, no "accurate/compatible", scheduled and WASI rows not cited | ADVERSARIAL 18, CONTEXT 7 | Confirmed by lint, `claim-check` with a synthetic results file, and `claims-report` |

### B.2 Contradicted or deviating from the earlier design

1. **W1 (sidecar `next_event`) contradicts the original design intent.** `11-DISCUSS-A-snapshot.md` line 15 says the resume cursor is *derived, not stored*: `next_event = snes_input_applied + snes_input_count` (both serialised), refuse if the recording prefix disagrees with `snes_input_last_at`. `11-ADVERSARIAL.md` item 5(c) warned that `applied + count` is only valid when the recording prefix is identical and asked for the recording SHA-256 in the sidecar; the plan (`11-03-PLAN.md:95`, summary line 60) then **stored** `next_event` and replaced equality by a range gate. The recording SHA is stored and checked, but the stored cursor is not tied back to `applied + count`, so a self-consistent edit that lowers it is accepted (my probe: `events_applied` 3 against 2, exit 0). The derivation the discuss memo wanted would have closed this. I found no earlier report that tests a tampered `next_event`; **new**, and it needs a consumer source change.
2. **The window ask deviates from the locked decision text.** `11-CONTEXT.md` D9 and `11-09-PLAN.md` truth 5 still say the ask is for the Frog Hop `short.xkqr` scenario; the implemented printer and mode use the original S0 PASS guest with a printf-built `mid120` recording, because the runner refuses snapshot options together with `--workload-content-sha256`, and the printer says so ("The Frog Hop scenario is not used"). The printed ask is internally consistent and honest; the plan text that 11-09 will quote is stale and would contradict it. **New (I)**: fix the plan text, not the printer.
3. **ADVERSARIAL 7 (differential test, "every violation refused by read_state is also rejected by preflight and vice versa") is real but has masked rows.** `snap.differential-preflight` kills my line, horizontal, head, hdma-state, cursor, queue-mask and last_at mutants, so it works; but the queue-order and count rows are shadowed by other conditions (my W2: `v-queue-sorted`, `v-count-cap+1` survive). The differential exists; two of its rows cannot isolate their own condition. **New.**
4. **Housekeeping drift (I1 confirmed and sharpened).** `STATE.md` says `stopped_at: Completed 11-07-PLAN.md`; `ROADMAP.md` leaves 11-08 unchecked ("7/9"); the bundle contains no `11-08-SUMMARY.md` although `git log` has `docs(11-08): complete claims, WASI half prepared, final lane and verifier package plan`. The 11-08 record lives only in `docs/checks.md`. Pending-by-design rows for STA-01/DBG-01 are correct. Plan 11-09 should add the 11-08 summary and move STATE and ROADMAP together.
5. **The plain `--plan-check` "unchanged / byte-identical" claim** (`11-08-PLAN.md` lines 109 and 146): true only modulo `mktemp` names (my I2: two runs differ in two lines). The plan's own wording ("byte-identical to before") cannot have been checked by a raw `cmp`; it needs the normalisation stated. Minor, **new**.

### B.3 Added (nothing earlier mentions it)

- **W5** (the 8193-byte line, with a demonstrated ASan overflow in the `n > LIMIT` mutant, plus six more `trace_diff.c` survivors). `11-07-SUMMARY.md` says "bounded byte-by-byte line reader (8192-byte limit, NUL and missing LF refused), ... 32-record limit" and the tool header repeats it, but no scenario sits on those bounds. The eight declared tool mutants were all detected exactly; none of them is on a bound.
- **W2** (six real survivors in the core validator: fourth magic byte, `header_len`, `advanced==2` at clock 0, input count `CAP+1`, queue order, `dsp_wr_flag`).
- **W3** (`ovf` and `cap` boundaries in the trace writer).
- **W6** (queued capture property satisfied by `has_last` at a shifted offset).
- **W7** (the printer and the run command are not bound by an expected hash). ADVERSARIAL 17 and DISCUSS-C asked for "exact frozen hash, one-line yes" and warned about the Phase 8 batch being given before the hash existed; the procedure is right and the printer makes it easy, but nothing in `--snapshot-selftest` rejects a different tree.
- **W8** (budget margin versus noise, CPU-seconds). `11-HANDOFF.md` item 2 already warned that per-plan lane caps summed to about 75 s idle against +40 s; the later ruling and the +32.6 s figure follow from it. The noise comparison (one candidate measured 152.97 s and 132.60 s) and the CPU time growth are mine.
- **W9** (lint misses `matches real console save states`, `is faithful to the console`, `restores any game`). Known limit of a lexical tripwire; no change to the shipped claims.

### B.4 What 11-09 can and cannot close (read against `11-09-PLAN.md`)

`11-09-PLAN.md` limits fixes to wording, claims, docs, checks and tests, and says a finding that needs a change to `c/`, consumer source or an include header stops the plan for a gap-closure plan.
By that rule: **W1 needs `consumer/replay.c` (stop and return, or declare as an honest limit with its `not_tested` line and a docs correction)**; W2, W3, W4, W5 and W6 are test and check additions only (hand-derived expectations
plus a negative control, the same shape as the existing rows) and fit 11-09; W7 changes `checks/wasm-replay.sh` (a check, allowed); W8 and the housekeeping items are documentation.
The `trace_diff.c` boundary (W5 D6) is the one test addition I would not defer: it tests a memory-safety bound whose off-by-one I demonstrated to overflow.

### B.5 Final verdict

**PASS WITH WARNINGS for the native half of STA-01 and DBG-01; Success Criterion 1 is met natively only (WASI prepared, rehearsed natively, owner window not run).** No blocker. The phase can close STA-01 and DBG-01 with the qualifier already written in the requirement rows
("native evidence done, WASI half pending the owner window") provided 11-09 gives each of W1 to W10 a recorded disposition and leaves the WASM window as the explicit owner STOP item.
Do not mark STA-01 Complete without that qualifier: the roadmap criterion text includes "under WASI", and the evidence for it is a native stand-in.

Independence note, restated: context freshness only; the clone is one commit; the WASI half, the lane timings and everything under git-ignored `build/` are read, not reproduced.
