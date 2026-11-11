---
schema_version: 1
open_count: 1
waived_count: 0
fixed_count: 3
total_count: 4
last_updated: 2026-11-11T14:43:52.815Z
---

# Broken Windows Ledger

> Cross-phase defect register. With `workflow.windows_enforce` enabled, `/gsd-ship` blocks while `open_count > 0`.
> Waive with `gsd-tools windows waive <id> "<reason>"` (reason required).
> Mark fixed with `gsd-tools windows fixed <id>`.

| id | phase | kind | file | line | description | status | reason | recorded_at | resolved_at |
|----|-------|------|------|------|-------------|--------|--------|-------------|-------------|
| 1 | 02 | stub | c/core/sched.inc | 48 | IRQ and NMI hooks return XKQ_FAULT_UNIMPLEMENTED until plan 02-10 implements interrupt entry. | fixed |  | 2026-11-10T15:35:04.090Z | 2026-11-11T14:43:52.815Z |
| 2 | 03 | deviation | .planning/phases/03-s0-vertical-slice/03-01-PLAN.md |  | Dispatcher corrected the false root-pin placeholder match before any repository write. | fixed |  | 2026-11-11T04:17:43.321Z | 2026-11-11T04:17:46.122Z |
| 3 | 03 | stub | c/core/sys.c | 229 | SNES event settlement is a no-op until a device slice owns scheduled events; the ROM-only tracer schedules none. | fixed |  | 2026-11-11T06:36:26.817Z | 2026-11-11T14:43:38.740Z |
| 4 | 03 | stub | c/core/bus.inc | 41 | Unsupported SNES device registers retain open-bus data masks in the shared bus table; this DMA plan uses only validated guest and PPU windows. | open |  | 2026-11-11T14:43:05.091Z |  |

````json
[
  {
    "id": 1,
    "kind": "stub",
    "phase": "02",
    "file": "c/core/sched.inc",
    "line": 48,
    "description": "IRQ and NMI hooks return XKQ_FAULT_UNIMPLEMENTED until plan 02-10 implements interrupt entry.",
    "status": "fixed",
    "reason": "",
    "recorded_at": "2026-11-10T15:35:04.090Z",
    "resolved_at": "2026-11-11T14:43:52.815Z",
    "milestone": null
  },
  {
    "id": 2,
    "kind": "deviation",
    "phase": "03",
    "file": ".planning/phases/03-s0-vertical-slice/03-01-PLAN.md",
    "line": null,
    "description": "Dispatcher corrected the false root-pin placeholder match before any repository write.",
    "status": "fixed",
    "reason": "",
    "recorded_at": "2026-11-11T04:17:43.321Z",
    "resolved_at": "2026-11-11T04:17:46.122Z",
    "milestone": null
  },
  {
    "id": 3,
    "kind": "stub",
    "phase": "03",
    "file": "c/core/sys.c",
    "line": 229,
    "description": "SNES event settlement is a no-op until a device slice owns scheduled events; the ROM-only tracer schedules none.",
    "status": "fixed",
    "reason": "",
    "recorded_at": "2026-11-11T06:36:26.817Z",
    "resolved_at": "2026-11-11T14:43:38.740Z",
    "milestone": null
  },
  {
    "id": 4,
    "kind": "stub",
    "phase": "03",
    "file": "c/core/bus.inc",
    "line": 41,
    "description": "Unsupported SNES device registers retain open-bus data masks in the shared bus table; this DMA plan uses only validated guest and PPU windows.",
    "status": "open",
    "reason": "",
    "recorded_at": "2026-11-11T14:43:05.091Z",
    "resolved_at": null,
    "milestone": null
  }
]
````
