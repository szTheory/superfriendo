/*
 * xkq.h - experimental C facade of the emulator core.
 *
 * This header is experimental (EXPERIMENTAL). There is no ABI promise and no API version: names, signatures and
 * behaviour may change in any commit. Every identifier here derives from the
 * registered prefix in docs/identifiers.tsv. The available profiles are the
 * original toy `diag-l0`, experimental `s0-ntsc-lorom`, experimental `s0-ntsc-hirom`,
 * and experimental battery `s0-ntsc-lorom-sram` (core, facade and Libretro consumer only,
 * no profile record, not confirmed by the owner gate G4, no ABI
 * promise); none establishes a hardware-accuracy or compatibility claim.
 *
 * BEHAVIOURAL CONTRACT (this comment block is the contract; tests assert it)
 *
 * Types. Fixed-width types only; no size_t, no pointer-sized fields in any
 * descriptor. The machine is opaque.
 *
 * Status. Every entry point except xkq_status_name returns an xkq_status:
 *   XKQ_OK                 success.
 *   XKQ_INVALID_ARGUMENT   the call is malformed: a required pointer is NULL, a value
 *                          is out of range, a buffer rule is broken, an input event
 *                          is out of order. The machine is unchanged.
 *   XKQ_UNSUPPORTED        the call is well formed but the profile refuses the
 *                          request (unknown profile id, content the profile does not
 *                          accept). A static refusal id names the cause.
 *   XKQ_BUFFER_TOO_SMALL   the caller buffer is smaller than *needed.
 *   XKQ_RESOURCE_EXHAUSTED an allocator hook returned NULL (or a pointer that is not
 *                          16-byte aligned) or the input queue (16 events) is full.
 *   XKQ_BAD_STATE          the call is not valid in the current lifecycle state.
 * On any failure every out-parameter is left untouched, except `*needed` where the
 * buffer rules below say it is written, and `*refusal_id` on a refusal.
 *
 * Refusals. Where a call has a `refusal_id` out-parameter, an UNSUPPORTED result
 * stores a static, NUL-terminated, never-owned, never-freed string there (for example
 * "profile.unsupported", "content.size"). On success `*refusal_id` is set to NULL.
 * `refusal_id` itself may be NULL, in which case nothing is stored.
 *
 * Ownership. The caller owns every buffer it passes in. `bytes` given to xkq_load is
 * borrowed for the duration of the call only; the machine keeps its own copy. The
 * machine-owned mutable SRAM pointer returned by xkq_sram_view is the only exception:
 * the host serializes access and stays within the returned extent. A successful
 * xkq_load or xkq_destroy ends that borrow; a refused load preserves it. xkq_destroy
 * releases everything the machine allocated.
 *
 * Allocator. There is no default: xkq_create requires both hooks. `alloc` returns
 * memory aligned to at least 16 bytes or NULL; `free` receives the pointer and the
 * same byte count that was requested (so arena allocators work). There is no realloc.
 * The hooks must not re-enter the machine and are the only callbacks the machine
 * ever makes. The machine allocates ONLY inside xkq_create (one block) and xkq_load
 * (one block for the content copy); xkq_advance, xkq_set_input and the read calls
 * never call a hook.
 *
 * Lifecycle. create -> load -> (set_input | advance | read)* -> destroy, and load may
 * be called again on a loaded machine (it replaces the content and powers on again).
 * The host serializes all calls on one instance; different instances are independent.
 *   xkq_create    validates the profile id, allocates, initialises. An unknown profile
 *                 is UNSUPPORTED with refusal "profile.unsupported" and `*out` is left
 *                 untouched. "diag-l0", "s0-ntsc-lorom", "s0-ntsc-hirom" and "s0-ntsc-lorom-sram" are accepted;
 *                 the HiROM profile loads only a profile-bound HiROM image (map byte 0x21 or
 *                 0x31, header at 0xFFC0, 64 KiB to 4 MiB, no cartridge RAM) and a HiROM machine
 *                 has no snapshot. The battery profile "s0-ntsc-lorom-sram" loads a LoROM image whose header
 *                 carries cartridge type 0x00 with RAM size byte 0, or type 0x02 with RAM size byte 1 to 5
 *                 (2 to 32 KiB), and is consumed by the core, facade and Libretro adapter (not a confirmed profile); see the Battery SRAM
 *                 paragraph.
 *   xkq_destroy   `xkq_destroy(NULL)` is INVALID_ARGUMENT; `xkq_destroy(&p)` with
 *                 `p == NULL` is an OK no-op; otherwise it frees and sets `*owned` to
 *                 NULL.
 *   xkq_load      order: validate the borrowed bytes, allocate the copy, copy, swap
 *                 the pointer, free the previous copy, power on from `seed`. Nothing
 *                 observable changes before the swap, so a refused load (and a load
 *                 that fails to allocate) leaves the session exactly as it was; a
 *                 refused load on an unloaded machine leaves it unloaded. L0 accepts
 *                 its existing 32-byte toy image; S0 accepts a validated LoROM and
 *                 keeps an owned copy outside serializable core state. Power-on is a
 *                 pure function of content and `seed`; there is no default seed or host entropy.
 *   xkq_set_input before load is BAD_STATE. L0 events use tick timestamps; S0
 *                 events use absolute master-clock timestamps. Both use port 0
 *                 and a 16-event pending queue. L0 state is at most 0xFFFF and
 *                 timestamps must strictly increase. S0 state is a 12-bit
 *                 active-high standard-pad mask and timestamps may be equal
 *                 (insertion order is preserved); neither machine accepts an
 *                 event earlier than current progress.ticks. The 17th pending
 *                 event is RESOURCE_EXHAUSTED. S0 host bits 0..11 are
 *                 B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R; manual serial
 *                 emits them in that order, then the four reserved zero bits
 *                 and the separate attached-pad status bit. Auto registers map
 *                 host bits 0..7 in reverse order to $4219 D7..D0 and bits
 *                 8..11 in reverse order to $4218 D7..D4; $4218 D3..D0 is the
 *                 reserved signature. `progress.events_applied` is the
 *                 cumulative number of events whose timestamps have been
 *                 reached, not the number merely accepted by xkq_set_input.
 *   xkq_advance   before load is BAD_STATE. L0 `units` is 1..64 ticks. S0 `units` is
 *                 1..XKQ_S0_MAX_ADVANCE master clocks, added to the current clock;
 *                 targets above 2^62 are rejected before the call changes state. An S0
 *                 instruction may finish past its requested target. An S0 advance returns
 *                 at its target or after at most one completed frame, whichever comes first;
 *                 `progress.frames` is the monotone completed-frame count.
 *
 * Outputs are pull and copy-out. xkq_read_video and xkq_read_audio describe the last
 * successful xkq_advance, are idempotent (reading twice yields identical bytes), and
 * do not change the machine. Before the first advance after load both are BAD_STATE;
 * xkq_read_video is also BAD_STATE when the last advance completed no frame.
 * Buffer rules (both reads): `m`, `desc` and `needed` must be non-NULL. `buf == NULL`
 * with `capacity == 0` is a size query: it returns OK, fills `desc`, and writes the
 * byte count to `*needed`. `buf == NULL` with `capacity > 0` is INVALID_ARGUMENT.
 * `capacity` smaller than the byte count is BUFFER_TOO_SMALL: only `*needed` is
 * written, `desc` and `buf` are untouched. Otherwise the bytes are written, `desc` is
 * filled and `*needed` is the byte count. Descriptors are zeroed before they are
 * filled, so no padding or stale value reaches a hash. All multi-byte values in
 * buffers are little-endian.
 *
 * Video. `width` and `height` count pixels; `stride` is row bytes; format 1 is one
 * little-endian 15-bit pixel per two bytes. `field=0` means the non-interlaced
 * candidate field. `region` is `XKQ_VIDEO_REGION_NONE` (0) for L0 and
 * `XKQ_VIDEO_REGION_NTSC` (1) for the candidate S0 profile. S0 `time_consumed` is
 * the actual master-clock interval between completed frame boundaries, including
 * the initial partial interval from power-on; it is not the requested advance length.
 *
 * Progress. xkq_progress is eight uint64_t fields. For L0, scratch_lo and scratch_hi
 * derive from the power-on seed (policy "l0-splitmix64-v0"), and time_consumed is
 * ticks consumed by the last advance. For S0, ticks is the actual master-clock count,
 * time_consumed is actual master clocks consumed (including instruction overshoot),
 * and L0-only counters are zero until their S0 device counterparts exist. S0
 * `time_consumed` is the actual delta for the last advance, including instruction
 * overshoot; it can therefore differ from the frame descriptor's boundary interval.
 *
 * Guest report. xkq_read_report is available only for S0; L0 returns UNSUPPORTED.
 * It copies the guest-owned 16-byte WRAM block at $7E:1F00: version:u8, verdict:u16le,
 * failure_bits:u16le, manual_input:u16le, auto_input:u16le, event_flags:u16le,
 * nmi_count:u16le, irq_count:u16le, and ppu_tile_result:u8 (bit 0 means the guest
 * completed and checked its DMA-backed PPU upload). The host never writes a
 * verdict into WRAM. Its size-query, capacity, null and untouched-output rules match
 * the audio/video reads. Video stays BAD_STATE until an S0 frame is published; S0 audio
 * reads after an advance return the raw S16LE stereo samples the integrated SPC700/S-DSP model produced
 * since the last advance, at the native 32 kHz rate, rate untouched; the sample count follows the
 * candidate rational sample clock, including valid zero-sample chunks. Without guest APU traffic the
 * chunk is all zero (repeatable). The DSP interpolation is an original B-spline, not the hardware gaussian
 * table, and the boot routine is a clean-room original, not the Nintendo IPL. This is not a hardware
 * audio-accuracy claim.
 *
 * Battery SRAM (experimental; file format id xkq-sram-v1, no cross-version promise; profile "s0-ntsc-lorom-sram" only, core,
 * facade and Libretro consumer, not a G4-confirmed profile, no profile record). The host owns the save file and the core does no IO. Host flow:
 * create, load, optionally import before the first advance, advance, export at any boundary, destroy; a later boot creates,
 * loads with a new seed and imports the file it kept. xkq_sram_export(m, buf, capacity, needed) writes 48 + N + 4 bytes
 * (N is the cartridge RAM size, 2100 for 2 KiB and 32820 for 32 KiB): `m` and `needed` must be non-NULL, `buf == NULL` with
 * `capacity > 0` is INVALID_ARGUMENT, L0 is UNSUPPORTED, before load is BAD_STATE, a cartridge without battery RAM is
 * UNSUPPORTED, `buf == NULL` with `capacity == 0` is a size query (OK, `*needed` set), a smaller capacity is
 * BUFFER_TOO_SMALL with only `*needed` written; it is idempotent, never allocates and never calls a hook. The layout is
 * little endian: magic 58 4B 51 42, version byte 1, three zero bytes, u32 header length 48, 24 bytes of NUL padded profile
 * id, u32 RAM size, u32 CRC-32C of the loaded cartridge bytes, u32 reserved zero, N payload bytes, u32 CRC-32C trailer over
 * every earlier byte. xkq_sram_view(m, bytes, size) returns the mutable inline SRAM span for a loaded battery cartridge;
 * all arguments are required, non-S0 is UNSUPPORTED, pre-load S0 is BAD_STATE, and a loaded cartridge without eligible
 * SRAM is UNSUPPORTED. Failures leave both outputs untouched. It allocates nothing and calls no hooks. The returned pointer
 * is borrowed machine storage: serialize host access, stay within `*size`, and treat successful xkq_load or destroy as the
 * end of the borrow; a failed load preserves it. This is raw cartridge RAM only, not framed data or save-file IO.
 * xkq_sram_import(m, bytes, size, refusal_id) is allowed only after load and only while no time has been
 * consumed: before load is BAD_STATE, L0 or a cartridge without battery RAM is UNSUPPORTED with `sram.unsupported`, after
 * the first advance it is BAD_STATE (`*refusal_id` untouched); a refused file is UNSUPPORTED with a static id and the
 * machine untouched (order: sram.length, sram.crc, sram.magic, sram.version, sram.header, sram.profile, sram.size,
 * sram.content, sram.reserved); success is OK with `*refusal_id` NULL. Blank cartridge RAM reads as zero by model
 * convention. The placement is a model convention (weakly sourced): LoROM banks $70-$7D and $F0-$FF, offsets $0000-$7FFF,
 * the same bytes in every bank, no copy at $8000-$FFFF, no write protection, no reset modelling. A snapshot is refused
 * for a battery-profile machine (xkq_snapshot UNSUPPORTED before any size query; xkq_restore `snapshot.sram-unsupported`),
 * so a battery file is restored with xkq_sram_import and never with a snapshot. CRC-32C detects accidental damage only:
 * it is forgeable and is not an identity or integrity guarantee, and the content CRC is not a binding to a cartridge.
 *
 * Snapshot (experimental; the format id is xkq-save-v1 and there is no cross-version promise). xkq_snapshot serializes
 * a loaded S0 machine into a caller-supplied buffer of XKQ_S0_SNAPSHOT_BYTES bytes (a 64-byte header, the machine
 * state payload, a 4-byte CRC-32C trailer; the layout is documented in c/core/sys.h). `m` and `needed` must be non-NULL.
 * `buf == NULL` with `capacity == 0` is a size query: OK, `*needed` set, nothing else touched. `buf == NULL` with
 * `capacity > 0` is INVALID_ARGUMENT. A `capacity` below the size is BUFFER_TOO_SMALL with only `*needed` written.
 * It is idempotent, never allocates and never calls an allocator hook. L0 is UNSUPPORTED; before load is BAD_STATE; a
 * machine that holds a core fault is UNSUPPORTED (the core refuses it as `snapshot.fault`; xkq_snapshot has no refusal_id
 * out-parameter, so the status is the whole answer). A loaded `s0-ntsc-hirom` machine is UNSUPPORTED for xkq_snapshot
 * (before any size query, `*needed` untouched) and for xkq_restore (`*refusal_id` is `snapshot.profile`). A snapshot is taken and restored at an advance boundary only. xkq_restore applies a snapshot to an `xkq_create`d and `xkq_load`ed
 * S0 machine that holds the SAME content (BAD_STATE before load, INVALID_ARGUMENT for a NULL argument, UNSUPPORTED with
 * `*refusal_id` set to a static `snapshot.*` string for L0 (`snapshot.profile`) or any refused snapshot). A refused
 * restore leaves the machine untouched. On success `*progress_out` carries ticks, frames, events_applied and
 * audio_samples_total of the restored state and `time_consumed` equal to the last advance of the snapshotted machine
 * (latch_xor and scratch are zero); on failure every output except `*refusal_id` is untouched. The restore refuses
 * every snapshot the checks below do not accept, but the CRC-32C only detects accidental damage: it is trivially
 * forgeable and is not an identity or integrity guarantee, and the content CRC in the header is not a binding to the
 * cartridge. The trace ring, the test-only sync policy and per-line render scratch are not part of a snapshot; a restore
 * resets them to their power-on values. A restore range checks every serialized field
 * that a consumer indexes, loops over, divides by or branches on, replays the scheduler's own consistency conditions at the
 * snapshot clock, requires the event cursor and audio clock to equal the clock and no line to be pending (the state of an advance
 * boundary), refuses fault != 0 and pins_emx != 0 (`snapshot.fault`), and validates the facade-only scalars (advanced is 1 exactly
 * when the clock is above 0, last_audio_samples is at most 8192 and at most the samples produced, last_master_delta is at most the
 * clock; `snapshot.facade`). Refusal ids: snapshot.magic, .version, .length, .trailing, .crc, .profile, .content, .reserved,
 * .field, .fault, .facade. This is a validity check, not a claim of hardware accuracy or compatibility.
 */
#ifndef XKQ_XKQ_H
#define XKQ_XKQ_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XKQ_SUPPORTED_PROFILES "diag-l0,s0-ntsc-lorom,s0-ntsc-hirom,s0-ntsc-lorom-sram"

/* Provisional S0 facade limits and guest-authored report size. */
#define XKQ_S0_MAX_ADVANCE 4194304u
#define XKQ_S0_MAX_CONTENT_BYTES 4194304u
#define XKQ_S0_REPORT_BYTES 16u
#define XKQ_S0_REPORT_VERSION 1u
#define XKQ_S0_WRAM_BYTES 131072u
#define XKQ_S0_AUDIO_RATE_HZ 32000u
/* Bytes of an S0 snapshot: 64 header + 528408 payload + 4 trailer (experimental format xkq-save-v1). */
#define XKQ_S0_SNAPSHOT_BYTES 528476u

typedef int32_t xkq_status;
#define XKQ_OK 0
#define XKQ_INVALID_ARGUMENT 1
#define XKQ_UNSUPPORTED 2
#define XKQ_BUFFER_TOO_SMALL 3
#define XKQ_RESOURCE_EXHAUSTED 4
#define XKQ_BAD_STATE 5

/* Video format 1: 15-bit colour, one uint16_t per pixel, little-endian. */
#define XKQ_VIDEO_FORMAT_15BIT_LE 1
/* The current S0 output path exposes a single non-interlaced field. */
#define XKQ_VIDEO_FIELD_NONINTERLACED 0
/* Region descriptor values: L0 is region-less; S0 currently selects a candidate NTSC profile. */
#define XKQ_VIDEO_REGION_NONE 0
#define XKQ_VIDEO_REGION_NTSC 1
/* Audio format 1: signed 16-bit little-endian, interleaved stereo (L then R). */
#define XKQ_AUDIO_FORMAT_S16LE_STEREO 1

typedef struct xkq_machine xkq_machine;

typedef struct xkq_allocator {
  void *ctx;
  void *(*alloc)(void *ctx, uint32_t bytes);
  void (*free)(void *ctx, void *ptr, uint32_t bytes);
} xkq_allocator;

typedef struct xkq_progress {
  uint64_t ticks;
  uint64_t frames;
  uint64_t events_applied;
  uint64_t latch_xor;
  uint64_t scratch_lo;
  uint64_t scratch_hi;
  uint64_t audio_samples_total;
  uint64_t time_consumed;
} xkq_progress;

typedef struct xkq_video_desc {
  uint32_t width;
  uint32_t height;
  uint32_t format;
  uint32_t stride; /* bytes per row */
  uint32_t field;
  uint32_t region; /* XKQ_VIDEO_REGION_*; replaces the experimental reserved slot */
  uint64_t time_consumed; /* actual clocks in this output interval */
} xkq_video_desc;

typedef struct xkq_audio_desc {
  uint32_t rate;
  uint32_t channels;
  uint32_t format;
  uint32_t samples; /* sample frames (one L and one R value each) */
  uint64_t time_consumed;
} xkq_audio_desc;

xkq_status xkq_create(const char *profile_id, const xkq_allocator *alloc, xkq_machine **out,
                      const char **refusal_id);
xkq_status xkq_destroy(xkq_machine **owned);
xkq_status xkq_load(xkq_machine *m, const uint8_t *bytes, uint32_t size, uint64_t seed,
                    const char **refusal_id);
xkq_status xkq_set_input(xkq_machine *m, uint32_t port, uint32_t state, uint64_t at);
xkq_status xkq_advance(xkq_machine *m, uint64_t units, xkq_progress *out);
xkq_status xkq_read_video(const xkq_machine *m, xkq_video_desc *desc, uint8_t *buf,
                          uint32_t capacity, uint32_t *needed);
xkq_status xkq_read_audio(const xkq_machine *m, xkq_audio_desc *desc, uint8_t *buf,
                          uint32_t capacity, uint32_t *needed);
xkq_status xkq_read_report(const xkq_machine *m, uint8_t *buf, uint32_t capacity,
                           uint32_t *needed);
/* S0 observation read of guest work RAM (observation only, never a write): copies `length` bytes
 * starting at WRAM offset `offset` ($7E:0000 is offset 0, $7F:0000 is 0x10000) into `buf`. NULL
 * `buf`, zero `length`, or offset+length beyond XKQ_S0_WRAM_BYTES is XKQ_INVALID_ARGUMENT with the
 * buffer untouched; before load it is BAD_STATE; L0 returns UNSUPPORTED. */
xkq_status xkq_read_wram(const xkq_machine *m, uint32_t offset, uint8_t *buf, uint32_t length);
/* Experimental snapshot pair; see the Snapshot paragraph of the contract above. */
xkq_status xkq_snapshot(const xkq_machine *m, uint8_t *buf, uint32_t capacity, uint32_t *needed);
xkq_status xkq_restore(xkq_machine *m, const uint8_t *bytes, uint32_t size, const char **refusal_id,
                       xkq_progress *progress_out);
/* Experimental battery SRAM pair; see the Battery SRAM paragraph of the contract above. */
xkq_status xkq_sram_export(const xkq_machine *m, uint8_t *buf, uint32_t capacity, uint32_t *needed);
xkq_status xkq_sram_import(xkq_machine *m, const uint8_t *bytes, uint32_t size, const char **refusal_id);
/* Raw mutable borrow of an eligible loaded battery cartridge's inline SRAM. Failure leaves both outputs untouched. */
xkq_status xkq_sram_view(xkq_machine *m, uint8_t **bytes, uint32_t *size);
/* Experimental read-only trace access (plan 11-06; the trace file format is xkq-trace-v0). The S0 core keeps a ring of the last 32
 * bus records (24 bytes each, c/core/sys.h `xkq_core_trace`); `xkq_trace_record` is the same record. Ordinal 0 is the first bus
 * cycle since the machine was powered on or last loaded; a restore resets the counters (the ring is not part of a snapshot).
 * xkq_trace_count writes the records appended so far and the bytes general DMA has moved so far (both cumulative, both 0 after
 * load); xkq_trace_read copies the record of one ordinal and succeeds only while that ordinal is still retained (the last 32
 * appended); otherwise it is INVALID_ARGUMENT and `out` is untouched. `records`, `dma_bytes` and `out` must be non-NULL
 * (INVALID_ARGUMENT, nothing written). L0 is UNSUPPORTED; before load is BAD_STATE. Neither call changes the machine, allocates
 * or calls an allocator hook, so an advance with and without tracing is the same execution. One advance is not one instruction
 * (a DMA byte, a block-move byte, a WAI cycle and a frame boundary each end a call); the records are bus cycles of the model,
 * not a hardware measurement. */
typedef struct xkq_trace_record {
  uint64_t t_start; /* master clock at which the cycle started */
  uint32_t w0;      /* addr24 | pins8 << 24, pins in the vector letter order (bit0 VDA, 1 VPA, 2 VPB, 3 write, 4 e, 5 m, 6 x, 7 MLB) */
  uint32_t w1;      /* value | has_value << 8 | driven << 16 | latch source << 24 */
  uint32_t cost;    /* master clocks the access cost */
  uint32_t stall;   /* master clocks the CPU was held before the cycle */
} xkq_trace_record;

xkq_status xkq_trace_count(const xkq_machine *m, uint64_t *records, uint64_t *dma_bytes);
xkq_status xkq_trace_read(const xkq_machine *m, uint64_t ordinal, xkq_trace_record *out);
/* First-fault provenance (experimental, Phase 31). A core fault is sticky and keeps its last assignment; this read
 * reports the FIRST transition from no fault (XKQ_FAULT_NONE) so the first fault can be explained. `code` is that first
 * fault's code (XKQ_FAULT_*); `stage` is the subsystem that raised it (XKQ_FAULT_STAGE_*); `pc` and `pbr` are the live CPU
 * registers at assignment; `opcode` is the last fetched opcode byte (0 when no instruction was in flight); `clock` is the
 * master clock at assignment. When no fault has occurred the record is all zero. `out` must be non-NULL (INVALID_ARGUMENT,
 * nothing written); L0 is UNSUPPORTED; before load is BAD_STATE. The call changes no state, allocates nothing and calls no
 * allocator hook. The record is never serialized: it is not part of a snapshot and is zeroed by init, by register recovery
 * and by xkq_restore. It is a property of the model, not a hardware measurement. */
#define XKQ_FAULT_NONE 0u
#define XKQ_FAULT_UNIMPLEMENTED 1u
#define XKQ_FAULT_INVARIANT 2u
#define XKQ_FAULT_TIME_RANGE 3u
#define XKQ_FAULT_STAGE_NONE 0u
#define XKQ_FAULT_STAGE_CPU_DECODE 1u
#define XKQ_FAULT_STAGE_CPU_UNIMPLEMENTED 2u
#define XKQ_FAULT_STAGE_CPU_INVARIANT 3u
#define XKQ_FAULT_STAGE_SCHED 4u
#define XKQ_FAULT_STAGE_BUS 5u
#define XKQ_FAULT_STAGE_EVENT 6u
#define XKQ_FAULT_STAGE_DMA 7u
typedef struct xkq_fault_info {
  uint32_t code;   /* XKQ_FAULT_* of the first fault */
  uint32_t stage;  /* XKQ_FAULT_STAGE_* of the first fault */
  uint32_t pc;     /* program counter at assignment */
  uint32_t pbr;    /* program bank at assignment */
  uint32_t opcode; /* last fetched opcode byte, 0 when none was in flight */
  uint64_t clock;  /* master clock at assignment */
} xkq_fault_info;

xkq_status xkq_read_fault(const xkq_machine *m, xkq_fault_info *out);
const char *xkq_status_name(xkq_status s);

#ifdef __cplusplus
}
#endif

#endif /* XKQ_XKQ_H */
