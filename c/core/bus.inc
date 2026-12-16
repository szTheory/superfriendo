/*
 * bus.inc - the bus part of the unity translation unit c/core/sys.c (plan 02-01; D-06..D-12).
 * Not compiled on its own (the purity rows glob only .c files). Everything here is static except
 * the exported superfriendo_core_bus_* functions, and the const tables below are the only tables.
 *
 * Region table (D-09; bank classes SYS = $00-$3F and $80-$BF, CART-LOW = $40-$7D, WRAM = $7E-$7F,
 * CART-HIGH = $C0-$FF). Cost is a pure function of (address, MEMSEL, kind of cycle), never of the
 * device behind the address. Sources: the speed classes of the public memory-map pages (fast 6, slow
 * 8, extra-slow 12 master clocks). The unused part of $4000-$41FF is taken as extra-slow (two
 * sources agree, a third lists only the joypad ports); it stays listed as not tested.
 */

/* Device ids of a row. */
#define BUS_DEV_NONE 0u
#define BUS_DEV_WRAM_MIRROR 1u /* low-RAM mirror in the system banks */
#define BUS_DEV_IOREG 2u       /* $4200-$43FF: candidate interrupt/timer/status subset plus $420D */
#define BUS_DEV_WRAM 3u        /* banks $7E-$7F */
#define BUS_DEV_PPU 4u         /* narrow S0 BG1/VRAM/CGRAM register path in $2100-$21FF */

/* Cost sentinels: resolved with MEMSEL bit 0 (6 if set, else 8). MEM2-HI also needs bank >= $80. */
#define BUS_COST_MEM2_HI 254u
#define BUS_COST_MEM2 255u

#define BUS_IDLE_COST 6u
#define BUS_ROWS 12u

/* Rows 0..8 belong to the system banks (table rows 1-9), 9 CART-LOW, 10 WRAM, 11 CART-HIGH. */
static const uint16_t k_row_lo[BUS_ROWS] = {0x0000u, 0x2000u, 0x2100u, 0x2200u, 0x4000u, 0x4200u,
                                            0x4400u, 0x6000u, 0x8000u, 0x0000u, 0x0000u, 0x0000u};
static const uint16_t k_row_hi[BUS_ROWS] = {0x1FFFu, 0x20FFu, 0x21FFu, 0x3FFFu, 0x41FFu, 0x43FFu,
                                            0x5FFFu, 0x7FFFu, 0xFFFFu, 0xFFFFu, 0xFFFFu, 0xFFFFu};
static const uint8_t k_row_cost[BUS_ROWS] = {8u, 6u, 6u, 6u, 12u, 6u, 6u, 8u,
                                             BUS_COST_MEM2_HI, 8u, 8u, BUS_COST_MEM2};
static const uint8_t k_row_dev[BUS_ROWS] = {BUS_DEV_WRAM_MIRROR, BUS_DEV_NONE, BUS_DEV_PPU, BUS_DEV_NONE,
                                            BUS_DEV_NONE,        BUS_DEV_IOREG, BUS_DEV_NONE, BUS_DEV_NONE,
                                            BUS_DEV_NONE,        BUS_DEV_NONE, BUS_DEV_WRAM,  BUS_DEV_NONE};
/* The latch that supplies the undriven bits of a read of the row. Phase 3 may change a row here. */
static const uint8_t k_row_src[BUS_ROWS] = {SUPERFRIENDO_SRC_CPU, SUPERFRIENDO_SRC_CPU, SUPERFRIENDO_SRC_CPU, SUPERFRIENDO_SRC_CPU,
                                            SUPERFRIENDO_SRC_CPU, SUPERFRIENDO_SRC_CPU, SUPERFRIENDO_SRC_CPU, SUPERFRIENDO_SRC_CPU,
                                            SUPERFRIENDO_SRC_CPU, SUPERFRIENDO_SRC_CPU, SUPERFRIENDO_SRC_CPU, SUPERFRIENDO_SRC_CPU};
/* 1: a Phase 3 device owns the row; its cost is asserted, its driven mask is a placeholder (open bus). */
static const uint8_t k_row_phase3[BUS_ROWS] = {0u, 0u, 1u, 0u, 1u, 1u, 0u, 0u, 0u, 0u, 0u, 0u};

/* Index of the row an address falls in (always found: rows 8, 9, 10 and 11 cover whole banks). */
static uint32_t bus_row(uint32_t addr24) {
  uint32_t bank = (addr24 >> 16) & 0xFFu;
  uint32_t off = addr24 & 0xFFFFu;
  uint32_t i;
  if (bank >= 0xC0u) return 11u;
  if (bank >= 0x7Eu && bank <= 0x7Fu) return 10u;
  if (bank >= 0x40u && bank <= 0x7Du) return 9u;
  for (i = 0u; i < 9u; i++) {
    if (off >= k_row_lo[i] && off <= k_row_hi[i]) return i;
  }
  return 8u;
}

/* Master clocks of an access to `row` in `bank` (the cost column; MEM2 sentinels resolved). */
static uint32_t bus_row_cost(const superfriendo_core_sys *s, uint32_t row, uint32_t bank) {
  uint32_t c = k_row_cost[row];
  if (c == BUS_COST_MEM2_HI) {
    if (bank < 0x80u) return 8u;
    return (s->memsel & 1u) != 0u ? 6u : 8u;
  }
  if (c == BUS_COST_MEM2) return (s->memsel & 1u) != 0u ? 6u : 8u;
  return c;
}

/* A read that touches no device: an idle cycle, or none of VDA, VPA, VPB, and not a write. */
static uint32_t bus_is_nomem(uint32_t pins) {
  if ((pins & SUPERFRIENDO_PIN_WR) != 0u) return 0u;
  return (pins & (SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_VPA | SUPERFRIENDO_PIN_VPB)) == 0u ? 1u : 0u;
}

/* The latch byte a source selects. Sources 6 and 7 are reserved and read as 0 (fail-closed). */
static uint32_t bus_latch(const superfriendo_core_sys *s, uint32_t src) {
  if (src == SUPERFRIENDO_SRC_CPU) return s->latch_cpu & 0xFFu;
  if (src == SUPERFRIENDO_SRC_PPU1) return s->latch_ppu1 & 0xFFu;
  if (src == SUPERFRIENDO_SRC_PPU2) return s->latch_ppu2 & 0xFFu;
  if (src == SUPERFRIENDO_SRC_ONES) return 0xFFu;
  if (src == SUPERFRIENDO_SRC_CPUINT) return s->latch_cpuint & 0xFFu;
  return 0u;
}

uint32_t superfriendo_core_bus_merge(const superfriendo_core_sys *s, uint32_t dev, uint32_t src) {
  uint32_t value = dev & 0xFFu;
  uint32_t driven = (dev >> 8) & 0xFFu;
  uint32_t byte = (value & driven) | (bus_latch(s, src) & ~driven & 0xFFu);
  return byte | (driven << 8) | ((src & 7u) << 16);
}

/* The borrowed ROM view is a tail resource of superfriendo_core_snes, never part of superfriendo_core_sys. */
static const superfriendo_core_rom_view *bus_snes_rom_view(const superfriendo_core_sys *s) {
  return (const superfriendo_core_rom_view *)((const uint8_t *)s + sizeof(superfriendo_core_sys));
}

/* The cartridge block is a tail resource of superfriendo_core_snes after the ROM view, never part of superfriendo_core_sys. */
static const superfriendo_core_cart *bus_snes_cart(const superfriendo_core_sys *s) {
  return (const superfriendo_core_cart *)((const uint8_t *)s + sizeof(superfriendo_core_sys) + sizeof(superfriendo_core_rom_view));
}

/* Battery RAM window of the profile s0-ntsc-lorom-sram (convention, weakly sourced: docs/cart-map-sources.md rows 14, 15):
 * banks $70-$7D and $F0-$FF, offsets $0000-$7FFF, the same bytes in every bank, no $8000-$FFFF copy, no write protection.
 * The index masks by sram_size (a power of two, 2 KiB to 32 KiB) and again by the array size, so no value can leave the array.
 * It is asked BEFORE the ROM helper in both device paths: for LoROM the ROM helper answers the same addresses with the low-half
 * mirror. A machine with sram_size 0 answers 0xFFFFFFFF immediately. */
static uint32_t bus_snes_sram_index(const superfriendo_core_sys *s, uint32_t addr24) {
  const superfriendo_core_cart *cart = bus_snes_cart(s);
  uint32_t bank = (addr24 >> 16) & 0xFFu;
  uint32_t off = addr24 & 0xFFFFu;
  if (s->snes_enabled == 0u || cart->sram_size == 0u) return 0xFFFFFFFFu;
  if (bank < 0x70u) return 0xFFFFFFFFu;
  if (bank > 0x7Du && bank < 0xF0u) return 0xFFFFFFFFu;
  if (off >= 0x8000u) return 0xFFFFFFFFu;
  return ((off & 0x7FFFu) & (cart->sram_size - 1u)) & (SUPERFRIENDO_SNES_SRAM_MAX_BYTES - 1u);
}

/* LoROM maps 32 KiB at $8000-$FFFF in each non-WRAM bank; the ROM offset is snes_map_offset (power of two: the
 * existing mask; two-power sum: the larger block low, the smaller repeated to the next power of two). */
static uint32_t bus_snes_rom_offset(const superfriendo_core_sys *s, uint32_t addr24) {
  const superfriendo_core_rom_view *view;
  uint32_t bank = (addr24 >> 16) & 0xFFu;
  uint32_t off = addr24 & 0xFFFFu;
  uint32_t index;
  if (s->snes_enabled == 0u || bank == 0x7Eu || bank == 0x7Fu) return 0xFFFFFFFFu;
  if (off < 0x8000u && !((bank >= 0x40u && bank <= 0x7Du) || bank >= 0xC0u)) return 0xFFFFFFFFu;
  view = bus_snes_rom_view(s);
  if (view->bytes == (const uint8_t *)0 || view->byte_count < SUPERFRIENDO_SNES_ROM_MIN_BYTES ||
      view->byte_count > SUPERFRIENDO_SNES_ROM_MAX_BYTES || snes_size_shape_ok(view->byte_count) == 0u)
    return 0xFFFFFFFFu;
  if (bus_snes_cart(s)->mapping == 1u) /* HiROM selector */
    index = ((bank & 0x3Fu) << 16) | off; /* HiROM: 64 KiB banks, one expression */
  else
    index = ((bank & 0x7Fu) << 15) | (off & 0x7FFFu);
  return snes_map_offset(index, view->byte_count);
}

/* Bit 16 marks a real ROM response so the device seam can distinguish it from open bus. */
static uint32_t bus_snes_rom_word(const superfriendo_core_sys *s, uint32_t addr24) {
  const superfriendo_core_rom_view *view = bus_snes_rom_view(s);
  uint32_t offset = bus_snes_rom_offset(s, addr24);
  if (offset == 0xFFFFFFFFu) return 0u;
  return 0x10000u | (uint32_t)view->bytes[offset] | 0xFF00u;
}

/* The device word (value | driven << 8) a read of the address returns. Flat mode: always driven. */
static uint32_t bus_device_word(const superfriendo_core_sys *s, uint32_t addr24, uint32_t row) {
  uint32_t dev = k_row_dev[row];
  uint32_t probe_off;
  if (s->snes_enabled != 0u) return snes_device_word(s, addr24, row);
  if (s->flat_mode != 0u) {
    const uint8_t *mem = (const uint8_t *)(s + 1);
    return (uint32_t)mem[addr24 & 0xFFFFFFu] | 0xFF00u;
  }
  probe_off = sched_probe_offset(s, addr24);
  if (probe_off == 0u) return (s->probe_lfsr & 0xFFu) | 0xFF00u;
  if (probe_off == 1u) return ((s->probe_lfsr >> 8) & 0xFFu) | 0xFF00u;
  if (probe_off < 16u) return 0u;
  if (dev == BUS_DEV_WRAM_MIRROR) return (uint32_t)s->wram[addr24 & 0x1FFFu] | 0xFF00u;
  if (dev == BUS_DEV_WRAM) return (uint32_t)s->wram[(((addr24 >> 16) & 1u) << 16) | (addr24 & 0xFFFFu)] | 0xFF00u;
  return 0u; /* no device, or a write-only register: undriven */
}

uint32_t superfriendo_core_bus_cost(const superfriendo_core_sys *s, uint32_t addr24, uint32_t pins) {
  uint32_t a = addr24 & 0xFFFFFFu;
  if (bus_is_nomem(pins) != 0u) return BUS_IDLE_COST;
  if (s->flat_mode != 0u) return 8u;
  return bus_row_cost(s, bus_row(a), (a >> 16) & 0xFFu);
}

uint32_t superfriendo_core_bus_peek(const superfriendo_core_sys *s, uint32_t addr24) {
  uint32_t a = addr24 & 0xFFFFFFu;
  uint32_t row = bus_row(a);
  uint32_t src = SUPERFRIENDO_SRC_CPU;
  if (s->flat_mode == 0u) src = k_row_src[row];
  return superfriendo_core_bus_merge(s, bus_device_word(s, a, row), src);
}

/* Trace pins8 in the vector letter order. Bits 4-6 (e, m, x) come from the CPU's per-instruction snapshot
 * pins_emx, which is non-zero only while superfriendo_core_cpu_step runs: a bus access made outside a CPU step
 * records them as 0 (D-12, D-20). */
static uint32_t bus_pins8(const superfriendo_core_sys *s, uint32_t pins) {
  return (pins & 15u) | (s->pins_emx & 0x70u) | ((pins & SUPERFRIENDO_PIN_MLB) != 0u ? 128u : 0u);
}

static uint32_t bus_pins8_initiated(const superfriendo_core_sys *s, uint32_t pins, uint32_t initiator) {
  if (initiator == 0u) return bus_pins8(s, pins);
  return (pins & 15u) | ((pins & SUPERFRIENDO_PIN_MLB) != 0u ? 128u : 0u);
}

static uint64_t bus_fold_le(uint64_t hash, uint64_t value, uint32_t bytes) {
  uint32_t i;
  for (i = 0u; i < bytes; i++) {
    hash ^= (value >> (8u * i)) & 0xFFu;
    hash *= 0x100000001B3ull;
  }
  return hash;
}

static void bus_trace_initiated(superfriendo_core_sys *s, uint64_t t_start, uint32_t addr24, uint32_t pins, uint32_t w1,
                                uint32_t cost, uint32_t stall, uint32_t initiator) {
  uint32_t idx = (uint32_t)(s->trace_count & (SUPERFRIENDO_TRACE_RECORDS - 1u));
  uint32_t w0 = (addr24 & 0xFFFFFFu) | (bus_pins8_initiated(s, pins, initiator) << 24);
  s->trace[idx].t_start = t_start;
  s->trace[idx].w0 = w0;
  s->trace[idx].w1 = w1;
  s->trace[idx].cost = cost;
  s->trace[idx].stall = stall;
  s->trace_fold = bus_fold_le(s->trace_fold, t_start, 8u);
  s->trace_fold = bus_fold_le(s->trace_fold, w0, 4u);
  s->trace_fold = bus_fold_le(s->trace_fold, w1, 4u);
  s->trace_fold = bus_fold_le(s->trace_fold, cost, 4u);
  s->trace_fold = bus_fold_le(s->trace_fold, stall, 4u);
  s->trace_count += 1u;
  if (s->trace_count - s->trace_mark > (uint64_t)SUPERFRIENDO_TRACE_RECORDS) s->trace_overflow = 1u;
}

static void bus_trace(superfriendo_core_sys *s, uint64_t t_start, uint32_t addr24, uint32_t pins, uint32_t w1,
                      uint32_t cost, uint32_t stall) {
  bus_trace_initiated(s, t_start, addr24, pins, w1, cost, stall, 0u);
}

static void bus_trace_dma(superfriendo_core_sys *s, uint64_t t_start, uint32_t addr24, uint32_t pins, uint32_t w1,
                          uint32_t cost, uint32_t stall) {
  bus_trace_initiated(s, t_start, addr24, pins, w1, cost, stall, 1u);
}

/* Start of the next cycle: max(clock, hold_until). */
static uint64_t bus_start(const superfriendo_core_sys *s) {
  if (s->hold_until > s->clock) return s->hold_until;
  return s->clock;
}

/* Accounts the stall of a cycle starting at `start` and returns it. */
static uint32_t bus_stall(superfriendo_core_sys *s, uint64_t start) {
  uint64_t st = start - s->clock;
  s->stall_total += st;
  return (uint32_t)st;
}

/* A refused access has no value; return the unchanged CPU latch in the NOMEM shape while fault stays sticky. */
static uint32_t bus_refused_read(const superfriendo_core_sys *s) {
  return (s->latch_cpu & 0xFFu) | (SUPERFRIENDO_SRC_CPU << 16) | SUPERFRIENDO_BUS_NOMEM;
}

static uint32_t bus_read_access(superfriendo_core_sys *s, uint32_t addr24, uint32_t pins, uint32_t cost,
                                uint32_t initiator, uint64_t start_floor) {
  uint32_t a = addr24 & 0xFFFFFFu;
  uint64_t start;
  if (initiator == 0u) {
    if (sched_before_access(s, cost) == 0u) return bus_refused_read(s);
    start = bus_start(s);
  } else if (sched_before_dma_access(s, cost, start_floor, &start) == 0u) return bus_refused_read(s);
  uint32_t stall = bus_stall(s, start);
  uint32_t pack;
  uint32_t w1;
  if (s->flat_mode == 0u && bus_is_nomem(pins) == 0u) {
    if (s->snes_enabled != 0u) snes_read_effect(s, a, start, cost);
    else sched_access_start(s, a, start);
  }
  if (bus_is_nomem(pins) != 0u) {
    /* no device is touched, the latch is unchanged: the CPU sees its own latch, undriven */
    pack = (s->latch_cpu & 0xFFu) | (((uint32_t)SUPERFRIENDO_SRC_CPU) << 16) | SUPERFRIENDO_BUS_NOMEM;
    w1 = 0u;
  } else {
    uint32_t row = bus_row(a);
    uint32_t src = SUPERFRIENDO_SRC_CPU;
    if (s->flat_mode == 0u) src = k_row_src[row];
    pack = superfriendo_core_bus_merge(s, bus_device_word(s, a, row), src);
    s->latch_cpu = pack & 0xFFu;
    w1 = (pack & 0xFFu) | 0x100u | (SUPERFRIENDO_BUS_DRIVEN(pack) << 16) | (SUPERFRIENDO_BUS_SRC(pack) << 24);
  }
  s->clock = start + (uint64_t)cost;
  s->accesses += 1u;
  if (initiator == 0u) {
    bus_trace(s, start, a, pins & ~SUPERFRIENDO_PIN_WR, w1, cost, stall);
  } else {
    bus_trace_dma(s, start, a, pins & ~SUPERFRIENDO_PIN_WR, w1, cost, stall);
  }
  sched_after_access(s);
  return pack;
}

uint32_t superfriendo_core_bus_read(superfriendo_core_sys *s, uint32_t addr24, uint32_t pins) {
  uint32_t a = addr24 & 0xFFFFFFu;
  return bus_read_access(s, a, pins, superfriendo_core_bus_cost(s, a, pins), 0u, 0u);
}

static uint32_t bus_dma_read(superfriendo_core_sys *s, uint32_t addr24, uint32_t cost, uint64_t start_floor) {
  return bus_read_access(s, addr24, SUPERFRIENDO_PIN_VDA, cost, 1u, start_floor);
}

static void bus_write_access(superfriendo_core_sys *s, uint32_t addr24, uint32_t data, uint32_t pins,
                             uint32_t cost, uint32_t initiator, uint64_t start_floor) {
  uint32_t a = addr24 & 0xFFFFFFu;
  uint32_t d = data & 0xFFu;
  uint64_t start;
  if (initiator == 0u) {
    if (sched_before_access(s, cost) == 0u) return;
    start = bus_start(s);
  } else if (sched_before_dma_access(s, cost, start_floor, &start) == 0u) return;
  uint32_t stall = bus_stall(s, start);
  if (s->flat_mode != 0u) {
    uint8_t *mem = (uint8_t *)(s + 1);
    mem[a] = (uint8_t)d;
  } else if (s->snes_enabled != 0u) {
    snes_write(s, a, d, start, cost);
  } else {
    uint32_t row = bus_row(a);
    uint32_t dev = k_row_dev[row];
    uint32_t probe_off = sched_probe_offset(s, a);
    sched_access_start(s, a, start);
    if (probe_off < 16u) {
      if (probe_off == 0u) s->probe_div = d == 0u ? 1u : d;
    } else if (dev == BUS_DEV_WRAM_MIRROR) {
      s->wram[a & 0x1FFFu] = (uint8_t)d;
    } else if (dev == BUS_DEV_WRAM) {
      s->wram[(((a >> 16) & 1u) << 16) | (a & 0xFFFFu)] = (uint8_t)d;
    } else if (dev == BUS_DEV_IOREG && (a & 0xFFFFu) == 0x420Du) {
      s->memsel = d & 1u; /* effective from the next access */
    }
  }
  s->latch_cpu = d;
  s->clock = start + (uint64_t)cost;
  s->accesses += 1u;
  if (initiator == 0u) bus_trace(s, start, a, pins | SUPERFRIENDO_PIN_WR, d | 0x100u | (0xFFu << 16), cost, stall);
  else bus_trace_dma(s, start, a, pins | SUPERFRIENDO_PIN_WR, d | 0x100u | (0xFFu << 16), cost, stall);
  sched_after_access(s);
}

void superfriendo_core_bus_write(superfriendo_core_sys *s, uint32_t addr24, uint32_t data, uint32_t pins) {
  uint32_t a = addr24 & 0xFFFFFFu;
  bus_write_access(s, a, data, pins, superfriendo_core_bus_cost(s, a, pins | SUPERFRIENDO_PIN_WR), 0u, 0u);
}

static void bus_dma_write(superfriendo_core_sys *s, uint32_t addr24, uint32_t data, uint32_t cost,
                          uint64_t start_floor) {
  bus_write_access(s, addr24, data, SUPERFRIENDO_PIN_VDA, cost, 1u, start_floor);
}

void superfriendo_core_bus_idle(superfriendo_core_sys *s, uint32_t addr24) {
  if (sched_before_access(s, BUS_IDLE_COST) == 0u) return;
  uint64_t start = bus_start(s);
  uint32_t stall = bus_stall(s, start);
  uint32_t a = addr24 == SUPERFRIENDO_BUS_NO_ADDR ? 0xFFFFFFu : (addr24 & 0xFFFFFFu);
  s->clock = start + (uint64_t)BUS_IDLE_COST;
  s->accesses += 1u;
  bus_trace(s, start, a, 0u, 0u, BUS_IDLE_COST, stall);
  sched_after_access(s);
}

uint32_t superfriendo_core_bus_hold(superfriendo_core_sys *s, uint32_t owner, uint64_t until) {
  uint64_t stall;
  if (s->fault != SUPERFRIENDO_FAULT_NONE) return SUPERFRIENDO_REQUEST_REFUSED;
  if (until <= s->clock || until <= s->hold_until) return SUPERFRIENDO_REQUEST_OK;
  if (s->clock > SUPERFRIENDO_CLOCK_MAX - SUPERFRIENDO_ACCESS_MAX || until > SUPERFRIENDO_CLOCK_MAX - SUPERFRIENDO_ACCESS_MAX) return SUPERFRIENDO_REQUEST_REFUSED;
  stall = until - s->clock;
  if (stall > SUPERFRIENDO_STALL_MAX) return SUPERFRIENDO_REQUEST_REFUSED;
  if (until > s->clock && until > s->hold_until) {
    s->hold_until = until;
    s->hold_owner = owner;
  }
  return SUPERFRIENDO_REQUEST_OK;
}
