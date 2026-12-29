/*
 * sys.c - unity root of the 65C816 machine core (plan 02-01; D-01). Parts are .inc files included
 * below; this file is the only translation unit, so the purity rows judge it as one object. Header
 * rules (no libc, no heap, no mutable globals, explicit loops, scalar returns) are in sys.h.
 */
#include "sys.h"

#define SNES_AUDIO_SAMPLE_NUMERATOR 4000ull
#define SNES_AUDIO_SAMPLE_DENOMINATOR 2684659ull

static uint32_t snes_device_word(const superfriendo_core_sys *s, uint32_t addr24, uint32_t row);
static void snes_read_effect(superfriendo_core_sys *s, uint32_t addr24, uint64_t start, uint32_t cost);
static void snes_after_access(superfriendo_core_sys *s);
static void snes_write(superfriendo_core_sys *s, uint32_t addr24, uint32_t data, uint64_t start, uint32_t cost);
static void snes_settle_events(superfriendo_core_sys *s, uint64_t t);
static uint32_t snes_events_preflight(const superfriendo_core_sys *s, uint64_t t);
static void snes_init_beam(superfriendo_core_sys *s);
static uint32_t snes_next_frame_clock(const superfriendo_core_sys *s, uint64_t *out);
static uint32_t snes_write_state(const superfriendo_core_sys *s, uint8_t *dst, uint32_t cap);
static uint32_t snes_ppu_vram_supported(const superfriendo_core_sys *s);
static void snes_ppu_increment_vram(superfriendo_core_sys *s);
static void snes_ppu_write(superfriendo_core_sys *s, uint32_t reg, uint32_t data);
static void snes_render_line(superfriendo_core_sys *s, uint32_t y);
static void snes_publish_frame(superfriendo_core_sys *s);
static void snes_hdma_init(superfriendo_core_sys *s);
static void snes_hdma_line(superfriendo_core_sys *s);
static uint32_t snes_audio_project(const superfriendo_core_sys *s, uint64_t t, uint64_t *total_out, uint32_t *remainder_out);
static uint32_t snes_audio_advance(superfriendo_core_sys *s, uint64_t t);
static uint32_t snes_dma_preflight_unit(superfriendo_core_sys *s, uint64_t start_floor);
static uint32_t snes_dma_service(superfriendo_core_sys *s, uint64_t target, uint64_t frame_before, uint32_t *yielded);

/* The audio units are parts of this unity translation unit (plan 07-07); each is also a standalone unit under c/apu. */
#include "../apu/spc700.c"
#include "../apu/dsp.c"

static void snes_apu_catch_up(superfriendo_core_sys *s);
static void snes_apu_reset(superfriendo_core_sys *s);

/* First-fault provenance (Phase 31, D-04..D-06). Capture only on the first NONE -> fault transition; the
 * sticky code keeps the last assignment exactly as before. Defined before the .inc parts so every raise
 * site and the lifecycle resets see it. */
void superfriendo_core_fault_set(superfriendo_core_sys *s, uint32_t code, uint32_t stage) {
  if (s->fault == SUPERFRIENDO_FAULT_NONE) {
    s->fault_code = code;
    s->fault_stage = stage;
    s->fault_pc = s->pc;
    s->fault_pbr = s->pbr;
    s->fault_opcode = s->cpu_opcode;
    s->fault_clock = s->clock;
  }
  s->fault = code; /* sticky: last assignment wins, as today */
}

/* Zero the provenance block and the live opcode, then reset the sticky code. Covers every byte including
 * fault_pad, so superfriendo_core_sys_init stays byte-identical for case init.writes-every-byte. */
static void superfriendo_core_fault_clear(superfriendo_core_sys *s) {
  s->fault_code = 0u;
  s->fault_stage = 0u;
  s->fault_pc = 0u;
  s->fault_pbr = 0u;
  s->fault_opcode = 0u;
  s->fault_clock = 0u;
  s->cpu_opcode = 0u;
  s->fault_pad[0] = 0u;
  s->fault_pad[1] = 0u;
  s->fault_pad[2] = 0u;
  s->fault_pad[3] = 0u;
  s->fault = SUPERFRIENDO_FAULT_NONE;
}

#include "sched.inc"

/* Size shape and two-part mapping (Phase 55; SIZE-01..04). One rule shared by both validators, the admit descriptor
 * and the bus: a content size is admissible when it is a power of two or the sum of exactly two distinct powers of
 * two; the larger block occupies the low mapped addresses and the smaller block repeats to the next power of two.
 * Static and total, no libc, no division, no aggregate copy (the codegen rules in sys.h). Defined before bus.inc so
 * the bus and both validators see the same functions. */
static uint32_t snes_size_shape_ok(uint32_t n) {
  uint32_t rest;
  if (n == 0u) return 0u;
  if ((n & (n - 1u)) == 0u) return 1u; /* power of two */
  rest = n & (n - 1u);                 /* clear the lowest set bit */
  return (rest & (rest - 1u)) == 0u ? 1u : 0u; /* exactly one bit remains: the sum of two distinct powers */
}

static uint32_t snes_next_pow2(uint32_t n) {
  uint32_t p = 1u;
  while (p < n) p <<= 1u;
  return p;
}

/* The stripped content size (SIZE-04): a copier prefix is exactly 512 bytes past a 32 KiB boundary. */
static uint32_t snes_content_bytes(uint32_t file_bytes) {
  return ((file_bytes & 0x7FFFu) == 0x200u) ? file_bytes - 512u : file_bytes;
}

/* Two-part mirror (SIZE-02): index -> file offset. byte_count must satisfy snes_size_shape_ok. */
static uint32_t snes_map_offset(uint32_t index, uint32_t byte_count) {
  uint32_t mapped = snes_next_pow2(byte_count); /* the mapped span: a power of two at or above byte_count */
  uint32_t low = 1u;
  uint32_t high;
  uint32_t i;
  if ((byte_count & (byte_count - 1u)) == 0u) return index & (byte_count - 1u); /* power of two: the existing mask */
  while ((low << 1u) <= byte_count) low <<= 1u; /* the highest power of two not above byte_count */
  high = byte_count - low;
  i = index & (mapped - 1u); /* mapped is a power of two, so this is index mod mapped */
  if (i < low) return i;
  return low + ((i - low) & (high - 1u));
}

/* Checksum markers (Phase 56, HEADER-01): the complement/checksum pair is metadata, never a content gate. ABSENT covers
 * an inconsistent pair and the degenerate 0/0xFFFF field; VERIFIED and MISMATCH compare the folded byte sum with the
 * declared checksum. Header markers (HEADER-02): PRESENT is 0 so an all-zero descriptor still reads as the declared path. */
#define SNES_CHECKSUM_ABSENT 0u
#define SNES_CHECKSUM_VERIFIED 1u
#define SNES_CHECKSUM_MISMATCH 2u
#define SNES_HEADER_PRESENT 0u
#define SNES_HEADER_ABSENT 1u

/* Folded checksum (Phase 56, HEADER-01): sum the normalized next_pow2 view through snes_map_offset with the four pair
 * bytes substituted by the documented preset (complement 0xFFFF, checksum 0x0000), exactly as tools/gen-cart.c and
 * tools/gen-size.c build their images (docs/cart-map-sources.md row 12). The stored pair is never read, so the sum is
 * independent of it. Static and total, no libc, no division, no aggregate copy (the codegen rules in sys.h). */
static uint32_t snes_checksum_fold(const uint8_t *content, uint32_t content_bytes, uint32_t header_offset) {
  uint32_t mapped = snes_next_pow2(content_bytes);
  uint32_t sum = 0u;
  uint32_t i;
  for (i = 0u; i < mapped; i++) {
    uint32_t off = snes_map_offset(i, content_bytes);
    if (off >= header_offset + 0x1Cu && off < header_offset + 0x20u)
      sum += (off == header_offset + 0x1Cu || off == header_offset + 0x1Du) ? 0xFFu : 0x00u; /* the 0xFFFF/0x0000 preset */
    else
      sum += content[off];
  }
  return sum & 0xFFFFu;
}

/* The checksum marker for one declared header: absent for an inconsistent pair or a 0/0xFFFF field, otherwise verified
 * when the fold equals the declared checksum and mismatch when it does not. Never a refusal. */
static uint32_t snes_checksum_state(const uint8_t *content, uint32_t content_bytes, uint32_t header_offset) {
  uint32_t complement = (uint32_t)content[header_offset + 0x1Cu] | ((uint32_t)content[header_offset + 0x1Du] << 8);
  uint32_t checksum = (uint32_t)content[header_offset + 0x1Eu] | ((uint32_t)content[header_offset + 0x1Fu] << 8);
  if ((checksum ^ complement) != 0xFFFFu || checksum == 0u || checksum == 0xFFFFu) return SNES_CHECKSUM_ABSENT;
  if (snes_checksum_fold(content, content_bytes, header_offset) == checksum) return SNES_CHECKSUM_VERIFIED;
  return SNES_CHECKSUM_MISMATCH;
}

#include "bus.inc"

void superfriendo_core_sys_init(superfriendo_core_sys *s) {
  uint32_t i;
  uint32_t j;
  s->clock = 0u;
  s->accesses = 0u;
  s->hold_until = 0u;
  s->stall_total = 0u;
  s->inj_ordinal = 0u;
  s->inj_len = 0u;
  s->probe_clock = 0u;
  s->trace_count = 0u;
  s->trace_mark = 0u;
  s->trace_fold = 0xcbf29ce484222325ull;
  s->phase0 = 0u;
  s->poll_clock = ~(uint64_t)0u;
  s->nmi_edge_at = ~(uint64_t)0u;
  s->irq_assert_at = ~(uint64_t)0u;
  s->flat_mode = 0u;
  s->flat_bytes = 0u;
  s->snes_enabled = 0u;
  s->snes_reserved0 = 0u;
  s->snes_reserved = 0u;
  s->snes_next_line_clock = 0u;
  s->snes_last_frame_clock = 0u;
  s->snes_frame_clock = 0u;
  s->snes_frame_time = 0u;
  s->snes_frame_id = 0u;
  s->snes_line = 0u;
  s->snes_horizontal = 0u;
  s->snes_vblank = 0u;
  s->snes_field = 0u;
  s->snes_region = 0u;
  s->snes_pending_frame = 0u;
  s->snes_nmitimen = 0u;
  s->snes_h_timer = 0u;
  s->snes_v_timer = 0u;
  s->snes_nmi_status = 0u;
  s->snes_irq_status = 0u;
  s->snes_ack_pending = 0u;
  s->snes_event_cursor = 0u;
  s->snes_pad_buttons = 0u;
  s->snes_input_head = 0u;
  s->snes_input_count = 0u;
  s->snes_input_last_at = 0u;
  s->snes_input_has_last = 0u;
  s->snes_input_applied = 0u;
  s->snes_manual_latched = 0u;
  s->snes_manual_index = 0u;
  s->snes_manual_strobe = 0u;
  s->snes_pad_read_pending = 0u;
  s->snes_auto_captured = 0u;
  s->snes_auto_published = 0u;
  s->snes_auto_busy = 0u;
  s->snes_auto_start_at = 0u;
  s->snes_auto_end_at = 0u;
  for (i = 0u; i < SUPERFRIENDO_SNES_INPUT_QUEUE_CAP; i++) {
    s->snes_input_at[i] = 0u;
    s->snes_input_state[i] = 0u;
  }
  s->snes_input_reserved0 = 0u;
  s->snes_input_reserved = 0u;
  s->snes_input_reserved1 = 0u;
  s->memsel = 0u;
  s->hold_owner = SUPERFRIENDO_HOLD_NONE;
  s->latch_cpu = 0u;
  s->latch_ppu1 = 0u;
  s->latch_ppu2 = 0u;
  s->latch_cpuint = 0u;
  s->trace_overflow = 0u;
  s->c = 0u;
  s->x = 0u;
  s->y = 0u;
  s->s = 0u;
  s->d = 0u;
  s->pc = 0u;
  s->dbr = 0u;
  s->pbr = 0u;
  s->p = 0u;
  s->e = 0u;
  s->halt = 0u;
  s->pend = 0u;
  s->pins_emx = 0u;
  superfriendo_core_fault_clear(s);
  s->sync_policy = 0u;
  s->probe_enabled = 0u;
  s->probe_base = 0u;
  s->probe_lfsr = 0xACE1u;
  s->probe_div = 1u;
  s->pad0 = 0u;
  s->pad1 = 0u;
  s->pad2 = 0u;
  s->pad3 = 0u;
  s->pad4 = 0u;
  s->pad5 = 0u;
  s->pad6 = 0u;
  s->pad7 = 0u;
  for (i = 0u; i < SUPERFRIENDO_TRACE_RECORDS; i++) {
    s->trace[i].t_start = 0u;
    s->trace[i].w0 = 0u;
    s->trace[i].w1 = 0u;
    s->trace[i].cost = 0u;
    s->trace[i].stall = 0u;
  }
  for (i = 0u; i < SUPERFRIENDO_WRAM_BYTES; i++) s->wram[i] = 0u;
  for (i = 0u; i < SUPERFRIENDO_SNES_FRAME_BYTES; i++) s->snes_framebuffer[i] = 0u;
  s->snes_ppu_inidisp = 0u;
  s->snes_ppu_bgmode = 0u;
  s->snes_ppu_bg1sc = 0u;
  s->snes_ppu_bg12nba = 0u;
  s->snes_ppu_vmain = 0u;
  s->snes_ppu_vram_addr = 0u;
  s->snes_ppu_cgram_addr = 0u;
  s->snes_ppu_cgram_latch = 0u;
  s->snes_ppu_cgram_write_high = 0u;
  s->snes_ppu_cgram_read_high = 0u;
  s->snes_ppu_tm = 0u;
  s->snes_ppu_read_pending = 0u;
  for (i = 0u; i < SUPERFRIENDO_SNES_PPU_VRAM_BYTES; i++) s->snes_vram[i] = 0u;
  for (i = 0u; i < SUPERFRIENDO_SNES_PPU_CGRAM_BYTES; i++) s->snes_cgram[i] = 0u;
  for (i = 0u; i < SUPERFRIENDO_SNES_DMA_CHANNELS; i++) {
    for (j = 0u; j < SUPERFRIENDO_SNES_DMA_REGS; j++) s->snes_dma_regs[i][j] = 0u;
    s->snes_dma_remaining[i] = 0u;
  }
  s->snes_dma_pending_mask = 0u;
  s->snes_dma_active = 0u;
  s->snes_dma_channel = 0u;
  s->snes_dma_pattern_index = 0u;
  s->snes_wrio_inv = 0u; /* $4201 = $FF (SNESdev MMIO registers) */
  s->snes_vram_prefetch = 0u;
  s->snes_dma_last_start = 0u;
  s->snes_dma_last_end = 0u;
  s->snes_dma_bytes_total = 0u;
  s->snes_audio_epoch = 0u;
  s->snes_audio_clock = 0u;
  s->snes_audio_samples_total = 0u;
  s->snes_audio_frame_origin_total = 0u;
  s->snes_audio_frame_samples = 0u;
  s->snes_audio_remainder = 0u;
  s->snes_audio_reserved = 0u;
  s->snes_apu_cycles = 0u;
  s->snes_apu_dsp_n = 0u;
  superfriendo_core_spc700_init(&s->snes_spc);
  superfriendo_core_dsp_init(&s->snes_dsp);
  for (i = 0u; i < SUPERFRIENDO_SNES_APU_RING_SAMPLES * 4u; i++) s->snes_audio_ring[i] = 0u;
  for (i = 0u; i < 8u; i++) s->snes_apu_pad[i] = 0u;
  s->snes_wrmpya = 0u;
  s->snes_wrdiv = 0u;
  s->snes_rddiv = 0u;
  s->snes_rdmpy = 0u;
  s->snes_ppu_obsel = 0u;
  s->snes_ppu_oam_addr = 0u;
  s->snes_ppu_oam_latch = 0u;
  s->snes_ppu_bg2sc = 0u;
  s->snes_ppu_bg3sc = 0u;
  s->snes_ppu_bg34nba = 0u;
  s->snes_ppu_ofs_latch = 0u;
  s->snes_ppu_hofs_latch = 0u;
  for (i = 0u; i < 4u; i++) {
    s->snes_ppu_hofs[i] = 0u;
    s->snes_ppu_vofs[i] = 0u;
  }
  s->snes_ppu_log_count = 0u;
  for (i = 0u; i < SUPERFRIENDO_SNES_PPU_LOG_ENTRIES; i++) {
    s->snes_ppu_log[i][0] = 0u;
    s->snes_ppu_log[i][1] = 0u;
  }
  s->snes_ppu_w12sel = 0u;
  s->snes_ppu_w34sel = 0u;
  s->snes_ppu_wobjsel = 0u;
  for (i = 0u; i < 4u; i++) s->snes_ppu_wh[i] = 0u;
  s->snes_ppu_wbglog = 0u;
  s->snes_ppu_wobjlog = 0u;
  s->snes_ppu_ts = 0u;
  s->snes_ppu_tmw = 0u;
  s->snes_ppu_tsw = 0u;
  s->snes_ppu_cgwsel = 0u;
  s->snes_ppu_cgadsub = 0u;
  for (i = 0u; i < 3u; i++) s->snes_ppu_fixed[i] = 0u;
  s->snes_ppu_m7sel = 0u;
  for (i = 0u; i < 4u; i++) s->snes_ppu_m7[i] = 0u;
  s->snes_ppu_m7x = 0u;
  s->snes_ppu_m7y = 0u;
  s->snes_ppu_m7hofs = 0u;
  s->snes_ppu_m7vofs = 0u;
  s->snes_ppu_m7_latch = 0u;
  s->snes_ppu_math_pad[0] = 0u;
  s->snes_ppu_mosaic = 0u;
  s->snes_ppu_setini = 0u;
  s->snes_ppu_bg4sc = 0u;
  s->snes_hdma_enable = 0u;
  for (i = 0u; i < SUPERFRIENDO_SNES_DMA_CHANNELS; i++) s->snes_hdma_state[i] = 0u;
  s->snes_wram_port_addr = 0u;
  s->snes_ppu_beam = 0u;
  s->snes_ppu_stat = 0u;
  for (i = 0u; i < SUPERFRIENDO_SNES_OAM_BYTES; i++) s->snes_oam[i] = 0u;
  for (i = 0u; i < SUPERFRIENDO_SNES_FRAME_BYTES; i++) s->snes_work_frame[i] = 0u;
  for (i = 0u; i < 256u; i++) {
    s->snes_line_obj_color[i] = 0u;
    s->snes_line_obj_prio[i] = 0u;
  }
}

uint32_t superfriendo_core_debug_set_flat(superfriendo_core_sys *s, uint32_t tail_bytes) {
  if (tail_bytes < SUPERFRIENDO_FLAT_BYTES || s->accesses != 0u || s->snes_enabled != 0u) return 1u;
  s->flat_mode = 1u;
  s->flat_bytes = SUPERFRIENDO_FLAT_BYTES;
  return 0u;
}

void superfriendo_core_debug_set_latch(superfriendo_core_sys *s, uint32_t owner, uint32_t value) {
  uint32_t v = value & 0xFFu;
  if (owner == SUPERFRIENDO_LATCH_CPU) s->latch_cpu = v;
  else if (owner == SUPERFRIENDO_LATCH_PPU1) s->latch_ppu1 = v;
  else if (owner == SUPERFRIENDO_LATCH_PPU2) s->latch_ppu2 = v;
  else if (owner == SUPERFRIENDO_LATCH_CPUINT) s->latch_cpuint = v;
}

void superfriendo_core_debug_trace_mark(superfriendo_core_sys *s) {
  s->trace_mark = s->trace_count;
}

/* Plan 11-06: read-only access to the bus trace ring by ordinal (production name; no mark, no mutation). The retained window
 * is the last SUPERFRIENDO_TRACE_RECORDS (32) appended records: ordinals first <= n < trace_count with first = trace_count - 32 once
 * more than 32 were appended, else 0. The record of ordinal n lives in slot n & 31 (bus_trace_initiated). The copy is
 * field by field: a struct assignment may call memcpy, which the core must not import. */
uint32_t superfriendo_core_snes_trace_read(const superfriendo_core_sys *s, uint64_t ordinal, superfriendo_core_trace *out) {
  uint64_t first = s->trace_count > (uint64_t)SUPERFRIENDO_TRACE_RECORDS ? s->trace_count - (uint64_t)SUPERFRIENDO_TRACE_RECORDS : 0u;
  const superfriendo_core_trace *slot;
  if (out == (superfriendo_core_trace *)0 || ordinal < first || ordinal >= s->trace_count) return 0u;
  slot = &s->trace[ordinal & (uint64_t)(SUPERFRIENDO_TRACE_RECORDS - 1u)];
  out->t_start = slot->t_start;
  out->w0 = slot->w0;
  out->w1 = slot->w1;
  out->cost = slot->cost;
  out->stall = slot->stall;
  return 1u;
}

/* Cumulative counters of the trace consumer: records appended since init and bytes moved by general DMA since init. Read only. */
void superfriendo_core_snes_trace_counters(const superfriendo_core_sys *s, uint64_t *records, uint64_t *dma_bytes) {
  *records = s->trace_count;
  *dma_bytes = s->snes_dma_bytes_total;
}

#include "power_on.inc"

#include "cpu_tables.inc"

#include "cpu_modes.inc"

#include "cpu_exec.inc"

#include "cpu_special.inc"

static const char k_empty_name[1] = {0};

uint32_t superfriendo_core_cpu_opinfo(uint32_t op) {
  uint32_t i = op & 0xFFu;
  return (uint32_t)k_op_mnemonic[i] | ((uint32_t)k_op_mode[i] << 8) | ((uint32_t)k_op_bytes[i] << 16) |
         ((uint32_t)k_op_cycles[i] << 20) | ((uint32_t)k_op_class[i] << 25) | ((uint32_t)k_op_width[i] << 28);
}

const char *superfriendo_core_cpu_mnemonic_name(uint32_t id) {
  if (id >= 92u) return k_empty_name;
  return k_mn_names[id];
}

const char *superfriendo_core_cpu_mode_name(uint32_t id) {
  if (id >= 24u) return k_empty_name;
  return k_mode_names[id];
}

static uint32_t snes_word_le(const uint8_t *bytes, uint32_t offset) {
  return (uint32_t)bytes[offset] | ((uint32_t)bytes[offset + 1u] << 8);
}

static uint32_t snes_header_looks_lorom(const uint8_t *rom, uint32_t byte_count, uint32_t offset) {
  uint32_t mode;
  uint32_t reset;
  uint32_t complement;
  uint32_t checksum;
  if (offset > byte_count || byte_count - offset < 0x40u) return 0u;
  mode = rom[offset + 0x15u];
  if (mode != 0x20u && mode != 0x30u) return 0u;
  if (rom[offset + 0x16u] != 0u || rom[offset + 0x18u] != 0u || rom[offset + 0x17u] > 12u || rom[offset + 0x19u] > 1u)
    return 0u;
  reset = snes_word_le(rom, offset + 0x3Cu);
  complement = snes_word_le(rom, offset + 0x1Cu);
  checksum = snes_word_le(rom, offset + 0x1Eu);
  if (reset < 0x8000u || (checksum ^ complement) != 0xFFFFu || checksum == 0u || checksum == 0xFFFFu) return 0u;
  return 1u;
}

#define SNES_HIROM_HEADER 0xFFC0u /* the one header offset of the HiROM profile (profile-bound, no scoring) */

/* New predicate for the HiROM profile (the LoROM predicate above is never edited): same field rules, mode 0x21 or 0x31. */
static uint32_t snes_header_looks_hirom(const uint8_t *rom, uint32_t byte_count, uint32_t offset) {
  uint32_t mode;
  uint32_t reset;
  uint32_t complement;
  uint32_t checksum;
  if (offset > byte_count || byte_count - offset < 0x40u) return 0u;
  mode = rom[offset + 0x15u];
  if (mode != 0x21u && mode != 0x31u) return 0u;
  if (rom[offset + 0x16u] != 0u || rom[offset + 0x18u] != 0u || rom[offset + 0x17u] > 12u || rom[offset + 0x19u] > 1u)
    return 0u;
  reset = snes_word_le(rom, offset + 0x3Cu);
  complement = snes_word_le(rom, offset + 0x1Cu);
  checksum = snes_word_le(rom, offset + 0x1Eu);
  if (reset < 0x8000u || (checksum ^ complement) != 0xFFFFu || checksum == 0u || checksum == 0xFFFFu) return 0u;
  return 1u;
}

/* Structural header presence (Phase 56, HEADER-02): the frozen field rules WITHOUT the checksum pair and WITHOUT the
 * region cap. A header is present when the type, SRAM size, ROM size code and reset vector are sane; the checksum is
 * metadata and the region is classified separately (Phase 54). The shared body is also the unmodelled-mode gate. */
static uint32_t snes_header_fields_sane(const uint8_t *rom, uint32_t byte_count, uint32_t offset) {
  if (offset > byte_count || byte_count - offset < 0x40u) return 0u;
  if (rom[offset + 0x16u] != 0u || rom[offset + 0x18u] != 0u || rom[offset + 0x17u] > 12u) return 0u;
  return snes_word_le(rom, offset + 0x3Cu) >= 0x8000u ? 1u : 0u;
}

/* The structural LoROM twin: the sane fields plus map mode 0x20 or 0x30 at +0x15. */
static uint32_t snes_header_struct_lorom(const uint8_t *rom, uint32_t byte_count, uint32_t offset) {
  if (snes_header_fields_sane(rom, byte_count, offset) == 0u) return 0u;
  return (rom[offset + 0x15u] == 0x20u || rom[offset + 0x15u] == 0x30u) ? 1u : 0u;
}

/* The structural HiROM twin: the sane fields plus map mode 0x21 or 0x31 at +0x15. */
static uint32_t snes_header_struct_hirom(const uint8_t *rom, uint32_t byte_count, uint32_t offset) {
  if (snes_header_fields_sane(rom, byte_count, offset) == 0u) return 0u;
  return (rom[offset + 0x15u] == 0x21u || rom[offset + 0x15u] == 0x31u) ? 1u : 0u;
}

/* Plausible 65816 entry opcodes (Phase 56, HEADER-03): a small documented model rule, not a hardware observation. A
 * headerless image's reset target counts as a mapping candidate only when its first byte is one of these; anything
 * outside the set scores zero. The set is exactly the locked list: SEI, CLD, CLC, SEC, XCE, REP, SEP, LDA/LDX/LDY
 * immediate, STA/STX/STY absolute, JML, JMP absolute, PHK, PLB, TAX, TAY, INX, INY, DEX, DEY and BRA. */
static uint32_t snes_plausible_entry(uint32_t opcode) {
  switch (opcode) {
    case 0x78u: case 0xD8u: case 0x18u: case 0x38u: case 0xFBu:
    case 0xC2u: case 0xE2u: case 0xA9u: case 0xA2u: case 0xA0u:
    case 0x8Du: case 0x8Eu: case 0x8Cu: case 0x5Cu: case 0x4Cu:
    case 0x4Bu: case 0xABu: case 0xAAu: case 0xA8u: case 0xE8u:
    case 0xC8u: case 0xCAu: case 0x88u: case 0x80u:
      return 1u;
    default:
      return 0u;
  }
}

/* Inference score (Phase 56, HEADER-03): +1 for a readable reset vector >= 0x8000, +1 for a plausible 65816 entry
 * opcode at the mapped reset target. 0..2; a candidate qualifies iff score == 2 (the one absolute threshold, with the
 * runner-up strictly below it: a margin of at least 1). The reset target goes through the same index rule the bus
 * uses (bus.inc): LoROM keeps the low 15 bits (0x8000 -> index 0), HiROM keeps the full 16-bit offset (0x8000 ->
 * index 0x8000). The vector and the target are both bounds-checked against content_bytes before any read (T-56-06). */
static uint32_t snes_infer_score(const uint8_t *content, uint32_t content_bytes, uint32_t mapping) {
  uint32_t vector_off = (mapping == 1u) ? 0xFFFCu : 0x7FFCu;
  uint32_t reset;
  uint32_t target_index;
  uint32_t target;
  if (vector_off + 2u > content_bytes) return 0u;
  reset = snes_word_le(content, vector_off);
  if (reset < 0x8000u) return 0u;
  target_index = (mapping == 1u) ? reset : (reset & 0x7FFFu);
  target = snes_map_offset(target_index, content_bytes);
  if (target < content_bytes && snes_plausible_entry((uint32_t)content[target]) != 0u) return 2u;
  return 1u;
}

/* Unmodelled mappings (Phase 56, HEADER-04): the reachable non-LoROM/HiROM map modes S-DD1 (0x22/0x32), SA-1 (0x23/
 * 0x33) and SPC7110 (0x2A/0x3A). 0x21/0x31 (HiROM) and 0x25/0x35 (ExHiROM) keep their existing unconditional refusal
 * clauses. Two rules refuse these six as snes.mapping-unsupported: the other header fields are sane (chipset type 0 and
 * SRAM size 0), or the header is a chip header (snes_chip_header below, D-81-01). A mode byte that meets neither falls
 * through, so an incidental one on a headerless image still reaches inference. A refusal is not chip support. */
static uint32_t snes_unmodelled_mode(uint32_t mode) {
  return (mode == 0x22u || mode == 0x23u || mode == 0x2Au || mode == 0x32u || mode == 0x33u || mode == 0x3Au) ? 1u : 0u;
}

/* A chip cartridge header (D-81-01; docs/cart-map-sources.md row 18): one of the six map modes above, a chipset byte of
 * that mode's family (high nibble 4 for S-DD1, 3 for SA-1, 0xF for SPC7110, low nibble 3 or more), a sane size code and
 * reset vector, and a consistent non-degenerate complement/checksum pair. The pair keeps a headerless image that matches
 * the other bytes by accident admitted; the byte sum is not computed here. The SRAM size and the region are not read. */
static uint32_t snes_chip_header(const uint8_t *rom, uint32_t byte_count, uint32_t offset) {
  uint32_t mode;
  uint32_t type;
  uint32_t family;
  uint32_t chip_complement;
  uint32_t chip_checksum;
  if (offset > byte_count || byte_count - offset < 0x40u) return 0u;
  mode = rom[offset + 0x15u];
  if (snes_unmodelled_mode(mode) == 0u) return 0u;
  type = rom[offset + 0x16u];
  family = ((mode & 0x0Fu) == 0x2u) ? 0x4u : (((mode & 0x0Fu) == 0x3u) ? 0x3u : 0xFu);
  if ((type >> 4) != family || (type & 0x0Fu) < 3u) return 0u;
  if (rom[offset + 0x17u] > 12u || snes_word_le(rom, offset + 0x3Cu) < 0x8000u) return 0u;
  chip_complement = snes_word_le(rom, offset + 0x1Cu);
  chip_checksum = snes_word_le(rom, offset + 0x1Eu);
  if ((chip_complement ^ chip_checksum) != 0xFFFFu || chip_checksum == 0u || chip_checksum == 0xFFFFu) return 0u;
  return 1u;
}

/* ExHiROM guard (Phase 56, HEADER-04): a structural ExHiROM header (map mode 0x25/0x35) at 0x40FFC0. The probe needs
 * content_bytes > 0x410000, which is above the 4 MiB cap (SUPERFRIENDO_SNES_ROM_MAX_BYTES), so every file large enough
 * is refused snes.size-over-cap before this point. The guard is documented and UNREACHED at the current cap; it is a
 * future-cap check, not an identified reachable image. */
static uint32_t snes_exhirom_guard(const uint8_t *content, uint32_t content_bytes) {
  if (content_bytes <= 0x40FFC0u + 0x40u) return 0u;
  if (snes_header_fields_sane(content, content_bytes, 0x40FFC0u) == 0u) return 0u;
  return (content[0x40FFD5u] == 0x25u || content[0x40FFD5u] == 0x35u) ? 1u : 0u;
}

/* Region classes (Phase 54, REGION-01/02): one table, total over 0..255, consumed by both validators at the existing
 * region gate position and by the descriptor write, so a refusal and its marker can never disagree. */
#define SNES_REGION_DECLARED_NTSC 1u /* 0x00, 0x01, 0x0D, 0x0F: NTSC, declared by the header */
#define SNES_REGION_PAL 2u           /* 0x02..0x0C, 0x11: 50 Hz, refused exactly */
#define SNES_REGION_ASSUMED_NTSC 3u  /* 0x0E, 0x10, 0xFF: admitted with an explicitly recorded NTSC assumption */
#define SNES_REGION_UNKNOWN 4u       /* every other byte (0x12..0xFE): video system not fixed by the source, refused */

static uint32_t snes_region_class(uint32_t code) {
  if (code == 0x00u || code == 0x01u || code == 0x0Du || code == 0x0Fu) return SNES_REGION_DECLARED_NTSC;
  if ((code >= 0x02u && code <= 0x0Cu) || code == 0x11u) return SNES_REGION_PAL;
  if (code == 0x0Eu || code == 0x10u || code == 0xFFu) return SNES_REGION_ASSUMED_NTSC;
  return SNES_REGION_UNKNOWN;
}

/* HiROM validation order (profile-bound): null, size rules (too small, over cap), copier strip, shape test on the
 * stripped size, truncated, ambiguity, mode, type, sram, region, reset, checksum marker, declared size against the next
 * power of two. Every header read uses the stripped content at 0xFFC0. The five trailing pointers are the internal
 * out-parameter set (Phase 56): each is nullable and is filled only on acceptance; on a declared admission the
 * checksum and header markers are filled and the inference scores stay 0, while a headerless inferred admission fills
 * the absent header and checksum markers and both inference scores (the inferred flag is derivable from the absent
 * header marker, so superfriendo_core_snes_admit passes no inferred pointer). */
static const char *snes_validate_hirom(const uint8_t *rom, uint32_t byte_count, uint32_t *checksum_state,
                                       uint32_t *header_state, uint32_t *lo_score, uint32_t *hi_score, uint32_t *inferred) {
  uint32_t content_bytes;
  const uint8_t *content;
  uint32_t mode;
  uint32_t region_class;
  uint32_t rom_size;
  uint32_t reset;
  uint32_t checksum_value;
  uint64_t declared_bytes;
  if (rom == (const uint8_t *)0) return "snes.null-content";
  if (byte_count < SUPERFRIENDO_SNES_ROM_MIN_BYTES) return "snes.size-too-small";
  if (byte_count > SUPERFRIENDO_SNES_ROM_MAX_BYTES) return "snes.size-over-cap";
  content_bytes = snes_content_bytes(byte_count);
  content = rom + (byte_count - content_bytes); /* 0 or 512: the strip precedes every size and header gate */
  if (snes_size_shape_ok(content_bytes) == 0u) return "snes.size-unsupported-shape";
  if (content_bytes < 0x10000u) return "snes.header-truncated";
  if (snes_exhirom_guard(content, content_bytes) != 0u) return "snes.mapping-unsupported";
  if (snes_header_looks_lorom(content, content_bytes, 0x7FC0u) != 0u &&
      snes_header_looks_hirom(content, content_bytes, SNES_HIROM_HEADER) != 0u)
    return "snes.header-ambiguous";
  mode = content[SNES_HIROM_HEADER + 0x15u];
  if (mode != 0x21u && mode != 0x31u) {
    uint32_t lo;
    uint32_t hi;
    if (mode == 0x25u || mode == 0x35u) return "snes.mapping-unsupported";
    /* HEADER-04: S-DD1/SA-1/SPC7110 are identified only when the other header fields are sane, so an incidental mode
     * byte on a genuinely headerless image falls through to inference. */
    if (snes_unmodelled_mode(mode) != 0u && snes_header_fields_sane(content, content_bytes, SNES_HIROM_HEADER) != 0u)
      return "snes.mapping-unsupported";
    if (snes_chip_header(content, content_bytes, 0x7FC0u) != 0u || snes_chip_header(content, content_bytes, 0xFFC0u) != 0u)
      return "snes.mapping-unsupported";
    if (snes_header_struct_lorom(content, content_bytes, 0x7FC0u) != 0u || mode == 0x20u || mode == 0x30u)
      return "snes.mapping-profile-mismatch";
    /* HEADER-03: score both mappings. Exactly one candidate at 2 admits as inferred HiROM; both refuse ambiguous and
     * neither refuses missing. A LoROM candidate at 2 is content for the other profile, so it refuses the mismatch. */
    lo = snes_infer_score(content, content_bytes, 0u);
    hi = snes_infer_score(content, content_bytes, 1u);
    if (lo >= 2u && hi >= 2u) return "snes.header-ambiguous";
    if (lo >= 2u) return "snes.mapping-profile-mismatch";
    if (hi < 2u) return "snes.header-missing";
    if (checksum_state != (uint32_t *)0) *checksum_state = SNES_CHECKSUM_ABSENT; /* no header: not applicable */
    if (header_state != (uint32_t *)0) *header_state = SNES_HEADER_ABSENT;
    if (lo_score != (uint32_t *)0) *lo_score = lo;
    if (hi_score != (uint32_t *)0) *hi_score = hi;
    if (inferred != (uint32_t *)0) *inferred = 1u;
    return (const char *)0;
  }
  if (content[SNES_HIROM_HEADER + 0x16u] != 0u) return "snes.cartridge-unsupported";
  if (content[SNES_HIROM_HEADER + 0x18u] != 0u) return "snes.sram-unsupported";
  region_class = snes_region_class(content[SNES_HIROM_HEADER + 0x19u]);
  if (region_class == SNES_REGION_PAL) return "snes.region-not-ntsc";
  if (region_class == SNES_REGION_UNKNOWN) return "snes.region-ambiguous";
  reset = snes_word_le(content, SNES_HIROM_HEADER + 0x3Cu);
  if (reset < 0x8000u) return "snes.reset-vector-invalid";
  /* HEADER-01: the pair is metadata. snes_checksum_state is the one place the marker is derived: a consistent pair records
   * verified/mismatch against the folded sum, an inconsistent or 0/0xFFFF field records absent. Never a refusal. */
  checksum_value = snes_checksum_state(content, content_bytes, SNES_HIROM_HEADER);
  rom_size = content[SNES_HIROM_HEADER + 0x17u];
  if (rom_size > 12u) return "snes.declared-size-invalid";
  declared_bytes = (uint64_t)1u << (rom_size + 10u);
  if (declared_bytes != (uint64_t)snes_next_pow2(content_bytes)) return "snes.declared-size-mismatch";
  if (checksum_state != (uint32_t *)0) *checksum_state = checksum_value;
  if (header_state != (uint32_t *)0) *header_state = SNES_HEADER_PRESENT;
  if (lo_score != (uint32_t *)0) *lo_score = 0u;
  if (hi_score != (uint32_t *)0) *hi_score = 0u;
  if (inferred != (uint32_t *)0) *inferred = 0u;
  return (const char *)0;
}

/* The LoROM validator. allow_sram 0 is the confirmed s0-ntsc-lorom acceptance set, byte for byte (pin: cart.lorom-validate-pin);
 * allow_sram 1 is the battery profile s0-ntsc-lorom-sram (core and facade only, not G4-confirmed). The five trailing pointers
 * are the internal out-parameter set (Phase 56): each is nullable and filled only on acceptance. A declared admission
 * fills the checksum and header markers and leaves the scores at 0; a headerless inferred admission fills the absent
 * markers and both inference scores (the inferred flag is derivable from the absent header marker, so the admit
 * dispatcher passes no inferred pointer). */
static const char *snes_validate_lorom(const uint8_t *rom, uint32_t byte_count, uint32_t allow_sram, uint32_t *checksum_state,
                                       uint32_t *header_state, uint32_t *lo_score, uint32_t *hi_score, uint32_t *inferred) {
  uint32_t content_bytes;
  const uint8_t *content;
  uint32_t mode;
  uint32_t region_class;
  uint32_t rom_size;
  uint32_t reset;
  uint32_t checksum_value;
  uint64_t declared_bytes;
  if (rom == (const uint8_t *)0) return "snes.null-content";
  if (byte_count < SUPERFRIENDO_SNES_ROM_MIN_BYTES) return "snes.size-too-small";
  if (byte_count > SUPERFRIENDO_SNES_ROM_MAX_BYTES) return "snes.size-over-cap";
  content_bytes = snes_content_bytes(byte_count);
  content = rom + (byte_count - content_bytes); /* 0 or 512: the strip precedes every size and header gate */
  if (snes_size_shape_ok(content_bytes) == 0u) return "snes.size-unsupported-shape";
  if (0x7FC0u > content_bytes || content_bytes - 0x7FC0u < 0x40u) return "snes.header-truncated";
  if (snes_exhirom_guard(content, content_bytes) != 0u) return "snes.mapping-unsupported";
  if (content_bytes >= 0x10000u && snes_header_looks_lorom(content, content_bytes, 0x7FC0u) != 0u &&
      snes_header_looks_lorom(content, content_bytes, 0xFFC0u) != 0u)
    return "snes.header-ambiguous";

  mode = content[0x7FD5u];
  if (mode != 0x20u && mode != 0x30u) {
    uint32_t lo;
    uint32_t hi;
    if (mode == 0x21u || mode == 0x25u || mode == 0x31u || mode == 0x35u) return "snes.mapping-unsupported";
    /* HEADER-04: S-DD1/SA-1/SPC7110 are identified only when the other header fields are sane, so an incidental mode
     * byte on a genuinely headerless image falls through to inference. */
    if (snes_unmodelled_mode(mode) != 0u && snes_header_fields_sane(content, content_bytes, 0x7FC0u) != 0u)
      return "snes.mapping-unsupported";
    if (snes_chip_header(content, content_bytes, 0x7FC0u) != 0u || snes_chip_header(content, content_bytes, 0xFFC0u) != 0u)
      return "snes.mapping-unsupported";
    /* HEADER-02: a structural HiROM header at the literal 0xFFC0 (not the SNES_HIROM_HEADER macro, so the scheduled
     * hirom-header-offset mutant stays scoped to the HiROM validator) is a profile mismatch, not a missing header. */
    if (snes_header_struct_hirom(content, content_bytes, 0xFFC0u) != 0u) return "snes.mapping-profile-mismatch";
    /* HEADER-04 battery guard: SRAM sizing reads 0x7FD8, which an absent header does not declare, so the battery
     * profile never infers a missing header. */
    if (allow_sram != 0u) return "snes.header-missing";
    /* HEADER-03: score both mappings. Exactly one candidate at 2 admits as inferred LoROM; both refuse ambiguous and
     * neither refuses missing. A HiROM candidate at 2 is content for the other profile, so it refuses the mismatch. */
    lo = snes_infer_score(content, content_bytes, 0u);
    hi = snes_infer_score(content, content_bytes, 1u);
    if (lo >= 2u && hi >= 2u) return "snes.header-ambiguous";
    if (hi >= 2u) return "snes.mapping-profile-mismatch";
    if (lo < 2u) return "snes.header-missing";
    if (checksum_state != (uint32_t *)0) *checksum_state = SNES_CHECKSUM_ABSENT; /* no header: not applicable */
    if (header_state != (uint32_t *)0) *header_state = SNES_HEADER_ABSENT;
    if (lo_score != (uint32_t *)0) *lo_score = lo;
    if (hi_score != (uint32_t *)0) *hi_score = hi;
    if (inferred != (uint32_t *)0) *inferred = 1u;
    return (const char *)0;
  }
  if (allow_sram == 0u) {
    if (content[0x7FD6u] != 0u) return "snes.cartridge-unsupported";
    if (content[0x7FD8u] != 0u) return "snes.sram-unsupported";
  } else {
    /* battery profile order: cartridge type, then the size range, then the type/size consistency */
    if (content[0x7FD6u] != 0x00u && content[0x7FD6u] != 0x02u) return "snes.cartridge-unsupported";
    if (content[0x7FD8u] > 5u) return "snes.sram-unsupported";
    if ((content[0x7FD6u] == 0x00u) != (content[0x7FD8u] == 0u)) return "snes.sram-type-mismatch";
  }
  region_class = snes_region_class(content[0x7FD9u]);
  /* Destination is accepted as explicit input policy; it does not identify the console's hardware region. */
  if (region_class == SNES_REGION_PAL) return "snes.region-not-ntsc";
  if (region_class == SNES_REGION_UNKNOWN) return "snes.region-ambiguous";

  reset = snes_word_le(content, 0x7FFCu);
  if (reset < 0x8000u) return "snes.reset-vector-invalid";
  /* HEADER-01: the pair is metadata. snes_checksum_state is the one place the marker is derived: a consistent pair records
   * verified/mismatch against the folded sum, an inconsistent or 0/0xFFFF field records absent. Never a refusal. */
  checksum_value = snes_checksum_state(content, content_bytes, 0x7FC0u);
  rom_size = content[0x7FD7u];
  if (rom_size > 12u) return "snes.declared-size-invalid";
  declared_bytes = (uint64_t)1u << (rom_size + 10u);
  if (declared_bytes != (uint64_t)snes_next_pow2(content_bytes)) return "snes.declared-size-mismatch";
  if (checksum_state != (uint32_t *)0) *checksum_state = checksum_value;
  if (header_state != (uint32_t *)0) *header_state = SNES_HEADER_PRESENT;
  if (lo_score != (uint32_t *)0) *lo_score = 0u;
  if (hi_score != (uint32_t *)0) *hi_score = 0u;
  if (inferred != (uint32_t *)0) *inferred = 0u;
  return (const char *)0;
}

const char *superfriendo_core_snes_validate(const uint8_t *rom, uint32_t byte_count) {
  return snes_validate_lorom(rom, byte_count, 0u, (uint32_t *)0, (uint32_t *)0, (uint32_t *)0, (uint32_t *)0, (uint32_t *)0);
}

/* One pure admission decision (Phase 53, ADMIT-01). A dispatcher over the two unchanged validators: the exact four-way
 * (mapping, sram_allowed) order is preserved, including (0, >1) -> snes.mapping-unsupported and the HiROM sram gate
 * AFTER snes_validate_hirom succeeds. The descriptor is written field by field, only on acceptance: no struct return,
 * no aggregate copy, no memset (the wasm32 core object must stay import-free). */
const char *superfriendo_core_snes_admit(const uint8_t *rom, uint32_t byte_count, uint32_t mapping, uint32_t sram_allowed,
                                         superfriendo_core_admission *out) {
  const char *refusal;
  uint32_t content_bytes;
  const uint8_t *content;
  uint32_t region_class;
  /* The internal out-parameter set (Phase 56): five scalar pointers, never an address-taken struct. The pointers target
   * the caller's descriptor fields, not core locals: an address-taken local forces a stack frame and the wasm32 core
   * object would import __stack_pointer (checks/wasm-core-object.sh). The declared LoROM paths pass the pointers directly
   * (not through the NULL-passing wrapper) so the descriptor records the markers the validator computed. */
  uint32_t *checksum_out = (out != (superfriendo_core_admission *)0) ? &out->reserved[0] : (uint32_t *)0;
  uint32_t *header_out = (out != (superfriendo_core_admission *)0) ? &out->reserved[1] : (uint32_t *)0;
  uint32_t *lo_out = (out != (superfriendo_core_admission *)0) ? &out->reserved[2] : (uint32_t *)0;
  uint32_t *hi_out = (out != (superfriendo_core_admission *)0) ? &out->reserved[3] : (uint32_t *)0;
  if (mapping == 0u && sram_allowed == 0u)
    refusal = snes_validate_lorom(rom, byte_count, 0u, checksum_out, header_out, lo_out, hi_out, (uint32_t *)0);
  else if (mapping == 0u && sram_allowed == 1u)
    refusal = snes_validate_lorom(rom, byte_count, 1u, checksum_out, header_out, lo_out, hi_out, (uint32_t *)0);
  else if (mapping != 1u || sram_allowed > 1u) refusal = "snes.mapping-unsupported";
  else {
    /* A HiROM image with sram_allowed != 0 is refused AFTER validation, so it must not write the
     * descriptor: pass NULL out-params on that path and keep a refusal byte-identical. */
    if (sram_allowed != 0u)
      refusal = snes_validate_hirom(rom, byte_count, (uint32_t *)0, (uint32_t *)0, (uint32_t *)0, (uint32_t *)0, (uint32_t *)0);
    else
      refusal = snes_validate_hirom(rom, byte_count, checksum_out, header_out, lo_out, hi_out, (uint32_t *)0);
    if (refusal == (const char *)0 && sram_allowed != 0u) refusal = "snes.sram-unsupported"; /* permanent: HiROM gets no cartridge RAM in this phase */
  }
  if (refusal != (const char *)0) return refusal;
  content_bytes = snes_content_bytes(byte_count);
  content = rom + (byte_count - content_bytes); /* 0 or 512: the stripped content the validators accepted */
  if (out != (superfriendo_core_admission *)0) {
    out->source_bytes = content_bytes;
    out->mapped_bytes = snes_next_pow2(content_bytes); /* the effective span; wider than source_bytes for a two-power sum */
    out->mapping = mapping; /* the profile gate refuses a differing inferred mapping, so it equals the profile mapping */
    /* reserved[0] (checksum state), reserved[1] (header state) and reserved[2]/reserved[3] (inference scores) were
     * written by the validator through the out-parameter set on acceptance. An absent header marks a headerless
     * inferred admission: an absent header carries no region or size field either, so all three sources are INFERRED
     * (HEADER-03; the locked [Headerless source markers] decision). The inferred out-param stays NULL because a pointer
     * to a core local would force a stack frame and the wasm32 object would import __stack_pointer. */
    if (out->reserved[1] == SNES_HEADER_ABSENT) {
      out->mapping_source = SUPERFRIENDO_ADMISSION_SOURCE_INFERRED;
      out->region_source = SUPERFRIENDO_ADMISSION_SOURCE_INFERRED;
      out->size_source = SUPERFRIENDO_ADMISSION_SOURCE_INFERRED;
    } else {
      /* The region read is in bounds only because the validator already returned NULL: the stripped content is at
       * least 32768 bytes under LoROM (0x7FD9 < 0x8000) and at least 0x10000 under HiROM (0xFFD9 < 0x10000); mapping
       * is 0 or 1 because the dispatch already refused every other value. */
      region_class = snes_region_class(content[mapping == 1u ? 0xFFD9u : 0x7FD9u]);
      out->mapping_source = SUPERFRIENDO_ADMISSION_SOURCE_DECLARED;
      out->region_source = (region_class == SNES_REGION_DECLARED_NTSC) ? SUPERFRIENDO_ADMISSION_SOURCE_DECLARED
                                                                      : SUPERFRIENDO_ADMISSION_SOURCE_INFERRED;
      out->size_source = SUPERFRIENDO_ADMISSION_SOURCE_DECLARED;
    }
  }
  return (const char *)0;
}

const char *superfriendo_core_snes_validate_cart(const uint8_t *rom, uint32_t byte_count, uint32_t mapping, uint32_t sram_allowed) {
  return superfriendo_core_snes_admit(rom, byte_count, mapping, sram_allowed, (superfriendo_core_admission *)0);
}

const char *superfriendo_core_snes_power_on_cart(superfriendo_core_snes *snes, uint64_t power_value, const uint8_t *rom, uint32_t byte_count,
                                        uint32_t mapping, uint32_t sram_allowed) {
  const char *refusal;
  uint32_t i;
  if (snes == (superfriendo_core_snes *)0) return "snes.null-envelope";
  refusal = superfriendo_core_snes_admit(rom, byte_count, mapping, sram_allowed, &snes->cart.admit);
  if (refusal != (const char *)0) return refusal;
  superfriendo_core_sys_power_on(&snes->state, power_value);
  /* The bus view is the stripped content: admit recorded source_bytes as the content length, so the interior pointer
   * skips the copier prefix. The facade still owns and frees the whole allocation at the original size. */
  snes->rom.bytes = rom + (byte_count - snes->cart.admit.source_bytes);
  snes->rom.byte_count = snes->cart.admit.source_bytes;
  for (i = 0u; i < SUPERFRIENDO_SNES_SRAM_MAX_BYTES; i++) snes->cart.sram[i] = 0u; /* cart-sram-zero-fill */
  snes->cart.mapping = mapping;
  snes->cart.sram_size = 0u;
  if (sram_allowed != 0u && snes->rom.bytes[0x7FD8u] != 0u) snes->cart.sram_size = 1024u << snes->rom.bytes[0x7FD8u]; /* cart-sram-size */
  snes->cart.sram_allowed = sram_allowed;
  snes->cart.reserved = 0u;
  snes->state.snes_enabled = 1u;
  snes_init_beam(&snes->state);
  return (const char *)0;
}

const char *superfriendo_core_snes_power_on(superfriendo_core_snes *snes, uint64_t power_value, const uint8_t *rom, uint32_t byte_count) {
  return superfriendo_core_snes_power_on_cart(snes, power_value, rom, byte_count, 0u, 0u);
}

int32_t superfriendo_core_snes_queue_input(superfriendo_core_sys *s, uint32_t port, uint32_t state, uint64_t at) {
  uint32_t tail;
  if (s == (superfriendo_core_sys *)0 || s->snes_enabled == 0u || s->fault != SUPERFRIENDO_FAULT_NONE || port != 0u ||
      (state & ~SUPERFRIENDO_SNES_PAD_BUTTON_MASK) != 0u || at > SUPERFRIENDO_RUN_TARGET_MAX || at < s->clock ||
      s->snes_input_head >= SUPERFRIENDO_SNES_INPUT_QUEUE_CAP || s->snes_input_count > SUPERFRIENDO_SNES_INPUT_QUEUE_CAP ||
      s->snes_input_has_last > 1u || (s->snes_input_has_last == 0u && s->snes_input_last_at != 0u) ||
      (s->snes_input_has_last != 0u && at < s->snes_input_last_at)) return SUPERFRIENDO_SNES_INPUT_BAD_ARG;
  if (s->snes_input_count >= SUPERFRIENDO_SNES_INPUT_QUEUE_CAP) return SUPERFRIENDO_SNES_INPUT_QUEUE_FULL;
  tail = (s->snes_input_head + s->snes_input_count) % SUPERFRIENDO_SNES_INPUT_QUEUE_CAP;
  s->snes_input_at[tail] = at;
  s->snes_input_state[tail] = state;
  s->snes_input_count += 1u;
  s->snes_input_last_at = at;
  s->snes_input_has_last = 1u;
  return SUPERFRIENDO_SNES_INPUT_OK;
}

static void snes_init_beam(superfriendo_core_sys *s) {
  s->snes_line = (uint32_t)(s->phase0 / SUPERFRIENDO_SNES_LINE_CLOCKS);
  s->snes_horizontal = (uint32_t)(s->phase0 % SUPERFRIENDO_SNES_LINE_CLOCKS);
  s->snes_next_line_clock = (uint64_t)(SUPERFRIENDO_SNES_LINE_CLOCKS - s->snes_horizontal);
  s->snes_last_frame_clock = 0u;
  s->snes_frame_clock = 0u;
  s->snes_frame_time = 0u;
  s->snes_frame_id = 0u;
  s->snes_audio_epoch = 0u;
  s->snes_audio_clock = 0u;
  s->snes_audio_samples_total = 0u;
  s->snes_audio_frame_origin_total = 0u;
  s->snes_audio_frame_samples = 0u;
  s->snes_audio_remainder = 0u;
  s->snes_audio_reserved = 0u;
  s->snes_apu_cycles = 0u;
  s->snes_apu_dsp_n = 0u;
  snes_apu_reset(s);
  s->snes_vblank = s->snes_line >= 224u ? 1u : 0u;
  s->snes_field = 0u;
  s->snes_region = SUPERFRIENDO_SNES_REGION_NTSC;
  s->snes_pending_frame = 0u;
}

/* Calculate the next line-261-to-0 wrap without an overflowing intermediate. */
static uint32_t snes_next_frame_clock(const superfriendo_core_sys *s, uint64_t *out) {
  if (s->snes_line >= SUPERFRIENDO_SNES_LINES_PER_FIELD) return 0u;
  uint64_t lines = (uint64_t)(SUPERFRIENDO_SNES_LINES_PER_FIELD - s->snes_line);
  uint64_t extra = (lines - 1u) * (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS;
  if (s->snes_next_line_clock > UINT64_MAX - extra) return 0u;
  *out = s->snes_next_line_clock + extra;
  return 1u;
}

/* ---- Plan 07-07: the integrated audio subsystem (SPC700 + S-DSP + ARAM + clean-room IPL) ----
 * Model assumptions (not hardware claims): 32 SMP cycles per 32 kHz sample, so one SMP cycle is 2684659/128000 master
 * clocks (about 1.024 MHz); the SMP runs instruction-atomically, in catch-up, to the cumulative cycle count the existing
 * sample-count model implies; the DSP produces one sample each time the SMP clock crosses a multiple of 32, never more
 * samples than the count model, so the sample counts per frame equal the Phase 4 silent model. The DSP register file lives
 * in snes_dsp; the SMP's $F3 reads see a mirror refreshed after every DSP sample and every forwarded write. */
static void snes_apu_reset(superfriendo_core_sys *s) {
  superfriendo_core_spc700_reset(&s->snes_spc);
  s->snes_dsp.reg[SUPERFRIENDO_DSP_FLG] = 0xE0u; /* the documented power-on FLG: soft reset, mute, echo write disabled */
  s->snes_spc.dsp_reg[SUPERFRIENDO_DSP_FLG] = 0xE0u;
}

static void snes_apu_emit(superfriendo_core_sys *s) {
  uint32_t i;
  uint32_t slot = (uint32_t)(s->snes_apu_dsp_n & (uint64_t)(SUPERFRIENDO_SNES_APU_RING_SAMPLES - 1u)) * 4u;
  uint32_t l;
  uint32_t r;
  superfriendo_core_dsp_sample(&s->snes_dsp, s->snes_spc.ram);
  for (i = 0u; i < 128u; i++) s->snes_spc.dsp_reg[i] = s->snes_dsp.reg[i];
  l = (uint32_t)s->snes_dsp.out_l;
  r = (uint32_t)s->snes_dsp.out_r;
  s->snes_audio_ring[slot] = (uint8_t)l;
  s->snes_audio_ring[slot + 1u] = (uint8_t)(l >> 8);
  s->snes_audio_ring[slot + 2u] = (uint8_t)r;
  s->snes_audio_ring[slot + 3u] = (uint8_t)(r >> 8);
  s->snes_apu_dsp_n += 1u;
}

static void snes_apu_catch_up(superfriendo_core_sys *s) {
  uint64_t target = s->snes_audio_samples_total * (uint64_t)SUPERFRIENDO_SNES_APU_SMP_PER_SAMPLE +
                    ((uint64_t)s->snes_audio_remainder * (uint64_t)SUPERFRIENDO_SNES_APU_SMP_PER_SAMPLE) / SNES_AUDIO_SAMPLE_DENOMINATOR;
  for (;;) {
    if (s->snes_apu_dsp_n < s->snes_audio_samples_total &&
        s->snes_apu_cycles >= (s->snes_apu_dsp_n + 1u) * (uint64_t)SUPERFRIENDO_SNES_APU_SMP_PER_SAMPLE) {
      snes_apu_emit(s);
      continue;
    }
    if (s->snes_apu_cycles < target) {
      s->snes_apu_cycles += (uint64_t)superfriendo_core_spc700_step(&s->snes_spc);
      if (s->snes_spc.dsp_wr_flag != 0u) {
        uint32_t addr = (uint32_t)s->snes_spc.dsp_wr_addr & 0x7Fu;
        superfriendo_core_dsp_write(&s->snes_dsp, addr, s->snes_spc.dsp_wr_val);
        s->snes_spc.dsp_reg[addr] = s->snes_dsp.reg[addr];
        s->snes_spc.dsp_wr_flag = 0u;
      }
      continue;
    }
    break;
  }
}

uint32_t superfriendo_core_snes_audio_copy(const superfriendo_core_sys *s, uint64_t first, uint32_t count, uint8_t *dst) {
  uint32_t i;
  uint32_t k;
  if (s->snes_enabled == 0u || count > SUPERFRIENDO_SNES_APU_RING_SAMPLES || first > s->snes_apu_dsp_n ||
      count > s->snes_apu_dsp_n - first) return 0u;
  /* the oldest retained sample index is dsp_n - 8192 (or 0) */
  if (s->snes_apu_dsp_n > (uint64_t)SUPERFRIENDO_SNES_APU_RING_SAMPLES &&
      first < s->snes_apu_dsp_n - (uint64_t)SUPERFRIENDO_SNES_APU_RING_SAMPLES) return 0u;
  for (i = 0u; i < count; i++) {
    uint32_t slot = (uint32_t)((first + (uint64_t)i) & (uint64_t)(SUPERFRIENDO_SNES_APU_RING_SAMPLES - 1u)) * 4u;
    for (k = 0u; k < 4u; k++) dst[i * 4u + k] = s->snes_audio_ring[slot + k];
  }
  return 1u;
}

/* Project the cumulative candidate count without multiplying an unbounded clock by the rate. */
static uint32_t snes_audio_project(const superfriendo_core_sys *s, uint64_t t, uint64_t *total_out,
                                  uint32_t *remainder_out) {
  uint64_t elapsed;
  uint64_t whole;
  uint64_t fraction;
  uint64_t added;
  uint64_t carry;
  if (s->snes_audio_epoch > s->snes_audio_clock || s->snes_audio_clock > t ||
      s->snes_audio_remainder >= SNES_AUDIO_SAMPLE_DENOMINATOR || s->snes_audio_reserved != 0u ||
      s->snes_audio_frame_origin_total > s->snes_audio_samples_total ||
      s->snes_apu_dsp_n != s->snes_audio_samples_total) return 0u;
  elapsed = t - s->snes_audio_clock;
  whole = elapsed / SNES_AUDIO_SAMPLE_DENOMINATOR;
  fraction = elapsed % SNES_AUDIO_SAMPLE_DENOMINATOR;
  if (whole > UINT64_MAX / SNES_AUDIO_SAMPLE_NUMERATOR) return 0u;
  added = whole * SNES_AUDIO_SAMPLE_NUMERATOR;
  fraction = fraction * SNES_AUDIO_SAMPLE_NUMERATOR + s->snes_audio_remainder;
  carry = fraction / SNES_AUDIO_SAMPLE_DENOMINATOR;
  if (added > UINT64_MAX - carry) return 0u;
  added += carry;
  if (s->snes_audio_samples_total > UINT64_MAX - added) return 0u;
  *total_out = s->snes_audio_samples_total + added;
  *remainder_out = (uint32_t)(fraction % SNES_AUDIO_SAMPLE_DENOMINATOR);
  return 1u;
}

static uint32_t snes_audio_advance(superfriendo_core_sys *s, uint64_t t) {
  uint64_t total;
  uint32_t remainder;
  if (snes_audio_project(s, t, &total, &remainder) == 0u) return 0u;
  s->snes_audio_clock = t;
  s->snes_audio_samples_total = total;
  s->snes_audio_remainder = remainder;
  snes_apu_catch_up(s);
  return 1u;
}

static uint32_t snes_events_preflight(const superfriendo_core_sys *s, uint64_t t) {
  uint64_t next = s->snes_next_line_clock;
  uint64_t count;
  uint64_t advance;
  uint64_t wraps = 0u;
  uint64_t audio_total;
  uint32_t audio_remainder;
  uint32_t line = s->snes_line;
  uint32_t i;
  if (line >= SUPERFRIENDO_SNES_LINES_PER_FIELD || s->snes_horizontal >= SUPERFRIENDO_SNES_LINE_CLOCKS ||
      s->snes_vblank > 1u || s->snes_pending_frame > 1u || s->snes_event_cursor > t ||
      snes_audio_project(s, t, &audio_total, &audio_remainder) == 0u ||
      s->snes_nmi_status > 1u || s->snes_irq_status > 1u || s->snes_ack_pending > 2u ||
      s->snes_h_timer > 0x1FFu || s->snes_v_timer > 0x1FFu ||
      s->snes_ppu_obsel > 0xFFu || s->snes_ppu_oam_addr > 0x3FFu || s->snes_ppu_oam_latch > 0xFFu ||
      s->snes_ppu_ofs_latch > 0xFFu || s->snes_ppu_hofs_latch > 0xFFu ||
      s->snes_ppu_hofs[0] > 0x3FFu || s->snes_ppu_hofs[1] > 0x3FFu || s->snes_ppu_hofs[2] > 0x3FFu ||
      s->snes_ppu_hofs[3] > 0x3FFu || s->snes_ppu_vofs[0] > 0x3FFu || s->snes_ppu_vofs[1] > 0x3FFu ||
      s->snes_ppu_vofs[2] > 0x3FFu || s->snes_ppu_vofs[3] > 0x3FFu ||
      s->snes_ppu_w12sel > 0xFFu || s->snes_ppu_w34sel > 0xFFu || s->snes_ppu_wobjsel > 0xFFu ||
      s->snes_ppu_wh[0] > 0xFFu || s->snes_ppu_wh[1] > 0xFFu || s->snes_ppu_wh[2] > 0xFFu ||
      s->snes_ppu_wh[3] > 0xFFu || s->snes_ppu_wbglog > 0xFFu || s->snes_ppu_wobjlog > 0xFFu ||
      s->snes_ppu_ts > 0xFFu || s->snes_ppu_tmw > 0xFFu || s->snes_ppu_tsw > 0xFFu ||
      s->snes_ppu_cgwsel > 0xFFu || s->snes_ppu_cgadsub > 0xFFu || s->snes_ppu_fixed[0] > 31u ||
      s->snes_ppu_fixed[1] > 31u || s->snes_ppu_fixed[2] > 31u ||
      s->snes_ppu_m7sel > 0xFFu || s->snes_ppu_m7[0] > 0xFFFFu || s->snes_ppu_m7[1] > 0xFFFFu ||
      s->snes_ppu_m7[2] > 0xFFFFu || s->snes_ppu_m7[3] > 0xFFFFu || s->snes_ppu_m7x > 0x1FFFu ||
      s->snes_ppu_m7y > 0x1FFFu || s->snes_ppu_m7hofs > 0x1FFFu || s->snes_ppu_m7vofs > 0x1FFFu ||
      s->snes_ppu_m7_latch > 0xFFu ||
      s->snes_hdma_enable > 0xFFu || s->snes_hdma_state[0] > 0x7F03u || s->snes_hdma_state[1] > 0x7F03u ||
      s->snes_hdma_state[2] > 0x7F03u || s->snes_hdma_state[3] > 0x7F03u || s->snes_hdma_state[4] > 0x7F03u ||
      s->snes_hdma_state[5] > 0x7F03u || s->snes_hdma_state[6] > 0x7F03u || s->snes_hdma_state[7] > 0x7F03u ||
      s->snes_wrmpya > 0xFFu || s->snes_wrdiv > 0xFFFFu || s->snes_rddiv > 0xFFFFu || s->snes_rdmpy > 0xFFFFu ||
      s->snes_input_head >= SUPERFRIENDO_SNES_INPUT_QUEUE_CAP || s->snes_input_count > SUPERFRIENDO_SNES_INPUT_QUEUE_CAP ||
      s->snes_input_has_last > 1u || s->snes_pad_buttons > SUPERFRIENDO_SNES_PAD_BUTTON_MASK ||
      s->snes_manual_latched > SUPERFRIENDO_SNES_PAD_BUTTON_MASK || s->snes_manual_index > 17u ||
      s->snes_manual_strobe > 1u || s->snes_pad_read_pending > 1u ||
      s->snes_auto_captured > 0xFFFFu || s->snes_auto_published > 0xFFFFu || s->snes_auto_busy > 1u ||
      s->snes_input_last_at > SUPERFRIENDO_RUN_TARGET_MAX ||
      (s->snes_input_has_last == 0u && (s->snes_input_last_at != 0u || s->snes_input_count != 0u)) ||
      (s->snes_input_count != 0u && s->snes_input_last_at < s->snes_event_cursor) ||
      (s->snes_auto_start_at != 0u && (s->snes_auto_busy != 0u || s->snes_auto_end_at < s->snes_auto_start_at)) ||
      (s->snes_auto_busy != 0u && (s->snes_auto_start_at != 0u || s->snes_auto_end_at == 0u)) ||
      (s->snes_auto_busy == 0u && s->snes_auto_start_at == 0u && s->snes_auto_end_at != 0u) ||
      (s->snes_auto_start_at != 0u && s->snes_auto_start_at < s->snes_event_cursor) ||
      (s->snes_auto_end_at != 0u && s->snes_auto_end_at < s->snes_event_cursor)) return 0u;
  {
    uint64_t previous = 0u;
    uint32_t due = 0u;
    for (i = 0u; i < s->snes_input_count; i++) {
      uint32_t index = (s->snes_input_head + i) % SUPERFRIENDO_SNES_INPUT_QUEUE_CAP;
      uint64_t event_at = s->snes_input_at[index];
      if (event_at > SUPERFRIENDO_RUN_TARGET_MAX || event_at < s->snes_event_cursor ||
          (s->snes_input_state[index] & ~SUPERFRIENDO_SNES_PAD_BUTTON_MASK) != 0u ||
          (i != 0u && event_at < previous)) return 0u;
      previous = event_at;
      if (event_at <= t) due += 1u;
    }
    if ((s->snes_input_count != 0u &&
         (s->snes_input_has_last == 0u || previous != s->snes_input_last_at)) ||
        (uint64_t)due > UINT64_MAX - s->snes_input_applied) return 0u;
  }
  if (next <= t) {
    count = (t - next) / (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS + 1u;
    if (count > (uint64_t)SUPERFRIENDO_SNES_EVENT_CATCHUP_MAX) return 0u;
    advance = count * (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS;
    if (next > UINT64_MAX - advance) return 0u;
    for (i = 0u; i < (uint32_t)count; i++) {
      uint64_t event_clock = next + (uint64_t)i * (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS;
      line += 1u;
      if (line == SUPERFRIENDO_SNES_LINES_PER_FIELD) line = 0u;
      if (line == 224u && (s->snes_nmitimen & 1u) != 0u && event_clock > UINT64_MAX - 4608u) return 0u;
      if (line == 0u) {
        if (event_clock < s->snes_last_frame_clock) return 0u;
        wraps += 1u;
      }
    }
    if (wraps > UINT64_MAX - s->snes_frame_id) return 0u;
  }
  return 1u;
}

/* The $2139/$213A read path keeps this narrow model limit: reads under a VMAIN address-remap mode remain
 * open-bus. Writes apply the documented remap in the $2118/$2119 branch. */
static uint32_t snes_ppu_vram_supported(const superfriendo_core_sys *s) {
  return (s->snes_ppu_vmain & 0x0Cu) == 0u ? 1u : 0u;
}

static void snes_ppu_increment_vram(superfriendo_core_sys *s) {
  uint32_t selector = s->snes_ppu_vmain & 3u;
  uint32_t step = selector == 0u ? 1u : (selector == 1u ? 32u : 128u);
  s->snes_ppu_vram_addr = (s->snes_ppu_vram_addr + step) & 0x7FFFu;
}

/* VMAIN address translation (bits 2-3): the documented thrice-left-rotate of the low 8, 9 or 10 bits of the
 * 15-bit word address (fullsnes: "8bit rotate", "9bit rotate", "10bit rotate"). In the 8-bit case the low
 * field is the 5-bit group column, the 3-bit tile pixel row and the tile plane index permuted; the 9/10-bit
 * modes add the plane bits. This is an address translation, not a hardware-timing claim. */
static uint32_t snes_ppu_vram_remap_word(const superfriendo_core_sys *s) {
  uint32_t a = s->snes_ppu_vram_addr & 0x7FFFu;
  uint32_t rr = (s->snes_ppu_vmain >> 2) & 3u;
  if (rr == 0u) return a;
  if (rr == 1u) return ((a & 0x7F00u) | ((a & 0x001Fu) << 3) | ((a >> 5) & 0x0007u)) & 0x7FFFu;
  if (rr == 2u) return ((a & 0x7E00u) | ((a & 0x003Fu) << 3) | ((a >> 6) & 0x0007u)) & 0x7FFFu;
  return ((a & 0x7C00u) | ((a & 0x007Fu) << 3) | ((a >> 7) & 0x0007u)) & 0x7FFFu;
}

/* Loads the VRAM read buffer with the word at the current address, after VMAIN translation (development manual, VRAM
 * read; fullsnes: the prefetch happens after an address change and before an increment). */
static void snes_ppu_load_vram_prefetch(superfriendo_core_sys *s) {
  uint32_t at = (snes_ppu_vram_remap_word(s) << 1) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u);
  s->snes_vram_prefetch = (uint32_t)s->snes_vram[at] | ((uint32_t)s->snes_vram[at + 1u] << 8);
}

/* D6-01: every PPU register write is appended to a bounded ring with the beam position at its effect
 * time; the write is visible to the renderer from the next line boundary (state is read per line). */
static void snes_ppu_log_append(superfriendo_core_sys *s, uint32_t reg, uint32_t d) {
  uint32_t slot = s->snes_ppu_log_count & (SUPERFRIENDO_SNES_PPU_LOG_ENTRIES - 1u);
  s->snes_ppu_log[slot][0] = (s->snes_line & 0xFFFFu) | ((s->snes_horizontal & 0xFFFFu) << 16);
  s->snes_ppu_log[slot][1] = (reg & 0xFFu) | (d << 8) | ((uint32_t)(s->snes_frame_id & 0xFFFFu) << 16);
  s->snes_ppu_log_count += 1u;
}

/* Scroll registers $210D-$2114: the documented write-twice latch. Horizontal keeps the low three bits of the
 * last horizontal write; vertical uses the previous byte of any scroll write. */
static void snes_ppu_scroll_write(superfriendo_core_sys *s, uint32_t reg, uint32_t d) {
  uint32_t bg = (reg - 0x210Du) >> 1;
  if (((reg - 0x210Du) & 1u) == 0u) {
    s->snes_ppu_hofs[bg] = ((d << 8) | (s->snes_ppu_ofs_latch & 0xF8u) | (s->snes_ppu_hofs_latch & 7u)) & 0x3FFu;
    s->snes_ppu_hofs_latch = d;
  } else {
    s->snes_ppu_vofs[bg] = ((d << 8) | s->snes_ppu_ofs_latch) & 0x3FFu;
  }
  s->snes_ppu_ofs_latch = d;
}

/* Mode 7 registers (R-M1, R-M2): the value is (d << 8) | the mode 7 latch, then the latch becomes d. The raw field
 * keeps 16 bits (matrix) or 13 bits (centre, offsets). Each rule is on its own line so a mutant can name it. */
static uint32_t snes_m7_raw13(uint32_t v) {
  return v & 0x1FFFu;
}

static uint32_t snes_m7_pair(const superfriendo_core_sys *s, uint32_t d) {
  return (d << 8) | s->snes_ppu_m7_latch;
}

static void snes_m7_write(superfriendo_core_sys *s, uint32_t reg, uint32_t d) {
  uint32_t v = snes_m7_pair(s, d);
  if (reg >= 0x211Bu && reg <= 0x211Eu) s->snes_ppu_m7[reg - 0x211Bu] = v & 0xFFFFu;
  else if (reg == 0x211Fu) s->snes_ppu_m7x = snes_m7_raw13(v);
  else if (reg == 0x2120u) s->snes_ppu_m7y = snes_m7_raw13(v);
  else if (reg == 0x210Du) s->snes_ppu_m7hofs = snes_m7_raw13(v);
  else if (reg == 0x210Eu) s->snes_ppu_m7vofs = snes_m7_raw13(v);
  s->snes_ppu_m7_latch = d;
}

/* STAT77 fields produced by the OBJ line scan (Phase 60 plan 02): bit 0 time_over, bit 1 range_over,
 * bit 2 oam_prio_enable, bits 9:3 oam_prio_base 0..127 (bit 10 is always 0). SNES_OBJ_TIME_LIMIT is the per-line
 * 34-tile time-over budget. */
#define SNES_PPU_STAT_TIME_OVER 1u
#define SNES_PPU_STAT_RANGE_OVER 2u
#define SNES_PPU_STAT_PRIO_ENABLE 4u
#define SNES_OBJ_TIME_LIMIT 34u

static void snes_ppu_write(superfriendo_core_sys *s, uint32_t reg, uint32_t data) {
  uint32_t d = data & 0xFFu;
  if (reg >= 0x2100u && reg <= 0x21FFu) snes_ppu_log_append(s, reg, d);
  if (reg == 0x210Du || reg == 0x210Eu || (reg >= 0x211Bu && reg <= 0x2120u)) snes_m7_write(s, reg, d);
  if (reg == 0x211Au) s->snes_ppu_m7sel = d;
  else if (reg >= 0x210Du && reg <= 0x2114u) snes_ppu_scroll_write(s, reg, d);
  else if (reg == 0x2101u) s->snes_ppu_obsel = d;
  else if (reg == 0x2102u) s->snes_ppu_oam_addr = (s->snes_ppu_oam_addr & 0x200u) | (d << 1);
  else if (reg == 0x2103u) {
    /* $2103 bit 7 is OAM priority rotation enable; bits 1-7 act as the rotation index. The base is captured here,
     * at the $2103 write, from the current OAM address: the live byte address, so an earlier $2104 write or an OAM
     * DMA advance is included (it is not the last $2102 reload). A sprite
     * occupies four OAM bytes, so the sprite index is the byte address >> 2 (the >> 1 word-address reading is
     * not_tested). The enable and base survive until the next $2103 write; only the two limit flags clear at line 0. */
    s->snes_ppu_oam_addr = (s->snes_ppu_oam_addr & 0x1FEu) | ((d & 1u) << 9);
    s->snes_ppu_stat = (s->snes_ppu_stat & ~0x7FCu) |
                       ((d & 0x80u) != 0u ? SNES_PPU_STAT_PRIO_ENABLE : 0u) |
                       (((s->snes_ppu_oam_addr >> 2) & 0x7Fu) << 3);
  }
  else if (reg == 0x2104u) {
    uint32_t a = s->snes_ppu_oam_addr & 0x3FFu;
    if (a >= 0x200u) s->snes_oam[0x200u + (a & 0x1Fu)] = (uint8_t)d;
    else if ((a & 1u) == 0u) s->snes_ppu_oam_latch = d;
    else {
      s->snes_oam[a - 1u] = (uint8_t)s->snes_ppu_oam_latch;
      s->snes_oam[a] = (uint8_t)d;
    }
    s->snes_ppu_oam_addr = (a + 1u) & 0x3FFu;
  } else if (reg == 0x2108u) s->snes_ppu_bg2sc = d;
  else if (reg == 0x2109u) s->snes_ppu_bg3sc = d;
  else if (reg == 0x210Au) s->snes_ppu_bg4sc = d;
  else if (reg == 0x210Cu) s->snes_ppu_bg34nba = d;
  else if (reg == 0x2100u) s->snes_ppu_inidisp = d & 0x8Fu;
  else if (reg == 0x2105u) s->snes_ppu_bgmode = d;
  else if (reg == 0x2106u) s->snes_ppu_mosaic = d;
  else if (reg == 0x2107u) s->snes_ppu_bg1sc = d;
  else if (reg == 0x210Bu) s->snes_ppu_bg12nba = d;
  else if (reg == 0x2115u) s->snes_ppu_vmain = d;
  else if (reg == 0x2116u) {
    s->snes_ppu_vram_addr = (s->snes_ppu_vram_addr & 0x7F00u) | d;
    snes_ppu_load_vram_prefetch(s);
  }
  else if (reg == 0x2117u) {
    s->snes_ppu_vram_addr = ((d & 0x7Fu) << 8) | (s->snes_ppu_vram_addr & 0xFFu);
    snes_ppu_load_vram_prefetch(s);
  }
  else if (reg == 0x2118u || reg == 0x2119u) {
    /* Both CPU and DMA writes reach this branch. The documented VMAIN remap translates the 15-bit word
     * address; the byte address is masked so a remapped write always stays inside snes_vram. */
    uint32_t word = snes_ppu_vram_remap_word(s);
    uint32_t byte_addr = ((word << 1) | (reg == 0x2119u ? 1u : 0u)) &
                         (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u);
    s->snes_vram[byte_addr] = (uint8_t)d;
    if (((s->snes_ppu_vmain & 0x80u) == 0u && reg == 0x2118u) ||
        ((s->snes_ppu_vmain & 0x80u) != 0u && reg == 0x2119u))
      snes_ppu_increment_vram(s);
  } else if (reg == 0x2121u) {
    s->snes_ppu_cgram_addr = d;
    s->snes_ppu_cgram_latch = 0u;
    s->snes_ppu_cgram_write_high = 0u;
    s->snes_ppu_cgram_read_high = 0u;
  } else if (reg == 0x2122u) {
    uint32_t byte_addr = (s->snes_ppu_cgram_addr & 0xFFu) * 2u;
    if (s->snes_ppu_cgram_write_high == 0u) {
      s->snes_ppu_cgram_latch = d; /* the low byte waits: the word reaches CGRAM with the high byte */
      s->snes_ppu_cgram_write_high = 1u;
    } else {
      s->snes_cgram[byte_addr] = (uint8_t)s->snes_ppu_cgram_latch;
      s->snes_cgram[byte_addr + 1u] = (uint8_t)(d & 0x7Fu);
      s->snes_ppu_cgram_write_high = 0u;
      s->snes_ppu_cgram_addr = (s->snes_ppu_cgram_addr + 1u) & 0xFFu;
    }
  } else if (reg == 0x2123u) s->snes_ppu_w12sel = d;
  else if (reg == 0x2124u) s->snes_ppu_w34sel = d;
  else if (reg == 0x2125u) s->snes_ppu_wobjsel = d;
  else if (reg >= 0x2126u && reg <= 0x2129u) s->snes_ppu_wh[reg - 0x2126u] = d;
  else if (reg == 0x212Au) s->snes_ppu_wbglog = d;
  else if (reg == 0x212Bu) s->snes_ppu_wobjlog = d;
  else if (reg == 0x2130u) s->snes_ppu_cgwsel = d;
  else if (reg == 0x2131u) s->snes_ppu_cgadsub = d;
  else if (reg == 0x2132u) {
    if ((d & 0x20u) != 0u) s->snes_ppu_fixed[0] = d & 0x1Fu;
    if ((d & 0x40u) != 0u) s->snes_ppu_fixed[1] = d & 0x1Fu;
    if ((d & 0x80u) != 0u) s->snes_ppu_fixed[2] = d & 0x1Fu;
  } else if (reg == 0x212Du) s->snes_ppu_ts = d;
  else if (reg == 0x212Eu) s->snes_ppu_tmw = d;
  else if (reg == 0x212Fu) s->snes_ppu_tsw = d;
  else if (reg == 0x212Cu) s->snes_ppu_tm = d;
  else if (reg == 0x2133u) s->snes_ppu_setini = d; /* $2133 SETINI stored raw; bit 6 EXTBG is acted on in Mode 7 only (interlace/overscan remain line-based non-effects) */
}

/* ---- plan 06-03: per-line renderer (D6-01, D6-03) ----
 * Priority ranks of mode 1 (higher is nearer). Index: 0..3 OBJ priority 0..3, 4 BG1 low, 5 BG1 high,
 * 6 BG2 low, 7 BG2 high, 8 BG3 low, 9 BG3 high; row selected by BGMODE bit 3. */
static const uint8_t k_m1_rank[2][10] = {{2u, 4u, 7u, 10u, 6u, 9u, 5u, 8u, 1u, 3u},
                                         {2u, 3u, 6u, 9u, 5u, 8u, 4u, 7u, 1u, 10u}};
/* Modes 2-5 ranks (higher is nearer), indexed 4 + bg * 2 + the tile priority bit: BG1 high 10, BG2 high 8,
 * BG1 low 6, BG2 low 4. Indices 0-3 are the OBJ priority 0..3 rows (5, 7, 9, 12; Phase 60). */
static const uint8_t k_mode2345_rank[8] = {5u, 7u, 9u, 12u, 6u, 10u, 4u, 8u};
/* Mode 6 ranks (higher is nearer), indexed 0..3 OBJ priority 0..3, 4 BG1 low, 5 BG1 high. The documented order is
 * S3 1H S2 S1 1L S0 (OBJ3 > BG1H > OBJ2 > OBJ1 > BG1L > OBJ0), so OBJ0..3 are 5, 7, 9, 12 and BG1 low/high are 6, 10. */
static const uint8_t k_m6_rank[6] = {5u, 7u, 9u, 12u, 6u, 10u};
/* Mode 0 ranks (higher is nearer), indexed 4 + bg * 2 + the tile priority bit. The documented order is
 * OBJ3 > BG1H > BG2H > OBJ2 > BG1L > BG2L > OBJ1 > BG3H > BG4H > OBJ0 > BG3L > BG4L, so BG1 high 11, BG2 high 10,
 * BG1 low 8, BG2 low 7, BG3 high 5, BG4 high 4, BG3 low 2, BG4 low 1. Indices 0-3 are the OBJ priority 0..3 rows
 * (3, 6, 9, 12; Phase 60). */
static const uint8_t k_m0_rank[12] = {3u, 6u, 9u, 12u, 8u, 11u, 7u, 10u, 2u, 5u, 1u, 4u};
/* OBJ sizes by OBSEL bits 7:5: width and height of the small and the large size. */
static const uint8_t k_obj_w[8][2] = {{8u, 16u}, {8u, 32u}, {8u, 64u}, {16u, 32u},
                                      {16u, 64u}, {32u, 64u}, {16u, 32u}, {16u, 32u}};
static const uint8_t k_obj_h[8][2] = {{8u, 16u}, {8u, 32u}, {8u, 64u}, {16u, 32u},
                                      {16u, 64u}, {32u, 64u}, {32u, 64u}, {32u, 32u}};
#define SNES_OBJ_LINE_LIMIT 32u

static uint32_t snes_cgram_color(const superfriendo_core_sys *s, uint32_t index) {
  uint32_t o = (index & 0xFFu) * 2u;
  return (uint32_t)s->snes_cgram[o] | ((uint32_t)(s->snes_cgram[o + 1u] & 0x7Fu) << 8);
}

/* The frame-boundary backdrop the renderer draws where no layer wins: CGRAM entry 0 scaled by the 5-bit
 * INIDISP brightness with the renderer's floor rule, and 0x0000 under forced blank or brightness 0. The
 * guards are negated on purpose so the pinned sys-render-forceblank mutant text stays a single occurrence
 * in this file (checks/mutants.tsv). */
uint32_t superfriendo_core_snes_backdrop(const superfriendo_core_sys *s) {
  uint32_t cgram0 = snes_cgram_color(s, 0u);
  uint32_t brightness = s->snes_ppu_inidisp & 0x0Fu;
  uint32_t red;
  uint32_t green;
  uint32_t blue;
  if ((s->snes_ppu_inidisp & 0x80u) != 0u) return 0u; /* forced blank */
  if (brightness == 0u) return 0u;
  red = ((cgram0 & 31u) * brightness) / 15u;
  green = (((cgram0 >> 5) & 31u) * brightness) / 15u;
  blue = (((cgram0 >> 10) & 31u) * brightness) / 15u;
  return red | (green << 5) | (blue << 10);
}

/* Direct colour (CGWSEL bit 0) for a 256-colour BG pixel. fullsnes "Direct Color Mode": the 8-bit pixel is
 * BBGGGRRR and the BG Map palette number supplies bgr LSBs; the 15-bit color is
 *   Color Bit7-6 -> Blue Bit4-3, Palette Bit2 -> Blue Bit2, Blue Bit1-0 = 0
 *   Color Bit5-3 -> Green Bit4-2, Palette Bit1 -> Green Bit1, Green Bit0 = 0
 *   Color Bit2-0 -> Red Bit4-2, Palette Bit0 -> Red Bit1, Red Bit0 = 0
 * i.e. (pixel<<7 & 0x6000) | (group<<10 & 0x1000) | (pixel<<4 & 0x0380) |
 *      (group<<5 & 0x0040) | (pixel<<2 & 0x001C) | (group<<1 & 0x0002).
 * Documented scope: 256-colour BG1 in modes 3, 4 and 7. Mode 7 has no map palette attributes so its group is 0;
 * modes 3 and 4 pack the map palette bits 10-12 as the bgr group. Pure bit assembly (fixed masks, no indexing),
 * so a wrong shift or mask fails the required-lane direct-colour guest. */
static uint32_t snes_direct_color(uint32_t pixel, uint32_t group) {
  return ((pixel << 7) & 0x6000u) | ((group << 10) & 0x1000u) | ((pixel << 4) & 0x0380u) |
         ((group << 5) & 0x0040u) | ((pixel << 2) & 0x001Cu) | ((group << 1) & 0x0002u);
}

/* One mode-1 BG pixel: CGRAM index (0 = transparent) in bits 7:0, the tile priority bit in bit 8.
 * 8x8 tiles; BG1/BG2 4bpp, BG3 2bpp; screen sizes 32x32, 64x32, 32x64 and 64x64. */
static uint32_t snes_m1_bg_pixel(const superfriendo_core_sys *s, uint32_t bg, uint32_t x, uint32_t y) {
  uint32_t sc = bg == 0u ? s->snes_ppu_bg1sc : (bg == 1u ? s->snes_ppu_bg2sc : s->snes_ppu_bg3sc);
  uint32_t nba = bg == 0u ? s->snes_ppu_bg12nba : (bg == 1u ? (s->snes_ppu_bg12nba >> 4) : s->snes_ppu_bg34nba);
  uint32_t hs = (sc & 1u) != 0u ? 2u : 1u;
  uint32_t vs = (sc & 2u) != 0u ? 2u : 1u;
  uint32_t xx = (x + s->snes_ppu_hofs[bg]) & (hs * 256u - 1u);
  uint32_t yy = (y + s->snes_ppu_vofs[bg]) & (vs * 256u - 1u);
  uint32_t screen = ((xx >> 8) & 1u) + (((yy >> 8) & 1u) != 0u ? hs : 0u);
  uint32_t map_word = ((sc & 0xFCu) << 8) + screen * 0x400u + ((yy >> 3) & 31u) * 32u + ((xx >> 3) & 31u);
  uint32_t map_byte = (map_word << 1) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u);
  uint32_t entry = (uint32_t)s->snes_vram[map_byte] |
                   ((uint32_t)s->snes_vram[(map_byte + 1u) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u)] << 8);
  uint32_t row = yy & 7u;
  uint32_t col = xx & 7u;
  uint32_t palette = (entry >> 10) & 7u;
  uint32_t addr;
  uint32_t bit;
  uint32_t pixel;
  if ((entry & 0x8000u) != 0u) row = 7u - row;
  if ((entry & 0x4000u) != 0u) col = 7u - col;
  addr = ((nba & 0x0Fu) << 13) + (entry & 0x03FFu) * (bg == 2u ? 16u : 32u) + row * 2u;
  bit = 7u - col;
  pixel = ((s->snes_vram[addr & 0xFFFFu] >> bit) & 1u) |
          (((s->snes_vram[(addr + 1u) & 0xFFFFu] >> bit) & 1u) << 1);
  if (bg != 2u)
    pixel |= (((s->snes_vram[(addr + 16u) & 0xFFFFu] >> bit) & 1u) << 2) |
             (((s->snes_vram[(addr + 17u) & 0xFFFFu] >> bit) & 1u) << 3);
  if (pixel == 0u) return 0u;
  return (bg == 2u ? palette * 4u + pixel : palette * 16u + pixel) | (((entry >> 13) & 1u) << 8);
}

/* One mode-1 16x16 BG pixel: CGRAM index (0 = transparent) in bits 7:0, the tile priority bit in bit 8.
 * The stored map entry is the top-left 8x8 quadrant; the other quadrants follow +1 (top-right), +16
 * (bottom-left) and +17 (bottom-right) in tile-index space and wrap modulo 0x400. Whole-cell H/V flip
 * swaps the quadrant, then mirrors inside the 8x8; all quadrants inherit the entry's palette/priority/flip.
 * Each 32x32-entry map screen covers 512x512 pixels, so bit 9 of the masked coordinate selects the screen
 * (index hbit + vbit*hs, order TL/TR/BL/BR); a 64x64 map is 1024x1024 pixels. The whole-cell flip, the
 * 0x400 wrap and this doubled-coverage arithmetic are stated model rules, not a hardware measurement. */
static uint32_t snes_m1_bg_pixel16(const superfriendo_core_sys *s, uint32_t bg, uint32_t x, uint32_t y) {
  uint32_t sc = bg == 0u ? s->snes_ppu_bg1sc : (bg == 1u ? s->snes_ppu_bg2sc : s->snes_ppu_bg3sc);
  uint32_t nba = bg == 0u ? s->snes_ppu_bg12nba : (bg == 1u ? (s->snes_ppu_bg12nba >> 4) : s->snes_ppu_bg34nba);
  uint32_t hs = (sc & 1u) != 0u ? 2u : 1u;
  uint32_t vs = (sc & 2u) != 0u ? 2u : 1u;
  uint32_t xx = (x + s->snes_ppu_hofs[bg]) & (hs * 512u - 1u);
  uint32_t yy = (y + s->snes_ppu_vofs[bg]) & (vs * 512u - 1u);
  uint32_t screen = ((xx >> 9) & 1u) + (((yy >> 9) & 1u) != 0u ? hs : 0u);
  uint32_t map_word = ((sc & 0xFCu) << 8) + screen * 0x400u + ((yy >> 4) & 31u) * 32u + ((xx >> 4) & 31u);
  uint32_t map_byte = (map_word << 1) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u);
  uint32_t entry = (uint32_t)s->snes_vram[map_byte] |
                   ((uint32_t)s->snes_vram[(map_byte + 1u) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u)] << 8);
  uint32_t cell_row = yy & 7u;
  uint32_t cell_col = xx & 7u;
  uint32_t qx = (xx >> 3) & 1u;
  uint32_t qy = (yy >> 3) & 1u;
  uint32_t palette = (entry >> 10) & 7u;
  uint32_t tile;
  uint32_t addr;
  uint32_t bit;
  uint32_t pixel;
  if ((entry & 0x4000u) != 0u) { qx ^= 1u; cell_col = 7u - cell_col; }
  if ((entry & 0x8000u) != 0u) { qy ^= 1u; cell_row = 7u - cell_row; }
  tile = ((entry & 0x03FFu) + qx + qy * 16u) & 0x3FFu;
  addr = ((nba & 0x0Fu) << 13) + tile * (bg == 2u ? 16u : 32u) + cell_row * 2u;
  bit = 7u - cell_col;
  pixel = ((s->snes_vram[addr & 0xFFFFu] >> bit) & 1u) |
          (((s->snes_vram[(addr + 1u) & 0xFFFFu] >> bit) & 1u) << 1);
  if (bg != 2u)
    pixel |= (((s->snes_vram[(addr + 16u) & 0xFFFFu] >> bit) & 1u) << 2) |
             (((s->snes_vram[(addr + 17u) & 0xFFFFu] >> bit) & 1u) << 3);
  if (pixel == 0u) return 0u;
  return (bg == 2u ? palette * 4u + pixel : palette * 16u + pixel) | (((entry >> 13) & 1u) << 8);
}

/* Does sprite i cover line y? dy = (y - (Y + 1)) & 0xFF, and the sprite covers when dy is inside its height. */
static uint32_t snes_obj_covers(const superfriendo_core_sys *s, uint32_t i, uint32_t y) {
  uint32_t hb = (s->snes_oam[512u + (i >> 2)] >> ((i & 3u) * 2u)) & 3u;
  uint32_t h = k_obj_h[(s->snes_ppu_obsel >> 5) & 7u][hb >> 1];
  uint32_t dy = (y - (((uint32_t)s->snes_oam[i * 4u + 1u] + 1u) & 0xFFu)) & 0xFFu;
  return dy < h ? 1u : 0u;
}

/* The tiles one sprite contributes to the 34-tile budget. A sprite whose 9-bit X is at least 256 has its left edge
 * off-screen at sx - 512 (negative) and still counts all w/8 tiles (ND-SPR reading; the manual's "not counted"
 * reading is not_tested); a sprite that fits counts w/8; one crossing the right edge counts only the tiles that
 * intersect columns 0..255. */
static uint32_t snes_obj_tiles(const superfriendo_core_sys *s, uint32_t i) {
  uint32_t hb = (s->snes_oam[512u + (i >> 2)] >> ((i & 3u) * 2u)) & 3u;
  uint32_t w = k_obj_w[(s->snes_ppu_obsel >> 5) & 7u][hb >> 1];
  uint32_t sx = (uint32_t)s->snes_oam[i * 4u] | ((hb & 1u) << 8);
  if (sx >= 256u) return w >> 3;
  if (sx + w <= 256u) return w >> 3;
  return ((255u - sx) >> 3) + 1u;
}

/* Fill the per-line OBJ scratch for line y with a three-pass scan. Sprites are evaluated in OAM priority rotation
 * order: with $2103 bit 7 set the evaluation start is (oam_prio_base + y) & 127 and the order wraps through 0, so
 * the first evaluated sprite wins an overlap; with rotation off it starts at sprite 0 (the historical "lower OAM
 * index wins" rule). Pass 1 counts every covering sprite and sets range_over above 32, keeping the position of the
 * 32nd selected. Pass 2 allocates the 34-tile budget in reverse over that selected prefix and drops the prefix of
 * the order whole at the first sprite that would exceed it, setting time_over (tile granularity is a model rule; the
 * sliver-granular mid-sprite cut is not_tested). Pass 3 draws the survivors forward, first evaluated wins. The scan
 * runs for every rendered mode and regardless of TM/TS so the two flags are produced; only the pixel writes are
 * gated by OBJ being enabled. The scratch is a screen-column map in modes 0-4 and 7 and a hires-column map in modes
 * 5/6: one sprite pixel covers two hires dots, so a source column px writes model columns 2*px and 2*px+1, and a
 * source column >= 128 lies outside the 256-column model frame and draws nothing. The hardware's exact per-scanline
 * rotation mechanism is not_tested. */
static void snes_obj_line(superfriendo_core_sys *s, uint32_t y) {
  uint32_t x;
  uint32_t p;
  uint32_t start;
  uint32_t rot = (s->snes_ppu_stat >> 2) & 1u;
  uint32_t prio_base = (s->snes_ppu_stat >> 3) & 0x7Fu;
  uint32_t obj_enabled = ((s->snes_ppu_tm | s->snes_ppu_ts) & 0x10u) != 0u;
  uint32_t hires_obj = ((s->snes_ppu_bgmode & 7u) == 5u || (s->snes_ppu_bgmode & 7u) == 6u) ? 1u : 0u;
  uint32_t selected = 0u;
  uint32_t cut = 128u;
  uint32_t budget = 0u;
  uint32_t first_survivor = 0u;
  uint32_t sel = (s->snes_ppu_obsel >> 5) & 7u;
  for (x = 0u; x < 256u; x++) {
    s->snes_line_obj_color[x] = 0u;
    s->snes_line_obj_prio[x] = 0u;
  }
  start = rot != 0u ? (prio_base + y) & 127u : 0u;
  for (p = 0u; p < 128u; p++) {
    if (snes_obj_covers(s, (start + p) & 127u, y) == 0u) continue;
    selected += 1u;
    if (selected <= SNES_OBJ_LINE_LIMIT) cut = p;
  }
  if (selected > SNES_OBJ_LINE_LIMIT) s->snes_ppu_stat |= SNES_PPU_STAT_RANGE_OVER;
  if (selected == 0u) return;
  for (p = cut + 1u; p-- > 0u;) {
    uint32_t t;
    if (snes_obj_covers(s, (start + p) & 127u, y) == 0u) continue;
    t = snes_obj_tiles(s, (start + p) & 127u);
    if (budget + t > SNES_OBJ_TIME_LIMIT) {
      s->snes_ppu_stat |= SNES_PPU_STAT_TIME_OVER;
      first_survivor = p + 1u;
      break;
    }
    budget += t;
  }
  for (p = first_survivor; p <= cut; p++) {
    uint32_t i = (start + p) & 127u;
    uint32_t hb = (s->snes_oam[512u + (i >> 2)] >> ((i & 3u) * 2u)) & 3u;
    uint32_t large = hb >> 1;
    uint32_t w = k_obj_w[sel][large];
    uint32_t h = k_obj_h[sel][large];
    uint32_t dy = (y - (((uint32_t)s->snes_oam[i * 4u + 1u] + 1u) & 0xFFu)) & 0xFFu;
    uint32_t attr = s->snes_oam[i * 4u + 3u];
    uint32_t tile = s->snes_oam[i * 4u + 2u];
    uint32_t sx = (uint32_t)s->snes_oam[i * 4u] | ((hb & 1u) << 8);
    uint32_t pal = (attr >> 1) & 7u;
    uint32_t pri = (attr >> 4) & 3u;
    uint32_t base;
    uint32_t row_in;
    uint32_t col;
    if (dy >= h) continue;
    base = ((s->snes_ppu_obsel & 7u) << 14) +
           ((attr & 1u) != 0u ? ((((s->snes_ppu_obsel >> 3) & 3u) + 1u) << 13) : 0u);
    row_in = (attr & 0x80u) != 0u ? h - 1u - dy : dy;
    for (col = 0u; col < w; col++) {
      uint32_t cx = (attr & 0x40u) != 0u ? w - 1u - col : col;
      uint32_t px;
      uint32_t mx;
      uint32_t span;
      /* Signed-X clipping: X is 9 bits, so sx >= 256 is a sprite whose left edge sits at sx - 512 (negative) and
       * only the columns landing in 0..255 are drawn. The pre-fix & 0x1FF wrap drew a sprite's off-screen columns
       * at the left edge instead of dropping them. */
      if (sx < 256u) {
        px = sx + col;
      } else {
        uint32_t neg = 512u - sx;
        if (col < neg) continue;
        px = col - neg;
      }
      /* Modes 5/6 are hires: one sprite pixel covers two hires dots, so a source column px maps to model columns
       * 2*px and 2*px+1. A source column >= 128 is outside the 256-column model frame and draws nothing. */
      if (hires_obj != 0u) {
        if (px >= 128u) continue;
        mx = px * 2u;
        span = 2u;
      } else {
        mx = px;
        span = 1u;
      }
      /* The column increment of a multi-tile OBJ name must carry into the high nibble: the name is the
       * 8-bit tile byte base + (row_in>>3)*16 + (cx>>3), wrapping modulo 0x100 inside the selected name
       * table. The pre-fix low-nibble mask dropped the carry for a base tile whose low nibble is 0xF. */
      uint32_t n = (tile + (row_in >> 3) * 16u + (cx >> 3)) & 0xFFu;
      uint32_t addr = base + n * 32u + (row_in & 7u) * 2u;
      uint32_t bit = 7u - (cx & 7u);
      uint32_t pixel;
      if (px >= 256u || obj_enabled == 0u || s->snes_line_obj_color[mx] != 0u) continue;
      pixel = ((s->snes_vram[addr & 0xFFFFu] >> bit) & 1u) |
              (((s->snes_vram[(addr + 1u) & 0xFFFFu] >> bit) & 1u) << 1) |
              (((s->snes_vram[(addr + 16u) & 0xFFFFu] >> bit) & 1u) << 2) |
              (((s->snes_vram[(addr + 17u) & 0xFFFFu] >> bit) & 1u) << 3);
      if (pixel == 0u) continue;
      s->snes_line_obj_color[mx] = (uint8_t)(128u + pal * 16u + pixel);
      s->snes_line_obj_prio[mx] = (uint8_t)pri;
      if (span == 2u) {
        s->snes_line_obj_color[mx + 1u] = (uint8_t)(128u + pal * 16u + pixel);
        s->snes_line_obj_prio[mx + 1u] = (uint8_t)pri;
      }
    }
  }
}

/* ---- plan 09-01: windows (PPU-04) ----
 * Rules R-W3..R-W7 of the plan: edges inclusive, left > right is empty, per-window invert, neither enabled
 * is false, one enabled ignores the logic field, both combine by OR/AND/XOR/XNOR. Each rule lives in one helper. */
static uint32_t snes_win_inside(const superfriendo_core_sys *s, uint32_t k, uint32_t x) {
  uint32_t lo = s->snes_ppu_wh[k * 2u];
  uint32_t hi = s->snes_ppu_wh[k * 2u + 1u];
  return (lo <= x && x <= hi) ? 1u : 0u;
}

static uint32_t snes_win_term(const superfriendo_core_sys *s, uint32_t k, uint32_t x, uint32_t nibble) {
  return snes_win_inside(s, k, x) ^ ((nibble >> (k * 2u)) & 1u);
}

static uint32_t snes_win_area(const superfriendo_core_sys *s, uint32_t x, uint32_t nibble, uint32_t logic) {
  uint32_t en1 = (nibble >> 1) & 1u;
  uint32_t en2 = (nibble >> 3) & 1u;
  uint32_t a = snes_win_term(s, 0u, x, nibble);
  uint32_t b = snes_win_term(s, 1u, x, nibble);
  if (en1 == 0u && en2 == 0u) return 0u;
  if (en2 == 0u) return a;
  if (en1 == 0u) return b;
  if (logic == 0u) return a | b;
  if (logic == 1u) return a & b;
  if (logic == 2u) return a ^ b;
  return (a ^ b) ^ 1u;
}

/* Layers 0..2 BG1-BG3, 3 BG4 (drawn in Mode 0), 4 OBJ. screen 0 main (TMW), 1 sub (TSW). */
static uint32_t snes_win_masked(const superfriendo_core_sys *s, uint32_t x, uint32_t layer, uint32_t screen) {
  uint32_t gate = screen == 0u ? s->snes_ppu_tmw : s->snes_ppu_tsw;
  uint32_t sel = layer < 2u ? s->snes_ppu_w12sel : (layer < 4u ? s->snes_ppu_w34sel : s->snes_ppu_wobjsel);
  uint32_t nibble = ((layer & 1u) == 0u ? sel : (sel >> 4)) & 0x0Fu;
  uint32_t logic = layer < 4u ? (s->snes_ppu_wbglog >> (layer * 2u)) & 3u : s->snes_ppu_wobjlog & 3u;
  if ((gate & (1u << layer)) == 0u) return 0u;
  return snes_win_area(s, x, nibble, logic);
}

/* The mosaic block origin on one axis: the grid is anchored at screen 0, and every pixel in a block
 * shows the pixel at the block's top-left corner. size is always 1..16, so the modulo is safe. */
static uint32_t snes_mosaic_origin(uint32_t v, uint32_t size) { return v - (v % size); }

/* The mosaic block size ($2106 bits 7-4, always 1..16) and the per-layer enable bit ($2106 bits 0-2). Each rule
 * lives in one helper so the pinned mutant lines occur exactly once. */
static uint32_t snes_mosaic_size(const superfriendo_core_sys *s) {
  uint32_t msize = ((s->snes_ppu_mosaic >> 4) & 0xFu) + 1u;
  return msize;
}

static uint32_t snes_mosaic_enabled(const superfriendo_core_sys *s, uint32_t bg) {
  if (((s->snes_ppu_mosaic >> bg) & 1u) != 0u) {
    return 1u;
  }
  return 0u;
}

/* The Mode 5/6 hires mosaic block origin on one axis (plan 58-04). The block grid is the same screen-anchored
 * grid, but it is evaluated in the source-column domain: x here is the source column (model column >> 1), so a
 * size-N block spans N source columns = 2N hires columns, and each block is N source lines tall. The body text is
 * distinct from the ranked loop's pinned origin line, so that line stays single-occurrence. */
static uint32_t snes_hires_mosaic_x(uint32_t x, const superfriendo_core_sys *s) {
  return snes_mosaic_origin(x, snes_mosaic_size(s));
}

/* The ranked BG compose loop for modes 0-4; defined after the per-mode fetches and compositors below. */
static uint32_t snes_compose_ranked(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen,
                                    uint32_t mode);

/* Mode-1 compose: delegates to the ranked loop at mode 1, keeping k_m1_rank[prio3] (BGMODE bit 3 selects the
 * row), the per-layer mosaic and the Mode 1 OBJ candidate. See snes_compose_ranked for the packed result, the
 * mosaic origin rule and the window rule. */
static uint32_t snes_m1_compose(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen) {
  return snes_compose_ranked(s, x, y, screen, 1u);
}

/* ---- plan 09-03: mode 7 BG1 (PPU-04) ----
 * Rules R-M3..R-M7 and MR-M1..MR-M4 of the plan. Every rule is on its own line so a mutant can name it. All
 * arithmetic is plain signed multiplication on bounded operands (no shift of a negative value, no address-taken locals). */
static int32_t snes_m7_s16(uint32_t raw) {
  int32_t v = (int32_t)(raw & 0xFFFFu);
  if ((raw & 0x8000u) != 0u) v -= 0x10000;
  return v;
}

static int32_t snes_m7_s13(uint32_t raw) {
  int32_t v = (int32_t)raw;
  if ((raw & 0x1000u) != 0u) v -= 0x2000;
  return v;
}

/* Plan 61-02 (BEAM-01): the signed-8 extension of the M7B high byte for the $2134-$2136 product. */
static int32_t snes_m7_s8(uint32_t raw) {
  int32_t v = (int32_t)(raw & 0xFFu);
  if ((raw & 0x80u) != 0u) v -= 0x100;
  return v;
}

/* R-M5: the offset clip, n in -8190..8190 gives -1024..1023 with the sign of n deciding. */
static int32_t snes_m7_clip(int32_t n) {
  int32_t m = (int32_t)((uint32_t)n & 1023u);
  return n >= 0 ? m : m - 1024;
}

/* Floor division by 256 of a bounded signed position (the arithmetic shift of a negative value is not relied on). */
static int32_t snes_m7_floor(int32_t v) {
  return v >= 0 ? v / 256 : -((-v + 255) / 256);
}

static uint32_t snes_m7_oob(int32_t px, int32_t py) {
  return (px < 0 || px > 1023 || py < 0 || py > 1023) ? 1u : 0u;
}

/* Character fetch: tile in the low byte of the map word, 8bpp pixel in the high byte of the character word. */
static uint32_t snes_m7_char(const superfriendo_core_sys *s, uint32_t tile, uint32_t cx, uint32_t cy) {
  uint32_t w = (tile * 64u + cy * 8u + cx) & 0x7FFFu;
  return s->snes_vram[(w * 2u + 1u) & 0xFFFFu];
}

static uint32_t snes_m7_plane(const superfriendo_core_sys *s, uint32_t px, uint32_t py) {
  uint32_t w = ((py >> 3) * 128u + (px >> 3)) & 0x7FFFu;
  return snes_m7_char(s, s->snes_vram[(w * 2u) & 0xFFFFu], px & 7u, py & 7u);
}

/* One mode 7 BG1 pixel: CGRAM index, 0 transparent. */
static uint32_t snes_m7_pixel(const superfriendo_core_sys *s, uint32_t x, uint32_t y) {
  uint32_t sx = (s->snes_ppu_m7sel & 1u) != 0u ? 255u - x : x;
  uint32_t sy = (s->snes_ppu_m7sel & 2u) != 0u ? 255u - y : y;
  int32_t cx = snes_m7_s13(s->snes_ppu_m7x);
  int32_t cy = snes_m7_s13(s->snes_ppu_m7y);
  int32_t ox = snes_m7_clip(snes_m7_s13(s->snes_ppu_m7hofs) - cx);
  int32_t oy = snes_m7_clip(snes_m7_s13(s->snes_ppu_m7vofs) - cy);
  int32_t ix = (int32_t)sx + ox;
  int32_t iy = (int32_t)sy + oy;
  int32_t px = snes_m7_floor(snes_m7_s16(s->snes_ppu_m7[0]) * ix + snes_m7_s16(s->snes_ppu_m7[1]) * iy + cx * 256);
  int32_t py = snes_m7_floor(snes_m7_s16(s->snes_ppu_m7[2]) * ix + snes_m7_s16(s->snes_ppu_m7[3]) * iy + cy * 256);
  uint32_t over = (s->snes_ppu_m7sel >> 6) & 3u;
  if (snes_m7_oob(px, py) != 0u) {
    if (over == 2u) return 0u;
    if (over == 3u) return snes_m7_char(s, 0u, (uint32_t)px & 7u, (uint32_t)py & 7u);
    px = (int32_t)((uint32_t)px & 1023u);
    py = (int32_t)((uint32_t)py & 1023u);
  }
  return snes_m7_plane(s, (uint32_t)px, (uint32_t)py);
}

/* Mode 7 compose: BG1 over the affine plane, plus the documented EXTBG BG2 layer when $2133 bit 6 is set, with the
 * documented Mode 7 priority order OBJ.3 > OBJ.2 > BG2.1p > OBJ.1 > BG1 > OBJ.0 > BG2.0p > backdrop (fullsnes
 * Background Priority Chart, Mode 7 column; SnesLab; the Super Famicom wiki). EXTBG makes BG2 a second layer from
 * the SAME 8-bit character pixel, tilemap, character data and M7HOFS/M7VOFS transform as BG1: bit 7 is the BG2
 * per-pixel priority (set BG2.1p rank 5, clear BG2.0p rank 1) and the lower 7 bits are the BG2 CGRAM index, so
 * pixel 0x00 and 0x80 are transparent (index 0). BG2 returns layer 1 (idx | (1u << 8)), so snes_m1_color gives it
 * CGADSUB bit 1 and excludes it from the layer-0 direct-colour gate. The ROADMAP phrase "its own 128x128 tilemap"
 * is read as the shared Mode 7 tilemap; the separate-BG2-map reading is a stated not_tested interpretation.
 * Sprite tiles are the ordinary 4bpp OBJ path (snes_obj_line: OBSEL base, 4bpp tile fetch, CGRAM range
 * 128+pal*16+pixel); the 8bpp tile data and the 128x128 tilemap belong to Mode 7 BG1, and no Mode 7-specific OBJ
 * tilemap or 8bpp sprite format is documented. A BG1 pixel is rank 3, OBJ priority 0 is rank 2 and priorities 1-3
 * are ranks 4/6/8, so OBJ.1 beats BG1 and OBJ.0 sits below it while OBJ.2/OBJ.3 beat BG2.1p. Same TM/TS and window
 * gates as the mode-1 compose; OBJ is not direct-coloured (direct colour is BG1-only, so the layer-4 packed result
 * never takes snes_direct_color). Mode 7 mosaic (plan 51-02, $2106; snes.nesdev.org/wiki/PPU_registers,
 * snes.nesdev.org/wiki/Mode_7): the block grid is screen-anchored at (0,0) and the affine fetch is evaluated at the
 * block's top-left origin, after scroll. BG1 uses bit 0 for both axes; BG2 uses bit 0 for vertical and bit 1 for
 * horizontal; OBJ is never mosaicked (it stays at the actual x). */
static uint32_t snes_m7_compose(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen) {
  uint32_t enable = screen == 0u ? s->snes_ppu_tm : s->snes_ppu_ts;
  uint32_t bg_rank = 0u;
  uint32_t bg_idx = 0u;
  uint32_t bg2_rank = 0u;
  uint32_t bg2_idx = 0u;
  uint32_t obj_rank = 0u;
  uint32_t obj_idx = 0u;
  uint32_t best_rank = 0u;
  uint32_t best_packed = 5u << 8;
  uint32_t m7size = ((s->snes_ppu_mosaic >> 4) & 0xFu) + 1u;
  uint32_t m7fx = x;
  uint32_t m7fy = y;
  uint32_t m7fx2 = x;
  uint32_t m7fy2 = y;
  if ((s->snes_ppu_mosaic & 1u) != 0u) {
    m7fx = snes_mosaic_origin(x, m7size);
    m7fy = snes_mosaic_origin(y, m7size);
  }
  if ((enable & 1u) != 0u && snes_win_masked(s, x, 0u, screen) == 0u) {
    bg_idx = snes_m7_pixel(s, m7fx, m7fy);
    if (bg_idx != 0u) bg_rank = 3u;
  }
  if ((s->snes_ppu_setini & 0x40u) != 0u && (enable & 2u) != 0u &&
      snes_win_masked(s, x, 1u, screen) == 0u) {
    uint32_t p;
    if ((s->snes_ppu_mosaic & 2u) != 0u) m7fx2 = snes_mosaic_origin(x, m7size);
    if ((s->snes_ppu_mosaic & 1u) != 0u) m7fy2 = snes_mosaic_origin(y, m7size);
    p = snes_m7_pixel(s, m7fx2, m7fy2);
    bg2_idx = p & 0x7Fu;
    if (bg2_idx != 0u) bg2_rank = (p & 0x80u) != 0u ? 5u : 1u;
  }
  if ((enable & 0x10u) != 0u && s->snes_line_obj_color[x] != 0u &&
      snes_win_masked(s, x, 4u, screen) == 0u) {
    uint32_t pri = s->snes_line_obj_prio[x] & 3u;
    obj_idx = s->snes_line_obj_color[x];
    obj_rank = pri * 2u + 2u;
  }
  if (bg_rank > best_rank) {
    best_rank = bg_rank;
    best_packed = bg_idx;
  }
  if (bg2_rank > best_rank) {
    best_rank = bg2_rank;
    best_packed = bg2_idx | (1u << 8);
  }
  if (obj_rank > best_rank) {
    best_rank = obj_rank;
    best_packed = obj_idx | (4u << 8);
  }
  return best_packed;
}

/* ---- plan 58-01: shared BG cell fetch (D-02) ----
 * One map/cell fetch for modes 2-4 (and mode 0 in Phase 59). snes_bg_cell_entry resolves the 16-bit map word for a
 * cell at the already-scrolled coordinate xx/yy: shift 3 for 8x8 and 4 for 16x16, with bit 8/9 selecting the map
 * screen and the same doubled-coverage extent the Mode 1 16x16 path uses. snes_bg_cell_planes resolves the quadrant
 * through the shared snes_hires_cell rule (16x16) or the 8x8 flip and returns tile | row << 10 | col << 13, so no
 * address is taken. snes_bg_cell_pixel and snes_bg_cell_8bpp read the 2bpp/4bpp and 8bpp planes and return the
 * packed pixel; both map bytes keep the VRAM size mask and every plane word index keeps its 0xFFFF mask, so a
 * guest-written scroll, map base or tile number cannot index outside VRAM. */

/* Shared hires 16x16 quadrant rule for the forced-hires modes (plan 50-01). The stored map entry is the
 * top-left 8x8 quadrant; the other quadrants follow +1 (top-right), +16 (bottom-left) and +17 (bottom-right)
 * in tile-index space and wrap modulo 0x400. Whole-cell H/V flip swaps the quadrant, then mirrors inside the
 * 8x8. Returns tile | (row << 10) | (col << 13), so no address is taken (the packed return keeps the WASM
 * object stack-free). Mirrors snes_m1_bg_pixel16; the whole-cell flip and the 0x400 wrap are stated model
 * rules, not a hardware measurement. */
static uint32_t snes_hires_cell(uint32_t entry, uint32_t xx, uint32_t yy) {
  uint32_t qx = (xx >> 3) & 1u;
  uint32_t qy = (yy >> 3) & 1u;
  uint32_t row = yy & 7u;
  uint32_t col = xx & 7u;
  uint32_t tile;
  if ((entry & 0x4000u) != 0u) { qx ^= 1u; col = 7u - col; }
  if ((entry & 0x8000u) != 0u) { qy ^= 1u; row = 7u - row; }
  tile = (entry & 0x03FFu);
  tile = (tile + qx + qy * 16u) & 0x3FFu;
  return tile | (row << 10) | (col << 13);
}

/* Resolve the cell quadrant: the shared 16x16 rule when big, else the 8x8 row/column flip. */
static uint32_t snes_bg_cell_planes(uint32_t entry, uint32_t xx, uint32_t yy, uint32_t big) {
  uint32_t row;
  uint32_t col;
  if (big != 0u) return snes_hires_cell(entry, xx, yy);
  row = yy & 7u;
  col = xx & 7u;
  if ((entry & 0x8000u) != 0u) row = 7u - row;
  if ((entry & 0x4000u) != 0u) col = 7u - col;
  return (entry & 0x03FFu) | (row << 10) | (col << 13);
}

/* The per-axis scroll extent of a BG map: hs (1 or 2 from BGnSC bit 0/1) screens of 256 (8x8) or 512 (16x16) source
 * pixels, minus one for the mask. hs is 1 or 2 and big is 0 or 1, so the result is 255/511/1023 and never underflows. */
static uint32_t snes_bg_cell_extent(uint32_t hs, uint32_t big) {
  return hs * (big != 0u ? 512u : 256u) - 1u;
}

/* The 16-bit map entry for the cell holding xx, yy. A 32x32-entry 8x8 map covers 256 pixels per axis and a 16x16
 * map covers 512, so bit 8 (8x8) or bit 9 (16x16) of the masked coordinate selects the screen (index hbit +
 * vbit * hs, order TL/TR/BL/BR). */
static uint32_t snes_bg_cell_entry(const superfriendo_core_sys *s, uint32_t sc, uint32_t xx, uint32_t yy,
                                   uint32_t big) {
  uint32_t hs = (sc & 1u) != 0u ? 2u : 1u;
  uint32_t cell_hbit = big != 0u ? 9u : 8u;
  uint32_t cell_shift = big != 0u ? 4u : 3u;
  uint32_t screen = ((xx >> cell_hbit) & 1u) + (((yy >> cell_hbit) & 1u) != 0u ? hs : 0u);
  uint32_t map_word = ((sc & 0xFCu) << 8) + screen * 0x400u + ((yy >> cell_shift) & 31u) * 32u +
                      ((xx >> cell_shift) & 31u);
  uint32_t map_byte = (map_word << 1) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u);
  return (uint32_t)s->snes_vram[map_byte] |
         ((uint32_t)s->snes_vram[(map_byte + 1u) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u)] << 8);
}

/* One 2bpp/4bpp cell pixel: CGRAM index in bits 7:0 and the tile priority bit in bit 8 (0 when transparent).
 * Tiles are 16 (2bpp) or 32 (4bpp) bytes; planes 0/1 sit at bytes 0-15 and planes 2/3 at 16-31. */
static uint32_t snes_bg_cell_pixel(const superfriendo_core_sys *s, uint32_t entry, uint32_t xx, uint32_t yy,
                                   uint32_t big, uint32_t depth, uint32_t char_base) {
  uint32_t cell = snes_bg_cell_planes(entry, xx, yy, big);
  uint32_t tile = cell & 0x3FFu;
  uint32_t row = (cell >> 10) & 7u;
  uint32_t col = (cell >> 13) & 7u;
  uint32_t palette = (entry >> 10) & 7u;
  uint32_t addr = char_base + tile * (depth == 4u ? 32u : 16u) + row * 2u;
  uint32_t bit = 7u - col;
  uint32_t pixel = ((s->snes_vram[addr & 0xFFFFu] >> bit) & 1u) |
                   (((s->snes_vram[(addr + 1u) & 0xFFFFu] >> bit) & 1u) << 1);
  if (depth == 4u)
    pixel |= (((s->snes_vram[(addr + 16u) & 0xFFFFu] >> bit) & 1u) << 2) |
             (((s->snes_vram[(addr + 17u) & 0xFFFFu] >> bit) & 1u) << 3);
  if (pixel == 0u) return 0u;
  return palette * (depth == 4u ? 16u : 4u) + pixel | (((entry >> 13) & 1u) << 8);
}

/* One 8bpp cell pixel: the 8-bit pixel is the CGRAM index, with the tile priority bit in bit 8 and the map
 * palette bits 10-12 packed into bits 11-13 (the direct-colour bgr group). Tiles are 64 bytes; planes 0/1 at
 * bytes 0-15, 2/3 at 16-31, 4/5 at 32-47 and 6/7 at 48-63. */
static uint32_t snes_bg_cell_8bpp(const superfriendo_core_sys *s, uint32_t entry, uint32_t xx, uint32_t yy,
                                  uint32_t big, uint32_t char_base) {
  uint32_t cell = snes_bg_cell_planes(entry, xx, yy, big);
  uint32_t tile = cell & 0x3FFu;
  uint32_t row = (cell >> 10) & 7u;
  uint32_t col = (cell >> 13) & 7u;
  uint32_t palette = (entry >> 10) & 7u;
  uint32_t addr = char_base + tile * 64u + row * 2u;
  uint32_t bit = 7u - col;
  uint32_t pixel = ((s->snes_vram[addr & 0xFFFFu] >> bit) & 1u) |
                   (((s->snes_vram[(addr + 1u) & 0xFFFFu] >> bit) & 1u) << 1) |
                   (((s->snes_vram[(addr + 16u) & 0xFFFFu] >> bit) & 1u) << 2) |
                   (((s->snes_vram[(addr + 17u) & 0xFFFFu] >> bit) & 1u) << 3) |
                   (((s->snes_vram[(addr + 32u) & 0xFFFFu] >> bit) & 1u) << 4) |
                   (((s->snes_vram[(addr + 33u) & 0xFFFFu] >> bit) & 1u) << 5) |
                   (((s->snes_vram[(addr + 48u) & 0xFFFFu] >> bit) & 1u) << 6) |
                   (((s->snes_vram[(addr + 49u) & 0xFFFFu] >> bit) & 1u) << 7);
  if (pixel == 0u) return 0u;
  return pixel | (((entry >> 13) & 1u) << 8) | (palette << 11);
}

/* ---- plan 45-01: Mode 2 offset-per-tile (MODE-01) ----
 * BG3's tilemap is the offset table (snes.nesdev.org/wiki/Offset-per-tile; fullsnes BG3 entry fields; ares/bsnes
 * Background::fetchOffset/fetchNameTable arithmetic). The row selected by BG3VOFS holds horizontal offsets and
 * the next tile row (the documented "+8 to VOFS" read) holds vertical offsets. A 16-bit entry: bit 15 is the
 * Mode 4-only axis select (unused here), bit 14 overrides BG2, bit 13 overrides BG1 and bits 9-0 are the new
 * scroll value. One entry applies to an entire tile column. Horizontal uses bits 9-3 plus the layer's fine
 * HOFS low 3 bits; vertical uses bits 9-0 and replaces VOFS. The four $210D-$2114 registers are ordinary
 * scroll; the OPT data lives in the BG3 map selected by BG3SC ($2109) and the BG3 scroll ($2111/$2112). */
static uint32_t snes_m2_opt_entry(const superfriendo_core_sys *s, uint32_t row, uint32_t col) {
  uint32_t word = ((s->snes_ppu_bg3sc & 0xFCu) << 8) + (row & 31u) * 32u + (col & 31u);
  uint32_t byte = (word << 1) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u);
  return (uint32_t)s->snes_vram[byte] |
         ((uint32_t)s->snes_vram[(byte + 1u) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u)] << 8);
}

/* The documented leftmost-column OPT exception (snes.nesdev.org/wiki/Offset-per-tile: the leftmost column of tiles
 * is not affected by the offsets, and the 0th entry applies instead to the second visible column). Both halves land
 * together: visible column 0 returns the no-override sentinel so the layer keeps its normal HOFS/VOFS, and visible
 * column N >= 1 reads table entry N - 1 (+ BG3HOFS >> 3). With 16x16 cells the visible column is x >> 4 (cell-origin
 * sampling, matching the Mode 6 model rule); the per-8-pixel OPT-column alternative is not tested. */
static uint32_t snes_opt_column(uint32_t x, uint32_t big, uint32_t hofs2) {
  uint32_t col = x >> (big != 0u ? 4u : 3u);
  if (col == 0u) return 0xFFFFFFFFu;
  return ((col - 1u) + (hofs2 >> 3u)) & 31u;
}

/* One Mode 2 BG pixel: 4bpp BG1/BG2 fetched through the shared cell fetch with the per-tile-column offset applied;
 * BGMODE bit 4 (BG1) or bit 5 (BG2) selects 16x16 cells, which resolve their +1/+16/+17 quadrants through the
 * shared snes_hires_cell rule. The offset column comes from snes_opt_column, so the first visible tile column keeps
 * the layer's normal scroll and entry 0 applies to the second visible column. CGRAM index in bits 7:0 and the tile
 * priority bit in bit 8 (0 when transparent), as snes_m1_bg_pixel. */
static uint32_t snes_m2_bg_pixel(const superfriendo_core_sys *s, uint32_t bg, uint32_t x, uint32_t y) {
  uint32_t sc = bg == 0u ? s->snes_ppu_bg1sc : s->snes_ppu_bg2sc;
  uint32_t nba = bg == 0u ? s->snes_ppu_bg12nba : (s->snes_ppu_bg12nba >> 4);
  uint32_t big = (s->snes_ppu_bgmode & (0x10u << bg)) != 0u ? 1u : 0u;
  uint32_t hs = (sc & 1u) != 0u ? 2u : 1u;
  uint32_t vs = (sc & 2u) != 0u ? 2u : 1u;
  uint32_t mask = bg == 0u ? 0x2000u : 0x4000u;
  uint32_t hrow = (s->snes_ppu_vofs[2] >> 3) & 31u;
  uint32_t vrow = (hrow + 1u) & 31u;
  uint32_t tcol = snes_opt_column(x, big, s->snes_ppu_hofs[2]);
  uint32_t h_entry = tcol == 0xFFFFFFFFu ? 0u : snes_m2_opt_entry(s, hrow, tcol);
  uint32_t v_entry = tcol == 0xFFFFFFFFu ? 0u : snes_m2_opt_entry(s, vrow, tcol);
  uint32_t eff_h = (h_entry & mask) != 0u
                       ? ((h_entry & 0x3F8u) | (s->snes_ppu_hofs[bg] & 7u))
                       : s->snes_ppu_hofs[bg];
  uint32_t eff_v = (v_entry & mask) != 0u ? (v_entry & 0x3FFu) : s->snes_ppu_vofs[bg];
  uint32_t xx = (x + eff_h) & snes_bg_cell_extent(hs, big);
  uint32_t yy = (y + eff_v) & snes_bg_cell_extent(vs, big);
  uint32_t entry = snes_bg_cell_entry(s, sc, xx, yy, big);
  return snes_bg_cell_pixel(s, entry, xx, yy, big, 4u, (nba & 0x0Fu) << 13);
}

/* Mode 2 compose over BG1, BG2 and OBJ: delegates to the ranked loop at mode 2, whose k_mode2345_rank rows give
 * the documented order BG1.1 > OBJ.2 > BG2.1 > OBJ.1 > BG1.0 > OBJ.0 > BG2.0 (Phase 60 adds the OBJ rows).
 * No colour math here; snes_apply_color applies it. */
static uint32_t snes_m2_compose(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen) {
  return snes_compose_ranked(s, x, y, screen, 2u);
}

/* ---- plan 45-01: Mode 3 BG1 8bpp and BG2 4bpp (MODE-02) ----
 * BG1 is 256-colour (8bpp): 64-byte tiles, planes 0/1 at bytes 0-15, 2/3 at 16-31, 4/5 at 32-47 and 6/7 at
 * 48-63; the 8-bit pixel is the CGRAM index. BG2 is 16-colour (4bpp): 32-byte tiles, palette*16+pixel. Both
 * resolve the cell through the shared snes_bg_cell_* fetch (32x32 map at (sc & 0xFC) << 8, 8x8 flip bits); BGMODE
 * bit 4 (BG1) or bit 5 (BG2) selects 16x16 cells, which resolve their +1/+16/+17 quadrants through the shared
 * snes_hires_cell rule, and both keep the tile priority bit in bit 8. BG1 also packs the map palette bits 10-12
 * into bits 11-13 (the direct-colour bgr group). */
static uint32_t snes_m3_bg_pixel(const superfriendo_core_sys *s, uint32_t bg, uint32_t x, uint32_t y) {
  uint32_t sc = bg == 0u ? s->snes_ppu_bg1sc : s->snes_ppu_bg2sc;
  uint32_t nba = bg == 0u ? (s->snes_ppu_bg12nba & 0x0Fu) : ((s->snes_ppu_bg12nba >> 4) & 0x0Fu);
  uint32_t big = (s->snes_ppu_bgmode & (0x10u << bg)) != 0u ? 1u : 0u;
  uint32_t hs = (sc & 1u) != 0u ? 2u : 1u;
  uint32_t vs = (sc & 2u) != 0u ? 2u : 1u;
  uint32_t xx = (x + s->snes_ppu_hofs[bg]) & snes_bg_cell_extent(hs, big);
  uint32_t yy = (y + s->snes_ppu_vofs[bg]) & snes_bg_cell_extent(vs, big);
  uint32_t entry = snes_bg_cell_entry(s, sc, xx, yy, big);
  if (bg == 0u) return snes_bg_cell_8bpp(s, entry, xx, yy, big, nba << 13);
  return snes_bg_cell_pixel(s, entry, xx, yy, big, 4u, nba << 13);
}

/* Mode 3 compose over BG1, BG2 and OBJ: delegates to the ranked loop at mode 3 with the same TM/TS, window and
 * rank rules as mode 2. BG1 keeps the map palette group in bits 11-13; the packed result is
 * index | layer << 8 | group << 11 (group 0 for BG2 or OBJ). */
static uint32_t snes_m3_compose(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen) {
  return snes_compose_ranked(s, x, y, screen, 3u);
}

/* ---- plan 46-01: Mode 4 BG1 8bpp/direct colour and BG2 2bpp with the single-row offset-per-tile model (MODE-03) ----
 * Documented basis (snes.nesdev.org/wiki/Backgrounds; fullsnes mode table; snes.nesdev.org/wiki/Offset-per-tile;
 * snes9x gfx.cpp one-row form): BG1 is 256-colour 8bpp (64-byte tiles; planes 0/1 at bytes 0-15, 2/3 at 16-31,
 * 4/5 at 32-47, 6/7 at 48-63; the 8-bit pixel is the CGRAM index) and BG2 is 2bpp (16-byte tiles,
 * palette*4+pixel). Both resolve the cell through the shared snes_bg_cell_* fetch; BGMODE bit 4 (BG1) or bit 5
 * (BG2) selects 16x16 cells, which resolve their +1/+16/+17 quadrants through the shared snes_hires_cell rule.
 * BG3 supplies the offset-per-tile table: the row is selected by BG3VOFS, the entry column by
 * the model column plus BG3HOFS, bit 15 selects horizontal (0) or vertical (1), bit 14 overrides BG2, bit 13
 * overrides BG1 and bits 9-0 are the value. Horizontal uses bits 9-3 plus the layer's fine HOFS, vertical
 * replaces VOFS, and one entry applies to a whole tile column. The column comes from snes_opt_column, so the first
 * visible tile column keeps the layer's normal scroll and entry 0 applies to the second visible column. ares
 * fetchNameTable reads a second row for the vertical value; this model follows the documented one-row form and that
 * ares variant is not tested. */
static uint32_t snes_m4_bg_pixel(const superfriendo_core_sys *s, uint32_t bg, uint32_t x, uint32_t y) {
  uint32_t sc = bg == 0u ? s->snes_ppu_bg1sc : s->snes_ppu_bg2sc;
  uint32_t nba = bg == 0u ? (s->snes_ppu_bg12nba & 0x0Fu) : ((s->snes_ppu_bg12nba >> 4) & 0x0Fu);
  uint32_t big = (s->snes_ppu_bgmode & (0x10u << bg)) != 0u ? 1u : 0u;
  uint32_t hs = (sc & 1u) != 0u ? 2u : 1u;
  uint32_t vs = (sc & 2u) != 0u ? 2u : 1u;
  uint32_t mask = bg == 0u ? 0x2000u : 0x4000u;
  uint32_t tcol = snes_opt_column(x, big, s->snes_ppu_hofs[2]);
  uint32_t opt = tcol == 0xFFFFFFFFu
                     ? 0u
                     : snes_m2_opt_entry(s, (s->snes_ppu_vofs[2] >> 3) & 31u, tcol);
  uint32_t eff_h = s->snes_ppu_hofs[bg];
  uint32_t eff_v = s->snes_ppu_vofs[bg];
  uint32_t xx;
  uint32_t yy;
  uint32_t entry;
  if ((opt & mask) != 0u) {
    if ((opt & 0x8000u) != 0u) eff_v = opt & 0x3FFu;
    else eff_h = (opt & 0x3F8u) | (s->snes_ppu_hofs[bg] & 7u);
  }
  xx = (x + eff_h) & snes_bg_cell_extent(hs, big);
  yy = (y + eff_v) & snes_bg_cell_extent(vs, big);
  entry = snes_bg_cell_entry(s, sc, xx, yy, big);
  if (bg == 0u) return snes_bg_cell_8bpp(s, entry, xx, yy, big, nba << 13);
  return snes_bg_cell_pixel(s, entry, xx, yy, big, 2u, nba << 13);
}

/* ---- plan 59-02: Mode 0 four-layer 2bpp fetch (MODE-18) ----
 * Every Mode 0 layer is 2bpp, with its own map base (BG1SC-BG4SC) and its own character-base nibble: BG12NBA low
 * nibble for BG1, high nibble for BG2, BG34NBA low nibble for BG3, high nibble for BG4. BGMODE bits 4-7 select
 * 16x16 per layer (bit 4 BG1 ... bit 7 BG4). The shared cell fetch resolves the map word, the 8x8/16x16 quadrant
 * and the 2bpp plane, and keeps the map-entry priority bit in bit 8. Guest registers only reach values the fetch
 * masks: every VRAM byte index keeps the VRAM size mask and the map extent is hs * (big ? 512 : 256) - 1. */
static uint32_t snes_m0_bg_pixel(const superfriendo_core_sys *s, uint32_t bg, uint32_t x, uint32_t y) {
  uint32_t sc = bg == 0u ? s->snes_ppu_bg1sc
                         : (bg == 1u ? s->snes_ppu_bg2sc : (bg == 2u ? s->snes_ppu_bg3sc : s->snes_ppu_bg4sc));
  uint32_t nba = bg < 2u ? s->snes_ppu_bg12nba : s->snes_ppu_bg34nba;
  uint32_t nib = (nba >> ((bg & 1u) * 4u)) & 0x0Fu;
  uint32_t big = (s->snes_ppu_bgmode >> (4u + bg)) & 1u;
  uint32_t hs = (sc & 1u) != 0u ? 2u : 1u;
  uint32_t vs = (sc & 2u) != 0u ? 2u : 1u;
  uint32_t xx = (x + s->snes_ppu_hofs[bg]) & snes_bg_cell_extent(hs, big);
  uint32_t yy = (y + s->snes_ppu_vofs[bg]) & snes_bg_cell_extent(vs, big);
  uint32_t entry = snes_bg_cell_entry(s, sc, xx, yy, big);
  return snes_bg_cell_pixel(s, entry, xx, yy, big, 2u, nib << 13);
}

/* Mode 4 compose over BG1 and BG2: delegates to the ranked loop at mode 4 with the same TM/TS, window and rank
 * rules as mode 2. BG1 keeps the map palette group in bits 11-13; the packed result is
 * index | layer << 8 | group << 11 (group 0 for BG2 or OBJ). */
static uint32_t snes_m4_compose(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen) {
  return snes_compose_ranked(s, x, y, screen, 4u);
}

/* Mode 0 compose over BG1-BG4: delegates to the ranked loop at mode 0, whose k_m0_rank rows give the documented
 * OBJ3 > BG1H > BG2H > OBJ2 > BG1L > BG2L > OBJ1 > BG3H > BG4H > OBJ0 > BG3L > BG4L order (OBJ is a candidate in
 * Phase 60). The backdrop is layer 5. */
static uint32_t snes_m0_compose(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen) {
  return snes_compose_ranked(s, x, y, screen, 0u);
}

/* The per-mode BG fetch dispatcher: a switch, never a function pointer. Mode 1 keeps its 8x8/16x16 pair (BGMODE
 * bits 4-6); modes 2-4 keep their offset-per-tile fetches; mode 0 uses the four-layer 2bpp fetch. */
static uint32_t snes_bg_pixel_mode(const superfriendo_core_sys *s, uint32_t mode, uint32_t bg, uint32_t x,
                                   uint32_t y) {
  switch (mode) {
    case 0u: return snes_m0_bg_pixel(s, bg, x, y);
    case 2u: return snes_m2_bg_pixel(s, bg, x, y);
    case 3u: return snes_m3_bg_pixel(s, bg, x, y);
    case 4u: return snes_m4_bg_pixel(s, bg, x, y);
    default: break;
  }
  return (s->snes_ppu_bgmode & (0x10u << bg)) != 0u ? snes_m1_bg_pixel16(s, bg, x, y)
                                                   : snes_m1_bg_pixel(s, bg, x, y);
}

/* One ranked BG loop for modes 0-4 (D-01): the winning CGRAM index in bits 7:0, the source layer in bits 10:8
 * (0..2 BG1-BG3, 3 BG4 in Mode 0, 4 OBJ, 5 backdrop) and the Mode 3/4 BG1 map-palette group in bits 13:11. Mode 0
 * keeps k_m0_rank and four 2bpp layers; mode 1 keeps k_m1_rank[prio3], BGMODE bits 4-6 for 16x16 BG1-BG3 and its
 * OBJ candidate; modes 2-4 use k_mode2345_rank with two layers. OBJ is a candidate in every one of these modes
 * (Phase 60), ranked by the same table's priority rows. Windows remove a layer pixel before the priority comparison. Mosaic is a model rule: for a
 * mosaicked layer the BG fetch (scroll, map wrap, tile, flip, palette and the tile-priority bit) is evaluated at
 * the block origin, while the window and the priority comparison stay at the actual pixel; OBJ is never mosaicked.
 * Modes 0-1 apply $2106 to BG1-BG3 (mode 1) or BG1-BG4 (mode 0); modes 2-4 apply it to BG1/BG2; because the Mode 2
 * fetch receives the origin coordinate, its OPT entry is evaluated at the mosaic-origin column (a stated model
 * rule; the actual-pixel alternative is not tested). No address-taken locals: the core object must not need a
 * WASM stack pointer. */
static uint32_t snes_compose_ranked(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen,
                                    uint32_t mode) {
  uint32_t prio3 = (s->snes_ppu_bgmode >> 3) & 1u;
  uint32_t enable = screen == 0u ? s->snes_ppu_tm : s->snes_ppu_ts;
  uint32_t bg_count = mode == 0u ? 4u : (mode == 1u ? 3u : 2u);
  uint32_t mosaic_mask = mode == 0u ? 0x0Fu : (mode == 1u ? 0x07u : 0x03u);
  uint32_t msize = snes_mosaic_size(s);
  uint32_t best_rank = 0u;
  uint32_t best_index = 0u;
  uint32_t best_layer = 5u;
  uint32_t best_group = 0u;
  uint32_t bg;
  uint32_t rank;
  uint32_t op;
  for (bg = 0u; bg < bg_count; bg++) {
    uint32_t p;
    uint32_t fx = x;
    uint32_t fy = y;
    if ((enable & (1u << bg)) == 0u) continue;
    if ((mosaic_mask & (1u << bg)) != 0u && snes_mosaic_enabled(s, bg) != 0u) {
      fx = snes_mosaic_origin(x, msize);
      fy = snes_mosaic_origin(y, msize);
    }
    p = snes_bg_pixel_mode(s, mode, bg, fx, fy);
    if (p == 0u || snes_win_masked(s, x, bg, screen) != 0u) continue;
    rank = mode == 0u ? k_m0_rank[4u + bg * 2u + ((p >> 8) & 1u)]
                      : (mode == 1u ? k_m1_rank[prio3][4u + bg * 2u + ((p >> 8) & 1u)]
                                    : k_mode2345_rank[4u + bg * 2u + ((p >> 8) & 1u)]);
    if (rank > best_rank) {
      best_rank = rank;
      best_index = p & 0xFFu;
      best_layer = bg;
      best_group = ((mode == 3u || mode == 4u) && bg == 0u) ? ((p >> 11) & 7u) : 0u;
    }
  }
  /* OBJ is a candidate in every ranked mode (Phase 60). Its rank comes from the same per-mode table the BG rows use,
   * indexed by the sprite priority (0..3); a win always clears the Mode 3/4 map-palette group because OBJ is never
   * direct-coloured. */
  if ((enable & 0x10u) != 0u && s->snes_line_obj_color[x] != 0u &&
      snes_win_masked(s, x, 4u, screen) == 0u) {
    op = s->snes_line_obj_prio[x] & 3u;
    rank = mode == 0u ? k_m0_rank[op] : (mode == 1u ? k_m1_rank[prio3][op] : k_mode2345_rank[op]);
    if (rank > best_rank) {
      best_rank = rank;
      best_index = s->snes_line_obj_color[x];
      best_layer = 4u;
      best_group = 0u;
    }
  }
  return best_index | (best_layer << 8) | (best_group << 11);
}

/* ---- plan 46-01: Mode 5 forced hires BG1 4bpp (main) and BG2 2bpp (sub) (MODE-04) ----
 * Documented basis (snes.nesdev.org/wiki/Backgrounds; snes.nesdev.org/wiki/PPU_registers; ares dac.cpp): Mode 5 is
 * forced hires, 512 pixels wide; BG1 is 4bpp and the main screen, BG2 is 2bpp and the auxiliary sub screen, and
 * the 8x8 BGMODE selection acts as 16x8 (a tile spans 16 hires columns). The screens are de-interleaved into the
 * output with the sub screen on even columns and the main screen on odd columns (ares writes the below/sub colour
 * first and the above/main colour second; the Backgrounds page's opposite parity is not followed). The fixed
 * 256x224 model frame represents the left 256 hires columns: model column x is hires column x, the source column
 * is x>>1, even = sub and odd = main. The right 256 hires columns are not represented (a stated model limit).
 * x here is the source column. */
static uint32_t snes_m5_bg_pixel(const superfriendo_core_sys *s, uint32_t bg, uint32_t x, uint32_t y) {
  uint32_t sc = bg == 0u ? s->snes_ppu_bg1sc : s->snes_ppu_bg2sc;
  uint32_t nba = bg == 0u ? (s->snes_ppu_bg12nba & 0x0Fu) : ((s->snes_ppu_bg12nba >> 4) & 0x0Fu);
  uint32_t big = (s->snes_ppu_bgmode & (0x10u << bg)) != 0u; /* BGMODE bit 4 BG1, bit 5 BG2 */
  /* A 32x32-entry 16x16 map covers 512 source pixels per axis (32 x 16), not the 8x8 path's 256. */
  uint32_t xx = (x + s->snes_ppu_hofs[bg]) & ((big ? 512u : 256u) - 1u);
  uint32_t yy = (y + s->snes_ppu_vofs[bg]) & ((big ? 512u : 256u) - 1u);
  uint32_t shift = big ? 4u : 3u;
  uint32_t map_word = ((sc & 0xFCu) << 8) + ((yy >> shift) & 31u) * 32u + ((xx >> shift) & 31u);
  uint32_t map_byte = (map_word << 1) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u);
  uint32_t entry = (uint32_t)s->snes_vram[map_byte] |
                   ((uint32_t)s->snes_vram[(map_byte + 1u) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u)] << 8);
  uint32_t tile;
  uint32_t row;
  uint32_t col;
  uint32_t palette = (entry >> 10) & 7u;
  uint32_t addr;
  uint32_t bit;
  uint32_t pixel;
  if (big) {
    uint32_t cell = snes_hires_cell(entry, xx, yy);
    tile = cell & 0x3FFu;
    row = (cell >> 10) & 7u;
    col = (cell >> 13) & 7u;
  } else {
    row = yy & 7u;
    col = xx & 7u;
    if ((entry & 0x8000u) != 0u) row = 7u - row;
    if ((entry & 0x4000u) != 0u) col = 7u - col;
    tile = entry & 0x03FFu;
  }
  bit = 7u - col;
  if (bg == 0u) {
    addr = (nba << 13) + tile * 32u + row * 2u;
    pixel = ((s->snes_vram[addr & 0xFFFFu] >> bit) & 1u) |
            (((s->snes_vram[(addr + 1u) & 0xFFFFu] >> bit) & 1u) << 1) |
            (((s->snes_vram[(addr + 16u) & 0xFFFFu] >> bit) & 1u) << 2) |
            (((s->snes_vram[(addr + 17u) & 0xFFFFu] >> bit) & 1u) << 3);
    if (pixel == 0u) return 0u;
    return palette * 16u + pixel | (((entry >> 13) & 1u) << 8);
  }
  addr = (nba << 13) + tile * 16u + row * 2u;
  pixel = ((s->snes_vram[addr & 0xFFFFu] >> bit) & 1u) |
          (((s->snes_vram[(addr + 1u) & 0xFFFFu] >> bit) & 1u) << 1);
  if (pixel == 0u) return 0u;
  return palette * 4u + pixel | (((entry >> 13) & 1u) << 8);
}

/* Mode 5 compose: screen 0 is the main screen (BG1, enabled by TM bit 0), screen 1 is the sub screen (BG2,
 * enabled by TS bit 1). Same window gate as the other compositors; no colour math here (snes_hires_color applies
 * the fixed-colour math to the main parity). The $2106 mosaic, when enabled for the layer, moves the BG fetch to
 * the source-column block origin while the window stays at the actual pixel. Packed layout model rule: bit 8 is
 * the source layer, bit 11 carries the tile priority (unused for Mode 5 before this rule), so the OBJ hook can rank
 * BG1H against a sprite without the priority bit colliding with the layer field. */
static uint32_t snes_m5_compose(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen) {
  uint32_t enable = screen == 0u ? s->snes_ppu_tm : s->snes_ppu_ts;
  uint32_t bg = screen == 0u ? 0u : 1u;
  uint32_t idx = 0u;
  if ((enable & (1u << bg)) != 0u && snes_win_masked(s, x, bg, screen) == 0u) {
    if (snes_mosaic_enabled(s, bg) != 0u)
      idx = snes_m5_bg_pixel(s, bg, snes_hires_mosaic_x(x, s), snes_hires_mosaic_x(y, s));
    else
      idx = snes_m5_bg_pixel(s, bg, x, y);
  }
  return idx != 0u ? ((idx & 0xFFu) | (bg << 8) | (((idx >> 8) & 1u) << 11)) : (5u << 8);
}

/* ---- plan 47-01: Mode 6 forced hires BG1 4bpp with the documented two-row BG3 offset-per-tile (MODE-05) ----
 * Documented basis (snes.nesdev.org/wiki/Backgrounds; snes.nesdev.org/wiki/Offset-per-tile; SNES Development
 * Manual A-13 <MODE 2,6>): Mode 6 is forced hires like Mode 5 but replaces BG2 with an invisible BG3
 * offset-per-tile layer; BG1 is 16-colour 4bpp (32-byte tiles; planes 0/1 at bytes 0-15, 2/3 at 16-31; index =
 * palette*16 + pixel). The mode 6 8x8 setting is treated as 16x8 for both BG1 and BG3, so a BG1 tile spans 16
 * hires columns and the OPT entry advances every 16 hires columns. BGMODE bit 4 selects BG1 16x16 (BG3 stays
 * 16x8 because bit 6 is clear): the shared snes_hires_cell quadrant rule applies, and a cell spanning two
 * 8-source-pixel OPT columns samples the entry at its left source column (cx = x & ~15), a stated cell-origin
 * OPT sampling model rule (the per-8-pixel alternative is not tested). The OPT table is the BG3 tilemap selected by
 * BG3SC ($2109): the row selected by BG3VOFS holds horizontal offsets and the next tile row holds vertical
 * offsets (the documented "+8 to VOFS" read). Each entry has bit 13 overriding BG1 and bits 9-0 as the value
 * (bit 15 is the Mode-4-only axis select and is not used here). Horizontal uses bits 9-3 plus the layer's fine
 * HOFS low 3 bits; vertical uses bits 9-0 and replaces VOFS; one entry applies to a whole tile column. The
 * documented leftmost-column exception is not modelled (following the Phase 45/46 OPT model). x here is the
 * source column (the model frame represents the left 256 of the 512 hires columns: model column x is hires x,
 * source x>>1, even = sub, odd = main; the right 256 hires columns are a stated model limit). */
static uint32_t snes_m6_bg_pixel(const superfriendo_core_sys *s, uint32_t x, uint32_t y) {
  uint32_t sc = s->snes_ppu_bg1sc;
  uint32_t nba = s->snes_ppu_bg12nba & 0x0Fu;
  uint32_t big = (s->snes_ppu_bgmode & 0x10u) != 0u; /* BGMODE bit 4: BG1 16x16 (BG3 stays 16x8, bit 6 clear) */
  uint32_t hrow = (s->snes_ppu_vofs[2] >> 3) & 31u;
  uint32_t vrow = (hrow + 1u) & 31u;
  uint32_t cx = big ? (x & ~15u) : x; /* cell-origin OPT sampling: a 16x16 cell spans two OPT columns */
  uint32_t tcol = ((cx >> 3) + (s->snes_ppu_hofs[2] >> 3)) & 31u;
  uint32_t h_entry = snes_m2_opt_entry(s, hrow, tcol);
  uint32_t v_entry = snes_m2_opt_entry(s, vrow, tcol);
  uint32_t eff_h = (h_entry & 0x2000u) != 0u
                       ? ((h_entry & 0x3F8u) | (s->snes_ppu_hofs[0] & 7u))
                       : s->snes_ppu_hofs[0];
  uint32_t eff_v = (v_entry & 0x2000u) != 0u ? (v_entry & 0x3FFu) : s->snes_ppu_vofs[0];
  /* A 32x32-entry 16x16 map covers 512 source pixels per axis (32 x 16), not the 8x8 path's 256. */
  uint32_t xx = (x + eff_h) & ((big ? 512u : 256u) - 1u);
  uint32_t yy = (y + eff_v) & ((big ? 512u : 256u) - 1u);
  uint32_t shift = big ? 4u : 3u;
  uint32_t map_word = ((sc & 0xFCu) << 8) + ((yy >> shift) & 31u) * 32u + ((xx >> shift) & 31u);
  uint32_t map_byte = (map_word << 1) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u);
  uint32_t entry = (uint32_t)s->snes_vram[map_byte] |
                   ((uint32_t)s->snes_vram[(map_byte + 1u) & (SUPERFRIENDO_SNES_PPU_VRAM_BYTES - 1u)] << 8);
  uint32_t tile;
  uint32_t row;
  uint32_t col;
  uint32_t palette = (entry >> 10) & 7u;
  uint32_t addr;
  uint32_t bit;
  uint32_t pixel;
  if (big) {
    uint32_t cell = snes_hires_cell(entry, xx, yy);
    tile = cell & 0x3FFu;
    row = (cell >> 10) & 7u;
    col = (cell >> 13) & 7u;
  } else {
    row = yy & 7u;
    col = xx & 7u;
    if ((entry & 0x8000u) != 0u) row = 7u - row;
    if ((entry & 0x4000u) != 0u) col = 7u - col;
    tile = entry & 0x03FFu;
  }
  addr = (nba << 13) + tile * 32u + row * 2u;
  bit = 7u - col;
  pixel = ((s->snes_vram[addr & 0xFFFFu] >> bit) & 1u) |
          (((s->snes_vram[(addr + 1u) & 0xFFFFu] >> bit) & 1u) << 1) |
          (((s->snes_vram[(addr + 16u) & 0xFFFFu] >> bit) & 1u) << 2) |
          (((s->snes_vram[(addr + 17u) & 0xFFFFu] >> bit) & 1u) << 3);
  if (pixel == 0u) return 0u;
  return palette * 16u + pixel | (((entry >> 13) & 1u) << 8);
}

/* Mode 6 compose over BG1 only: BG1 is enabled per screen by TM/TS bit 0, the same window gate as the other
 * compositors; the backdrop is layer 5. The $2106 mosaic, when enabled for BG1, moves the BG fetch to the
 * source-column block origin while the window stays at the actual pixel. No colour math here: Mode 6 colour math is
 * applied to the main (odd) hires pixel in snes_hires_color via snes_apply_color (the sub/even pixel stays the raw
 * composite). Packed layout model rule (the same encoding as Mode 5): bit 8 is the source layer (0 for BG1), bit 11
 * carries the tile priority, so the OBJ hook can rank BG1 high against a sprite without the priority bit colliding
 * with the layer field that snes_apply_color reads to select the CGADSUB enable. */
static uint32_t snes_m6_compose(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen) {
  uint32_t enable = screen == 0u ? s->snes_ppu_tm : s->snes_ppu_ts;
  uint32_t masked = snes_win_masked(s, x, 0u, screen);
  uint32_t idx = 0u;
  if ((enable & 1u) != 0u && masked == 0u) {
    if (snes_mosaic_enabled(s, 0u) != 0u)
      idx = snes_m6_bg_pixel(s, snes_hires_mosaic_x(x, s), snes_hires_mosaic_x(y, s));
    else
      idx = snes_m6_bg_pixel(s, x, y);
  }
  return idx != 0u ? ((idx & 0xFFu) | (((idx >> 8) & 1u) << 11)) : (5u << 8);
}

static uint32_t snes_compose(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t screen) {
  uint32_t mode = s->snes_ppu_bgmode & 7u;
  if (mode == 0u) return snes_m0_compose(s, x, y, screen);
  if (mode == 2u) return snes_m2_compose(s, x, y, screen);
  if (mode == 3u) return snes_m3_compose(s, x, y, screen);
  if (mode == 4u) return snes_m4_compose(s, x, y, screen);
  if (mode == 5u) return snes_m5_compose(s, x, y, screen);
  if (mode == 6u) return snes_m6_compose(s, x, y, screen);
  return mode == 7u ? snes_m7_compose(s, x, y, screen) : snes_m1_compose(s, x, y, screen);
}

/* ---- plan 09-02: colour math (PPU-04) ----
 * Rules R-C1..R-C6 of the plan. Model level; every expression lives on its own line so a mutant can name it. */
static uint32_t snes_cm_region(uint32_t field, uint32_t inside) {
  return field == 1u ? inside ^ 1u : (field == 2u ? inside : (field == 3u ? 1u : 0u));
}

/* One channel (0..31 each): main -/+ operand, optional half (before the clamp), clamp to 0..31. */
static uint32_t snes_cm_chan(uint32_t m, uint32_t o, uint32_t sub, uint32_t half) {
  int32_t v = (int32_t)m + (int32_t)o;
  if (sub != 0u) v = (int32_t)m - (int32_t)o;
  if (half != 0u) v = v >> 1;
  if (v < 0) v = 0;
  if (v > 31) v = 31;
  return (uint32_t)v;
}

/* Colour math for one main-screen composite (D-03): direct colour, the sub or fixed operand, clip/prevent, half
 * and the per-channel clamp. Brightness is applied later by the caller (R-C6). Direct colour (CGWSEL bit 0) is
 * a pixel-to-RGB conversion applied before math, scoped to 256-colour BG1 in modes 3, 4 and 7 (fullsnes). Modes
 * 3 and 4 BG1 pack the map palette group in bits 11-13, so the layer field is masked to three bits. */
static uint32_t snes_apply_color(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t packed) {
  uint32_t layer = (packed >> 8) & 7u;
  uint32_t idx = packed & 0xFFu;
  uint32_t cgwsel = s->snes_ppu_cgwsel;
  uint32_t mode = s->snes_ppu_bgmode & 7u;
  uint32_t direct = ((mode == 7u || mode == 3u || mode == 4u) && (cgwsel & 1u) != 0u) ? 1u : 0u;
  uint32_t group = ((mode == 3u || mode == 4u) && layer == 0u) ? ((packed >> 11) & 7u) : 0u;
  uint32_t main_rgb = (direct != 0u && layer == 0u) ? snes_direct_color(idx, group) : snes_cgram_color(s, idx);
  uint32_t adsub = s->snes_ppu_cgadsub;
  uint32_t inside = snes_win_area(s, x, (s->snes_ppu_wobjsel >> 4) & 0x0Fu, (s->snes_ppu_wobjlog >> 2) & 3u);
  uint32_t clip = snes_cm_region((cgwsel >> 6) & 3u, inside);
  uint32_t prevent = snes_cm_region((cgwsel >> 4) & 3u, inside);
  uint32_t en = (adsub >> layer) & 1u;
  uint32_t operand;
  uint32_t transparent = 0u;
  uint32_t half;
  uint32_t out = 0u;
  uint32_t c;
  /* The OBJ colour-math enable is CGADSUB bit 4 for every sprite palette; the removed `idx >= 192`
   * threshold disabled palettes 0-3. */
  if (layer == 4u) en = (adsub >> 4) & 1u;
  if (layer == 5u) en = (adsub >> 5) & 1u;
  if (clip != 0u) main_rgb = 0u;
  if (en == 0u || prevent != 0u) return main_rgb;
  operand = s->snes_ppu_fixed[0] | (s->snes_ppu_fixed[1] << 5) | (s->snes_ppu_fixed[2] << 10);
  if ((cgwsel & 2u) != 0u) {
    uint32_t sub = snes_compose(s, x, y, 1u);
    uint32_t sub_layer = (sub >> 8) & 7u;
    if (sub_layer == 5u) transparent = 1u;
    else operand = (direct != 0u && sub_layer == 0u)
                       ? snes_direct_color(sub & 0xFFu, (mode == 3u || mode == 4u) ? ((sub >> 11) & 7u) : 0u)
                       : snes_cgram_color(s, sub & 0xFFu);
  }
  half = (adsub >> 6) & 1u;
  if (clip != 0u) half = 0u;
  if (transparent != 0u) half = 0u;
  for (c = 0u; c < 3u; c++)
    out |= snes_cm_chan((main_rgb >> (c * 5u)) & 31u, (operand >> (c * 5u)) & 31u, (adsub >> 7) & 1u, half) << (c * 5u);
  return out;
}

/* Main-screen pixel with colour math applied (brightness is applied later by the caller, R-C6). */
static uint32_t snes_m1_color(const superfriendo_core_sys *s, uint32_t x, uint32_t y) {
  return snes_apply_color(s, x, y, snes_compose(s, x, y, 0u));
}

/* plan 46-01: one hires output pixel (Mode 5, or SETINI bit 3 pseudo-hires in modes 1-4). Model column x is
 * hires column x, the source column is x>>1, and the screen parity is even = sub, odd = main. The sub screen is
 * the TS composite and the main screen the TM composite, so the de-interleaved output carries both. Direct colour
 * follows snes_m1_color's gate (modes 3, 4 and 7, layer 0) with the same map palette group. Mode 6 (plan 51-02)
 * applies the documented hires colour math to the odd (main) pixel only: it is the main-screen target at the
 * source column, so snes_apply_color gives it the sub-screen composite operand when CGWSEL bit 1 is set (otherwise
 * the fixed colour) and its per-channel add/subtract, half, clip/prevent and clamp rules; the even (sub) pixel
 * keeps the raw sub composite. The composition is done once here and the math applied once, never recomposed. Mode 5
 * (plan 58-04) applies the documented fixed-colour math to the same main (odd) pixel through snes_apply_color at the
 * source column; its even (sub) pixel keeps the raw sub composite, and screen add/sub in Mode 5 is not modelled
 * (the sources say it must not be used). Pseudo-hires keeps the raw path (the sub screen there is the interleaved
 * second layer, not a colour-math operand). Modes 5/6 also compose OBJ here, at the hires column x, ranked against
 * the BG composite by the mode's documented table (never inside snes_m5_compose/snes_m6_compose, which receive the
 * source column). The ares both-parity blend with its one-pixel lag and
 * the wiki "not practical" note are stated not_tested alternatives. */
static uint32_t snes_hires_color(const superfriendo_core_sys *s, uint32_t x, uint32_t y) {
  uint32_t src = x >> 1;
  uint32_t screen = (x & 1u) ^ 1u;
  uint32_t packed = snes_compose(s, src, y, screen);
  uint32_t layer = (packed >> 8) & 7u;
  uint32_t idx = packed & 0xFFu;
  uint32_t cgwsel = s->snes_ppu_cgwsel;
  uint32_t mode = s->snes_ppu_bgmode & 7u;
  uint32_t direct = ((mode == 7u || mode == 3u || mode == 4u) && (cgwsel & 1u) != 0u) ? 1u : 0u;
  uint32_t group = ((mode == 3u || mode == 4u) && layer == 0u) ? ((packed >> 11) & 7u) : 0u;
  uint32_t op;
  uint32_t bg;
  uint32_t bg_rank;
  uint32_t obj_rank;
  /* Modes 5/6 compose OBJ at the hires column x (the same column as the scratch): one sprite pixel covers two
   * hires dots, so the rank compares the sprite priority against the BG composite at this exact column. Both modes
   * carry the BG1 tile priority in packed bit 11, keeping bit 8 as the source layer. */
  if ((mode == 5u || mode == 6u) && (s->snes_line_obj_color[x] != 0u) &&
      ((screen == 0u ? s->snes_ppu_tm : s->snes_ppu_ts) & 0x10u) != 0u && snes_win_masked(s, x, 4u, screen) == 0u) {
    op = s->snes_line_obj_prio[x] & 3u;
    bg = (packed >> 8) & 7u;
    bg_rank = mode == 5u ? (bg == 5u ? 0u : k_mode2345_rank[4u + bg * 2u + ((packed >> 11) & 1u)]) : (bg == 5u ? 0u : k_m6_rank[4u + ((packed >> 11) & 1u)]);
    obj_rank = mode == 5u ? k_mode2345_rank[op] : k_m6_rank[op];
    if (obj_rank > bg_rank) {
      packed = s->snes_line_obj_color[x] | (4u << 8);
      layer = 4u;
      idx = packed & 0xFFu;
    }
  }
  if ((mode == 5u || mode == 6u) && screen == 0u) return snes_apply_color(s, src, y, packed);
  return (direct != 0u && layer == 0u) ? snes_direct_color(idx, group) : snes_cgram_color(s, idx);
}

/* D6-01: render visible line y from the registers, VRAM, CGRAM and OAM as they stand at its line boundary.
 * C3 floor-scaled 5-bit brightness is a deterministic model rule, not a hardware claim. */
static void snes_render_line(superfriendo_core_sys *s, uint32_t y) {
  uint32_t x;
  uint32_t brightness = s->snes_ppu_inidisp & 0x0Fu;
  uint32_t mode = s->snes_ppu_bgmode & 7u;
  uint32_t hires = mode == 5u || mode == 6u ||
                   ((s->snes_ppu_setini & 8u) != 0u && mode >= 1u && mode <= 4u);
  if (y >= SUPERFRIENDO_SNES_VISIBLE_HEIGHT) return;
  snes_obj_line(s, y);
  for (x = 0u; x < SUPERFRIENDO_SNES_VISIBLE_WIDTH; x++) {
    uint32_t color = 0u;
    uint32_t offset = (y * SUPERFRIENDO_SNES_VISIBLE_WIDTH + x) * 2u;
    if ((s->snes_ppu_inidisp & 0x80u) == 0u && brightness != 0u) {
      uint32_t raw = hires ? snes_hires_color(s, x, y) : snes_m1_color(s, x, y);
      uint32_t red = ((raw & 31u) * brightness) / 15u;
      uint32_t green = (((raw >> 5) & 31u) * brightness) / 15u;
      uint32_t blue = (((raw >> 10) & 31u) * brightness) / 15u;
      color = red | (green << 5) | (blue << 10);
    }
    s->snes_work_frame[offset] = (uint8_t)(color & 0xFFu);
    s->snes_work_frame[offset + 1u] = (uint8_t)((color >> 8) & 0x7Fu);
  }
}

/* At the frame boundary the lines rendered during the frame become the completed frame. The lines of the very
 * first frame that began before power-on (up to and including the power-on beam line) were never rendered at
 * their boundary; they are rendered here from the registers as they stand, as the pre-per-line model did. */
static void snes_publish_frame(superfriendo_core_sys *s) {
  uint32_t i;
  if (s->snes_frame_id == 1u) {
    uint32_t first = (uint32_t)(s->phase0 / SUPERFRIENDO_SNES_LINE_CLOCKS) + 1u;
    uint32_t y;
    if (first > SUPERFRIENDO_SNES_VISIBLE_HEIGHT) first = SUPERFRIENDO_SNES_VISIBLE_HEIGHT;
    for (y = 0u; y < first; y++) snes_render_line(s, y);
  }
  for (i = 0u; i < SUPERFRIENDO_SNES_FRAME_BYTES; i++) s->snes_framebuffer[i] = s->snes_work_frame[i];
}

/* ---- plan 06-04: HDMA (D6-04); plan 61-04: the shared pattern table and the frame-start control latch ----
 * Direct and indirect tables, the eight DMA transfer patterns, line counter with the repeat bit. The table is read
 * and the B-bus registers are written without bus cycles at the line boundary, before that line is rendered; CPU
 * timing against HDMA is not claimed. The pattern table is the same eight-entry table general DMA uses: pattern 5
 * is modelled as offsets 0,1,0,1 and patterns 6/7 are aliases of 2/3. The DMAP control is latched at frame start
 * (state bits 8-15), so a mid-frame $43n0 rewrite takes effect at the next frame start and can never index out of
 * the table (hardware latching is not_tested). The B-to-A direction bit stays a tested refusal (the channel ends
 * and nothing is written). Channel state: bit 0 active, bit 1 transfer on this line, bits 8-15 the latched DMAP
 * control. Registers reuse the DMA channel block: 2/3 table start, 4 table bank, 5/6 indirect address, 7 indirect
 * bank, 8/9 current table address, 10 counter. */

static uint32_t snes_hdma_read(const superfriendo_core_sys *s, uint32_t addr24) {
  return snes_device_word(s, addr24 & 0xFFFFFFu, bus_row(addr24 & 0xFFFFFFu)) & 0xFFu;
}

/* The one pattern table, shared with general DMA: bytes per transfer and the B-bus register offset of each byte. */
static const uint8_t k_snes_dma_pattern_length[8] = {1u, 2u, 2u, 4u, 4u, 4u, 2u, 4u};
static const uint8_t k_snes_dma_pattern_offsets[8][4] = {
    {0u, 0u, 0u, 0u}, {0u, 1u, 0u, 0u}, {0u, 0u, 0u, 0u}, {0u, 0u, 1u, 1u},
    {0u, 1u, 2u, 3u}, {0u, 1u, 0u, 1u}, {0u, 0u, 0u, 0u}, {0u, 0u, 1u, 1u}};

/* Load the next table entry: counter byte, and for an indirect channel the two-byte data address. */
static void snes_hdma_next_entry(superfriendo_core_sys *s, uint32_t c) {
  uint32_t bank = s->snes_dma_regs[c][4] & 0xFFu;
  uint32_t at = (s->snes_dma_regs[c][8] | (s->snes_dma_regs[c][9] << 8)) & 0xFFFFu;
  uint32_t counter = snes_hdma_read(s, (bank << 16) | at);
  at = (at + 1u) & 0xFFFFu;
  s->snes_dma_regs[c][10] = counter;
  if (counter == 0u) {
    s->snes_hdma_state[c] = s->snes_hdma_state[c] & 0xFF00u;
  } else {
    s->snes_hdma_state[c] = (s->snes_hdma_state[c] & 0xFF00u) | 3u;
    if ((((s->snes_hdma_state[c] >> 8) & 0xFFu) & 0x40u) != 0u) {
      s->snes_dma_regs[c][5] = snes_hdma_read(s, (bank << 16) | at);
      s->snes_dma_regs[c][6] = snes_hdma_read(s, (bank << 16) | ((at + 1u) & 0xFFFFu));
      at = (at + 2u) & 0xFFFFu;
    }
  }
  s->snes_dma_regs[c][8] = at & 0xFFu;
  s->snes_dma_regs[c][9] = (at >> 8) & 0xFFu;
}

/* Frame start (line 0): every enabled channel latches its DMAP control and restarts at its table; a refused
 * direction ends it. A mid-frame rewrite of $43n0 changes nothing until the next frame start. */
static void snes_hdma_init(superfriendo_core_sys *s) {
  uint32_t c;
  for (c = 0u; c < SUPERFRIENDO_SNES_DMA_CHANNELS; c++) {
    s->snes_hdma_state[c] = 0u;
    if ((s->snes_hdma_enable & (1u << c)) == 0u) continue;
    if ((s->snes_dma_regs[c][0] & 0x80u) != 0u) continue; /* B-to-A: tested refusal, nothing is written */
    s->snes_hdma_state[c] = (s->snes_dma_regs[c][0] & 0xFFu) << 8;
    s->snes_dma_regs[c][8] = s->snes_dma_regs[c][2];
    s->snes_dma_regs[c][9] = s->snes_dma_regs[c][3];
    snes_hdma_next_entry(s, c);
  }
}

/* One visible line: transfer when the channel's flag says so, then count the line down. */
static void snes_hdma_line(superfriendo_core_sys *s) {
  uint32_t c;
  for (c = 0u; c < SUPERFRIENDO_SNES_DMA_CHANNELS; c++) {
    uint32_t control;
    uint32_t counter;
    uint32_t left;
    if ((s->snes_hdma_enable & (1u << c)) == 0u || (s->snes_hdma_state[c] & 1u) == 0u) continue;
    control = (s->snes_hdma_state[c] >> 8) & 0xFFu;
    if ((s->snes_hdma_state[c] & 2u) != 0u) {
      uint32_t mode = control & 7u;
      uint32_t i;
      for (i = 0u; i < k_snes_dma_pattern_length[mode]; i++) {
        uint32_t addr;
        uint32_t data;
        if ((control & 0x40u) != 0u) {
          uint32_t at = (s->snes_dma_regs[c][5] | (s->snes_dma_regs[c][6] << 8)) & 0xFFFFu;
          addr = ((s->snes_dma_regs[c][7] & 0xFFu) << 16) | at;
          at = (at + 1u) & 0xFFFFu;
          s->snes_dma_regs[c][5] = at & 0xFFu;
          s->snes_dma_regs[c][6] = (at >> 8) & 0xFFu;
        } else {
          uint32_t at = (s->snes_dma_regs[c][8] | (s->snes_dma_regs[c][9] << 8)) & 0xFFFFu;
          addr = ((s->snes_dma_regs[c][4] & 0xFFu) << 16) | at;
          at = (at + 1u) & 0xFFFFu;
          s->snes_dma_regs[c][8] = at & 0xFFu;
          s->snes_dma_regs[c][9] = (at >> 8) & 0xFFu;
        }
        data = snes_hdma_read(s, addr);
        snes_ppu_write(s, 0x2100u | ((s->snes_dma_regs[c][1] + k_snes_dma_pattern_offsets[mode][i]) & 0xFFu), data);
      }
    }
    counter = s->snes_dma_regs[c][10] & 0xFFu;
    left = (counter - 1u) & 0x7Fu;
    s->snes_dma_regs[c][10] = (counter & 0x80u) | left;
    if (left == 0u) snes_hdma_next_entry(s, c);
    else s->snes_hdma_state[c] = (s->snes_hdma_state[c] & 0xFF00u) | 1u | ((counter & 0x80u) != 0u ? 2u : 0u);
  }
}

/* Latches the current H/V pair into OPHCT/OPVCT and sets the counter-latch flag; the byte selectors are kept. */
static void snes_latch_hv(superfriendo_core_sys *s) {
  uint32_t h = (s->snes_horizontal >> 2) & 0x1FFu;
  uint32_t v = (uint32_t)s->snes_line & 0x1FFu;
  s->snes_ppu_beam = (s->snes_ppu_beam & ~0x3FFFFu) | (h | (v << 9) | (1u << 18));
}

static void snes_read_effect(superfriendo_core_sys *s, uint32_t addr24, uint64_t start, uint32_t cost) {
  uint32_t reg = addr24 & 0xFFFFu;
  /* Apply candidate beam events through t_eff before the addressed device effect is observed. */
  sched_access_start(s, addr24, start);
  if (start > UINT64_MAX - cost) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_BUS);
    return;
  }
  snes_settle_events(s, start + (uint64_t)cost);
  s->snes_ppu_read_pending = 0u;
  if (s->fault == SUPERFRIENDO_FAULT_NONE && bus_row(addr24) == 5u) {
    if (reg == 0x4210u) s->snes_ack_pending = 1u;
    else if (reg == 0x4211u) s->snes_ack_pending = 2u;
  } else if (s->fault == SUPERFRIENDO_FAULT_NONE && bus_row(addr24) == 4u && reg == 0x4016u) {
    s->snes_pad_read_pending = 1u;
  } else if (s->fault == SUPERFRIENDO_FAULT_NONE && bus_row(addr24) == 2u) {
    if (snes_ppu_vram_supported(s) != 0u) {
      if (reg == 0x2139u && (s->snes_ppu_vmain & 0x80u) == 0u) s->snes_ppu_read_pending = 1u;
      else if (reg == 0x213Au && (s->snes_ppu_vmain & 0x80u) != 0u) s->snes_ppu_read_pending = 2u;
    }
    if (reg == 0x213Bu) s->snes_ppu_read_pending = s->snes_ppu_cgram_read_high == 0u ? 3u : 4u;
    else if (reg == 0x2138u) s->snes_ppu_read_pending = 5u;
    else if (reg == 0x2180u) s->snes_ppu_read_pending = 6u; /* WRAM data port: post-increment after the read (plan 49-01) */
    else if (reg == 0x2137u) {
      /* $2137: every read latches while $4201 bit 7 is set (development manual, SLHV; fullsnes, anomie). SNESdev's PPU
       * registers page instead describes a latch only when the counter-latch flag goes from 0 to 1, and says that
       * behaviour has not been fully confirmed. */
      if ((s->snes_wrio_inv & 0x80u) == 0u) snes_latch_hv(s);
    } else if (reg == 0x213Cu) s->snes_ppu_read_pending = 8u; /* $213C: OPHCT byte selected by bit 19 */
    else if (reg == 0x213Du) s->snes_ppu_read_pending = 9u; /* $213D: OPVCT byte selected by bit 20 */
    else if (reg == 0x213Fu) s->snes_ppu_read_pending = 7u; /* $213F: clear the latch and selectors after sampling */
  }
}

/* The bus samples a status value during snes_read_effect, then acknowledges after merge. Peeks do
 * not enter this path and therefore leave the status latches unchanged. */
static void snes_after_access(superfriendo_core_sys *s) {
  if (s->snes_ack_pending == 1u) s->snes_nmi_status = 0u;
  else if (s->snes_ack_pending == 2u) {
    s->snes_irq_status = 0u;
    s->irq_assert_at = ~(uint64_t)0u;
  }
  s->snes_ack_pending = 0u;
  if (s->snes_pad_read_pending != 0u) {
    if (s->snes_manual_strobe == 0u && s->snes_manual_index < 17u) s->snes_manual_index += 1u;
    s->snes_pad_read_pending = 0u;
  }
  if (s->snes_ppu_read_pending == 1u || s->snes_ppu_read_pending == 2u) {
    snes_ppu_load_vram_prefetch(s); /* before the increment, so the first word after an address change is read twice */
    snes_ppu_increment_vram(s);
  }
  else if (s->snes_ppu_read_pending == 5u) s->snes_ppu_oam_addr = (s->snes_ppu_oam_addr + 1u) & 0x3FFu;
  else if (s->snes_ppu_read_pending == 3u) s->snes_ppu_cgram_read_high = 1u;
  else if (s->snes_ppu_read_pending == 4u) {
    s->snes_ppu_cgram_read_high = 0u;
    s->snes_ppu_cgram_addr = (s->snes_ppu_cgram_addr + 1u) & 0xFFu;
  }
  else if (s->snes_ppu_read_pending == 6u) s->snes_wram_port_addr = (s->snes_wram_port_addr + 1u) & 0x1FFFFu;
  else if (s->snes_ppu_read_pending == 8u) s->snes_ppu_beam ^= (1u << 19); /* $213C toggles the OPHCT byte selector */
  else if (s->snes_ppu_read_pending == 9u) s->snes_ppu_beam ^= (1u << 20); /* $213D toggles the OPVCT byte selector */
  else if (s->snes_ppu_read_pending == 7u) s->snes_ppu_beam &= ~((1u << 18) | (1u << 19) | (1u << 20)); /* $213F clears the latch and selectors */
  s->snes_ppu_read_pending = 0u;
}

static void snes_write(superfriendo_core_sys *s, uint32_t addr24, uint32_t data, uint64_t start, uint32_t cost) {
  uint32_t a = addr24 & 0xFFFFFFu;
  uint32_t row = bus_row(a);
  uint32_t dev = k_row_dev[row];
  uint32_t rom_offset;
  uint32_t sram_index;
  uint32_t probe_off;
  sched_access_start(s, a, start);
  if (start > UINT64_MAX - cost) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_BUS);
    return;
  }
  snes_settle_events(s, start + (uint64_t)cost);
  sram_index = bus_snes_sram_index(s, a);
  if (sram_index != 0xFFFFFFFFu) { /* battery RAM window, before the ROM helper (R3) */
    ((superfriendo_core_cart *)(void *)((uint8_t *)s + sizeof(superfriendo_core_sys) + sizeof(superfriendo_core_rom_view)))->sram[sram_index] = (uint8_t)data;
    return;
  }
  rom_offset = bus_snes_rom_offset(s, a);
  if (rom_offset != 0xFFFFFFFFu) return; /* cartridge ROM is immutable */
  probe_off = sched_probe_offset(s, a);
  if (probe_off < 16u) return; /* the diagnostic probe is not part of this cartridge profile */
  if (row == 4u && (a & 0xFFFFu) == 0x4016u) {
    uint32_t strobe = data & 1u;
    if (s->snes_manual_strobe != 0u && strobe == 0u) {
      s->snes_manual_latched = s->snes_pad_buttons;
      s->snes_manual_index = 0u;
    }
    s->snes_manual_strobe = strobe;
  }
  if (dev == BUS_DEV_WRAM_MIRROR) s->wram[a & 0x1FFFu] = (uint8_t)data;
  else if (dev == BUS_DEV_WRAM) s->wram[(((a >> 16) & 1u) << 16) | (a & 0xFFFFu)] = (uint8_t)data;
  else if (dev == BUS_DEV_PPU && (a & 0xFFFFu) >= 0x2140u && (a & 0xFFFFu) <= 0x217Fu)
    superfriendo_core_spc700_port_write(&s->snes_spc, a & 3u, (uint8_t)data); /* $2140-$217F mirror the four APU ports */
  else if (dev == BUS_DEV_PPU && (a & 0xFFFFu) >= 0x2180u && (a & 0xFFFFu) <= 0x2183u) {
    /* Plan 49-01: the WRAM data port. $2180 transfers one byte and post-increments; $2181-$2183 set the
     * 17-bit transfer address (low, high, then the bank bit). Wrapping at 0x1FFFF keeps it in WRAM. */
    uint32_t port = a & 0xFFFFu;
    if (port == 0x2180u) {
      s->wram[s->snes_wram_port_addr & 0x1FFFFu] = (uint8_t)data;
      s->snes_wram_port_addr = (s->snes_wram_port_addr + 1u) & 0x1FFFFu;
    } else if (port == 0x2181u) {
      s->snes_wram_port_addr = (s->snes_wram_port_addr & 0x1FF00u) | (data & 0xFFu);
    } else if (port == 0x2182u) {
      s->snes_wram_port_addr = (s->snes_wram_port_addr & 0x100FFu) | ((data & 0xFFu) << 8);
    } else {
      s->snes_wram_port_addr = (s->snes_wram_port_addr & 0xFFFFu) | ((data & 1u) << 16);
    }
  } else if (dev == BUS_DEV_PPU) snes_ppu_write(s, a & 0xFFFFu, data);
  else if (dev == BUS_DEV_IOREG) {
    uint32_t reg = a & 0xFFFFu;
    if (reg == 0x420Bu) s->snes_dma_pending_mask |= data & 0xFFu;
    else if (reg >= 0x4300u && reg <= 0x437Fu) {
      uint32_t channel = (reg >> 4) & 7u;
      uint32_t offset = reg & 15u;
      if (offset < SUPERFRIENDO_SNES_DMA_REGS) s->snes_dma_regs[channel][offset] = data & 0xFFu;
    }
    else if (reg == 0x4200u) {
      uint32_t before = s->snes_nmitimen;
      s->snes_nmitimen = data & 0xB1u;
      /* TIMEUP: leaving V-EN and H-EN both clear resets the timer flag (development manual), and the asserted line
       * drops as it does for a $4211 read. */
      if ((s->snes_nmitimen & 0x30u) == 0u) {
        s->snes_irq_status = 0u;
        s->irq_assert_at = ~(uint64_t)0u;
      }
      /* NMI follows $4200 bit 7 AND the RDNMI flag, so enabling it while the flag is unread is an edge at this
       * write's completion clock (SNESdev MMIO registers, fullsnes). */
      if ((before & 0x80u) == 0u && (s->snes_nmitimen & 0x80u) != 0u && s->snes_nmi_status != 0u &&
          s->nmi_edge_at == ~(uint64_t)0u)
        superfriendo_core_sched_nmi(s, start + (uint64_t)cost);
    }
    else if (reg == 0x4201u) {
      /* WRIO: taking bit 7 from 1 to 0 latches the H/V counters (development manual, I/O port; fullsnes, anomie). */
      uint32_t before = s->snes_wrio_inv;
      s->snes_wrio_inv = ~data & 0xFFu;
      if ((before & 0x80u) == 0u && (s->snes_wrio_inv & 0x80u) != 0u) snes_latch_hv(s);
    }
    else if (reg == 0x4207u) s->snes_h_timer = (s->snes_h_timer & 0x100u) | data;
    else if (reg == 0x4208u) s->snes_h_timer = (s->snes_h_timer & 0xFFu) | ((data & 1u) << 8);
    else if (reg == 0x4209u) s->snes_v_timer = (s->snes_v_timer & 0x100u) | data;
    else if (reg == 0x420Au) s->snes_v_timer = (s->snes_v_timer & 0xFFu) | ((data & 1u) << 8);
    else if (reg == 0x420Du) s->memsel = data & 1u;
    else if (reg == 0x420Cu) s->snes_hdma_enable = data & 0xFFu;
    else if (reg == 0x4202u) s->snes_wrmpya = data & 0xFFu;
    else if (reg == 0x4203u) {
      /* D6-02: the product is available at the write; the hardware latency is not modelled. */
      s->snes_rdmpy = (s->snes_wrmpya * (data & 0xFFu)) & 0xFFFFu;
      s->snes_rddiv = data & 0xFFu; /* a multiply also leaves the multiplier in RDDIVL and 0 in RDDIVH (fullsnes) */
    } else if (reg == 0x4204u) s->snes_wrdiv = (s->snes_wrdiv & 0xFF00u) | (data & 0xFFu);
    else if (reg == 0x4205u) s->snes_wrdiv = (s->snes_wrdiv & 0x00FFu) | ((data & 0xFFu) << 8);
    else if (reg == 0x4206u) {
      uint32_t divisor = data & 0xFFu;
      if (divisor == 0u) {
        s->snes_rddiv = 0xFFFFu; /* documented division-by-zero result */
        s->snes_rdmpy = s->snes_wrdiv;
      } else {
        s->snes_rddiv = s->snes_wrdiv / divisor;
        s->snes_rdmpy = s->snes_wrdiv % divisor;
      }
    }
  }
}

/* Candidate H compare uses four master clocks per timer step. This is a project model assumption,
 * recorded in the phase ADR; it is not evidence of hardware timing accuracy. */
static uint32_t snes_timer_next(const superfriendo_core_sys *s, uint64_t cursor, uint64_t *out) {
  const uint64_t field = (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD;
  uint32_t h_enabled = (s->snes_nmitimen & 0x10u) != 0u; /* NMITIMEN: H-EN is D4, V-EN is D5 (development manual) */
  uint32_t v_enabled = (s->snes_nmitimen & 0x20u) != 0u;
  uint32_t h_clock = 0u;
  uint32_t line = 0u;
  uint64_t phase;
  uint64_t phase_in_line;
  uint64_t delta;
  if (h_enabled == 0u && v_enabled == 0u) return 0u;
  if (h_enabled != 0u) {
    h_clock = s->snes_h_timer * 4u;
    if (h_clock >= SUPERFRIENDO_SNES_LINE_CLOCKS) return 0u;
  }
  phase = ((s->phase0 % field) + (cursor % field)) % field;
  phase_in_line = phase % SUPERFRIENDO_SNES_LINE_CLOCKS;
  if (v_enabled != 0u) {
    line = s->snes_v_timer;
    if (line >= SUPERFRIENDO_SNES_LINES_PER_FIELD) return 0u;
    {
      uint64_t target_phase = (uint64_t)line * SUPERFRIENDO_SNES_LINE_CLOCKS + h_clock;
      delta = target_phase > phase ? target_phase - phase : field - phase + target_phase;
    }
  } else {
    delta = h_clock > phase_in_line ? h_clock - phase_in_line : SUPERFRIENDO_SNES_LINE_CLOCKS - phase_in_line + h_clock;
  }
  if (delta == 0u) delta = field;
  if (cursor > UINT64_MAX - delta) return 0u;
  *out = cursor + delta;
  return 1u;
}

/* Convert wire-order state (B first) to the CPU auto-read register layout. The manual lists
 * B..Right in $4219, A/X/L/R in $4218[7:4], and a zero signature in $4218[3:0]. */
static uint32_t snes_pad_report(uint32_t buttons) {
  uint32_t report = 0u;
  uint32_t bit;
  for (bit = 0u; bit < 12u; bit++) {
    if (((buttons >> bit) & 1u) != 0u) report |= 1u << (15u - bit);
  }
  return report;
}

static void snes_settle_events(superfriendo_core_sys *s, uint64_t t) {
  uint64_t timer_cursor = s->snes_event_cursor;
  uint32_t h0;
  uint32_t h1;
  if (s->fault != SUPERFRIENDO_FAULT_NONE) return;
  if (snes_events_preflight(s, t) == 0u) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_EVENT);
    return;
  }
  for (;;) {
    uint64_t event_clock = UINT64_MAX;
    uint32_t input_due = 0u;
    uint32_t start_due = 0u;
    uint32_t end_due = 0u;
    uint32_t line_due = 0u;
    if (s->snes_input_count != 0u && s->snes_input_at[s->snes_input_head] < event_clock)
      event_clock = s->snes_input_at[s->snes_input_head];
    if (s->snes_auto_start_at != 0u && s->snes_auto_start_at < event_clock)
      event_clock = s->snes_auto_start_at;
    if (s->snes_auto_end_at != 0u && s->snes_auto_end_at < event_clock)
      event_clock = s->snes_auto_end_at;
    if (s->snes_next_line_clock < event_clock) event_clock = s->snes_next_line_clock;
    if (event_clock > t) break;
    input_due = s->snes_input_count != 0u && s->snes_input_at[s->snes_input_head] == event_clock;
    start_due = s->snes_auto_start_at != 0u && s->snes_auto_start_at == event_clock;
    end_due = s->snes_auto_end_at != 0u && s->snes_auto_end_at == event_clock;
    line_due = s->snes_next_line_clock == event_clock;

    /* Advance the sample phase at the real event timestamp before publishing frame deltas. */
    if (snes_audio_advance(s, event_clock) == 0u) {
      superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_EVENT);
      return;
    }

    /* C4 tie order: consume all timestamped inputs in insertion order before any capture or beam event. */
    while (input_due != 0u) {
      uint32_t head = s->snes_input_head;
      s->snes_pad_buttons = s->snes_input_state[head];
      s->snes_input_at[head] = 0u;
      s->snes_input_state[head] = 0u;
      s->snes_input_head = (head + 1u) % SUPERFRIENDO_SNES_INPUT_QUEUE_CAP;
      s->snes_input_count -= 1u;
      s->snes_input_applied += 1u;
      input_due = s->snes_input_count != 0u && s->snes_input_at[s->snes_input_head] == event_clock;
    }
    if (start_due != 0u) {
      s->snes_auto_captured = snes_pad_report(s->snes_pad_buttons);
      s->snes_auto_busy = 1u;
      s->snes_auto_start_at = 0u;
    }
    if (end_due != 0u) {
      s->snes_auto_published = s->snes_auto_captured;
      s->snes_auto_busy = 0u;
      s->snes_auto_end_at = 0u;
    }
    if (line_due != 0u) {
      uint32_t next_line;
      s->snes_next_line_clock += (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS;
      next_line = s->snes_line + 1u;
      if (next_line == SUPERFRIENDO_SNES_LINES_PER_FIELD) next_line = 0u;
      s->snes_line = next_line;
      s->snes_horizontal = 0u;
      if (next_line == 224u) {
        /* Status latches at the candidate V-Blank transition before a tied timer match is applied. */
        s->snes_vblank = 1u;
        s->snes_nmi_status = 1u;
        if ((s->snes_nmitimen & 0x80u) != 0u && s->nmi_edge_at == ~(uint64_t)0u)
          superfriendo_core_sched_nmi(s, event_clock);
        if ((s->snes_nmitimen & 1u) != 0u && s->snes_auto_busy == 0u &&
            s->snes_auto_start_at == 0u && s->snes_auto_end_at == 0u) {
          s->snes_auto_start_at = event_clock + 384u;
          s->snes_auto_end_at = event_clock + 4608u;
        }
      }
      if (next_line == 0u) {
        /* Stable tie order at wrap: advance the line, clear V-Blank, then publish frame metadata. */
        if (s->snes_audio_samples_total < s->snes_audio_frame_origin_total) {
          superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_INVARIANT, SUPERFRIENDO_FAULT_STAGE_EVENT);
          return;
        }
        s->snes_audio_frame_samples = s->snes_audio_samples_total - s->snes_audio_frame_origin_total;
        s->snes_audio_frame_origin_total = s->snes_audio_samples_total;
        s->snes_vblank = 0u;
        s->snes_nmi_status = 0u; /* RDNMI: the flag is written 0 at the end of V-Blank (development manual) */
        s->snes_frame_id += 1u;
        s->snes_frame_time = event_clock - s->snes_last_frame_clock;
        s->snes_last_frame_clock = event_clock;
        s->snes_frame_clock = event_clock;
        s->snes_field = 0u;
        s->snes_pending_frame = 1u;
        snes_publish_frame(s);
      }
      if (next_line == 0u) {
        /* The model's end of V-blank: the two OBJ limit flags clear here. The OAM rotation enable and base bits
         * are not cleared (they survive until the next $2103 write). */
        s->snes_ppu_stat &= ~0x3u;
        snes_hdma_init(s);
      }
      if (next_line < SUPERFRIENDO_SNES_VISIBLE_HEIGHT) {
        snes_hdma_line(s);
        snes_render_line(s, next_line);
      }
    }
  }
  {
    uint64_t timer_event = 0u;
    if (snes_audio_advance(s, t) == 0u) {
      superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_EVENT);
      return;
    }
    if (snes_timer_next(s, timer_cursor, &timer_event) != 0u && timer_event <= t) {
      s->snes_irq_status = 1u;
      if (s->irq_assert_at == ~(uint64_t)0u) superfriendo_core_sched_irq(s, timer_event);
    }
    s->snes_event_cursor = t;
  }
  h0 = (uint32_t)(s->phase0 % SUPERFRIENDO_SNES_LINE_CLOCKS);
  h1 = (uint32_t)(t % SUPERFRIENDO_SNES_LINE_CLOCKS);
  s->snes_horizontal = h0 + h1;
  if (s->snes_horizontal >= SUPERFRIENDO_SNES_LINE_CLOCKS) s->snes_horizontal -= SUPERFRIENDO_SNES_LINE_CLOCKS;
}

static uint32_t snes_device_word(const superfriendo_core_sys *s, uint32_t addr24, uint32_t row) {
  uint32_t a = addr24 & 0xFFFFFFu;
  uint32_t reg = a & 0xFFFFu;
  uint32_t sram_index = bus_snes_sram_index(s, a);
  uint32_t rom_word;
  if (sram_index != 0xFFFFFFFFu) return (uint32_t)bus_snes_cart(s)->sram[sram_index] | 0xFF00u; /* battery RAM first (R3) */
  rom_word = bus_snes_rom_word(s, a);
  if ((rom_word & 0x10000u) != 0u) return rom_word & 0xFFFFu;
  if (row == 0u) return (uint32_t)s->wram[a & 0x1FFFu] | 0xFF00u;
  if (row == 10u) return (uint32_t)s->wram[(((a >> 16) & 1u) << 16) | (a & 0xFFFFu)] | 0xFF00u;
  if (row == 2u) {
    if (reg == 0x2180u) return (uint32_t)s->wram[s->snes_wram_port_addr & 0x1FFFFu] | 0xFF00u; /* WRAM data port (plan 49-01) */
    if (reg == 0x2181u) return (s->snes_wram_port_addr & 0xFFu) | 0xFF00u;
    if (reg == 0x2182u) return ((s->snes_wram_port_addr >> 8) & 0xFFu) | 0xFF00u;
    if (reg == 0x2183u) return ((s->snes_wram_port_addr >> 16) & 1u) | 0xFF00u;
    if (reg >= 0x2140u && reg <= 0x217Fu) return (uint32_t)superfriendo_core_spc700_port_read(&s->snes_spc, reg & 3u) | 0xFF00u;
    if (reg == 0x2139u && snes_ppu_vram_supported(s) != 0u) return (s->snes_vram_prefetch & 0xFFu) | 0xFF00u;
    if (reg == 0x213Au && snes_ppu_vram_supported(s) != 0u) return ((s->snes_vram_prefetch >> 8) & 0xFFu) | 0xFF00u;
    if (reg == 0x2138u) {
      uint32_t oa = s->snes_ppu_oam_addr & 0x3FFu;
      return (uint32_t)s->snes_oam[oa >= 0x200u ? 0x200u + (oa & 0x1Fu) : oa] | 0xFF00u;
    }
    if (reg == 0x213Bu) {
      uint32_t byte_addr = (s->snes_ppu_cgram_addr & 0xFFu) * 2u + (s->snes_ppu_cgram_read_high != 0u ? 1u : 0u);
      if (s->snes_ppu_cgram_read_high != 0u) return (uint32_t)(s->snes_cgram[byte_addr] & 0x7Fu) | 0x7F00u;
      return (uint32_t)s->snes_cgram[byte_addr] | 0xFF00u;
    }
    if (reg == 0x213Cu || reg == 0x213Du) { /* $213C/$213D: the latched counter byte selected by bit 19/20 (plan 61-01) */
      uint32_t sel = (reg == 0x213Cu) ? 19u : 20u;
      uint32_t counter = (reg == 0x213Cu) ? (s->snes_ppu_beam & 0x1FFu) : ((s->snes_ppu_beam >> 9) & 0x1FFu);
      if (((s->snes_ppu_beam >> sel) & 1u) == 0u) return (counter & 0xFFu) | 0xFF00u;
      return ((counter >> 8) & 1u) | 0xFF00u;
    }
    if (reg >= 0x2134u && reg <= 0x2136u) { /* $2134-$2136: signed 16x8 product bytes (plan 61-02; BEAM-01) */
      /* M7A read as signed 16, M7B high byte read as signed 8; the product fits int32_t (bounded 16x8) and
       * is cast to uint32_t before every shift, so no signed overflow or signed right shift is reachable. */
      int32_t p = snes_m7_s16(s->snes_ppu_m7[0]) * snes_m7_s8((s->snes_ppu_m7[1] >> 8) & 0xFFu);
      uint32_t u = (uint32_t)p;
      return ((u >> (8u * (reg - 0x2134u))) & 0xFFu) | 0xFF00u;
    }
    if (reg == 0x213Eu) { /* $213E STAT77: time-over bit 7, range-over bit 6 (plan 61-02; BEAM-03) */
      /* Each mapped bit on its own line so a mutant can name it. Only snes_ppu_stat bits 0 and 1 are exposed;
       * bits 2 (priority enable) and 9:3 (priority base) never leak. */
      return (((s->snes_ppu_stat >> 0) & 1u) << 7) |
             (((s->snes_ppu_stat >> 1) & 1u) << 6) |
             (0u << 5) | /* master/slave: 0 = normal = master */
             (0u << 4) | /* PPU1 open bus modelled 0 */
             1u |        /* PPU1 version nibble (pinned model constant, not a hardware claim) */
             0xFF00u;
    }
    if (reg == 0x213Fu) { /* $213F STAT78: interlace field bit 7, counter-latch bit 6 (plan 61-02; BEAM-03) */
      return (((s->snes_field & 1u) << 7) |
              (((s->snes_ppu_beam >> 18) & 1u) << 6) |
              (0u << 5) | /* PPU2 open bus modelled 0 */
              (((s->snes_region == SUPERFRIENDO_SNES_REGION_NTSC) ? 0u : 1u) << 4) | /* PAL bit */
              3u |        /* PPU2 version nibble (pinned model constant, not a hardware claim) */
              0xFF00u);
    }
  }
  if (row == 4u && reg == 0x4016u) {
    uint32_t bit;
    if (s->snes_manual_strobe != 0u) bit = s->snes_pad_buttons & 1u;
    else if (s->snes_manual_index < 12u) bit = (s->snes_manual_latched >> s->snes_manual_index) & 1u;
    else if (s->snes_manual_index < 16u) bit = 0u; /* primary manual signature is 0000 */
    else bit = 1u; /* SD16 reports the attached pad; later unused reads idle high in this model */
    return bit | 0x0100u;
  }
  /* JOYSER1: bits 4-2 read 1 (SNESdev MMIO registers, anomie) and bits 1-0 read 0 with no pad on the second port;
   * bits 7-5 stay open bus. */
  if (row == 4u && reg == 0x4017u) return 0x1Cu | 0x1F00u;
  if (row == 5u) {
    /* $4210: RDNMI flag in bit 7, CPU version 2 in bits 3-0 (fullsnes, SNESdev); bits 6-4 stay open bus. */
    if (reg == 0x4210u) return ((s->snes_nmi_status & 1u) << 7) | 2u | 0x8F00u;
    if (reg == 0x4211u) return ((s->snes_irq_status & 1u) << 7) | 0x8000u;
    if (reg == 0x4212u) { /* $4212: H/V blank flags and auto-joypad busy (plan 61-03; BEAM-04) */
      /* H-blank is the stated line-granular model rule: the last 340 master clocks of the 1364-clock line
       * (snes_horizontal >= 1024 = the visible width * 4), evaluated from the settled beam and never derived
       * from snes_vblank. 0xC100 drives bits 7, 6 and 0; appending 0x8140 would set value bit 6 and leave it
       * undriven under the value | driven << 8 encoding. */
      uint32_t hblank = s->snes_horizontal >= (SUPERFRIENDO_SNES_VISIBLE_WIDTH * 4u) ? 1u : 0u;
      return ((s->snes_vblank & 1u) << 7) | (hblank << 6) | ((s->snes_auto_busy & 1u) << 0) | 0xC100u;
    }
    /* $4213: the $4201 latch as read back; no external device pulls a pin low in this model. */
    if (reg == 0x4213u) return (~s->snes_wrio_inv & 0xFFu) | 0xFF00u;
    if (reg == 0x4214u) return (s->snes_rddiv & 0xFFu) | 0xFF00u;
    if (reg == 0x4215u) return ((s->snes_rddiv >> 8) & 0xFFu) | 0xFF00u;
    if (reg == 0x4216u) return (s->snes_rdmpy & 0xFFu) | 0xFF00u;
    if (reg == 0x4217u) return ((s->snes_rdmpy >> 8) & 0xFFu) | 0xFF00u;
    if (reg == 0x4218u) return (s->snes_auto_published & 0xFFu) | 0xFF00u;
    if (reg == 0x4219u) return ((s->snes_auto_published >> 8) & 0xFFu) | 0xFF00u;
    /* $421A-$421F: joypads 2-4 auto-read; nothing is connected, so every bit reads 0 (SNESdev Controller reading). */
    if (reg >= 0x421Au && reg <= 0x421Fu) return 0xFF00u;
    /* $43x0-$43xA read back (SNESdev DMA registers, fullsnes). The channel and offset masks bound the index; the
     * other offsets stay open bus. */
    if (reg >= 0x4300u && reg <= 0x437Fu && (reg & 15u) < SUPERFRIENDO_SNES_DMA_REGS)
      return (s->snes_dma_regs[(reg >> 4) & 7u][reg & 15u] & 0xFFu) | 0xFF00u;
  }
  return 0u;
}

static uint32_t snes_put_bytes(uint8_t *dst, uint32_t at, const uint8_t *src, uint32_t n) {
  uint32_t i;
  for (i = 0u; i < n; i++) dst[at + i] = src[i];
  return at + n;
}

/* Plan 07-07: every APU field, little endian, field by field (sizes in sys.h). */
static uint32_t snes_apu_write_state(const superfriendo_core_sys *s, uint8_t *dst, uint32_t at) {
  uint32_t i;
  uint32_t j;
  const superfriendo_core_spc700 *c = &s->snes_spc;
  const superfriendo_core_dsp *d = &s->snes_dsp;
  dst[at] = (uint8_t)c->pc;
  dst[at + 1u] = (uint8_t)(c->pc >> 8);
  at += 2u;
  dst[at++] = c->ctl;
  dst[at++] = c->flat;
  dst[at++] = c->a;
  dst[at++] = c->x;
  dst[at++] = c->y;
  dst[at++] = c->sp;
  dst[at++] = c->psw;
  dst[at++] = c->test;
  dst[at++] = c->dsp_addr;
  at = snes_put_bytes(dst, at, c->in, 4u);
  at = snes_put_bytes(dst, at, c->out, 4u);
  at = snes_put_bytes(dst, at, c->timer_target, 3u);
  at = snes_put_bytes(dst, at, c->timer_stage, 3u);
  at = snes_put_bytes(dst, at, c->timer_out, 3u);
  for (i = 0u; i < 3u; i++) {
    dst[at] = (uint8_t)c->timer_div[i];
    dst[at + 1u] = (uint8_t)(c->timer_div[i] >> 8);
    at += 2u;
  }
  dst[at++] = c->dsp_wr_flag;
  dst[at++] = c->dsp_wr_addr;
  dst[at++] = c->dsp_wr_val;
  at = snes_put_bytes(dst, at, c->pad0, 3u);
  at = sched_put64(dst, at, c->cycles);
  at = snes_put_bytes(dst, at, c->dsp_reg, 128u);
  at = snes_put_bytes(dst, at, c->ram, 65536u);
  at = snes_put_bytes(dst, at, d->reg, 128u);
  at = sched_put32(dst, at, d->counter);
  at = sched_put32(dst, at, d->echo_pos);
  at = sched_put32(dst, at, d->kon_latch);
  at = sched_put32(dst, at, (uint32_t)d->out_l);
  at = sched_put32(dst, at, (uint32_t)d->out_r);
  for (i = 0u; i < 8u; i++) at = sched_put32(dst, at, (uint32_t)d->fir_l[i]);
  for (i = 0u; i < 8u; i++) at = sched_put32(dst, at, (uint32_t)d->fir_r[i]);
  for (i = 0u; i < 8u; i++) {
    dst[at] = (uint8_t)d->v_addr[i];
    dst[at + 1u] = (uint8_t)(d->v_addr[i] >> 8);
    at += 2u;
  }
  for (i = 0u; i < 8u; i++) at = sched_put32(dst, at, d->v_counter[i]);
  for (i = 0u; i < 8u; i++) at = sched_put32(dst, at, (uint32_t)d->v_env[i]);
  for (i = 0u; i < 8u; i++) at = sched_put32(dst, at, (uint32_t)d->v_prev_out[i]);
  for (i = 0u; i < 8u; i++) {
    for (j = 0u; j < 16u; j++) at = sched_put32(dst, at, (uint32_t)d->v_buf[i][j]);
  }
  for (i = 0u; i < 8u; i++) {
    for (j = 0u; j < 3u; j++) at = sched_put32(dst, at, (uint32_t)d->v_hist[i][j]);
  }
  at = snes_put_bytes(dst, at, d->v_mode, 8u);
  at = snes_put_bytes(dst, at, d->v_on, 8u);
  at = snes_put_bytes(dst, at, d->v_kon_delay, 8u);
  at = snes_put_bytes(dst, at, d->pad0, 8u);
  at = sched_put32(dst, at, d->noise);
  at = sched_put64(dst, at, s->snes_apu_cycles);
  at = sched_put64(dst, at, s->snes_apu_dsp_n);
  at = snes_put_bytes(dst, at, s->snes_audio_ring, SUPERFRIENDO_SNES_APU_RING_SAMPLES * 4u);
  return at;
}

static uint32_t snes_write_state(const superfriendo_core_sys *s, uint8_t *dst, uint32_t cap) {
  uint32_t i;
  uint32_t j;
  uint32_t at = 0u;
  if (s->snes_enabled == 0u || cap < SUPERFRIENDO_SNES_STATE_EXTENSION_BYTES) return 0u;
  for (i = 0u; i < 4u; i++) dst[at + i] = 0u;
  dst[0] = (uint8_t)s->snes_enabled;
  at += 4u;
  at = sched_put32(dst, at, s->snes_line);
  at = sched_put32(dst, at, s->snes_horizontal);
  at = sched_put32(dst, at, s->snes_vblank);
  at = sched_put32(dst, at, s->snes_field);
  at = sched_put32(dst, at, s->snes_region);
  at = sched_put32(dst, at, s->snes_pending_frame);
  at = sched_put32(dst, at, s->snes_nmitimen);
  at = sched_put32(dst, at, s->snes_h_timer);
  at = sched_put32(dst, at, s->snes_v_timer);
  at = sched_put32(dst, at, s->snes_nmi_status);
  at = sched_put32(dst, at, s->snes_irq_status);
  at = sched_put32(dst, at, s->snes_ack_pending);
  at = sched_put64(dst, at, s->snes_event_cursor);
  at = sched_put32(dst, at, s->snes_pad_buttons);
  at = sched_put32(dst, at, s->snes_input_head);
  at = sched_put32(dst, at, s->snes_input_count);
  at = sched_put32(dst, at, s->snes_input_has_last);
  at = sched_put32(dst, at, s->snes_manual_latched);
  at = sched_put32(dst, at, s->snes_manual_index);
  at = sched_put32(dst, at, s->snes_manual_strobe);
  at = sched_put32(dst, at, s->snes_pad_read_pending);
  at = sched_put32(dst, at, s->snes_auto_captured);
  at = sched_put32(dst, at, s->snes_auto_published);
  at = sched_put32(dst, at, s->snes_auto_busy);
  at = sched_put64(dst, at, s->snes_input_last_at);
  at = sched_put64(dst, at, s->snes_input_applied);
  at = sched_put64(dst, at, s->snes_auto_start_at);
  at = sched_put64(dst, at, s->snes_auto_end_at);
  for (i = 0u; i < SUPERFRIENDO_SNES_INPUT_QUEUE_CAP; i++) at = sched_put64(dst, at, s->snes_input_at[i]);
  for (i = 0u; i < SUPERFRIENDO_SNES_INPUT_QUEUE_CAP; i++) at = sched_put32(dst, at, s->snes_input_state[i]);
  at = sched_put32(dst, at, s->snes_input_reserved0);
  at = sched_put64(dst, at, s->snes_input_reserved);
  at = sched_put64(dst, at, s->snes_input_reserved1);
  at = sched_put64(dst, at, s->snes_next_line_clock);
  at = sched_put64(dst, at, s->snes_last_frame_clock);
  at = sched_put64(dst, at, s->snes_frame_clock);
  at = sched_put64(dst, at, s->snes_frame_time);
  at = sched_put64(dst, at, s->snes_frame_id);
  for (i = 0u; i < SUPERFRIENDO_SNES_FRAME_BYTES; i++) dst[at + i] = s->snes_framebuffer[i];
  at += SUPERFRIENDO_SNES_FRAME_BYTES;
  at = sched_put32(dst, at, s->snes_ppu_inidisp);
  at = sched_put32(dst, at, s->snes_ppu_bgmode);
  at = sched_put32(dst, at, s->snes_ppu_bg1sc);
  at = sched_put32(dst, at, s->snes_ppu_bg12nba);
  at = sched_put32(dst, at, s->snes_ppu_vmain);
  at = sched_put32(dst, at, s->snes_ppu_vram_addr);
  at = sched_put32(dst, at, s->snes_ppu_cgram_addr);
  at = sched_put32(dst, at, s->snes_ppu_cgram_latch);
  at = sched_put32(dst, at, s->snes_ppu_cgram_write_high);
  at = sched_put32(dst, at, s->snes_ppu_cgram_read_high);
  at = sched_put32(dst, at, s->snes_ppu_tm);
  at = sched_put32(dst, at, s->snes_ppu_read_pending);
  for (i = 0u; i < SUPERFRIENDO_SNES_PPU_VRAM_BYTES; i++) dst[at + i] = s->snes_vram[i];
  at += SUPERFRIENDO_SNES_PPU_VRAM_BYTES;
  for (i = 0u; i < SUPERFRIENDO_SNES_PPU_CGRAM_BYTES; i++) dst[at + i] = s->snes_cgram[i];
  at += SUPERFRIENDO_SNES_PPU_CGRAM_BYTES;
  for (i = 0u; i < SUPERFRIENDO_SNES_DMA_CHANNELS; i++) {
    for (j = 0u; j < SUPERFRIENDO_SNES_DMA_REGS; j++) at = sched_put32(dst, at, s->snes_dma_regs[i][j]);
  }
  for (i = 0u; i < SUPERFRIENDO_SNES_DMA_CHANNELS; i++) at = sched_put32(dst, at, s->snes_dma_remaining[i]);
  at = sched_put32(dst, at, s->snes_dma_pending_mask);
  at = sched_put32(dst, at, s->snes_dma_active);
  at = sched_put32(dst, at, s->snes_dma_channel);
  at = sched_put32(dst, at, s->snes_dma_pattern_index);
  at = sched_put32(dst, at, s->snes_wrio_inv);
  at = sched_put32(dst, at, s->snes_vram_prefetch);
  at = sched_put64(dst, at, s->snes_dma_last_start);
  at = sched_put64(dst, at, s->snes_dma_last_end);
  at = sched_put64(dst, at, s->snes_dma_bytes_total);
  at = sched_put64(dst, at, s->snes_audio_epoch);
  at = sched_put64(dst, at, s->snes_audio_clock);
  at = sched_put64(dst, at, s->snes_audio_samples_total);
  at = sched_put64(dst, at, s->snes_audio_frame_origin_total);
  at = sched_put64(dst, at, s->snes_audio_frame_samples);
  at = sched_put32(dst, at, s->snes_audio_remainder);
  at = sched_put32(dst, at, s->snes_audio_reserved);
  at = sched_put32(dst, at, s->snes_wrmpya);
  at = sched_put32(dst, at, s->snes_wrdiv);
  at = sched_put32(dst, at, s->snes_rddiv);
  at = sched_put32(dst, at, s->snes_rdmpy);
  at = sched_put32(dst, at, s->snes_ppu_obsel);
  at = sched_put32(dst, at, s->snes_ppu_oam_addr);
  at = sched_put32(dst, at, s->snes_ppu_oam_latch);
  at = sched_put32(dst, at, s->snes_ppu_bg2sc);
  at = sched_put32(dst, at, s->snes_ppu_bg3sc);
  at = sched_put32(dst, at, s->snes_ppu_bg34nba);
  at = sched_put32(dst, at, s->snes_ppu_ofs_latch);
  at = sched_put32(dst, at, s->snes_ppu_hofs_latch);
  for (i = 0u; i < 4u; i++) at = sched_put32(dst, at, s->snes_ppu_hofs[i]);
  for (i = 0u; i < 4u; i++) at = sched_put32(dst, at, s->snes_ppu_vofs[i]);
  at = sched_put32(dst, at, s->snes_ppu_log_count);
  for (i = 0u; i < SUPERFRIENDO_SNES_PPU_LOG_ENTRIES; i++) {
    at = sched_put32(dst, at, s->snes_ppu_log[i][0]);
    at = sched_put32(dst, at, s->snes_ppu_log[i][1]);
  }
  at = sched_put32(dst, at, s->snes_ppu_w12sel);
  at = sched_put32(dst, at, s->snes_ppu_w34sel);
  at = sched_put32(dst, at, s->snes_ppu_wobjsel);
  for (i = 0u; i < 4u; i++) at = sched_put32(dst, at, s->snes_ppu_wh[i]);
  at = sched_put32(dst, at, s->snes_ppu_wbglog);
  at = sched_put32(dst, at, s->snes_ppu_wobjlog);
  at = sched_put32(dst, at, s->snes_ppu_ts);
  at = sched_put32(dst, at, s->snes_ppu_tmw);
  at = sched_put32(dst, at, s->snes_ppu_tsw);
  at = sched_put32(dst, at, s->snes_ppu_cgwsel);
  at = sched_put32(dst, at, s->snes_ppu_cgadsub);
  for (i = 0u; i < 3u; i++) at = sched_put32(dst, at, s->snes_ppu_fixed[i]);
  at = sched_put32(dst, at, s->snes_ppu_m7sel);
  for (i = 0u; i < 4u; i++) at = sched_put32(dst, at, s->snes_ppu_m7[i]);
  at = sched_put32(dst, at, s->snes_ppu_m7x);
  at = sched_put32(dst, at, s->snes_ppu_m7y);
  at = sched_put32(dst, at, s->snes_ppu_m7hofs);
  at = sched_put32(dst, at, s->snes_ppu_m7vofs);
  at = sched_put32(dst, at, s->snes_ppu_m7_latch);
  at = sched_put32(dst, at, s->snes_ppu_mosaic);
  at = sched_put32(dst, at, s->snes_ppu_setini);
  at = sched_put32(dst, at, s->snes_ppu_bg4sc);
  at = sched_put32(dst, at, s->snes_hdma_enable);
  for (i = 0u; i < SUPERFRIENDO_SNES_DMA_CHANNELS; i++) at = sched_put32(dst, at, s->snes_hdma_state[i]);
  at = sched_put32(dst, at, s->snes_wram_port_addr);
  at = sched_put32(dst, at, s->snes_ppu_beam);
  at = sched_put32(dst, at, s->snes_ppu_stat);
  for (i = 0u; i < SUPERFRIENDO_SNES_OAM_BYTES; i++) dst[at + i] = s->snes_oam[i];
  at += SUPERFRIENDO_SNES_OAM_BYTES;
  for (i = 0u; i < SUPERFRIENDO_SNES_FRAME_BYTES; i++) dst[at + i] = s->snes_work_frame[i];
  at += SUPERFRIENDO_SNES_FRAME_BYTES;
  at = snes_apu_write_state(s, dst, at);
  return at;
}

static uint32_t snes_dma_first_channel(uint32_t mask) {
  uint32_t channel;
  for (channel = 0u; channel < SUPERFRIENDO_SNES_DMA_CHANNELS; channel++) {
    if ((mask & (1u << channel)) != 0u) return channel;
  }
  return SUPERFRIENDO_SNES_DMA_CHANNELS;
}

/* Prepare the full selected request before it starts so overflow cannot wrap midway through DMA. */
static uint32_t snes_dma_activate(superfriendo_core_sys *s) {
  uint64_t total = 0u;
  uint64_t start;
  uint64_t end;
  uint32_t channel;
  uint32_t mask = s->snes_dma_pending_mask & 0xFFu;
  if (s->snes_dma_active != 0u || mask == 0u) return 1u;
  for (channel = 0u; channel < SUPERFRIENDO_SNES_DMA_CHANNELS; channel++) {
    if ((mask & (1u << channel)) != 0u) {
      uint32_t count = s->snes_dma_regs[channel][5] | (s->snes_dma_regs[channel][6] << 8);
      uint32_t remaining = count == 0u ? 65536u : count;
      total += remaining;
    }
  }
  if (total == 0u || total > (uint64_t)SUPERFRIENDO_SNES_DMA_CHANNELS * 65536u ||
      s->clock > UINT64_MAX - 7u || s->accesses > UINT64_MAX - total * 2u ||
      s->trace_count > UINT64_MAX - total * 2u || s->snes_dma_bytes_total > UINT64_MAX - total) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_DMA);
    return 0u;
  }
  start = (s->clock + 7u) & ~(uint64_t)7u;
  if (total > (UINT64_MAX - start) / 8u) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_DMA);
    return 0u;
  }
  end = start + total * 8u;
  if (end > UINT64_MAX - SUPERFRIENDO_ACCESS_MAX || end < s->clock || end - s->clock > SUPERFRIENDO_STALL_MAX ||
      s->stall_total > UINT64_MAX - (end - s->clock) || snes_dma_preflight_unit(s, start) == 0u ||
      superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_DMA, end) != SUPERFRIENDO_REQUEST_OK) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_DMA);
    return 0u;
  }
  for (channel = 0u; channel < SUPERFRIENDO_SNES_DMA_CHANNELS; channel++) {
    if ((mask & (1u << channel)) != 0u) {
      uint32_t count = s->snes_dma_regs[channel][5] | (s->snes_dma_regs[channel][6] << 8);
      s->snes_dma_remaining[channel] = count == 0u ? 65536u : count;
    } else {
      s->snes_dma_remaining[channel] = 0u;
    }
  }
  s->snes_dma_active = 1u;
  s->snes_dma_channel = snes_dma_first_channel(mask);
  s->snes_dma_pattern_index = 0u;
  s->snes_dma_last_start = start;
  s->snes_dma_last_end = 0u;
  return s->snes_dma_channel < SUPERFRIENDO_SNES_DMA_CHANNELS ? 1u : 0u;
}

/* Preflight both subaccesses of a byte before either can mutate a device or observation counter. */
static uint32_t snes_dma_preflight_unit(superfriendo_core_sys *s, uint64_t start_floor) {
  uint64_t start = s->clock;
  uint64_t stall;
  if (start_floor > start) start = start_floor;
  stall = start - s->clock;
  if (start > UINT64_MAX - 8u || stall > SUPERFRIENDO_STALL_MAX ||
      s->stall_total > UINT64_MAX - stall || s->stall_total + stall > UINT64_MAX - 8u ||
      s->accesses > UINT64_MAX - 2u || s->trace_count > UINT64_MAX - 2u ||
      s->snes_dma_bytes_total == UINT64_MAX || snes_events_preflight(s, start + 8u) == 0u) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_DMA);
    return 0u;
  }
  return 1u;
}

/* Run whole bytes only. Each byte is two shared-boundary subaccesses on a candidate 8-clock grid. */
static uint32_t snes_dma_service(superfriendo_core_sys *s, uint64_t target, uint64_t frame_before, uint32_t *yielded) {
  uint32_t bytes = 0u;
  *yielded = 0u;
  if (snes_dma_activate(s) == 0u) return 0u;
  if (s->snes_dma_active == 0u) return 1u;
  while (s->snes_dma_active != 0u) {
    uint32_t channel = s->snes_dma_channel;
    uint32_t control;
    uint32_t mode;
    uint32_t pattern_length;
    uint32_t pattern_offset;
    uint32_t a_addr;
    uint32_t b_addr;
    uint32_t data;
    uint32_t remaining;
    uint32_t a_offset;
    uint32_t adjust;
    if (bytes >= SUPERFRIENDO_SNES_DMA_SERVICE_MAX_BYTES) {
      *yielded = 1u;
      return 1u;
    }
    if (channel >= SUPERFRIENDO_SNES_DMA_CHANNELS || s->snes_dma_remaining[channel] == 0u ||
        (s->snes_dma_pending_mask & (1u << channel)) == 0u) {
      superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_INVARIANT, SUPERFRIENDO_FAULT_STAGE_DMA);
      return 0u;
    }
    if (snes_dma_preflight_unit(s, s->snes_dma_last_start) == 0u) return 0u;
    control = s->snes_dma_regs[channel][0] & 0xFFu;
    mode = control & 7u;
    pattern_length = k_snes_dma_pattern_length[mode];
    pattern_offset = k_snes_dma_pattern_offsets[mode][s->snes_dma_pattern_index % pattern_length];
    a_offset = s->snes_dma_regs[channel][2] | (s->snes_dma_regs[channel][3] << 8);
    a_addr = ((s->snes_dma_regs[channel][4] & 0xFFu) << 16) | a_offset;
    b_addr = 0x002100u | ((s->snes_dma_regs[channel][1] + pattern_offset) & 0xFFu);
    if ((control & 0x80u) == 0u) {
      data = SUPERFRIENDO_BUS_BYTE(bus_dma_read(s, a_addr, 4u, s->snes_dma_last_start));
      if (s->fault != SUPERFRIENDO_FAULT_NONE) return 0u;
      bus_dma_write(s, b_addr, data, 4u, 0u);
    } else {
      data = SUPERFRIENDO_BUS_BYTE(bus_dma_read(s, b_addr, 4u, s->snes_dma_last_start));
      if (s->fault != SUPERFRIENDO_FAULT_NONE) return 0u;
      bus_dma_write(s, a_addr, data, 4u, 0u);
    }
    if (s->fault != SUPERFRIENDO_FAULT_NONE) return 0u;
    if (s->stall_total > UINT64_MAX - 8u) {
      superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_DMA);
      return 0u;
    }
    s->stall_total += 8u; /* one CPU wait charge for the byte, independent of its two bus records */
    s->snes_dma_bytes_total += 1u;
    remaining = s->snes_dma_remaining[channel] - 1u;
    s->snes_dma_remaining[channel] = remaining;
    s->snes_dma_regs[channel][5] = remaining & 0xFFu;
    s->snes_dma_regs[channel][6] = (remaining >> 8) & 0xFFu;
    adjust = (control >> 3) & 3u;
    if (adjust == 0u) a_offset = (a_offset + 1u) & 0xFFFFu;
    else if (adjust == 2u) a_offset = (a_offset - 1u) & 0xFFFFu;
    s->snes_dma_regs[channel][2] = a_offset & 0xFFu;
    s->snes_dma_regs[channel][3] = (a_offset >> 8) & 0xFFu;
    s->snes_dma_pattern_index = (s->snes_dma_pattern_index + 1u) % pattern_length;
    bytes += 1u;
    if (remaining == 0u) {
      s->snes_dma_pending_mask &= ~(1u << channel);
      s->snes_dma_channel = snes_dma_first_channel(s->snes_dma_pending_mask);
      s->snes_dma_pattern_index = 0u;
      if (s->snes_dma_channel >= SUPERFRIENDO_SNES_DMA_CHANNELS) {
        s->snes_dma_active = 0u;
        s->snes_dma_pending_mask = 0u;
        s->snes_dma_last_end = s->clock;
      }
    }
    if (s->snes_frame_id != frame_before || s->clock >= target) {
      *yielded = 1u;
      return 1u;
    }
  }
  return 1u;
}

/* Plan 11-01: the snapshot parts come last so every static helper above is visible. */
#include "snap.inc"

#include "sram.inc"
