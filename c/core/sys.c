/*
 * sys.c - unity root of the 65C816 machine core (plan 02-01; D-01). Parts are .inc files included
 * below; this file is the only translation unit, so the purity rows judge it as one object. Header
 * rules (no libc, no heap, no mutable globals, explicit loops, scalar returns) are in sys.h.
 */
#include "sys.h"

static uint32_t snes_device_word(const xkq_core_sys *s, uint32_t addr24, uint32_t row);
static void snes_read_effect(xkq_core_sys *s, uint32_t addr24, uint64_t start);
static void snes_after_access(xkq_core_sys *s);
static void snes_write(xkq_core_sys *s, uint32_t addr24, uint32_t data, uint64_t start);
static void snes_settle_events(xkq_core_sys *s, uint64_t t);
static uint32_t snes_events_preflight(const xkq_core_sys *s, uint64_t t);
static void snes_init_beam(xkq_core_sys *s);
static uint32_t snes_next_frame_clock(const xkq_core_sys *s, uint64_t *out);
static uint32_t snes_write_state(const xkq_core_sys *s, uint8_t *dst, uint32_t cap);
static uint32_t snes_ppu_vram_supported(const xkq_core_sys *s);
static void snes_ppu_increment_vram(xkq_core_sys *s);
static void snes_ppu_write(xkq_core_sys *s, uint32_t reg, uint32_t data);
static uint32_t snes_ppu_bg1_color(const xkq_core_sys *s, uint32_t x, uint32_t y);
static void snes_render_frame(xkq_core_sys *s);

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
  for (i = 0u; i < XKQ_SNES_FRAME_BYTES; i++) s->snes_framebuffer[i] = 0u;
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
  for (i = 0u; i < XKQ_SNES_PPU_VRAM_BYTES; i++) s->snes_vram[i] = 0u;
  for (i = 0u; i < XKQ_SNES_PPU_CGRAM_BYTES; i++) s->snes_cgram[i] = 0u;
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
  snes_init_beam(&snes->state);
  return (const char *)0;
}

static void snes_init_beam(xkq_core_sys *s) {
  s->snes_line = (uint32_t)(s->phase0 / XKQ_SNES_LINE_CLOCKS);
  s->snes_horizontal = (uint32_t)(s->phase0 % XKQ_SNES_LINE_CLOCKS);
  s->snes_next_line_clock = (uint64_t)(XKQ_SNES_LINE_CLOCKS - s->snes_horizontal);
  s->snes_last_frame_clock = 0u;
  s->snes_frame_clock = 0u;
  s->snes_frame_time = 0u;
  s->snes_frame_id = 0u;
  s->snes_vblank = s->snes_line >= 224u ? 1u : 0u;
  s->snes_field = 0u;
  s->snes_region = XKQ_SNES_REGION_NTSC;
  s->snes_pending_frame = 0u;
}

/* Calculate the next line-261-to-0 wrap without an overflowing intermediate. */
static uint32_t snes_next_frame_clock(const xkq_core_sys *s, uint64_t *out) {
  if (s->snes_line >= XKQ_SNES_LINES_PER_FIELD) return 0u;
  uint64_t lines = (uint64_t)(XKQ_SNES_LINES_PER_FIELD - s->snes_line);
  uint64_t extra = (lines - 1u) * (uint64_t)XKQ_SNES_LINE_CLOCKS;
  if (s->snes_next_line_clock > UINT64_MAX - extra) return 0u;
  *out = s->snes_next_line_clock + extra;
  return 1u;
}

static uint32_t snes_events_preflight(const xkq_core_sys *s, uint64_t t) {
  uint64_t next = s->snes_next_line_clock;
  uint64_t count;
  uint64_t advance;
  uint64_t wraps = 0u;
  uint32_t line = s->snes_line;
  uint32_t i;
  if (line >= XKQ_SNES_LINES_PER_FIELD || s->snes_horizontal >= XKQ_SNES_LINE_CLOCKS ||
      s->snes_vblank > 1u || s->snes_pending_frame > 1u || s->snes_event_cursor > t ||
      s->snes_nmi_status > 1u || s->snes_irq_status > 1u || s->snes_ack_pending > 2u ||
      s->snes_h_timer > 0x1FFu || s->snes_v_timer > 0x1FFu) return 0u;
  if (next > t) return 1u;
  count = (t - next) / (uint64_t)XKQ_SNES_LINE_CLOCKS + 1u;
  if (count > (uint64_t)XKQ_SNES_EVENT_CATCHUP_MAX) return 0u;
  advance = count * (uint64_t)XKQ_SNES_LINE_CLOCKS;
  if (next > UINT64_MAX - advance) return 0u;
  for (i = 0u; i < (uint32_t)count; i++) {
    uint64_t event_clock = next + (uint64_t)i * (uint64_t)XKQ_SNES_LINE_CLOCKS;
    line += 1u;
    if (line == XKQ_SNES_LINES_PER_FIELD) line = 0u;
    if (line == 0u) {
      if (event_clock < s->snes_last_frame_clock) return 0u;
      wraps += 1u;
    }
  }
  return wraps <= UINT64_MAX - s->snes_frame_id ? 1u : 0u;
}

static uint32_t snes_ppu_vram_supported(const xkq_core_sys *s) {
  /* VMAIN address-remapping modes are deliberately outside this narrow mode-0 model. */
  return (s->snes_ppu_vmain & 0x0Cu) == 0u ? 1u : 0u;
}

static void snes_ppu_increment_vram(xkq_core_sys *s) {
  uint32_t selector = s->snes_ppu_vmain & 3u;
  uint32_t step = selector == 0u ? 1u : (selector == 1u ? 32u : 128u);
  s->snes_ppu_vram_addr = (s->snes_ppu_vram_addr + step) & 0x7FFFu;
}

static void snes_ppu_write(xkq_core_sys *s, uint32_t reg, uint32_t data) {
  uint32_t d = data & 0xFFu;
  if (reg == 0x2100u) s->snes_ppu_inidisp = d & 0x8Fu;
  else if (reg == 0x2105u) s->snes_ppu_bgmode = d;
  else if (reg == 0x2107u) s->snes_ppu_bg1sc = d;
  else if (reg == 0x210Bu) s->snes_ppu_bg12nba = d;
  else if (reg == 0x2115u) s->snes_ppu_vmain = d;
  else if (reg == 0x2116u) s->snes_ppu_vram_addr = (s->snes_ppu_vram_addr & 0x7F00u) | d;
  else if (reg == 0x2117u) s->snes_ppu_vram_addr = ((d & 0x7Fu) << 8) | (s->snes_ppu_vram_addr & 0xFFu);
  else if (reg == 0x2118u || reg == 0x2119u) {
    if (snes_ppu_vram_supported(s) != 0u) {
      uint32_t byte_addr = ((s->snes_ppu_vram_addr << 1) | (reg == 0x2119u ? 1u : 0u)) &
                           (XKQ_SNES_PPU_VRAM_BYTES - 1u);
      s->snes_vram[byte_addr] = (uint8_t)d;
      if (((s->snes_ppu_vmain & 0x80u) == 0u && reg == 0x2118u) ||
          ((s->snes_ppu_vmain & 0x80u) != 0u && reg == 0x2119u))
        snes_ppu_increment_vram(s);
    }
  } else if (reg == 0x2121u) {
    s->snes_ppu_cgram_addr = d;
    s->snes_ppu_cgram_latch = 0u;
    s->snes_ppu_cgram_write_high = 0u;
    s->snes_ppu_cgram_read_high = 0u;
  } else if (reg == 0x2122u) {
    uint32_t byte_addr = (s->snes_ppu_cgram_addr & 0xFFu) * 2u;
    if (s->snes_ppu_cgram_write_high == 0u) {
      s->snes_ppu_cgram_latch = d;
      s->snes_cgram[byte_addr] = (uint8_t)d;
      s->snes_ppu_cgram_write_high = 1u;
    } else {
      s->snes_cgram[byte_addr + 1u] = (uint8_t)(d & 0x7Fu);
      s->snes_ppu_cgram_write_high = 0u;
      s->snes_ppu_cgram_addr = (s->snes_ppu_cgram_addr + 1u) & 0xFFu;
    }
  } else if (reg == 0x212Cu) s->snes_ppu_tm = d;
}

/* This path models one 32x32, 8x8-tile, 2bpp mode-0 BG1 with no scroll or other layers. */
static uint32_t snes_ppu_bg1_color(const xkq_core_sys *s, uint32_t x, uint32_t y) {
  uint32_t map_word;
  uint32_t map_byte;
  uint32_t entry;
  uint32_t tile;
  uint32_t palette;
  uint32_t row;
  uint32_t col;
  uint32_t tile_byte;
  uint32_t bit;
  uint32_t pixel;
  uint32_t color_index;
  if ((s->snes_ppu_bgmode & 7u) != 0u || (s->snes_ppu_bgmode & 0x10u) != 0u ||
      (s->snes_ppu_bg1sc & 3u) != 0u || (s->snes_ppu_tm & 1u) == 0u)
    return (uint32_t)s->snes_cgram[0] | ((uint32_t)(s->snes_cgram[1] & 0x7Fu) << 8);
  map_word = ((s->snes_ppu_bg1sc & 0xFCu) << 8) + ((y >> 3) * 32u) + (x >> 3);
  map_byte = (map_word << 1) & (XKQ_SNES_PPU_VRAM_BYTES - 1u);
  entry = (uint32_t)s->snes_vram[map_byte] | ((uint32_t)s->snes_vram[(map_byte + 1u) & (XKQ_SNES_PPU_VRAM_BYTES - 1u)] << 8);
  tile = entry & 0x03FFu;
  palette = (entry >> 10) & 7u;
  row = y & 7u;
  col = x & 7u;
  if ((entry & 0x8000u) != 0u) row = 7u - row;
  if ((entry & 0x4000u) != 0u) col = 7u - col;
  tile_byte = (((s->snes_ppu_bg12nba & 0x0Fu) << 13) + tile * 16u + row * 2u) &
              (XKQ_SNES_PPU_VRAM_BYTES - 1u);
  bit = 7u - col;
  pixel = ((s->snes_vram[tile_byte] >> bit) & 1u) |
          (((s->snes_vram[(tile_byte + 1u) & (XKQ_SNES_PPU_VRAM_BYTES - 1u)] >> bit) & 1u) << 1);
  color_index = pixel == 0u ? 0u : palette * 4u + pixel;
  color_index = (color_index & 0xFFu) * 2u;
  return (uint32_t)s->snes_cgram[color_index] | ((uint32_t)(s->snes_cgram[color_index + 1u] & 0x7Fu) << 8);
}

/* C3 snapshot cadence and floor-scaled 5-bit brightness are deterministic model rules, not hardware claims. */
static void snes_render_frame(xkq_core_sys *s) {
  uint32_t y;
  uint32_t brightness = s->snes_ppu_inidisp & 0x0Fu;
  for (y = 0u; y < XKQ_SNES_VISIBLE_HEIGHT; y++) {
    uint32_t x;
    for (x = 0u; x < XKQ_SNES_VISIBLE_WIDTH; x++) {
      uint32_t color = 0u;
      uint32_t offset = (y * XKQ_SNES_VISIBLE_WIDTH + x) * 2u;
      if ((s->snes_ppu_inidisp & 0x80u) == 0u && brightness != 0u) {
        uint32_t raw = snes_ppu_bg1_color(s, x, y);
        uint32_t red = ((raw & 31u) * brightness) / 15u;
        uint32_t green = (((raw >> 5) & 31u) * brightness) / 15u;
        uint32_t blue = (((raw >> 10) & 31u) * brightness) / 15u;
        color = red | (green << 5) | (blue << 10);
      }
      s->snes_framebuffer[offset] = (uint8_t)(color & 0xFFu);
      s->snes_framebuffer[offset + 1u] = (uint8_t)((color >> 8) & 0x7Fu);
    }
  }
}

static void snes_read_effect(xkq_core_sys *s, uint32_t addr24, uint64_t start) {
  uint32_t cost = xkq_core_bus_cost(s, addr24, XKQ_PIN_VDA);
  uint32_t reg = addr24 & 0xFFFFu;
  /* Apply candidate beam events through t_eff before the addressed device effect is observed. */
  sched_access_start(s, addr24, start);
  if (start > UINT64_MAX - cost) {
    s->fault = XKQ_FAULT_TIME_RANGE;
    return;
  }
  snes_settle_events(s, start + (uint64_t)cost);
  s->snes_ppu_read_pending = 0u;
  if (s->fault == XKQ_FAULT_NONE && bus_row(addr24) == 5u) {
    if (reg == 0x4210u) s->snes_ack_pending = 1u;
    else if (reg == 0x4211u) s->snes_ack_pending = 2u;
  } else if (s->fault == XKQ_FAULT_NONE && bus_row(addr24) == 2u) {
    if (snes_ppu_vram_supported(s) != 0u) {
      if (reg == 0x2139u && (s->snes_ppu_vmain & 0x80u) == 0u) s->snes_ppu_read_pending = 1u;
      else if (reg == 0x213Au && (s->snes_ppu_vmain & 0x80u) != 0u) s->snes_ppu_read_pending = 2u;
    }
    if (reg == 0x213Bu) s->snes_ppu_read_pending = s->snes_ppu_cgram_read_high == 0u ? 3u : 4u;
  }
}

/* The bus samples a status value during snes_read_effect, then acknowledges after merge. Peeks do
 * not enter this path and therefore leave the status latches unchanged. */
static void snes_after_access(xkq_core_sys *s) {
  if (s->snes_ack_pending == 1u) s->snes_nmi_status = 0u;
  else if (s->snes_ack_pending == 2u) {
    s->snes_irq_status = 0u;
    s->irq_assert_at = ~(uint64_t)0u;
  }
  s->snes_ack_pending = 0u;
  if (s->snes_ppu_read_pending == 1u || s->snes_ppu_read_pending == 2u) snes_ppu_increment_vram(s);
  else if (s->snes_ppu_read_pending == 3u) s->snes_ppu_cgram_read_high = 1u;
  else if (s->snes_ppu_read_pending == 4u) {
    s->snes_ppu_cgram_read_high = 0u;
    s->snes_ppu_cgram_addr = (s->snes_ppu_cgram_addr + 1u) & 0xFFu;
  }
  s->snes_ppu_read_pending = 0u;
}

static void snes_write(xkq_core_sys *s, uint32_t addr24, uint32_t data, uint64_t start) {
  uint32_t a = addr24 & 0xFFFFFFu;
  uint32_t row = bus_row(a);
  uint32_t dev = k_row_dev[row];
  uint32_t cost = xkq_core_bus_cost(s, a, XKQ_PIN_VDA);
  uint32_t rom_offset;
  uint32_t probe_off;
  sched_access_start(s, a, start);
  if (start > UINT64_MAX - cost) {
    s->fault = XKQ_FAULT_TIME_RANGE;
    return;
  }
  snes_settle_events(s, start + (uint64_t)cost);
  rom_offset = bus_snes_rom_offset(s, a);
  if (rom_offset != 0xFFFFFFFFu) return; /* cartridge ROM is immutable */
  probe_off = sched_probe_offset(s, a);
  if (probe_off < 16u) return; /* the diagnostic probe is not part of this cartridge profile */
  if (dev == BUS_DEV_WRAM_MIRROR) s->wram[a & 0x1FFFu] = (uint8_t)data;
  else if (dev == BUS_DEV_WRAM) s->wram[(((a >> 16) & 1u) << 16) | (a & 0xFFFFu)] = (uint8_t)data;
  else if (dev == BUS_DEV_PPU) snes_ppu_write(s, a & 0xFFFFu, data);
  else if (dev == BUS_DEV_IOREG) {
    uint32_t reg = a & 0xFFFFu;
    if (reg == 0x4200u) s->snes_nmitimen = data & 0xB0u;
    else if (reg == 0x4207u) s->snes_h_timer = (s->snes_h_timer & 0x100u) | data;
    else if (reg == 0x4208u) s->snes_h_timer = (s->snes_h_timer & 0xFFu) | ((data & 1u) << 8);
    else if (reg == 0x4209u) s->snes_v_timer = (s->snes_v_timer & 0x100u) | data;
    else if (reg == 0x420Au) s->snes_v_timer = (s->snes_v_timer & 0xFFu) | ((data & 1u) << 8);
    else if (reg == 0x420Du) s->memsel = data & 1u;
  }
}

/* Candidate H compare uses four master clocks per timer step. This is a project model assumption,
 * recorded in the phase ADR; it is not evidence of hardware timing accuracy. */
static uint32_t snes_timer_next(const xkq_core_sys *s, uint64_t cursor, uint64_t *out) {
  const uint64_t field = (uint64_t)XKQ_SNES_LINE_CLOCKS * XKQ_SNES_LINES_PER_FIELD;
  uint32_t h_enabled = (s->snes_nmitimen & 0x20u) != 0u;
  uint32_t v_enabled = (s->snes_nmitimen & 0x10u) != 0u;
  uint32_t h_clock = 0u;
  uint32_t line = 0u;
  uint64_t phase;
  uint64_t phase_in_line;
  uint64_t delta;
  if (h_enabled == 0u && v_enabled == 0u) return 0u;
  if (h_enabled != 0u) {
    h_clock = s->snes_h_timer * 4u;
    if (h_clock >= XKQ_SNES_LINE_CLOCKS) return 0u;
  }
  phase = ((s->phase0 % field) + (cursor % field)) % field;
  phase_in_line = phase % XKQ_SNES_LINE_CLOCKS;
  if (v_enabled != 0u) {
    line = s->snes_v_timer;
    if (line >= XKQ_SNES_LINES_PER_FIELD) return 0u;
    {
      uint64_t target_phase = (uint64_t)line * XKQ_SNES_LINE_CLOCKS + h_clock;
      delta = target_phase > phase ? target_phase - phase : field - phase + target_phase;
    }
  } else {
    delta = h_clock > phase_in_line ? h_clock - phase_in_line : XKQ_SNES_LINE_CLOCKS - phase_in_line + h_clock;
  }
  if (delta == 0u) delta = field;
  if (cursor > UINT64_MAX - delta) return 0u;
  *out = cursor + delta;
  return 1u;
}

static void snes_settle_events(xkq_core_sys *s, uint64_t t) {
  uint64_t next = s->snes_next_line_clock;
  uint64_t count;
  uint64_t advance;
  uint64_t wraps = 0u;
  uint32_t i;
  uint32_t line;
  uint32_t h0;
  uint32_t h1;
  if (s->fault != XKQ_FAULT_NONE) return;
  if (snes_events_preflight(s, t) == 0u) {
    s->fault = XKQ_FAULT_TIME_RANGE;
    return;
  }
  if (next <= t) {
    count = (t - next) / (uint64_t)XKQ_SNES_LINE_CLOCKS + 1u;
    if (count > (uint64_t)XKQ_SNES_EVENT_CATCHUP_MAX) {
      s->fault = XKQ_FAULT_TIME_RANGE;
      return;
    }
    advance = count * (uint64_t)XKQ_SNES_LINE_CLOCKS;
    if (next > UINT64_MAX - advance) {
      s->fault = XKQ_FAULT_TIME_RANGE;
      return;
    }
    line = s->snes_line;
    for (i = 0u; i < (uint32_t)count; i++) {
      line += 1u;
      if (line == XKQ_SNES_LINES_PER_FIELD) line = 0u;
      if (line == 0u) wraps += 1u;
    }
    if (wraps > UINT64_MAX - s->snes_frame_id) {
      s->fault = XKQ_FAULT_TIME_RANGE;
      return;
    }
    for (i = 0u; i < (uint32_t)count; i++) {
      uint64_t event_clock = next + (uint64_t)i * (uint64_t)XKQ_SNES_LINE_CLOCKS;
      s->snes_line += 1u;
      if (s->snes_line == XKQ_SNES_LINES_PER_FIELD) s->snes_line = 0u;
      s->snes_horizontal = 0u;
      if (s->snes_line == 224u) {
        /* Status latches at the candidate V-Blank transition before a tied timer match is applied. */
        s->snes_vblank = 1u;
        s->snes_nmi_status = 1u;
        if ((s->snes_nmitimen & 0x80u) != 0u && s->nmi_edge_at == ~(uint64_t)0u)
          xkq_core_sched_nmi(s, event_clock);
      }
      if (s->snes_line == 0u) {
        /* Stable tie order at wrap: advance the line, clear V-Blank, then publish frame metadata. */
        s->snes_vblank = 0u;
        s->snes_frame_id += 1u;
        s->snes_frame_time = event_clock - s->snes_last_frame_clock;
        s->snes_last_frame_clock = event_clock;
        s->snes_frame_clock = event_clock;
        s->snes_field = 0u;
        s->snes_pending_frame = 1u;
        snes_render_frame(s);
      }
    }
    s->snes_next_line_clock = next + advance;
  }
  {
    uint64_t timer_event = 0u;
    if (snes_timer_next(s, s->snes_event_cursor, &timer_event) != 0u && timer_event <= t) {
      s->snes_irq_status = 1u;
      if (s->irq_assert_at == ~(uint64_t)0u) xkq_core_sched_irq(s, timer_event);
    }
    s->snes_event_cursor = t;
  }
  h0 = (uint32_t)(s->phase0 % XKQ_SNES_LINE_CLOCKS);
  h1 = (uint32_t)(t % XKQ_SNES_LINE_CLOCKS);
  s->snes_horizontal = h0 + h1;
  if (s->snes_horizontal >= XKQ_SNES_LINE_CLOCKS) s->snes_horizontal -= XKQ_SNES_LINE_CLOCKS;
}

static uint32_t snes_device_word(const xkq_core_sys *s, uint32_t addr24, uint32_t row) {
  uint32_t a = addr24 & 0xFFFFFFu;
  uint32_t reg = a & 0xFFFFu;
  uint32_t rom_word = bus_snes_rom_word(s, a);
  if ((rom_word & 0x10000u) != 0u) return rom_word & 0xFFFFu;
  if (row == 0u) return (uint32_t)s->wram[a & 0x1FFFu] | 0xFF00u;
  if (row == 10u) return (uint32_t)s->wram[(((a >> 16) & 1u) << 16) | (a & 0xFFFFu)] | 0xFF00u;
  if (row == 2u) {
    if (reg == 0x2139u && snes_ppu_vram_supported(s) != 0u)
      return (uint32_t)s->snes_vram[(s->snes_ppu_vram_addr << 1) & (XKQ_SNES_PPU_VRAM_BYTES - 1u)] | 0xFF00u;
    if (reg == 0x213Au && snes_ppu_vram_supported(s) != 0u)
      return (uint32_t)s->snes_vram[((s->snes_ppu_vram_addr << 1) + 1u) & (XKQ_SNES_PPU_VRAM_BYTES - 1u)] | 0xFF00u;
    if (reg == 0x213Bu) {
      uint32_t byte_addr = (s->snes_ppu_cgram_addr & 0xFFu) * 2u + (s->snes_ppu_cgram_read_high != 0u ? 1u : 0u);
      if (s->snes_ppu_cgram_read_high != 0u) return (uint32_t)(s->snes_cgram[byte_addr] & 0x7Fu) | 0x7F00u;
      return (uint32_t)s->snes_cgram[byte_addr] | 0xFF00u;
    }
  }
  if (row == 5u) {
    if (reg == 0x4210u) return ((s->snes_nmi_status & 1u) << 7) | 0x8000u;
    if (reg == 0x4211u) return ((s->snes_irq_status & 1u) << 7) | 0x8000u;
    if (reg == 0x4212u) return ((s->snes_vblank & 1u) << 7) | 0x8000u;
  }
  return 0u;
}

static uint32_t snes_write_state(const xkq_core_sys *s, uint8_t *dst, uint32_t cap) {
  uint32_t i;
  uint32_t at = 0u;
  if (s->snes_enabled == 0u || cap < XKQ_SNES_STATE_EXTENSION_BYTES) return 0u;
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
  at = sched_put64(dst, at, s->snes_next_line_clock);
  at = sched_put64(dst, at, s->snes_last_frame_clock);
  at = sched_put64(dst, at, s->snes_frame_clock);
  at = sched_put64(dst, at, s->snes_frame_time);
  at = sched_put64(dst, at, s->snes_frame_id);
  for (i = 0u; i < XKQ_SNES_FRAME_BYTES; i++) dst[at + i] = s->snes_framebuffer[i];
  at += XKQ_SNES_FRAME_BYTES;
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
  for (i = 0u; i < XKQ_SNES_PPU_VRAM_BYTES; i++) dst[at + i] = s->snes_vram[i];
  at += XKQ_SNES_PPU_VRAM_BYTES;
  for (i = 0u; i < XKQ_SNES_PPU_CGRAM_BYTES; i++) dst[at + i] = s->snes_cgram[i];
  at += XKQ_SNES_PPU_CGRAM_BYTES;
  return at;
}
