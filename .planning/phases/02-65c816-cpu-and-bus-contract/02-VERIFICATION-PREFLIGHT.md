# Phase 02 verifier preflight correction

The existing phase was already marked `mode: mvp`, but its legacy technical goal
failed the current runtime's required user-story syntax validator. No verifier
report was produced on that refused dispatch. The goal is now phrased in the
canonical actor/capability/outcome format, preserving the existing technical scope,
all five success criteria, all seven requirements and all completed plans.

This is a syntax-only reconciliation of an already-approved, already-MVP phase.
The MVP conversion/replanning command was not invoked: its active-phase conversion
status guard is inapplicable to this goal-format repair, and no force flag, mode
change, plan reset, new product choice or gate waiver was used.

## Prior goal

The 65C816 executes its instruction set with per-bus-access cost accounting, checked against pinned independent vectors. The bus contract (value plus driven-bit mask, seeded power-on state, scheduler ADR and a second-bus-master stall seam) is fixed before any PPU or DMA code depends on it.

## Canonical goal

As a core developer, I want to execute the complete 65C816 instruction set with per-bus-access cost accounting checked against pinned external vectors and a fixed bus contract for driven-bit masks, seeded power-on state, scheduler synchronization and second-master stalls, so that I can build PPU and DMA behavior on a tested deterministic foundation.

## Validator result

```json
{
  "valid": true,
  "errors": [],
  "slots": {
    "role": "core developer",
    "capability": "execute the complete 65C816 instruction set with per-bus-access cost accounting checked against pinned external vectors and a fixed bus contract for driven-bit masks, seeded power-on state, scheduler synchronization and second-master stalls",
    "outcome": "I can build PPU and DMA behavior on a tested deterministic foundation"
  }
}
```

No code, test, evidence, resource limit or hardware/fixture authority changed.
Existing runtime records remain valid. The verifier can resume against the same
success criteria; there is no reason to ask the owner to restate the scope or
execute completed plans again.
