# Phase 1 deviations from locked decision text

These rows depart from the literal text of decisions locked in `01-CONTEXT.md`. That file is not edited; the owner's reply below is the authority for each acknowledgement. Later plans read the `ack=` values on the lines below: plan 01-04 applies AMD-01 and AMD-02 only when they say `ack=yes`, and halts at its precondition on `ack=pending` or `ack=no`.

Owner reply to the blocking-human checkpoint of plan 01-01 (Task 2), quoted verbatim, 2026-11-09 (selections made in the orchestrator's question dialog: prefix option `xkq-derived`; deviations option "ack all five"):

> owner: xkq-derived
> owner: amendments: ack
> owner: deviations: ack

## Acknowledgements

DEV-01 ack=yes locked=D-28 summary=provisional prefix zvk replaced by xkq after re-probe (zvk collides on npm scope, Vulkan wrapper repos and RISC-V Zvk macro names)
DEV-02 ack=yes locked=D-15,D-18,D-19 summary=content magic, recording first line and digest domains derived from the prefix (XKQL0, XKQR 1, xkq-video-v0 and siblings) instead of the SF forms; grammar and layout unchanged
DEV-03 ack=yes locked=D-26 summary=gitignore denylist written as the first block with one pattern per line, since one line with spaces matches only names containing spaces
AMD-01 ack=yes locked=D-34 summary=profile id at create: xkq_create(const char *profile_id, const xkq_allocator *alloc, xkq_machine **out, const char **refusal_id), so an unknown profile is refused at create (D-36, D-41)
AMD-02 ack=yes locked=D-34 summary=seed at load: xkq_load(m, bytes, size, uint64_t seed, refusal_id), load means copy plus power on from the recording seed with no default (D-22)

## Owner alternatives

None. No line is `ack=no`.
