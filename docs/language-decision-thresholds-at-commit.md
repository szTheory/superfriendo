## (e) Flip triggers (pre-registered)

Baseline: the recommendation starts as Rust (the D-04 research lean, advisory only).

Flip triggers (any one flips the recommendation to C17):

- T1: STACK criterion 1 fails for Rust.
- T2: STACK criterion 2 fails for Rust, defined for Phase 1 exactly as D-06's veto: "no Rust gate 2a route exists without a toolchain the owner declined", i.e. every Rust route's spike file records `toolchain_declined=yes` (the route requires a toolchain, component or target that the G1 record declined or never accepted). A route whose build fails, or that builds but fails libfuturo's relocated-consumer check, under a toolchain the owner accepted is a recorded `findings=` entry that caps confidence at medium, never a trigger (D-06: a failed 2a is not an automatic veto).
- T3: STACK criterion 3 (allocator hooks with allocation-failure injection) fails for Rust.
- T4: STACK criterion 4 fails for Rust.
- T5: the Rust skeleton (core plus facade, non-blank non-comment lines) exceeds 2x the C17 skeleton for identical digests.
- T6: the cleanest buildable gate 2a Rust route adds more than 60 CMake lines to libfuturo, or needs any network fetch that is not hash-pinned.
- T7: the Rust required-lane wall time exceeds 3x the C17 time AND exceeds 60 s absolute.
- T8: G1 was declined (Rust untraced).

No trigger fires: the recommendation stays Rust.

Not a trigger: STACK criterion 5 (deferred to Phase 4 per D-08) and toolchain acquisition cost (download size, unpacked size, time), which is recorded as a fact.

The evaluator (plan 01-16) applies exactly T1..T8 to the measured values; the recommendation is C17 if the triggered list is non-empty, else Rust. The owner may amend these numbers only at G2, and an amendment is recorded as such.

## (f) Reversal cost by phase
