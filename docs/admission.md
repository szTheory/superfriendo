# Load admission diagnostics

`superfriendo-admit` is a build-tree consumer tool (Phase 43; ADMIT-01, ADMIT-02, ADMIT-03) that classifies one
content file's load admission. It prints exactly one machine-readable line per run, with nine fields in the locked
order `profile`, `class`, `reason`, `stage`, `admitted`, `fallback`, `mapping`, `region`, `size`:

```
ADMIT profile=<id> class=<class> reason=<reason> stage=<stage> admitted=<admitted> fallback=<fallback> mapping=<mapping-source> region=<region-source> size=<size-source>
```

It reports the model's admission outcome, not a compatibility, accuracy or timing result.

## Classes

Every content-refusal id returned by the two validators in `c/core/sys.c` maps to exactly one class.
`snes.null-envelope` is excluded: it is a null argument to `superfriendo_core_snes_power_on_cart`, not a
content admission result. The required check diffs this table against the core in both directions, so a new
core id that is not classified, or a stale table row, fails.

| class | reason ids |
|-------|------------|
| `region` | `snes.region-ambiguous`, `snes.region-not-ntsc` |
| `size` | `snes.size-unsupported-shape` |
| `header` | `snes.header-missing`, `snes.header-truncated`, `snes.header-ambiguous`, `snes.mapping-unsupported`, `snes.mapping-profile-mismatch`, `snes.reset-vector-invalid`, `snes.checksum-invalid` |
| `cartridge` | `snes.cartridge-unsupported`, `snes.sram-unsupported`, `snes.sram-type-mismatch` |
| `content-size` | `snes.null-content`, `snes.size-too-small`, `snes.size-over-cap`, `snes.declared-size-invalid`, `snes.declared-size-mismatch` |

The class is coarser than the reason on purpose: two different region reasons
(`snes.region-ambiguous` and `snes.region-not-ntsc`) share the `region` class, which proves the class is not
the reason. An accepted load prints `class=none reason=none`.

## Stages

`stage` is the farthest stage actually observed, in this order:

| stage | definition |
|-------|------------|
| `refused-at-load` | `superfriendo_load` returned `SUPERFRIENDO_UNSUPPORTED`; the machine was never advanced. |
| `loaded` | `superfriendo_load` returned `SUPERFRIENDO_OK` and no advance was made (`--advance 0`). |
| `rendered` | an advance completed at least one frame (`progress.frames > 0`). |

The stage control changes only the advance: the same accepted image prints `loaded` with `--advance 0` and
`rendered` with the default advance.

## Admission provenance

`mapping`, `region` and `size` are **source words**, not the descriptor's effective mapping id or byte counts: each
says how that attribute was established for this admission.

| source word | meaning |
|-------------|---------|
| `declared` | the content declared the attribute and the admission read it from the content |
| `inferred` | the admission established the attribute by a documented inference because the content did not declare it unambiguously |
| `inferred-ntsc` | the region-specific form of `inferred`: the source did not fix the video system, so the admission assumed NTSC |
| `none` | the attribute was not established, or no descriptor exists because the load was refused |

Mapping and size are still declared; region may now be declared (`0x00`, `0x01`, `0x0D`, `0x0F`) or inferred
(`0x0E`, `0x10`, `0xFF`, which admit with an NTSC assumption). An inferred region prints the region-specific word
`inferred-ntsc`, while mapping and size keep `inferred`; a declared region prints `declared`.

`admitted` is a checked derived summary of the three source words, never an unchecked duplicate:

- `declared` iff `mapping`, `region` and `size` are all `declared`;
- `inferred` iff any of the three is `inferred`;
- `none` iff the content was refused at load and no descriptor exists.

The sweep asserts `admitted == OR(mapping, region, size)` on every emitted line, so a line that prints
`admitted=declared` while a source is `none`, or `admitted=none` while a source is `declared` or `inferred`, fails
with `admission.admitted-fold`.

`fallback` is a closed set: `none`, or an ordered comma-joined subset of `ntsc-assumed`, `mapping-inferred`,
`header-inferred`, `mirrored`, `checksum-mismatch` and `copier-stripped`. Only `ntsc-assumed`, `mirrored` and
`copier-stripped` are emitted today; the other three stay reserved for later phases. An inferred region emits
`ntsc-assumed`; `mirrored` means the mapped span exceeds the source span (`mapped_bytes != source_bytes`); and
`copier-stripped` means the file is 512 bytes longer than the stripped content. A line with none of these emits
`none`. Later phases add values, never fields.

A refusal carries no descriptor and prints the fixed tail
`admitted=none fallback=none mapping=none region=none size=none`, so a later refusal-to-admission flip changes values,
not line shape.

## Running it

```
superfriendo-admit --content PATH [--profile ID] [--advance N]
```

`--advance N` makes up to `N` calls of 1364 master clocks (one candidate scanline); the default is 1024 and
`0` means no advance. The tool exits 0 when it printed a report, 1 on an unclassified refusal or a facade
failure, and 2 on usage or a read failure.

Without `--profile`, the tool mirrors the adapter rule in `libretro/superfriendo_libretro.c` without changing
it: the battery profile `s0-ntsc-lorom-sram` is chosen only when the input is longer than `0x7FD6` and byte
`0x7FD6` is `0x02`; every other input uses `s0-ntsc-lorom`.

The required check runs it over the seven ledger-pinned generated images under
`fixtures/s0-source/run-a` and three one-byte mutations of the pass image, all in a task-owned `mktemp`
directory: `0x7FD5 = 0x00` (header missing), `0x7FD6 = 0x01` (unsupported cartridge) and `0x7FD9 = 0x02`
(region not NTSC). The generated set includes `diag-s0-region-0d.sfc` (header region byte `0x0D`, a declared
NTSC code above `0x01`, admitted as `region=declared`) and `diag-s0-region-ff.sfc` (header region byte
`0xFF`, admitted as `region=inferred-ntsc fallback=ntsc-assumed`); `diag-s0-region-ambiguous.sfc` is regenerated
with region byte `0x12` and a consistent checksum/complement pair. The `region` class keeps two representatives
after `0xFF` changes class: the `0x02` mutation (`snes.region-not-ntsc`) and the regenerated `0x12` image
(`snes.region-ambiguous`). `diag-s0-copier.sfc` (32 KiB + a 512-byte copier prefix) is now admitted with
`fallback=copier-stripped`, and `diag-s0-nonpow2.sfc` (32769 bytes, a two-power sum) refuses
`class=content-size reason=snes.declared-size-mismatch` against the next power of two.

## Privacy

The tool reads only the file named by `--content`, keeps a bounded copy, prints no path and writes nothing.
The repository check never reads an owner ROM, save, path or capture; the same tool can be pointed at a
private collection by the owner without the repository storing anything. This row is model-level admission
evidence only.
