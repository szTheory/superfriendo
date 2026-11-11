/*
 * sys.c - unity root of the 65C816 machine core (plan 02-01; D-01). Parts are .inc files included
 * below; this file is the only translation unit, so the purity rows judge it as one object. Header
 * rules (no libc, no heap, no mutable globals, explicit loops, scalar returns) are in sys.h.
 */
#include "sys.h"

static uint32_t snes_device_word(const xkq_core_sys *s, uint32_t addr24, uint32_t row);
static void snes_read_effect(xkq_core_sys *s, uint32_t addr24, uint64_t start);
static void snes_write(xkq_core_sys *s, uint32_t addr24, uint32_t data, uint64_t start);
static void snes_settle_events(xkq_core_sys *s, uint64_t t);
static uint32_t snes_write_state(const xkq_core_sys *s, uint8_t *dst, uint32_t cap);

#include "sched.inc"

#include "bus.inc"

void xkq_core_sys_init(xkq_core_sys *s) {
  uint32_t i;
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
  s->memsel = 0u;
  s->hold_owner = XKQ_HOLD_NONE;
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
  s->fault = 0u;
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
  for (i = 0u; i < XKQ_TRACE_RECORDS; i++) {
    s->trace[i].t_start = 0u;
    s->trace[i].w0 = 0u;
    s->trace[i].w1 = 0u;
    s->trace[i].cost = 0u;
    s->trace[i].stall = 0u;
  }
  for (i = 0u; i < XKQ_WRAM_BYTES; i++) s->wram[i] = 0u;
}

uint32_t xkq_core_debug_set_flat(xkq_core_sys *s, uint32_t tail_bytes) {
  if (tail_bytes < XKQ_FLAT_BYTES || s->accesses != 0u || s->snes_enabled != 0u) return 1u;
  s->flat_mode = 1u;
  s->flat_bytes = XKQ_FLAT_BYTES;
  return 0u;
}

void xkq_core_debug_set_latch(xkq_core_sys *s, uint32_t owner, uint32_t value) {
  uint32_t v = value & 0xFFu;
  if (owner == XKQ_LATCH_CPU) s->latch_cpu = v;
  else if (owner == XKQ_LATCH_PPU1) s->latch_ppu1 = v;
  else if (owner == XKQ_LATCH_PPU2) s->latch_ppu2 = v;
  else if (owner == XKQ_LATCH_CPUINT) s->latch_cpuint = v;
}

void xkq_core_debug_trace_mark(xkq_core_sys *s) {
  s->trace_mark = s->trace_count;
}

#include "power_on.inc"

#include "cpu_tables.inc"

#include "cpu_modes.inc"

#include "cpu_exec.inc"

#include "cpu_special.inc"

static const char k_empty_name[1] = {0};

uint32_t xkq_core_cpu_opinfo(uint32_t op) {
  uint32_t i = op & 0xFFu;
  return (uint32_t)k_op_mnemonic[i] | ((uint32_t)k_op_mode[i] << 8) | ((uint32_t)k_op_bytes[i] << 16) |
         ((uint32_t)k_op_cycles[i] << 20) | ((uint32_t)k_op_class[i] << 25) | ((uint32_t)k_op_width[i] << 28);
}

const char *xkq_core_cpu_mnemonic_name(uint32_t id) {
  if (id >= 92u) return k_empty_name;
  return k_mn_names[id];
}

const char *xkq_core_cpu_mode_name(uint32_t id) {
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

const char *xkq_core_snes_validate(const uint8_t *rom, uint32_t byte_count) {
  uint32_t size;
  uint32_t mode;
  uint32_t region;
  uint32_t rom_size;
  uint32_t reset;
  uint32_t complement;
  uint32_t checksum;
  uint64_t declared_bytes;
  if (rom == (const uint8_t *)0) return "snes.null-content";
  if (byte_count < XKQ_SNES_ROM_MIN_BYTES) return "snes.size-too-small";
  if (byte_count > XKQ_SNES_ROM_MAX_BYTES) return "snes.size-over-cap";
  for (size = XKQ_SNES_ROM_MIN_BYTES; size <= XKQ_SNES_ROM_MAX_BYTES; size <<= 1u) {
    if (byte_count == size + 512u) return "snes.copier-prefix";
  }
  if ((byte_count & (byte_count - 1u)) != 0u) return "snes.size-not-power-of-two";
  if (0x7FC0u > byte_count || byte_count - 0x7FC0u < 0x40u) return "snes.header-truncated";
  if (byte_count >= 0x10000u && snes_header_looks_lorom(rom, byte_count, 0x7FC0u) != 0u &&
      snes_header_looks_lorom(rom, byte_count, 0xFFC0u) != 0u)
    return "snes.header-ambiguous";

  mode = rom[0x7FD5u];
  if (mode != 0x20u && mode != 0x30u) {
    if (mode == 0x21u || mode == 0x25u || mode == 0x31u || mode == 0x35u) return "snes.mapping-unsupported";
    return "snes.header-missing";
  }
  if (rom[0x7FD6u] != 0u) return "snes.cartridge-unsupported";
  if (rom[0x7FD8u] != 0u) return "snes.sram-unsupported";
  region = rom[0x7FD9u];
  if (region == 0xFFu) return "snes.region-ambiguous";
  /* Destination is accepted as explicit input policy; it does not identify the console's hardware region. */
  if (region > 1u) return "snes.region-not-ntsc";

  reset = snes_word_le(rom, 0x7FFCu);
  if (reset < 0x8000u) return "snes.reset-vector-invalid";
  complement = snes_word_le(rom, 0x7FDCu);
  checksum = snes_word_le(rom, 0x7FDEu);
  if ((checksum ^ complement) != 0xFFFFu || checksum == 0u || checksum == 0xFFFFu) return "snes.checksum-invalid";
  rom_size = rom[0x7FD7u];
  if (rom_size > 12u) return "snes.declared-size-invalid";
  declared_bytes = (uint64_t)1u << (rom_size + 10u);
  if (declared_bytes != (uint64_t)byte_count) return "snes.declared-size-mismatch";
  return (const char *)0;
}

const char *xkq_core_snes_power_on(xkq_core_snes *snes, uint64_t power_value, const uint8_t *rom, uint32_t byte_count) {
  const char *refusal;
  if (snes == (xkq_core_snes *)0) return "snes.null-envelope";
  refusal = xkq_core_snes_validate(rom, byte_count);
  if (refusal != (const char *)0) return refusal;
  xkq_core_sys_power_on(&snes->state, power_value);
  snes->rom.bytes = rom;
  snes->rom.byte_count = byte_count;
  snes->state.snes_enabled = 1u;
  return (const char *)0;
}

static void snes_read_effect(xkq_core_sys *s, uint32_t addr24, uint64_t start) {
  /* Device reads share the existing timeline boundary; this slice has no read-to-clear registers yet. */
  sched_access_start(s, addr24, start);
}

static void snes_write(xkq_core_sys *s, uint32_t addr24, uint32_t data, uint64_t start) {
  uint32_t a = addr24 & 0xFFFFFFu;
  uint32_t row = bus_row(a);
  uint32_t dev = k_row_dev[row];
  uint32_t rom_offset;
  uint32_t probe_off;
  sched_access_start(s, a, start);
  rom_offset = bus_snes_rom_offset(s, a);
  if (rom_offset != 0xFFFFFFFFu) return; /* cartridge ROM is immutable */
  probe_off = sched_probe_offset(s, a);
  if (probe_off < 16u) return; /* the diagnostic probe is not part of this cartridge profile */
  if (dev == BUS_DEV_WRAM_MIRROR) s->wram[a & 0x1FFFu] = (uint8_t)data;
  else if (dev == BUS_DEV_WRAM) s->wram[(((a >> 16) & 1u) << 16) | (a & 0xFFFFu)] = (uint8_t)data;
  else if (dev == BUS_DEV_IOREG && (a & 0xFFFFu) == 0x420Du) s->memsel = data & 1u;
}

static void snes_settle_events(xkq_core_sys *s, uint64_t t) {
  /* No SNES devices own scheduled events in this ROM-only tracer; later slices extend this same seam. */
  (void)s;
  (void)t;
}

static uint32_t snes_device_word(const xkq_core_sys *s, uint32_t addr24, uint32_t row) {
  uint32_t a = addr24 & 0xFFFFFFu;
  uint32_t rom_word = bus_snes_rom_word(s, a);
  if ((rom_word & 0x10000u) != 0u) return rom_word & 0xFFFFu;
  if (row == 0u) return (uint32_t)s->wram[a & 0x1FFFu] | 0xFF00u;
  if (row == 10u) return (uint32_t)s->wram[(((a >> 16) & 1u) << 16) | (a & 0xFFFFu)] | 0xFF00u;
  return 0u;
}

static uint32_t snes_write_state(const xkq_core_sys *s, uint8_t *dst, uint32_t cap) {
  uint32_t i;
  if (s->snes_enabled == 0u || cap < XKQ_SNES_STATE_EXTENSION_BYTES) return 0u;
  for (i = 0u; i < XKQ_SNES_STATE_EXTENSION_BYTES; i++) dst[i] = 0u;
  dst[0] = (uint8_t)s->snes_enabled;
  return XKQ_SNES_STATE_EXTENSION_BYTES;
}
