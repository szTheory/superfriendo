# Phase 3 spec-less probe disposition

Input: 03-EDGE-PROBE.json (15 surfaced rows). This is a planning disposition, not execution evidence. No SPEC is invented. The raw report remains unchanged.

## Classified edges: explicit criteria

| Raw row | Requirement/category | Explicit criterion | Plan/task |
|---|---|---|---|
| 2 | MAC-02 boundary | At line/frame/IRQ/NMI/DMA thresholds minus one/equal/plus, events occur exactly once under declared effect/capture order | 03-07.1,08.1,10.1 |
| 3 | MAC-02 precision | Guard all clock/cost/hold/counter additions; no unsigned wrap. Rational sample accumulation carries remainder and uses cumulative integer deltas, with independently authored phase/epoch expectations | 03-07.1,10.1,12.1 |
| 10 | COR-05 adjacency | Adjacent frame intervals have defined shared endpoint, monotone IDs, no duplicate/missing frame delivery | 03-07.1/2,10.1 |
| 11 | COR-05 empty | No completed frame is BAD_STATE; after completion null/zero size query returns exact bytes without mutation; null/nonzero and undersized buffers follow explicit untouched-output rules | 03-05.2,07.2 |
| 12 | COR-05 encoding | Width/height count pixels; stride and length count bytes; 15-bit pixels are little-endian; actual elapsed time is master clocks | 03-07.2,09 |
| 13 | COR-05 ordering | Stable documented equal-time event order and frame completion snapshots, no repeated/omitted boundary | 03-07,08,10,11 |

Projection: these six items are plain must_haves.truths in their plans, backed by explicit test actions. No classified item requires a backstop. There is no unexamined edge represented as passed.

## Unclassified rows: flagged assumptions

These nine remain unresolved, exactly as the fallback requires. Assignment to investigation/tests is not automatic resolution. The executor and verifier must surface the eventual outcome and any remaining limitation.

| Raw row | Requirement | Flagged assumption, not verified at planning | Investigation/observable acceptance assignment |
|---|---|---|---|
| 1 | MAC-01 | The strict stated header/region/size policy is sufficient for original S0 content without overclaiming physical cartridge coverage | 03-04/05 bounded parser and refusal twins |
| 4 | MAC-03 | One port-1 standard pad model plus explicit C4 suffices for original diagnostic capture semantics | 03-11 manual/auto/threshold original guest controls |
| 5 | MAC-04 | Narrow mode-0 BG1 guest uploads can produce readable independent PASS/FAIL glyphs | 03-09 real guest pixel oracle |
| 6 | MAC-05 | Selected explicit ratio/epoch model yields defensible silent count semantics; no hardware DSP accuracy is implied | 03-02/12 independent exact arithmetic and labels |
| 7 | MAC-06 | Narrow existing-compiler generator can produce the source-owned real diagnostic and genuinely failing guest without external assets | 03-03/04/06 generator and guest report checks |
| 8 | COR-02 | Explicit envelope/view and all new device/output/input state are truly per-instance | 03-04/05/13 public interleaved differential |
| 9 | COR-03 | Equal identified workload gives separate equal progress/raw video/raw audio while semantics also pass | 03-06/12/13/14 fresh equal runs and identity |
| 14 | PRF-01 | Primary sources plus authored diagnostics support a complete explicitly assumed model profile, without physical qualification | 03-02/14 field/evidence readiness and limitations |
| 15 | PRF-05 | The concrete tested candidate will be acceptable to the owner; only actual later reply can resolve this | 03-15 blocking-human G4 |

Conservation: 15 raw items = 6 explicitly planned classified predicates + 9 surfaced unresolved assumptions. Zero dropped or auto-dismissed items.

## Prohibition recall and projection

Adversarial recall covered malformed/overflow content, private/protected assets, debug exposure, shared state, host overlays, hash-only success, invented timing, silent/missing audio, owner-gate bypass and hardware/game claims. Parser bounds, debug imports, isolation, determinism, missing controls and output buffer hygiene are ordinary engineering/canon: route to existing checks, STRIDE mitigations and secure-phase review; do not mint duplicate prohibitions.

Two bespoke owner values remain:

1. Original/private content rights: no commercial ROMs, protected firmware, private saves or unapproved third-party fixture assets in source/public CI.
2. Evidence honesty and authority: diagnostics/silence/target delegation do not establish hardware/game/audio accuracy, owner G4 confirmation or release authority.

Both are status=unresolved, descriptor-less, flagged-unverified. They are projected using the installed probe-core.cjs projectProhibitions serializer into 03-03 and 03-14 must_haves.prohibitions. No check_kind/check_target/check_rule/violation fixture is fabricated. Existing rights/claim controls are useful evidence but do not automatically dispose these value/authority judgments. Accountable verifier review remains visible; no extra routine user acknowledgment is created. G4 remains the actual owner-only boundary.

## Assumption-delta/API/schema hooks

Assumption-delta detector returned detected=true on optional external fixture and chosen C3. Decision: no-change; canonical machine instance is primary, timing/input capture are profile rules, L0 is an explicit toy adapter and optional external CPU ROMs are unused. The invariant is assigned to 03-13.

No database/ORM schema or external API/service integration exists. The API detector ran on the concatenation of the completed plan files and resolved roadmap phase: detected=false, signals=[]. No capability matrix or API approval checkpoint applies.

