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
| `header` | `snes.header-missing`, `snes.header-truncated`, `snes.header-ambiguous`, `snes.mapping-unsupported`, `snes.mapping-profile-mismatch`, `snes.reset-vector-invalid` |
| `cartridge` | `snes.cartridge-unsupported`, `snes.sram-unsupported`, `snes.sram-type-mismatch` |
| `content-size` | `snes.null-content`, `snes.size-too-small`, `snes.size-over-cap`, `snes.declared-size-invalid`, `snes.declared-size-mismatch` |

The class is coarser than the reason on purpose: two different region reasons
(`snes.region-ambiguous` and `snes.region-not-ntsc`) share the `region` class, which proves the class is not
the reason. An accepted load prints `class=none reason=none`.

A chip cartridge header at `0x7FC0` or `0xFFC0` (an S-DD1, SA-1 or SPC7110 map mode, a chipset byte of the same family, a sane size code and reset
vector and a consistent checksum pair; `docs/cart-map-sources.md` row 18) is refused `snes.mapping-unsupported` by both profiles where the profile's own
map byte does not declare one of its map modes. This is a refusal, not chip support.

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
| `inferred-lorom` | the mapping-specific form of `inferred`: the content had no header, exactly one mapping candidate qualified, and it is LoROM |
| `inferred-hirom` | the mapping-specific form of `inferred`: the content had no header, exactly one mapping candidate qualified, and it is HiROM |
| `inferred-ntsc` | the region-specific form of `inferred`: the source did not fix the video system, so the admission assumed NTSC |
| `none` | the attribute was not established, or no descriptor exists because the load was refused |

Mapping and size are still declared on an ordinary admission; region may be declared (`0x00`, `0x01`, `0x0D`,
`0x0F`) or inferred (`0x0E`, `0x10`, `0xFF`, which admit with an NTSC assumption). An inferred region prints the
region-specific word `inferred-ntsc`, while size keeps `inferred`; a declared region prints `declared`. A headerless
image that admits by inference records all three sources as inferred (an absent header carries no region or size
field either): the mapping prints `inferred-lorom` or `inferred-hirom` and the region and size print
`inferred-ntsc` and `inferred`.

`admitted` is a checked derived summary of the three source words, never an unchecked duplicate:

- `declared` iff `mapping`, `region` and `size` are all `declared`;
- `inferred` iff any of the three is `inferred`;
- `none` iff the content was refused at load and no descriptor exists.

The sweep asserts `admitted == OR(mapping, region, size)` on every emitted line, so a line that prints
`admitted=declared` while a source is `none`, or `admitted=none` while a source is `declared` or `inferred`, fails
with `admission.admitted-fold`.

`fallback` is a closed set: `none`, or an ordered comma-joined subset of `ntsc-assumed`, `mapping-inferred`,
`header-inferred`, `mirrored`, `checksum-mismatch` and `copier-stripped`. All six are emitted today. An inferred
region emits `ntsc-assumed`; an inferred mapping emits `mapping-inferred` and `header-inferred` (a headerless
admission has no header, so both the mapping and the header are inferred); `mirrored` means the mapped span exceeds
the source span (`mapped_bytes != source_bytes`); `checksum-mismatch` means a declared header's consistent pair does
not match the folded byte sum, and it is never emitted on a headerless admission (the marker is not applicable); and
`copier-stripped` means the file is 512 bytes longer than the stripped content. A line with none of these emits
`none`. Later phases add values, never fields.

A refusal carries no descriptor and prints the fixed tail
`admitted=none fallback=none mapping=none region=none size=none`, so a later refusal-to-admission flip changes values,
not line shape.

## Checksum marker

A declared header's complement/checksum pair is metadata (Phase 56, HEADER-01), never a content gate. It has three
states, and none of them is a refusal:

| state | condition | line effect |
|-------|-----------|-------------|
| `verified` | the pair is consistent (`complement ^ checksum == 0xFFFF`), neither field is `0x0000`/`0xFFFF`, and the folded byte sum over the normalized `next_pow2` view equals the declared checksum | no fallback word |
| `mismatch` | the pair is consistent and non-degenerate but the folded sum differs | `fallback=checksum-mismatch` |
| `absent` | the pair is inconsistent or a field is `0x0000`/`0xFFFF` | no fallback word; the header is still present |

A headerless inferred admission records the checksum marker as absent/not applicable: an absent header carries no pair, so
`checksum-mismatch` is never emitted on it. A truncated prefix is visible only through the `mismatch` marker (the folded
sum covers the stripped content and the declared size is not re-derived from it), never through a refusal.

## Running it

```
superfriendo-admit --content PATH [--profile ID] [--advance N]
```

`--advance N` makes up to `N` calls of 1364 master clocks (one candidate scanline); the default is 1024 and
`0` means no advance. The tool exits 0 when it printed a report, 1 on an unclassified refusal or a facade
failure, and 2 on usage or a read failure.

Without `--profile`, the tool uses the same profile rule as the adapter in `libretro/superfriendo_libretro.c`: the
battery profile `s0-ntsc-lorom-sram` is chosen only when the input is longer than `0x7FD6` and byte `0x7FD6` is
`0x02`; every other input uses `s0-ntsc-lorom`. Both sites carry one identical marked `profile_for` body, and the
required check `checks/profile-rule-cross-check.sh` extracts both bodies and requires identical answers over a
fixture set (with a control that mutates one copy and requires the disagreement to be detected); no public function
is added.

The required check runs it over the seven ledger-pinned generated S0 images under
`fixtures/s0-source/run-a`, four one-byte mutations of the pass image, the three ledger-pinned size images under
`fixtures/size-source/run-a`, a zero-filled 32 KiB image and a sparse over-cap file, all in a task-owned `mktemp`
directory: `0x7FD5 = 0x00` (headerless, admitted as `mapping=inferred-lorom` because exactly one mapping candidate
qualifies), `0x7FD6 = 0x01` (unsupported cartridge), `0x7FD9 = 0x02` (region not NTSC) and the title byte at
`0x7FC0 = 0x00` (declared header, folded sum mismatch). The zero-filled image has no reset vector at or above
`0x8000` for either mapping, so neither candidate qualifies and it refuses `class=header reason=snes.header-missing`.
The generated S0 set
includes `diag-s0-region-0d.sfc` (header region byte `0x0D`, a declared NTSC code above `0x01`, admitted as
`region=declared`) and `diag-s0-region-ff.sfc` (header region byte `0xFF`, admitted as
`region=inferred-ntsc fallback=ntsc-assumed`); `diag-s0-region-ambiguous.sfc` is regenerated with region byte `0x12`
and a consistent checksum/complement pair. The `region` class keeps two representatives after `0xFF` changes class:
the `0x02` mutation (`snes.region-not-ntsc`) and the regenerated `0x12` image (`snes.region-ambiguous`).
`diag-s0-copier.sfc` (32 KiB + a 512-byte copier prefix) is admitted with `fallback=copier-stripped`, and
`diag-s0-nonpow2.sfc` (32769 bytes, a two-power sum) refuses `class=content-size reason=snes.declared-size-mismatch`
against the next power of two.

The size images prove the two-part mapping and the shape refusal, not just the load: `diag-size-3m.sfc` (0x300000, a
two-power sum) is admitted with `fallback=mirrored` and its guest reads tags through the bus; `diag-size-3m-copier.sfc`
(0x300200) is admitted with `fallback=mirrored,copier-stripped` through the stripped view; and `diag-size-shape.sfc`
(0x380000, three powers) refuses `class=size reason=snes.size-unsupported-shape`. A sparse 4194305-byte file
(`dd if=/dev/zero of=overcap.sfc bs=1 count=0 seek=4194305`) prints `class=content-size reason=snes.size-over-cap`
with exit 0. The tool classifies by file length before reading: for an over-cap file it reads at most `min(length,
0x7FD7)` bytes for the profile byte and never allocates or reads the claimed length, so a buffer smaller than the
claimed size is never passed to the facade. `mirrored` and `copier-stripped` are the two size-and-mapping fallback
values already named in the closed set above; they are emitted today.

Copier-prefix profile limitation: the tool keeps the adapter rule at file byte `0x7FD6` on the original file. For a
copier-prefixed image that byte lies 512 bytes before the stripped header, so a copier-prefixed battery image is not
classified by its header type in this phase; the size and S0 copier fixtures are non-battery, so the expected lines
are unaffected. The 4 MiB cap is applied to the file length before the strip, so a 4 MiB + 512 copier-prefixed
image is over-cap and refuses `snes.size-over-cap`; its byte at `0x7FD6` is a prefix byte, which
does not affect that refusal.

## Privacy

The tool reads only the file named by `--content`, keeps a bounded copy, prints no path and writes nothing.
The repository check never reads an owner ROM, save, path or capture; the same tool can be pointed at a
private collection by the owner without the repository storing anything. This row is model-level admission
evidence only.
