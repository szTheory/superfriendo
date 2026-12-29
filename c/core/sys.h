/*
 * sys.h - host-free core of the 65C816 machine: the bus half (plan 02-01). The state block, the pin
 * and pack macros, the status codes, the exported prototypes and the debug API of the core live here.
 * Nothing in include/superfriendo/superfriendo.h or the facade refers to this file (reconciliation H1: Phase 2 changes
 * nothing user-visible).
 *
 * Rules this directory follows (D-01, D-02, D-07, D-08, D-30..D-34; checked by the purity rows):
 *  - only stdint.h and stddef.h from the compiler resource directory; no libc, no heap, no clock,
 *    no host callbacks, no floats, no mutable globals;
 *  - the whole machine is one fixed-size state block the caller provides; all-zero is a valid state
 *    and superfriendo_core_sys_init still writes every field (and every pad word) itself;
 *  - codegen: no struct returns, no address-taken locals, no function pointers, no aggregate copies
 *    or initialisers, every fill and copy is an explicit loop, all tables static const, every helper
 *    static, every exported name starts superfriendo_core_, so the wasm32 object has no imports;
 *  - fixed-width integers only (no size_t in the state), wrapping arithmetic on unsigned types;
 *  - unity root: c/core/sys.c is the only translation unit of this machine; its parts (bus.inc now,
 *    later power-on, scheduler and CPU parts) are .inc files reached by quoted includes, so every
 *    .c file in this directory stays self-contained (no cross-file call);
 *  - flat test mode (D-04): when the harness enables it through superfriendo_core_debug_set_flat, memory is a
 *    16 MiB tail directly after the state struct. Caller promise: the caller allocates
 *    sizeof(superfriendo_core_sys) + 16 MiB when it enables flat mode (the core cannot check it; set_flat
 *    refuses a tail argument below 16 MiB and any call after the first bus access).
 *
 * Bus contract (ADR 0002, COR-06). A read returns one packed uint32_t:
 *   bits 7:0   the byte the CPU sees: (device & driven) | (latch[src] & ~driven)
 *   bits 15:8  the driven mask: 1 = the addressed device drove that bit
 *   bits 18:16 the latch source that supplied the undriven bits (SUPERFRIENDO_SRC_*)
 *   bit 19     NOMEM: no device was accessed (an idle cycle, or a read with none of VDA, VPA, VPB)
 *   bits 31:20 zero
 * A row with no device drives 0 (fail-closed). Time advances only inside the boundary: start =
 * max(clock, hold_until), stall = start - clock, clock = start + cost, accesses += 1. A hold is
 * monotone and time-only: it changes no latch, address or value. Latch rules: a read sets latch_cpu
 * to the merged byte, a write sets latch_cpu to the written byte, an idle or NOMEM cycle changes no
 * latch, no latch decays (best-known hardware behaviour: about two frames, per-bit refresh, not
 * modelled); a CPU access never writes a PPU latch.
 */
#ifndef SUPERFRIENDO_SYS_H
#define SUPERFRIENDO_SYS_H

#include <stddef.h>
#include <stdint.h>

#include "../apu/spc700.h"
#include "../apu/dsp.h"

/* Pins passed to the boundary (D-06). E, M and X are appended by the CPU snapshot (pins_emx), never passed in. */
#define SUPERFRIENDO_PIN_VDA 1u
#define SUPERFRIENDO_PIN_VPA 2u
#define SUPERFRIENDO_PIN_VPB 4u
#define SUPERFRIENDO_PIN_WR 8u
#define SUPERFRIENDO_PIN_MLB 16u

/* Pack of a read (D-07). */
#define SUPERFRIENDO_BUS_BYTE(r) ((r) & 0xFFu)
#define SUPERFRIENDO_BUS_DRIVEN(r) (((r) >> 8) & 0xFFu)
#define SUPERFRIENDO_BUS_SRC(r) (((r) >> 16) & 7u)
#define SUPERFRIENDO_BUS_NOMEM (1u << 19)

/* Latch sources (the src field of the pack). 5 is reserved for the 5A22 internal read bus. */
#define SUPERFRIENDO_SRC_CPU 0u
#define SUPERFRIENDO_SRC_PPU1 1u
#define SUPERFRIENDO_SRC_PPU2 2u
#define SUPERFRIENDO_SRC_ZERO 3u
#define SUPERFRIENDO_SRC_ONES 4u
#define SUPERFRIENDO_SRC_CPUINT 5u

/* Latch owners of superfriendo_core_debug_set_latch. */
#define SUPERFRIENDO_LATCH_CPU 0u
#define SUPERFRIENDO_LATCH_PPU1 1u
#define SUPERFRIENDO_LATCH_PPU2 2u
#define SUPERFRIENDO_LATCH_CPUINT 3u

/* An idle cycle without a meaningful address. */
#define SUPERFRIENDO_BUS_NO_ADDR 0xFFFFFFFFu

/* Hold owners (D-11). EXT0 and EXT1 are for future coprocessors; only tests use them in Phase 2. */
#define SUPERFRIENDO_HOLD_NONE 0u
#define SUPERFRIENDO_HOLD_REFRESH 1u
#define SUPERFRIENDO_HOLD_DMA 2u
#define SUPERFRIENDO_HOLD_HDMA 3u
#define SUPERFRIENDO_HOLD_EXT0 4u
#define SUPERFRIENDO_HOLD_EXT1 5u

/* Status codes of the CPU step (D-14). */
#define SUPERFRIENDO_STEP_DONE 0u
#define SUPERFRIENDO_STEP_CONTINUE 1u
#define SUPERFRIENDO_STEP_HALTED 2u
#define SUPERFRIENDO_STEP_FAULT 3u

/* Scheduler run result (plan 02-05). */
#define SUPERFRIENDO_RUN_TARGET 0u
#define SUPERFRIENDO_RUN_FAULT 1u
#define SUPERFRIENDO_RUN_REFUSED 2u

/* Requested targets stop at 2^62; the clock itself uses the full u64 range with guarded access additions. */
#define SUPERFRIENDO_RUN_TARGET_MAX ((uint64_t)1u << 62)
#define SUPERFRIENDO_CLOCK_MAX UINT64_MAX
#define SUPERFRIENDO_ACCESS_MAX 12u
#define SUPERFRIENDO_STALL_MAX ((uint64_t)UINT32_MAX)

/* Status for internal hold/injection requests; refused requests leave their request state unchanged. */
#define SUPERFRIENDO_REQUEST_OK 0u
#define SUPERFRIENDO_REQUEST_REFUSED 1u

#define SUPERFRIENDO_WRAM_BYTES 131072u
#define SUPERFRIENDO_TRACE_RECORDS 32u
#define SUPERFRIENDO_FLAT_BYTES 16777216u
#define SUPERFRIENDO_SNES_ROM_MIN_BYTES 32768u
#define SUPERFRIENDO_SNES_ROM_MAX_BYTES 4194304u
#define SUPERFRIENDO_SNES_LINE_CLOCKS 1364u
#define SUPERFRIENDO_SNES_LINES_PER_FIELD 262u
#define SUPERFRIENDO_SNES_VISIBLE_WIDTH 256u
#define SUPERFRIENDO_SNES_VISIBLE_HEIGHT 224u
#define SUPERFRIENDO_SNES_FRAME_BYTES (SUPERFRIENDO_SNES_VISIBLE_WIDTH * SUPERFRIENDO_SNES_VISIBLE_HEIGHT * 2u)
#define SUPERFRIENDO_SNES_EVENT_CATCHUP_MAX 262u
#define SUPERFRIENDO_SNES_REGION_NTSC 1u
#define SUPERFRIENDO_SNES_PPU_VRAM_BYTES 65536u
#define SUPERFRIENDO_SNES_PPU_CGRAM_BYTES 512u
#define SUPERFRIENDO_SNES_PPU_REG_BYTES (12u * 4u)
#define SUPERFRIENDO_SNES_DMA_CHANNELS 8u
#define SUPERFRIENDO_SNES_DMA_REGS 11u
#define SUPERFRIENDO_SNES_DMA_SERVICE_MAX_BYTES 65536u
#define SUPERFRIENDO_SNES_INPUT_QUEUE_CAP 16u
#define SUPERFRIENDO_SNES_PAD_BUTTON_MASK 0x0FFFu
#define SUPERFRIENDO_SNES_AUDIO_STATE_BYTES ((5u * 8u) + (2u * 4u))
#define SUPERFRIENDO_SNES_MULDIV_STATE_BYTES (4u * 4u)
/* Bytes serialized after the audio block (appended by plans 06-02..06-04). */
#define SUPERFRIENDO_SNES_OAM_BYTES 544u
#define SUPERFRIENDO_SNES_PPU_LOG_ENTRIES 64u
#define SUPERFRIENDO_SNES_PPU2_WORDS (17u + 2u * SUPERFRIENDO_SNES_PPU_LOG_ENTRIES + 3u + 12u + 5u + 10u)
#define SUPERFRIENDO_SNES_PPU2_STATE_BYTES (SUPERFRIENDO_SNES_PPU2_WORDS * 4u + SUPERFRIENDO_SNES_OAM_BYTES + SUPERFRIENDO_SNES_FRAME_BYTES)
#define SUPERFRIENDO_SNES_HDMA_STATE_BYTES (12u * 4u)
/* Plan 07-07: the integrated SPC700 + S-DSP + 64 KiB ARAM and the raw 32 kHz S16 stereo ring. Serialized sizes, field by field:
 * SPC700 = 65712 (pc 2, ctl/flat 2, a x y sp psw 5, test, dsp_addr 2, in out 8, timer target/stage/out 9, timer_div 6,
 * dsp_wr flag/addr/val + pad 6, cycles 8, dsp_reg 128, ram 65536); S-DSP = 968 (reg 128, counter/echo_pos/kon_latch 12,
 * out_l/out_r 8, fir 64, v_addr 16, v_counter 32, v_env 32, v_prev_out 32, v_buf 512, v_hist 96, v_mode/v_on/v_kon_delay 24,
 * pad 8, noise 4); two u64 counters (SMP cycles, DSP samples); the ring (8192 stereo S16LE pairs). */
#define SUPERFRIENDO_SNES_APU_RING_SAMPLES 8192u
#define SUPERFRIENDO_SNES_APU_SMP_PER_SAMPLE 32u
#define SUPERFRIENDO_SNES_APU_SPC_BYTES 65712u
#define SUPERFRIENDO_SNES_APU_DSP_BYTES 968u
#define SUPERFRIENDO_SNES_APU_STATE_BYTES (SUPERFRIENDO_SNES_APU_SPC_BYTES + SUPERFRIENDO_SNES_APU_DSP_BYTES + 16u + SUPERFRIENDO_SNES_APU_RING_SAMPLES * 4u)
#define SUPERFRIENDO_SNES_APPENDED_BYTES (SUPERFRIENDO_SNES_MULDIV_STATE_BYTES + SUPERFRIENDO_SNES_PPU2_STATE_BYTES + SUPERFRIENDO_SNES_HDMA_STATE_BYTES + \
                                 SUPERFRIENDO_SNES_APU_STATE_BYTES)
#define SUPERFRIENDO_SNES_INPUT_OK 0
#define SUPERFRIENDO_SNES_INPUT_BAD_ARG 1
#define SUPERFRIENDO_SNES_INPUT_QUEUE_FULL 2
#define SUPERFRIENDO_SNES_INPUT_STATE_BYTES ((12u * 4u) + (22u * 8u) + (SUPERFRIENDO_SNES_INPUT_QUEUE_CAP * 4u))
#define SUPERFRIENDO_SNES_STATE_EXTENSION_BYTES \
  (4u + (12u * 4u) + (6u * 8u) + SUPERFRIENDO_SNES_INPUT_STATE_BYTES + SUPERFRIENDO_SNES_FRAME_BYTES + \
   SUPERFRIENDO_SNES_PPU_REG_BYTES + SUPERFRIENDO_SNES_PPU_VRAM_BYTES + \
   SUPERFRIENDO_SNES_PPU_CGRAM_BYTES + (SUPERFRIENDO_SNES_DMA_CHANNELS * SUPERFRIENDO_SNES_DMA_REGS * 4u) + \
   (SUPERFRIENDO_SNES_DMA_CHANNELS * 4u) + (6u * 4u) + (3u * 8u) + SUPERFRIENDO_SNES_AUDIO_STATE_BYTES + \
   SUPERFRIENDO_SNES_APPENDED_BYTES)

/* Bytes of the serialized CPU state (superfriendo_core_cpu_write_state): 14 little-endian u32 fields and 3 u64 fields. */
#define SUPERFRIENDO_CPU_STATE_BYTES 80u
#define SUPERFRIENDO_SYS_STATE_BYTES (SUPERFRIENDO_WRAM_BYTES + (8u * 8u) + SUPERFRIENDO_CPU_STATE_BYTES + (20u * 4u))
#define SUPERFRIENDO_SNES_STATE_BYTES (SUPERFRIENDO_SYS_STATE_BYTES + SUPERFRIENDO_SNES_STATE_EXTENSION_BYTES)

/* Values of the CPU `halt` field and bits of the `pend` field (D-20). pend bit 3 is reserved for ABORT. */
#define SUPERFRIENDO_HALT_RUN 0u
#define SUPERFRIENDO_HALT_WAI 1u
#define SUPERFRIENDO_HALT_STP 2u
#define SUPERFRIENDO_PEND_RESET 1u
#define SUPERFRIENDO_PEND_NMI 2u
#define SUPERFRIENDO_PEND_IRQ 4u

/* Values of the sticky core fault field. */
#define SUPERFRIENDO_FAULT_NONE 0u
#define SUPERFRIENDO_FAULT_UNIMPLEMENTED 1u
#define SUPERFRIENDO_FAULT_INVARIANT 2u
#define SUPERFRIENDO_FAULT_TIME_RANGE 3u /* clock, stall, accounting or trace counter cannot advance safely */

/* Values of the first-fault provenance stage (which subsystem raised the first fault; 0 = none). */
#define SUPERFRIENDO_FAULT_STAGE_NONE 0u
#define SUPERFRIENDO_FAULT_STAGE_CPU_DECODE 1u
#define SUPERFRIENDO_FAULT_STAGE_CPU_UNIMPLEMENTED 2u
#define SUPERFRIENDO_FAULT_STAGE_CPU_INVARIANT 3u
#define SUPERFRIENDO_FAULT_STAGE_SCHED 4u
#define SUPERFRIENDO_FAULT_STAGE_BUS 5u
#define SUPERFRIENDO_FAULT_STAGE_EVENT 6u
#define SUPERFRIENDO_FAULT_STAGE_DMA 7u

/* One trace record (D-12, 24 bytes):
 *   w0 = addr24 | pins8 << 24, pins8 in the vector letter order: bit0 d (VDA), bit1 p (VPA), bit2 v (VPB),
 *        bit3 write (1) or read (0), bit4 e, bit5 m, bit6 x, bit7 l (MLB); an idle cycle without an
 *        address stores addr 0xFFFFFF;
 *   w1 = value | has_value << 8 | driven << 16 | src << 24; a write stores the data with driven 0xFF
 *        and src CPU (the CPU drives all 8 bits), a NOMEM cycle stores 0 with has_value 0. */
typedef struct superfriendo_core_trace {
  uint64_t t_start;
  uint32_t w0;
  uint32_t w1;
  uint32_t cost;
  uint32_t stall;
} superfriendo_core_trace;

typedef struct superfriendo_core_sys {
  /* time and accounting */
  uint64_t clock;       /* master clocks since power-on */
  uint64_t accesses;    /* bus cycles since init */
  uint64_t hold_until;  /* the CPU may not start a bus cycle before this clock */
  uint64_t stall_total; /* sum of every stall */
  uint64_t inj_ordinal; /* access ordinal at which the test-only stall injector fires */
  uint64_t inj_len;     /* one-shot injected hold length, zero when disabled */
  uint64_t probe_clock; /* the probe device's last caught-up master clock */
  uint64_t trace_count; /* records appended since init */
  uint64_t trace_mark;  /* trace_count when the harness last drained */
  uint64_t trace_fold;  /* FNV-1a fold over all trace records; observation only */
  uint64_t phase0;      /* power-on phase in master clocks, 0..357367; stored, never added to clock (poweron-v1) */
  /* CPU interrupt bookkeeping (plan 02-04; D-20): all ones means none, superfriendo_core_sys_init writes all ones */
  uint64_t poll_clock;    /* t_start of the last cycle of the latest CPU step */
  uint64_t nmi_edge_at;   /* clock of the latest NMI edge, or all ones */
  uint64_t irq_assert_at; /* clock the IRQ line was asserted, or all ones */
  /* modes and bus registers */
  uint32_t flat_mode;   /* 1 only after a successful superfriendo_core_debug_set_flat */
  uint32_t flat_bytes;  /* 16777216 in flat mode, else 0 */
  uint32_t memsel;      /* bit 0 of the last $420D write */
  uint32_t hold_owner;  /* SUPERFRIENDO_HOLD_*, the owner of the longest hold so far */
  uint32_t latch_cpu;
  uint32_t latch_ppu1;
  uint32_t latch_ppu2;
  uint32_t latch_cpuint; /* reserved: never written by the core in Phase 2 */
  uint32_t trace_overflow; /* sticky: 1 once more than 32 records were appended since a mark */
  /* CPU architectural registers (written by power-on; the CPU step of a later plan owns them) */
  uint32_t c;   /* accumulator, 16 bits */
  uint32_t x;   /* index X, 16 bits */
  uint32_t y;   /* index Y, 16 bits */
  uint32_t s;   /* stack pointer, 16 bits */
  uint32_t d;   /* direct page, 16 bits */
  uint32_t pc;  /* program counter, 16 bits */
  uint32_t dbr; /* data bank */
  uint32_t pbr; /* program bank */
  uint32_t p;   /* status byte (N V M X D I Z C) */
  uint32_t e;   /* emulation flag, 0 or 1 */
  /* CPU control state (plan 02-04; D-20) */
  uint32_t halt;     /* SUPERFRIENDO_HALT_*: 0 run, 1 WAI, 2 STP */
  uint32_t pend;     /* SUPERFRIENDO_PEND_* bits */
  uint32_t pins_emx; /* bits 4-6 of the trace pin byte (e, m, x) of the running step; 0 outside a step */
  uint32_t fault;    /* SUPERFRIENDO_FAULT_*: 0 none, 1 unimplemented opcode, 2 invariant violated, 3 time range */
  uint32_t sync_policy;  /* 0 LAZY, 1 EAGER_ACCESS; debug reference policy */
  uint32_t probe_enabled; /* 1 when the diagnostic 16-byte probe window is mapped */
  uint32_t probe_base;    /* 24-bit bus address of the diagnostic probe window */
  uint32_t probe_lfsr;    /* low 16 bits of the probe device's deterministic state */
  uint32_t probe_div;     /* non-zero divider; each LFSR step costs div * 8 clocks */
  uint32_t pad0;
  uint32_t pad1;
  uint32_t pad2;
  uint32_t pad3;
  uint32_t pad4;
  uint32_t pad5;
  uint32_t pad6;
  uint32_t pad7;
  uint32_t snes_enabled; /* 1 only after a validated superfriendo_core_snes_power_on */
  uint32_t snes_reserved0; /* zero; avoids implicit padding before the aligned reserve */
  uint64_t snes_reserved; /* zero; retains the state and flat-tail alignment contract */
  /* Candidate S0 beam and last completed output. Kept outside the legacy serialized prefix. */
  uint64_t snes_next_line_clock; /* absolute next line boundary from power-on */
  uint64_t snes_last_frame_clock; /* previous frame boundary; zero before the first one */
  uint64_t snes_frame_clock; /* absolute master clock of the most recently completed frame */
  uint64_t snes_frame_time; /* actual clocks between the previous and current frame boundaries */
  uint64_t snes_frame_id; /* monotonically increasing completed-frame count */
  uint32_t snes_line; /* candidate beam line, 0..261 */
  uint32_t snes_horizontal; /* candidate master-clock offset within line, 0..1363 */
  uint32_t snes_vblank; /* 1 from line 224 through line 261 */
  uint32_t snes_field; /* 0: candidate non-interlaced field */
  uint32_t snes_region; /* SUPERFRIENDO_SNES_REGION_NTSC: candidate region */
  uint32_t snes_pending_frame; /* a new completed frame is available since the last run call */
  uint32_t snes_nmitimen; /* candidate $4200 interrupt/timer enable bits (7, 5, 4) */
  uint32_t snes_h_timer; /* candidate 9-bit $4207-$4208 horizontal compare */
  uint32_t snes_v_timer; /* candidate 9-bit $4209-$420A vertical compare */
  uint32_t snes_nmi_status; /* candidate V-Blank status latch read at $4210 */
  uint32_t snes_irq_status; /* candidate timer status latch read at $4211 */
  uint32_t snes_ack_pending; /* 1: acknowledge NMI after current read, 2: acknowledge IRQ */
  uint64_t snes_event_cursor; /* latest clock through which the candidate event model was settled */
  uint64_t snes_input_last_at; /* last accepted timestamp, including events already applied */
  uint64_t snes_input_applied;
  uint64_t snes_auto_start_at; /* zero means no scheduled candidate start */
  uint64_t snes_auto_end_at; /* zero means no scheduled candidate completion */
  uint64_t snes_input_at[SUPERFRIENDO_SNES_INPUT_QUEUE_CAP];
  /* Candidate C4 input queue and independent manual/automatic standard-pad paths. */
  uint32_t snes_pad_buttons; /* current port-1 button mask, B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R */
  uint32_t snes_input_head;
  uint32_t snes_input_count;
  uint32_t snes_input_has_last;
  uint32_t snes_manual_latched;
  uint32_t snes_manual_index; /* 0..17, includes SD16 connection status, then saturates */
  uint32_t snes_manual_strobe;
  uint32_t snes_pad_read_pending;
  uint32_t snes_auto_captured;
  uint32_t snes_auto_published;
  uint32_t snes_auto_busy;
  uint32_t snes_input_state[SUPERFRIENDO_SNES_INPUT_QUEUE_CAP];
  uint32_t snes_input_reserved0; /* zero; aligns the following reserved word explicitly */
  uint64_t snes_input_reserved; /* zero; preserves 16-byte state alignment */
  uint64_t snes_input_reserved1; /* zero; retains the explicit layout at the next 16-byte boundary */
  uint8_t snes_framebuffer[SUPERFRIENDO_SNES_FRAME_BYTES]; /* latest completed raw little-endian 15-bit frame */
  superfriendo_core_trace trace[SUPERFRIENDO_TRACE_RECORDS];
  uint8_t wram[SUPERFRIENDO_WRAM_BYTES];
  /* Narrow S0 PPU model state; power-on bytes are explicit zero model defaults, not hardware measurements. */
  uint32_t snes_ppu_inidisp;
  uint32_t snes_ppu_bgmode;
  uint32_t snes_ppu_bg1sc;
  uint32_t snes_ppu_bg12nba;
  uint32_t snes_ppu_vmain;
  uint32_t snes_ppu_vram_addr;
  uint32_t snes_ppu_cgram_addr;
  uint32_t snes_ppu_cgram_latch;
  uint32_t snes_ppu_cgram_write_high;
  uint32_t snes_ppu_cgram_read_high;
  uint32_t snes_ppu_tm;
  uint32_t snes_ppu_read_pending;
  uint8_t snes_vram[SUPERFRIENDO_SNES_PPU_VRAM_BYTES];
  uint8_t snes_cgram[SUPERFRIENDO_SNES_PPU_CGRAM_BYTES];
  /* Candidate general DMA channel registers and resumable transfer state. */
  uint32_t snes_dma_regs[SUPERFRIENDO_SNES_DMA_CHANNELS][SUPERFRIENDO_SNES_DMA_REGS];
  uint32_t snes_dma_remaining[SUPERFRIENDO_SNES_DMA_CHANNELS];
  uint32_t snes_dma_pending_mask;
  uint32_t snes_dma_active;
  uint32_t snes_dma_channel;
  uint32_t snes_dma_pattern_index;
  /* WRIO, the $4201 output latch (plan 80-03), stored inverted in bits 7-0 so that a zero word means $FF, its power-on
   * value. $4213 reads the latch; bit 7 gates the $2137 H/V latch. It consumes a former DMA reserved word, so the state
   * size is unchanged. */
  uint32_t snes_wrio_inv;
  /* The VRAM read buffer (plan 80-03): the word $2139 (low byte) and $213A (high byte) return. A $2116/$2117 write and
   * each incrementing read load it; $2118/$2119 writes do not. It consumes the last former DMA reserved word. */
  uint32_t snes_vram_prefetch;
  uint64_t snes_dma_last_start;
  uint64_t snes_dma_last_end;
  uint64_t snes_dma_bytes_total;
  /* Native silent-sample model phase; independent from the legacy power-on phase stream. */
  uint64_t snes_audio_epoch;
  uint64_t snes_audio_clock;
  uint64_t snes_audio_samples_total;
  uint64_t snes_audio_frame_origin_total;
  uint64_t snes_audio_frame_samples;
  uint32_t snes_audio_remainder;
  uint32_t snes_audio_reserved;
  /* Multiply/divide unit (plan 06-02, D6-02): operands and results computed at the write that starts them. */
  uint32_t snes_wrmpya; /* $4202 multiplicand, 8 bits */
  uint32_t snes_wrdiv;  /* $4204-$4205 dividend, 16 bits */
  uint32_t snes_rddiv;  /* $4214-$4215 quotient */
  uint32_t snes_rdmpy;  /* $4216-$4217 product, or remainder after a division */
  /* Plan 06-03 (D6-01, D6-03): mode-1 registers, scroll write-twice latches, OAM, the PPU write log and the
   * work frame the line renderer fills one visible line at a time (published into snes_framebuffer at the
   * frame boundary). snes_line_obj_* is per-line scratch, rewritten before use and never serialized. */
  uint32_t snes_ppu_obsel;       /* $2101 */
  uint32_t snes_ppu_oam_addr;    /* internal OAM byte address, 0..1023 */
  uint32_t snes_ppu_oam_latch;   /* first byte of a low-table pair written through $2104 */
  uint32_t snes_ppu_bg2sc;       /* $2108 */
  uint32_t snes_ppu_bg3sc;       /* $2109 */
  uint32_t snes_ppu_bg34nba;     /* $210C */
  uint32_t snes_ppu_ofs_latch;   /* last byte written to any scroll register */
  uint32_t snes_ppu_hofs_latch;  /* last byte written to a horizontal scroll register */
  uint32_t snes_ppu_hofs[4];     /* BG1..BG4 horizontal scroll, 10 bits */
  uint32_t snes_ppu_vofs[4];     /* BG1..BG4 vertical scroll, 10 bits */
  uint32_t snes_ppu_log_count;   /* PPU register writes appended since power-on (wraps at 2^32) */
  uint32_t snes_ppu_log[SUPERFRIENDO_SNES_PPU_LOG_ENTRIES][2]; /* w0 = line | horizontal << 16; w1 = reg | value << 8 | frame_id << 16 */
  /* Plan 09-01 (PPU-04): window registers, stored raw (8 bits) and applied from the next line boundary. */
  uint32_t snes_ppu_w12sel;      /* $2123: bits 3-0 BG1 nibble, 7-4 BG2 nibble */
  uint32_t snes_ppu_w34sel;      /* $2124: bits 3-0 BG3 nibble, 7-4 BG4 nibble (stored, never drawn in mode 1) */
  uint32_t snes_ppu_wobjsel;     /* $2125: bits 3-0 OBJ nibble, 7-4 colour-window nibble */
  uint32_t snes_ppu_wh[4];       /* $2126-$2129: W1 left, W1 right, W2 left, W2 right */
  uint32_t snes_ppu_wbglog;      /* $212A: 2-bit logic per BG1..BG4 */
  uint32_t snes_ppu_wobjlog;     /* $212B: 2-bit logic for OBJ (1-0) and colour (3-2) */
  uint32_t snes_ppu_ts;          /* $212D */
  uint32_t snes_ppu_tmw;         /* $212E */
  uint32_t snes_ppu_tsw;         /* $212F */
  /* Plan 09-02 (PPU-04): colour math. $2130 CGWSEL, $2131 CGADSUB stored raw; fixed colour components 0..31. */
  uint32_t snes_ppu_cgwsel;
  uint32_t snes_ppu_cgadsub;
  uint32_t snes_ppu_fixed[3];    /* red, green, blue from $2132 */
  /* Plan 09-03 (PPU-04): mode 7 BG1 registers, stored raw, with their own write-twice latch (R-M1). */
  uint32_t snes_ppu_m7sel;       /* $211A: bit 0 flip X, bit 1 flip Y, bits 7-6 screen-over mode */
  uint32_t snes_ppu_m7[4];       /* $211B-$211E A, B, C, D: raw 16 bits, read as signed 8.8 */
  uint32_t snes_ppu_m7x;         /* $211F centre X: raw 13 bits, read as signed 13 */
  uint32_t snes_ppu_m7y;         /* $2120 centre Y */
  uint32_t snes_ppu_m7hofs;      /* M7HOFS, also fed by $210D: raw 13 bits */
  uint32_t snes_ppu_m7vofs;      /* M7VOFS, also fed by $210E: raw 13 bits */
  uint32_t snes_ppu_m7_latch;    /* last byte written to $211B-$2120, $210D or $210E; independent of the BG latches */
  uint32_t snes_ppu_math_pad[1]; /* keeps sizeof a multiple of 16 (D-04); always 0, not serialized */
  uint32_t snes_ppu_mosaic;      /* $2106: bits 7-4 size-1, bits 3-0 BG1-BG4 enable; raw masked byte */
  uint32_t snes_ppu_setini;      /* $2133 raw: bit 0 screen interlace, bit 1 OBJ interlace, bit 2 overscan, bit 3 pseudo-hires, bit 6 EXTBG */
  uint32_t snes_ppu_bg4sc; /* $210A BG4SC: bits 7-2 map base, bits 1-0 map size; consumes the former PPU2 reserved word */
  /* Plan 06-04 (D6-04); plan 61-04: HDMA channel enable and per-channel state (bit 0 active, bit 1 transfer on
   * this line, bits 8-15 the frame-start DMAP control latch). */
  uint32_t snes_hdma_enable;
  uint32_t snes_hdma_state[SUPERFRIENDO_SNES_DMA_CHANNELS];
  /* Plan 49-01: the $2180-$2183 WRAM data port. snes_wram_port_addr is the 17-bit transfer address
   * (bit 16 = the $2183 bank bit); a $2180 access transfers one byte and post-increments it, wrapping
   * at 0x1FFFF. It occupies the first former HDMA reserved word, so the state size is unchanged. */
  uint32_t snes_wram_port_addr;
  /* Plan 61-01: the last former HDMA reserved word is the packed $2137/$213C/$213D/$213F beam latch:
   * bits 8:0 latched OPHCT (snes_horizontal >> 2), 17:9 latched OPVCT (snes_line), 18 counter_latch,
   * 19 ophct_byte (0 next read low, 1 next read high), 20 opvct_byte. */
  uint32_t snes_ppu_beam;
  uint32_t snes_ppu_stat; /* STAT77: bit 0 time_over, bit 1 range_over, bit 2 oam_prio_enable,
                           * bits 9:3 oam_prio_base 0..127 (bit 10 is always 0); produced in Phase 60, read through $213E in Phase 61 */
  uint8_t snes_oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t snes_work_frame[SUPERFRIENDO_SNES_FRAME_BYTES];
  uint8_t snes_line_obj_color[256];
  uint8_t snes_line_obj_prio[256];
  /* Plan 07-07: the SPC700, the S-DSP and the stereo ring. SMP clock model assumption: 32 SMP cycles per 32 kHz sample, so
   * one SMP cycle is 2684659 / 128000 = 20.9739 master clocks (about 1.0240 MHz from the NTSC master clock; the SMP's
   * real oscillator is separate and not claimed). snes_apu_cycles counts SMP cycles consumed (an instruction may overshoot
   * the target by its length); snes_apu_dsp_n counts DSP samples produced and always equals snes_audio_samples_total at a
   * settled point. Sample n of the stream sits in ring slot n % 8192 as left then right S16 little endian. */
  uint64_t snes_apu_cycles;
  uint64_t snes_apu_dsp_n;
  superfriendo_core_spc700 snes_spc;
  superfriendo_core_dsp snes_dsp;
  uint8_t snes_audio_ring[SUPERFRIENDO_SNES_APU_RING_SAMPLES * 4u];
  uint8_t snes_apu_pad[8];
  /* First-fault provenance (Phase 31): observation only, never serialized, zeroed by init/recovery/restore.
   * The sticky s->fault keeps the last assignment; this block freezes the FIRST NONE -> fault transition.
   * cpu_opcode is live scratch: the last fetched opcode byte (0 when no instruction is in flight). */
  uint32_t fault_code;   /* first fault's SUPERFRIENDO_FAULT_* */
  uint32_t fault_stage;  /* SUPERFRIENDO_FAULT_STAGE_* */
  uint32_t fault_pc;     /* live pc at assignment */
  uint32_t fault_pbr;    /* live pbr at assignment */
  uint32_t fault_opcode; /* last fetched opcode at assignment */
  uint32_t cpu_opcode;   /* live, non-serialized */
  uint64_t fault_clock;  /* s->clock at assignment */
  uint32_t fault_pad[4]; /* zero; keeps the block 48 bytes with no implicit padding */
} superfriendo_core_sys;

_Static_assert(_Alignof(superfriendo_core_sys) <= 16, "state alignment must be at most 16 (D-04)");
_Static_assert(sizeof(superfriendo_core_sys) % 16 == 0, "state size must be a multiple of 16 so the flat tail is aligned (D-04)");
_Static_assert(sizeof(superfriendo_core_trace) == 24, "trace records are 24 bytes (D-12)");

/* Immutable caller-owned cartridge bytes live in the envelope tail, outside the serialized mutable machine state. */
typedef struct superfriendo_core_rom_view {
  const uint8_t *bytes;
  uint32_t byte_count;
} superfriendo_core_rom_view;

/* Cartridge block (Phase 12): the mapping tag selects the cartridge address translation (0 LoROM, 1 HiROM). The sram array is
 * envelope storage that the machine state never serializes and no snapshot carries; power-on zero-fills all of it. */
#define SUPERFRIENDO_SNES_SRAM_MAX_BYTES 32768u
#define SUPERFRIENDO_CART_MAPPING_LOROM 0u
#define SUPERFRIENDO_CART_MAPPING_HIROM 1u

/* Source vocabulary (Phase 53, ADMIT-01): one shared append-only enum for mapping, region and size. NONE = 0 so an all-zero
 * descriptor reads "no admission recorded", never a false "declared". Later phases consume reserved[], never a new field. */
#define SUPERFRIENDO_ADMISSION_SOURCE_NONE 0u
#define SUPERFRIENDO_ADMISSION_SOURCE_DECLARED 1u
#define SUPERFRIENDO_ADMISSION_SOURCE_INFERRED 2u

/* Admission descriptor (Phase 53; ADMIT-01..02). Envelope storage, never serialized: it lives after sram[] so every existing
 * cart field offset is unchanged, and later phases consume reserved[], never a new field. */
typedef struct superfriendo_core_admission {
  uint32_t source_bytes;   /* stripped content length handed to the decision (a copier prefix is not counted) */
  uint32_t mapped_bytes;   /* effective span the bus may address: next_pow2(source_bytes), equal only for a power of two */
  uint32_t mapping;        /* SUPERFRIENDO_CART_MAPPING_LOROM / _HIROM */
  uint32_t mapping_source; /* SUPERFRIENDO_ADMISSION_SOURCE_* */
  uint32_t region_source;  /* SUPERFRIENDO_ADMISSION_SOURCE_* */
  uint32_t size_source;    /* SUPERFRIENDO_ADMISSION_SOURCE_* */
  uint32_t reserved[4];    /* [0] checksum state (0 absent, 1 verified, 2 mismatch), [1] header state (0 present,
                            * 1 absent; absent marks a headerless inferred admission), [2]/[3] LoROM/HiROM inference
                            * scores (0 on a declared admission); zero on a refusal */
} superfriendo_core_admission;

typedef struct superfriendo_core_cart {
  uint32_t mapping;      /* 0 LoROM, 1 HiROM */
  uint32_t sram_size;    /* 0, or 1024 << header byte (2..32 KiB) under the battery profile */
  uint32_t sram_allowed; /* 0 or 1 */
  uint32_t reserved;     /* zero */
  uint8_t sram[SUPERFRIENDO_SNES_SRAM_MAX_BYTES];
  superfriendo_core_admission admit; /* appended last: 32784 -> 32824 */
} superfriendo_core_cart;

typedef struct superfriendo_core_snes {
  superfriendo_core_sys state;
  superfriendo_core_rom_view rom;
  superfriendo_core_cart cart;
} superfriendo_core_snes;

_Static_assert(offsetof(superfriendo_core_snes, state) == 0u, "SNES envelope state must be first");
_Static_assert(offsetof(superfriendo_core_snes, rom) == sizeof(superfriendo_core_sys), "SNES ROM view must start at the state tail");
_Static_assert(_Alignof(superfriendo_core_snes) == _Alignof(superfriendo_core_sys), "SNES envelope alignment must match the state");
_Static_assert(offsetof(superfriendo_core_snes, cart) == sizeof(superfriendo_core_sys) + sizeof(superfriendo_core_rom_view), "cartridge block follows the ROM view");
_Static_assert(offsetof(superfriendo_core_cart, mapping) == 0u && offsetof(superfriendo_core_cart, sram_size) == 4u &&
                   offsetof(superfriendo_core_cart, sram_allowed) == 8u && offsetof(superfriendo_core_cart, reserved) == 12u &&
                   offsetof(superfriendo_core_cart, sram) == 16u, "cartridge block field offsets");
/* The cart block is 16 + 32768 + 40 = 32824 bytes on every target; the envelope is 529792 (state) + the ROM view (16 with 8-byte
 * pointers, 8 on wasm32) + 32824 = 562632 native (562624 wasm32). The SRAM array and the admission descriptor are state-free
 * envelope storage, never serialized. */
_Static_assert(sizeof(superfriendo_core_admission) == 40u, "admission descriptor size");
_Static_assert(offsetof(superfriendo_core_cart, admit) == 32784u, "admission descriptor follows the SRAM array");
_Static_assert(sizeof(superfriendo_core_cart) == 32824u, "cartridge block size");
_Static_assert(sizeof(superfriendo_core_snes) == (sizeof(void *) == 8u ? 562632u : 562624u), "SNES envelope size");
_Static_assert(offsetof(superfriendo_core_snes, cart) >= SUPERFRIENDO_SNES_STATE_BYTES,
               "the cartridge block (and its admission descriptor) must lie outside the serialized state");

/* Write every field of the state (a powered-down machine, flat mode off, no hold, empty trace). */
void superfriendo_core_sys_init(superfriendo_core_sys *s);

/* Power-on from a 64-bit value the host supplies (policy poweron-v1, docs/power-on.md): runs init, then
 * derives WRAM, the undefined CPU register bits, the power-on phase and the CPU/PPU1/PPU2 latches from it
 * and writes every documented-known value. Nothing derived from it is kept except those outputs; clock and
 * accesses stay 0 for every value. */
void superfriendo_core_sys_power_on(superfriendo_core_sys *s, uint64_t seed);

/* Validate the only supported initial cartridge profile, returning NULL when accepted or a stable refusal id. */
const char *superfriendo_core_snes_validate(const uint8_t *rom, uint32_t byte_count);
/* Initialize the full caller-owned envelope from a valid immutable LoROM view; refusal leaves it unchanged. */
const char *superfriendo_core_snes_power_on(superfriendo_core_snes *snes, uint64_t power_value, const uint8_t *rom, uint32_t byte_count);
/* Battery SRAM file (plan 12-04, format id superfriendo-sram-v1, layout in c/core/sram.inc and docs/checks.md). Experimental.
 * Gate: 0 ready, 1 unsupported (machine disabled, not the battery profile, or no cartridge RAM), 2 not at power-on (the clock
 * has moved). Import is allowed at gate state 0 only. Export size is 48 + RAM size + 4 (0 when there is no battery RAM);
 * export writes that many bytes at any boundary (0 when impossible). Import validates every gate and field against the buffer
 * without assigning, in the order: machine state, length, trailer CRC, magic, version, header, profile, size, content,
 * reserved (sram.unsupported, sram.length, sram.crc, sram.magic, sram.version, sram.header, sram.profile, sram.size,
 * sram.content, sram.reserved), then copies the payload by loop; a refusal changes nothing. CRC-32C detects accidental damage
 * only: it is forgeable and is not identity, and the content CRC is not a binding to a cartridge. */
uint32_t superfriendo_core_snes_sram_gate(const superfriendo_core_snes *snes);
uint32_t superfriendo_core_snes_sram_export_size(const superfriendo_core_snes *snes);
uint32_t superfriendo_core_snes_sram_export(const superfriendo_core_snes *snes, uint8_t *dst, uint32_t capacity);
const char *superfriendo_core_snes_sram_import(superfriendo_core_snes *snes, const uint8_t *bytes, uint32_t size);
/* Cartridge-profile entries (mapping 0 LoROM or 1 HiROM, sram_allowed 0 or 1). The two entries above are the (0, 0) wrappers.
 * Mapping 0 with sram_allowed 0 is the unchanged confirmed LoROM acceptance set. Mapping 0 with sram_allowed 1 is the battery
 * profile s0-ntsc-lorom-sram (core and facade only, not G4-confirmed): cartridge type $00 needs RAM size byte 0 and $02 needs
 * 1..5 (1024 << byte bytes); any other type is snes.cartridge-unsupported, a size byte above 5 is snes.sram-unsupported, an
 * inconsistent pair is snes.sram-type-mismatch (that precedence). Mapping 1 with sram_allowed 1 stays snes.sram-unsupported
 * (HiROM never gets cartridge RAM in Phase 12). HiROM validation is profile-bound (header read at 0xFFC0 only, no scoring).
 * Refusal leaves the envelope unchanged. */
const char *superfriendo_core_snes_validate_cart(const uint8_t *rom, uint32_t byte_count, uint32_t mapping, uint32_t sram_allowed);
/* One pure admission decision (Phase 53, ADMIT-01), consumed by both cartridge entries. NULL = accepted and *out filled field by
 * field when out is non-NULL; a static refusal id = refused and *out untouched (a refusal changes nothing). */
const char *superfriendo_core_snes_admit(const uint8_t *rom, uint32_t byte_count, uint32_t mapping, uint32_t sram_allowed,
                                         superfriendo_core_admission *out);
const char *superfriendo_core_snes_power_on_cart(superfriendo_core_snes *snes, uint64_t power_value, const uint8_t *rom, uint32_t byte_count,
                                        uint32_t mapping, uint32_t sram_allowed);
/* Copies `count` stereo S16LE pairs of the produced stream, starting at absolute sample index `first`, into dst (4*count
 * bytes). Returns 1 on success; returns 0 and writes nothing when the range is not inside the retained window (the most recent
 * 8192 samples) or has not been produced. Raw native-rate samples only; the core never converts the rate (APU-04). */
uint32_t superfriendo_core_snes_audio_copy(const superfriendo_core_sys *s, uint64_t first, uint32_t count, uint8_t *dst);
/* Queue a port-1 standard-pad state change at an absolute master-clock timestamp. Equal timestamps
 * are accepted in insertion order; invalid requests and full capacity leave the complete state unchanged. */
int32_t superfriendo_core_snes_queue_input(superfriendo_core_sys *s, uint32_t port, uint32_t state, uint64_t at);

/* Run instruction-atomic steps until the absolute target, reporting a sticky core fault. Targets above 2^62
 * are refused unchanged; a boundary time-range fault returns SUPERFRIENDO_RUN_FAULT. */
uint32_t superfriendo_core_sys_run(superfriendo_core_sys *s, uint64_t target);
/* Plan 11-06: read-only trace access for the facade (production names, never superfriendo_core_debug_*). trace_read copies the record of
 * the given ordinal (0 = the first bus record since init) into out and returns 1 while the ordinal lies in the retained window
 * (the last 32 appended records); otherwise it returns 0 and writes nothing. trace_counters reports the records appended since
 * init and the bytes moved by general DMA since init. Neither changes any state. */
uint32_t superfriendo_core_snes_trace_read(const superfriendo_core_sys *s, uint64_t ordinal, superfriendo_core_trace *out);
void superfriendo_core_snes_trace_counters(const superfriendo_core_sys *s, uint64_t *records, uint64_t *dma_bytes);
/* The frame-boundary backdrop: CGRAM entry 0 scaled by INIDISP with the renderer's floor rule, and 0x0000 under forced blank or brightness 0. */
uint32_t superfriendo_core_snes_backdrop(const superfriendo_core_sys *s);
/* Serialize machine state explicitly, excluding trace storage/identity and the test-only sync policy. */
uint32_t superfriendo_core_sys_write_state(const superfriendo_core_sys *s, uint8_t *dst, uint32_t cap);

/* Plan 11-01: the S0 snapshot (format id superfriendo-save-v1, docs/identifiers.tsv). Experimental: no cross-version promise.
 *
 * File layout, little endian, no pointers, no padding other than the named zero bytes:
 *   header 64 bytes: magic "XKQS" (4), version byte 0x02 (SUPERFRIENDO_SNAPSHOT_VERSION), three zero bytes, u32 header_len (64), profile id (24 bytes,
 *   NUL padded "s0-ntsc-lorom"), u32 content_size, u32 content CRC-32C (of the loaded cartridge bytes), u32 advanced,
 *   u32 last_audio_samples, u64 last_master_delta (the three facade-only scalars), u32 payload_len;
 *   payload: exactly the bytes of superfriendo_core_sys_write_state (SUPERFRIENDO_SNES_STATE_BYTES for an S0 machine);
 *   trailer: u32 CRC-32C over every byte before it.
 * 64 + 528408 + 4 = 528476 bytes (SUPERFRIENDO_SNAPSHOT_BYTES). CRC-32C detects accidental damage only; it is trivially forgeable and
 * is NOT an identity or integrity guarantee: the content CRC is not a binding to the cartridge, identity is the runner's
 * SHA-256 sidecar (plan 11-03). The trailer is checked before any field is parsed.
 *
 * Fields NOT serialized (excluded by design, reset to their superfriendo_core_sys_init value by every restore): the trace ring
 * (trace[]), trace_count, trace_mark, trace_fold, trace_overflow (observation only), sync_policy (test-only), the per-line
 * scratch snes_line_obj_color and snes_line_obj_prio (rewritten before use), snes_ppu_math_pad, snes_reserved0,
 * snes_reserved and snes_apu_pad (always zero), and the first-fault provenance block (fault_code, fault_stage, fault_pc,
 * fault_pbr, fault_opcode, fault_clock, cpu_opcode, fault_pad: observation only). The facade-only scalars travel in the
 * header. The immutable cartridge view
 * (rom) is not state. Any change to the struct needs a format-version decision and a write_state/read_state edit; the size
 * pin below fails first.
 *
 * Restore is staged: every field is validated before any is assigned, so a refusal leaves the state byte-identical.
 * Plan 11-02 completes the validation: every serialized field whose consumer indexes memory, loops, divides or gates a decision is
 * range checked (table: docs/checks.md "Per-field range table"), the scheduler conditions of snes_events_preflight are replayed at
 * the payload clock with the boundary invariants, the facade-only scalars are validated against the payload, and a snapshot of
 * a machine with fault != 0 is refused on both sides (snapshot.fault). A snapshot is taken and restored at an advance boundary only.
 *
 * Version byte: a restore refuses every other value (snapshot.version). A snapshot holds the SPC700 PC and registers but not the
 * boot ROM they index, so a change to the bytes of spc_boot_rom (c/apu/spc700.c), or to the meaning of a serialized word, needs a
 * new version even when the size does not change. Version 1: every build before the Phase 80 boot routine. Version 2: that
 * routine (its instructions moved and it keeps the last echo in A), and two former DMA reserved words hold the $4201 latch and
 * the VRAM read buffer. */
#define SUPERFRIENDO_SNAPSHOT_VERSION 2u
#define SUPERFRIENDO_SNAPSHOT_HEADER_BYTES 64u
#define SUPERFRIENDO_SNAPSHOT_TRAILER_BYTES 4u
#define SUPERFRIENDO_SNAPSHOT_PROFILE_BYTES 24u
#define SUPERFRIENDO_SNAPSHOT_BYTES (SUPERFRIENDO_SNAPSHOT_HEADER_BYTES + SUPERFRIENDO_SNES_STATE_BYTES + SUPERFRIENDO_SNAPSHOT_TRAILER_BYTES)
_Static_assert(sizeof(superfriendo_core_sys) == 529792u,
               "sizeof(superfriendo_core_sys) changed: a snapshot format-version decision and a write_state/read_state edit are required (plan 11-01)");

/* CRC-32C (Castagnoli, reflected polynomial 0x82F63B78, initial value and final xor all ones); the CRC of the ASCII bytes
 * 123456789 is 0xE3069283 and of zero bytes is 0. */
uint32_t superfriendo_core_crc32c(const uint8_t *bytes, uint32_t count);
/* Exact inverse of superfriendo_core_sys_write_state for an S0 payload of SUPERFRIENDO_SNES_STATE_BYTES bytes. Returns NULL on success or a
 * static refusal id (snapshot.length, snapshot.fault, snapshot.field, snapshot.reserved); a refusal changes nothing. */
const char *superfriendo_core_sys_read_state(superfriendo_core_sys *s, const uint8_t *src, uint32_t len);
/* NULL for a LoROM machine with no battery profile, else a refusal id: snapshot.profile for HiROM machines (no snapshot) and
 * snapshot.sram-unsupported for the battery profile (a snapshot would omit cartridge RAM; restore a battery file with the
 * SRAM import instead). */
const char *superfriendo_core_snes_snapshot_refusal(const superfriendo_core_snes *snes);
/* Write the whole snapshot (header, payload, trailer) of a powered-on S0 machine into dst. Returns SUPERFRIENDO_SNAPSHOT_BYTES, or 0
 * and a refusal id through refusal_out (non-NULL) when the machine is not an S0 machine, holds a fault, or dst is too small. */
uint32_t superfriendo_core_snes_snapshot_write(const superfriendo_core_snes *snes, uint32_t advanced, uint32_t last_audio_samples,
                                      uint64_t last_master_delta, uint8_t *dst, uint32_t cap, const char **refusal_out);
/* Validate and apply a snapshot to a loaded S0 machine of the same content. Returns NULL on success (and only then writes
 * the three facade-only scalars) or a static refusal id: snapshot.length, snapshot.trailing, snapshot.crc, snapshot.magic,
 * snapshot.version, snapshot.reserved, snapshot.profile, snapshot.content, snapshot.fault, snapshot.field. Check order:
 * size, trailer CRC, header fields, payload validation, then the commit. */
const char *superfriendo_core_snes_snapshot_restore(superfriendo_core_snes *snes, const uint8_t *bytes, uint32_t size,
                                           uint32_t *advanced_out, uint32_t *last_audio_samples_out,
                                           uint64_t *last_master_delta_out);

/* The boundary. addr24 is masked to 24 bits. Time advances here and nowhere else (D-10). */
uint32_t superfriendo_core_bus_read(superfriendo_core_sys *s, uint32_t addr24, uint32_t pins);
void superfriendo_core_bus_write(superfriendo_core_sys *s, uint32_t addr24, uint32_t data, uint32_t pins);
/* An internal cycle: cost 6, no device, no latch change. addr24 may be SUPERFRIENDO_BUS_NO_ADDR. */
void superfriendo_core_bus_idle(superfriendo_core_sys *s, uint32_t addr24);
/* The pack a VDA read of addr24 would return, with no clock, latch, counter or trace change. */
uint32_t superfriendo_core_bus_peek(const superfriendo_core_sys *s, uint32_t addr24);
/* From now on no bus cycle starts before `until` (monotone; a hold not later than the clock or than
 * the current hold is a no-op; the owner is recorded only when the hold grows). A growing request is
 * refused unchanged if its stall exceeds UINT32_MAX or its deadline leaves no room for a 12-clock
 * access before SUPERFRIENDO_CLOCK_MAX. */
uint32_t superfriendo_core_bus_hold(superfriendo_core_sys *s, uint32_t owner, uint64_t until);
/* Master clocks the access (addr24, pins) costs right now. Pure function of the address, the pins,
 * memsel and the mode. */
uint32_t superfriendo_core_bus_cost(const superfriendo_core_sys *s, uint32_t addr24, uint32_t pins);
/* Pure merge: dev = value | driven << 8; the undriven bits come from the latch `src` selects. */
uint32_t superfriendo_core_bus_merge(const superfriendo_core_sys *s, uint32_t dev, uint32_t src);

/* CPU opcode tables (plan 02-03, D-18). The tables are generated by scripts/gen-cpu-tables.sh from
 * docs/cpu/opcodes.tsv (the WDC W65C816S datasheet, March 13 2024 edition) into c/core/cpu_tables.inc.
 * superfriendo_core_cpu_opinfo packs the row of an opcode (op is masked to 8 bits):
 *   bits 7:0 mnemonic id (0-91, sorted name order), bits 15:8 mode id (0-23, Table 5-6 order),
 *   bits 19:16 instruction bytes, bits 24:20 base cycles (M = X = 1, no page cross, branch not taken),
 *   bits 27:25 class (0 R, 1 W, 2 RMW, 3 A, 4 S), bits 29:28 width (0 none, 1 M, 2 X).
 * The name accessors return a pointer into a constant table, or an empty string for an out-of-range id. */
uint32_t superfriendo_core_cpu_opinfo(uint32_t op);
const char *superfriendo_core_cpu_mnemonic_name(uint32_t id);
const char *superfriendo_core_cpu_mode_name(uint32_t id);

/* The CPU (plan 02-04, CPU-01). One call executes one instruction through the bus boundary. It snapshots
 * E/M/X before the first cycle (the boundary appends them to every trace pin byte of the step and clears
 * them when the step returns), returns SUPERFRIENDO_STEP_DONE, SUPERFRIENDO_STEP_CONTINUE (a block move between bytes),
 * SUPERFRIENDO_STEP_HALTED or SUPERFRIENDO_STEP_FAULT. An opcode this build does not implement performs its opcode fetch,
 * sets fault = 1 and returns FAULT; a non-zero fault is sticky and returns FAULT with no bus cycle. */
uint32_t superfriendo_core_cpu_step(superfriendo_core_sys *s);
/* Bitmask of broken CPU invariants (0 = none): 1 E = 1 with M or X clear, 2 E = 1 with the S high byte not $01,
 * 4 X flag set with an index high byte non-zero, 8 a register out of range. Non-zero also sets fault = 2. */
uint32_t superfriendo_core_cpu_invariants(superfriendo_core_sys *s);
/* Serialize the CPU fields, little endian, field by field. Returns SUPERFRIENDO_CPU_STATE_BYTES, or 0 when cap is smaller. */
uint32_t superfriendo_core_cpu_write_state(const superfriendo_core_sys *s, uint8_t *dst, uint32_t cap);
/* Restore them. Returns 0 on success; returns 1 and changes nothing when len is not SUPERFRIENDO_CPU_STATE_BYTES or a
 * value is out of range. */
uint32_t superfriendo_core_cpu_read_state(superfriendo_core_sys *s, const uint8_t *src, uint32_t len);

/* Debug API (D-03): declared here only, never in superfriendo.h, never used by the facade, all off in the
 * all-zero state. */
/* Raise a fault at a raise site: on the first NONE -> fault transition it freezes stage, pc, pbr, the
 * last fetched opcode and the clock in the provenance block, then always assigns the sticky code (last
 * assignment wins, as before). One call site per fault; never called on a successful advance. */
void superfriendo_core_fault_set(superfriendo_core_sys *s, uint32_t code, uint32_t stage);
/* Enable flat mode. Returns 1 and changes nothing when tail_bytes < 16 MiB or a bus cycle already
 * happened; else enables it and returns 0. */
uint32_t superfriendo_core_debug_set_flat(superfriendo_core_sys *s, uint32_t tail_bytes);
/* Preload a latch (SUPERFRIENDO_LATCH_*, value masked to 8 bits); an unknown owner is ignored. */
void superfriendo_core_debug_set_latch(superfriendo_core_sys *s, uint32_t owner, uint32_t value);
/* The harness drained the trace: sets trace_mark = trace_count (the overflow flag stays sticky). */
void superfriendo_core_debug_trace_mark(superfriendo_core_sys *s);
/* Set the architectural registers exactly as given (no mode normalisation, so a vector's initial state is
 * reproduced). Returns 1 and changes nothing when a value is out of range (pc, sp, a, x, y, d at most 65535;
 * p, dbr, pbr at most 255; e 0 or 1); else stores them, clears halt, pend, fault, the first-fault provenance
 * record and pins_emx and returns 0. */
uint32_t superfriendo_core_debug_set_regs(superfriendo_core_sys *s, uint32_t pc, uint32_t sp, uint32_t p, uint32_t a, uint32_t x,
                                 uint32_t y, uint32_t dbr, uint32_t d, uint32_t pbr, uint32_t e);
/* One-shot injector and interrupt-line hooks; reachable only through the test/debug core header. */
/* Arm the test-only one-shot stall. Returns SUPERFRIENDO_REQUEST_REFUSED unchanged if len exceeds the trace's
 * 32-bit stall field or cannot fit with a maximum access in the supported clock range. */
uint32_t superfriendo_core_debug_arm_stall(superfriendo_core_sys *s, uint64_t ordinal, uint64_t len);
void superfriendo_core_sched_irq(superfriendo_core_sys *s, uint64_t at);
void superfriendo_core_sched_nmi(superfriendo_core_sys *s, uint64_t at);
uint32_t superfriendo_core_debug_set_sync_policy(superfriendo_core_sys *s, uint32_t policy);
void superfriendo_core_debug_enable_probe(superfriendo_core_sys *s, uint32_t base24);

#endif /* SUPERFRIENDO_SYS_H */
