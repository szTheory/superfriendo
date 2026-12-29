/*
 * spc700.c - the SPC700 instruction core (plan 07-02). Written from the documented instruction set; see
 * spc700.h for the purity rules. Memory goes through rd/wr only, so plan 07-03 can put the APU map behind them.
 */
#include "spc700.h"

#define F_C SUPERFRIENDO_SPC700_PSW_C
#define F_Z SUPERFRIENDO_SPC700_PSW_Z
#define F_I SUPERFRIENDO_SPC700_PSW_I
#define F_H SUPERFRIENDO_SPC700_PSW_H
#define F_B SUPERFRIENDO_SPC700_PSW_B
#define F_P SUPERFRIENDO_SPC700_PSW_P
#define F_V SUPERFRIENDO_SPC700_PSW_V
#define F_N SUPERFRIENDO_SPC700_PSW_N

/* Documented base cycle counts; a taken branch adds 2 (applied where the branch is taken). */
static const uint8_t spc_cycles[256] = {
  2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 4, 6, 8,
  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 6, 5, 2, 2, 4, 6,
  2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 4, 5, 2,
  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 6, 5, 2, 2, 3, 8,
  2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 4, 6, 6,
  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 4, 5, 2, 2, 4, 3,
  2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 4, 5, 5,
  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 3, 6,
  2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 2, 4, 5,
  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 12, 5,
  3, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 2, 4, 4,
  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 3, 4,
  3, 8, 4, 5, 4, 5, 4, 7, 2, 5, 6, 4, 5, 2, 4, 9,
  2, 8, 4, 5, 5, 6, 6, 7, 4, 5, 5, 5, 2, 2, 6, 3,
  2, 8, 4, 5, 3, 4, 3, 6, 2, 4, 5, 3, 4, 3, 4, 3,
  2, 8, 4, 5, 4, 5, 5, 6, 3, 4, 5, 4, 2, 2, 4, 3
};

/*
 * The boot ROM: an original routine written from the documented upload protocol only (docs/apu/ipl-clean-room.md);
 * no Nintendo bytes were consulted or copied. Reset vector at $FFFE points to $FFC0. The order of the opening (clear
 * upward, then stack, then ready signal) and its register use are this project's own choices.
 */
static const uint8_t spc_boot_rom[64] = {
  0xE8, 0x00, 0xCD, 0x00, 0x8D, 0xF0, 0xAF, 0xFE, 0xFD, 0xCD, 0xEF, 0xBD, 0xE8, 0xAA, 0x8D, 0xBB,
  0xDA, 0xF4, 0xE8, 0xCC, 0x2E, 0xF4, 0xFD, 0xBA, 0xF6, 0xDA, 0x00, 0xE4, 0xF4, 0xF8, 0xF5, 0xC4,
  0xF4, 0xD0, 0x03, 0x1F, 0x00, 0x00, 0x8D, 0x00, 0x64, 0xF4, 0xF0, 0xFC, 0x7E, 0xF4, 0xD0, 0xE7,
  0xE4, 0xF5, 0xD7, 0x00, 0xDD, 0xC4, 0xF4, 0xFC, 0xD0, 0xEE, 0xAB, 0x01, 0x2F, 0xEA, 0xC0, 0xFF
};

static uint8_t io_read(superfriendo_core_spc700 *s, uint32_t reg) {
  uint8_t v;
  switch (reg) {
    case 0x2: return s->dsp_addr;
    case 0x3: return s->dsp_reg[s->dsp_addr & 0x7Fu];
    case 0x4: case 0x5: case 0x6: case 0x7: return s->in[reg - 4u];
    case 0x8: case 0x9: return s->ram[0xF0u + reg];
    case 0xD: case 0xE: case 0xF:
      v = s->timer_out[reg - 0xDu];
      s->timer_out[reg - 0xDu] = 0;
      return v;
    default: return 0; /* $F0, $F1, $FA-$FC: write-only, modelled as 0 */
  }
}

static void io_write(superfriendo_core_spc700 *s, uint32_t reg, uint8_t v) {
  uint32_t i;
  switch (reg) {
    case 0x0: s->test = v; break;
    case 0x1:
      if (v & 0x10u) { s->in[0] = 0; s->in[1] = 0; }
      if (v & 0x20u) { s->in[2] = 0; s->in[3] = 0; }
      for (i = 0; i < 3u; i++)
        if ((v & (1u << i)) && !(s->ctl & (1u << i))) { /* a 0 to 1 transition restarts the stage-2 and output counters */
          s->timer_stage[i] = 0;
          s->timer_out[i] = 0;
        }
      s->ctl = (uint8_t)(v & 0x87u);
      break;
    case 0x2: s->dsp_addr = v; break;
    case 0x3:
      if (!(s->dsp_addr & 0x80u)) {
        s->dsp_reg[s->dsp_addr] = v;
        s->dsp_wr_flag = 1;
        s->dsp_wr_addr = s->dsp_addr;
        s->dsp_wr_val = v;
      }
      break;
    case 0x4: case 0x5: case 0x6: case 0x7: s->out[reg - 4u] = v; break;
    case 0x8: case 0x9: s->ram[0xF0u + reg] = v; break;
    case 0xA: case 0xB: case 0xC: s->timer_target[reg - 0xAu] = v; break;
    default: break; /* $FD-$FF are read-only */
  }
}

static uint8_t rd(superfriendo_core_spc700 *s, uint16_t addr) {
  if (s->flat) return s->ram[addr];
  if (addr >= 0xF0u && addr <= 0xFFu) return io_read(s, (uint32_t)(addr - 0xF0u));
  if (addr >= SUPERFRIENDO_SPC700_ROM_BASE && (s->ctl & 0x80u)) return spc_boot_rom[addr - SUPERFRIENDO_SPC700_ROM_BASE];
  return s->ram[addr];
}

static void wr(superfriendo_core_spc700 *s, uint16_t addr, uint8_t v) {
  if (s->flat) { s->ram[addr] = v; return; }
  if (addr >= 0xF0u && addr <= 0xFFu) { io_write(s, (uint32_t)(addr - 0xF0u), v); return; }
  s->ram[addr] = v;
}

static void timers_tick(superfriendo_core_spc700 *s, uint32_t cyc) {
  uint32_t i, period;
  for (i = 0; i < 3u; i++) {
    period = (i == 2u) ? 16u : 128u;
    s->timer_div[i] = (uint16_t)(s->timer_div[i] + cyc);
    while (s->timer_div[i] >= period) {
      s->timer_div[i] = (uint16_t)(s->timer_div[i] - period);
      if (s->ctl & (1u << i)) {
        s->timer_stage[i] = (uint8_t)(s->timer_stage[i] + 1u);
        if (s->timer_stage[i] == s->timer_target[i]) { /* a target of 0 matches the wrap after 256 ticks */
          s->timer_stage[i] = 0;
          s->timer_out[i] = (uint8_t)((s->timer_out[i] + 1u) & 0xFu);
        }
      }
    }
  }
}

static uint8_t fetch(superfriendo_core_spc700 *s) {
  uint8_t v = rd(s, s->pc);
  s->pc = (uint16_t)(s->pc + 1u);
  return v;
}

static uint16_t fetch16(superfriendo_core_spc700 *s) {
  uint16_t lo = fetch(s);
  uint16_t hi = fetch(s);
  return (uint16_t)(lo | (hi << 8));
}

/* The direct page is $0000 or $0100 (PSW.P); an index wraps inside the page. */
static uint16_t dp(superfriendo_core_spc700 *s, uint8_t d) {
  return (uint16_t)(((s->psw & F_P) ? 0x100u : 0u) + d);
}

static uint16_t dp_ptr(superfriendo_core_spc700 *s, uint8_t d) {
  uint16_t lo = rd(s, dp(s, d));
  uint16_t hi = rd(s, dp(s, (uint8_t)(d + 1u)));
  return (uint16_t)(lo | (hi << 8));
}

static void set_nz(superfriendo_core_spc700 *s, uint8_t v) {
  s->psw = (uint8_t)(s->psw & ~(F_N | F_Z));
  if (v & 0x80u) s->psw |= F_N;
  if (v == 0) s->psw |= F_Z;
}

static void set_nz16(superfriendo_core_spc700 *s, uint32_t v) {
  s->psw = (uint8_t)(s->psw & ~(F_N | F_Z));
  if (v & 0x8000u) s->psw |= F_N;
  if ((v & 0xFFFFu) == 0) s->psw |= F_Z;
}

static void set_flag(superfriendo_core_spc700 *s, uint8_t f, uint32_t on) {
  if (on) s->psw |= f; else s->psw = (uint8_t)(s->psw & ~f);
}

static void push(superfriendo_core_spc700 *s, uint8_t v) {
  wr(s, (uint16_t)(0x100u + s->sp), v);
  s->sp = (uint8_t)(s->sp - 1u);
}

static uint8_t pop(superfriendo_core_spc700 *s) {
  s->sp = (uint8_t)(s->sp + 1u);
  return rd(s, (uint16_t)(0x100u + s->sp));
}

static uint8_t adc8(superfriendo_core_spc700 *s, uint8_t a, uint8_t b) {
  uint32_t c = (s->psw & F_C) ? 1u : 0u;
  uint32_t r = (uint32_t)a + b + c;
  set_flag(s, F_C, r > 0xFFu);
  set_flag(s, F_H, ((uint32_t)(a & 0xFu) + (b & 0xFu) + c) > 0xFu);
  set_flag(s, F_V, (~((uint32_t)a ^ b) & ((uint32_t)a ^ r) & 0x80u) != 0);
  set_nz(s, (uint8_t)r);
  return (uint8_t)r;
}

/* family: 0 OR, 1 AND, 2 EOR, 3 CMP, 4 ADC, 5 SBC. Returns the value to write (CMP writes nothing). */
static uint8_t alu(superfriendo_core_spc700 *s, uint32_t family, uint8_t a, uint8_t b) {
  uint8_t r;
  switch (family) {
    case 0: r = (uint8_t)(a | b); set_nz(s, r); return r;
    case 1: r = (uint8_t)(a & b); set_nz(s, r); return r;
    case 2: r = (uint8_t)(a ^ b); set_nz(s, r); return r;
    case 3:
      set_flag(s, F_C, a >= b);
      set_nz(s, (uint8_t)(a - b));
      return a;
    case 4: return adc8(s, a, b);
    default: return adc8(s, a, (uint8_t)~b);
  }
}

static void cmp8(superfriendo_core_spc700 *s, uint8_t a, uint8_t b) {
  set_flag(s, F_C, a >= b);
  set_nz(s, (uint8_t)(a - b));
}

/* kind: 0 ASL, 1 ROL, 2 LSR, 3 ROR, 4 DEC, 5 INC. */
static uint8_t rmw(superfriendo_core_spc700 *s, uint32_t kind, uint8_t v) {
  uint8_t r;
  uint32_t cin = (s->psw & F_C) ? 1u : 0u;
  switch (kind) {
    case 0: set_flag(s, F_C, v & 0x80u); r = (uint8_t)(v << 1); break;
    case 1: set_flag(s, F_C, v & 0x80u); r = (uint8_t)(((uint32_t)v << 1) | cin); break;
    case 2: set_flag(s, F_C, v & 1u); r = (uint8_t)(v >> 1); break;
    case 3: set_flag(s, F_C, v & 1u); r = (uint8_t)((v >> 1) | (cin << 7)); break;
    case 4: r = (uint8_t)(v - 1u); break;
    default: r = (uint8_t)(v + 1u); break;
  }
  set_nz(s, r);
  return r;
}

static uint16_t rd16dp(superfriendo_core_spc700 *s, uint8_t d) {
  uint16_t lo = rd(s, dp(s, d));
  uint16_t hi = rd(s, dp(s, (uint8_t)(d + 1u)));
  return (uint16_t)(lo | (hi << 8));
}

static void wr16dp(superfriendo_core_spc700 *s, uint8_t d, uint16_t v) {
  wr(s, dp(s, d), (uint8_t)(v & 0xFFu));
  wr(s, dp(s, (uint8_t)(d + 1u)), (uint8_t)(v >> 8));
}

/* Branch helper: relative operand r is already fetched; returns the extra cycles. */
static uint32_t branch(superfriendo_core_spc700 *s, uint8_t r, uint32_t taken) {
  if (!taken) return 0;
  s->pc = (uint16_t)(s->pc + (uint16_t)(int16_t)(int8_t)r);
  return 2;
}

/* Absolute bit operand: low 13 bits are the address (no direct page), the top 3 bits are the bit number. */
static uint32_t membit(superfriendo_core_spc700 *s, uint16_t operand) {
  return (uint32_t)((rd(s, (uint16_t)(operand & 0x1FFFu)) >> (operand >> 13)) & 1u);
}

static void membit_write(superfriendo_core_spc700 *s, uint16_t operand, uint32_t bit) {
  uint16_t addr = (uint16_t)(operand & 0x1FFFu);
  uint32_t sh = (uint32_t)(operand >> 13);
  uint8_t v = rd(s, addr);
  v = (uint8_t)((v & ~(1u << sh)) | ((bit & 1u) << sh));
  wr(s, addr, v);
}

void superfriendo_core_spc700_init(superfriendo_core_spc700 *s) {
  uint32_t i;
  s->pc = 0;
  s->a = 0;
  s->x = 0;
  s->y = 0;
  s->sp = 0;
  s->psw = 0;
  s->flat = 0;
  s->ctl = 0;
  s->test = 0;
  s->dsp_addr = 0;
  for (i = 0; i < 4u; i++) { s->in[i] = 0; s->out[i] = 0; }
  for (i = 0; i < 3u; i++) { s->timer_target[i] = 0; s->timer_stage[i] = 0; s->timer_out[i] = 0; s->timer_div[i] = 0; }
  s->dsp_wr_flag = 0;
  s->dsp_wr_addr = 0;
  s->dsp_wr_val = 0;
  for (i = 0; i < 3u; i++) s->pad0[i] = 0;
  s->cycles = 0;
  for (i = 0; i < 128u; i++) s->dsp_reg[i] = 0;
  for (i = 0; i < 65536u; i++) s->ram[i] = 0;
}

void superfriendo_core_spc700_reset(superfriendo_core_spc700 *s) {
  uint32_t i;
  s->a = 0;
  s->x = 0;
  s->y = 0;
  s->sp = 0;
  s->psw = 0;
  s->ctl = 0x80;
  s->test = 0;
  s->dsp_addr = 0;
  s->dsp_wr_flag = 0;
  for (i = 0; i < 4u; i++) { s->in[i] = 0; s->out[i] = 0; }
  for (i = 0; i < 3u; i++) { s->timer_target[i] = 0; s->timer_stage[i] = 0; s->timer_out[i] = 0; s->timer_div[i] = 0; }
  s->pc = (uint16_t)(rd(s, 0xFFFEu) | ((uint16_t)rd(s, 0xFFFFu) << 8));
}

void superfriendo_core_spc700_port_write(superfriendo_core_spc700 *s, uint32_t n, uint8_t v) { s->in[n & 3u] = v; }

uint8_t superfriendo_core_spc700_port_read(const superfriendo_core_spc700 *s, uint32_t n) { return s->out[n & 3u]; }

uint32_t superfriendo_core_spc700_step(superfriendo_core_spc700 *s) {
  uint32_t op = fetch(s);
  uint32_t cyc = spc_cycles[op];
  uint32_t hi = op >> 4;
  uint32_t lo = op & 0xFu;
  uint8_t t, u, v;
  uint16_t addr, ea;
  uint32_t fam, w, r;

  /* The six ALU families 0x-Ax (even high nibble selects the family, odd high nibble the indexed forms),
     including the memory-to-memory and immediate-to-memory forms. */
  if (lo >= 4 && lo <= 9 && hi < 0xC) {
    fam = hi >> 1;
    if (lo == 9) {
      if (hi & 1u) { /* (X),(Y) : destination (X), source (Y) */
        u = rd(s, dp(s, s->y));
        addr = dp(s, s->x);
      } else { /* dd,ds : the source byte comes first */
        t = fetch(s);
        u = rd(s, dp(s, t));
        t = fetch(s);
        addr = dp(s, t);
      }
      w = alu(s, fam, rd(s, addr), u);
      if (fam != 3) wr(s, addr, (uint8_t)w);
    } else if (lo == 8 && (hi & 1u)) { /* d,#i : the immediate comes first */
      u = fetch(s);
      t = fetch(s);
      addr = dp(s, t);
      w = alu(s, fam, rd(s, addr), u);
      if (fam != 3) wr(s, addr, (uint8_t)w);
    } else {
      switch (lo) {
        case 4: t = fetch(s); ea = (hi & 1u) ? dp(s, (uint8_t)(t + s->x)) : dp(s, t); u = rd(s, ea); break;
        case 5: ea = fetch16(s); if (hi & 1u) ea = (uint16_t)(ea + s->x); u = rd(s, ea); break;
        case 6:
          if (hi & 1u) { ea = (uint16_t)(fetch16(s) + s->y); u = rd(s, ea); }
          else u = rd(s, dp(s, s->x));
          break;
        case 7:
          t = fetch(s);
          if (hi & 1u) ea = (uint16_t)(dp_ptr(s, t) + s->y);
          else ea = dp_ptr(s, (uint8_t)(t + s->x));
          u = rd(s, ea);
          break;
        default: u = fetch(s); break; /* 8, even high nibble: #i */
      }
      w = alu(s, fam, s->a, u);
      if (fam != 3) s->a = (uint8_t)w;
    }
    s->cycles += cyc;
    if (!s->flat) timers_tick(s, cyc);
    return cyc;
  }

  switch (op) {
    case 0x00: break; /* NOP */
    case 0xEF: break; /* SLEEP: no halt semantics */
    case 0xFF: break; /* STOP: no halt semantics */

    /* flag instructions */
    case 0x20: s->psw = (uint8_t)(s->psw & ~F_P); break;
    case 0x40: s->psw |= F_P; break;
    case 0x60: s->psw = (uint8_t)(s->psw & ~F_C); break;
    case 0x80: s->psw |= F_C; break;
    case 0xA0: s->psw |= F_I; break;
    case 0xC0: s->psw = (uint8_t)(s->psw & ~F_I); break;
    case 0xE0: s->psw = (uint8_t)(s->psw & ~(F_V | F_H)); break;
    case 0xED: s->psw ^= F_C; break;

    /* TCALL n: vector at $FFDE - 2n */
    case 0x01: case 0x11: case 0x21: case 0x31: case 0x41: case 0x51: case 0x61: case 0x71:
    case 0x81: case 0x91: case 0xA1: case 0xB1: case 0xC1: case 0xD1: case 0xE1: case 0xF1:
      push(s, (uint8_t)(s->pc >> 8));
      push(s, (uint8_t)(s->pc & 0xFFu));
      ea = (uint16_t)(0xFFDEu - 2u * hi);
      s->pc = (uint16_t)(rd(s, ea) | ((uint16_t)rd(s, (uint16_t)(ea + 1u)) << 8));
      break;

    /* SET1 / CLR1 d.b */
    case 0x02: case 0x22: case 0x42: case 0x62: case 0x82: case 0xA2: case 0xC2: case 0xE2:
    case 0x12: case 0x32: case 0x52: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2:
      t = fetch(s);
      addr = dp(s, t);
      v = rd(s, addr);
      if (hi & 1u) v = (uint8_t)(v & ~(1u << (hi >> 1)));
      else v = (uint8_t)(v | (1u << (hi >> 1)));
      wr(s, addr, v);
      break;

    /* BBS / BBC d.b,r */
    case 0x03: case 0x23: case 0x43: case 0x63: case 0x83: case 0xA3: case 0xC3: case 0xE3:
    case 0x13: case 0x33: case 0x53: case 0x73: case 0x93: case 0xB3: case 0xD3: case 0xF3:
      t = fetch(s);
      u = fetch(s);
      v = rd(s, dp(s, t));
      w = (v >> (hi >> 1)) & 1u;
      if (hi & 1u) w = !w;
      cyc += branch(s, u, w != 0);
      break;

    /* Bcc r : N V C Z, clear (even 0x10 step) or set */
    case 0x10: case 0x30: case 0x50: case 0x70: case 0x90: case 0xB0: case 0xD0: case 0xF0:
      u = fetch(s);
      switch ((op >> 6) & 3u) {
        case 0: w = (s->psw & F_N) != 0; break;
        case 1: w = (s->psw & F_V) != 0; break;
        case 2: w = (s->psw & F_C) != 0; break;
        default: w = (s->psw & F_Z) != 0; break;
      }
      if (!(op & 0x20u)) w = !w;
      cyc += branch(s, u, w != 0);
      break;
    case 0x2F: u = fetch(s); cyc += branch(s, u, 1); break; /* BRA */

    /* read-modify-write shifts, INC and DEC: kind = op >> 5 */
    case 0x0B: case 0x2B: case 0x4B: case 0x6B: case 0x8B: case 0xAB:
      addr = dp(s, fetch(s));
      wr(s, addr, rmw(s, op >> 5, rd(s, addr)));
      break;
    case 0x1B: case 0x3B: case 0x5B: case 0x7B: case 0x9B: case 0xBB:
      addr = dp(s, (uint8_t)(fetch(s) + s->x));
      wr(s, addr, rmw(s, op >> 5, rd(s, addr)));
      break;
    case 0x0C: case 0x2C: case 0x4C: case 0x6C: case 0x8C: case 0xAC:
      addr = fetch16(s);
      wr(s, addr, rmw(s, op >> 5, rd(s, addr)));
      break;
    case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0x9C: case 0xBC:
      s->a = rmw(s, op >> 5, s->a);
      break;
    case 0x1D: s->x = (uint8_t)(s->x - 1u); set_nz(s, s->x); break;
    case 0x3D: s->x = (uint8_t)(s->x + 1u); set_nz(s, s->x); break;
    case 0xDC: s->y = (uint8_t)(s->y - 1u); set_nz(s, s->y); break;
    case 0xFC: s->y = (uint8_t)(s->y + 1u); set_nz(s, s->y); break;

    /* compares of X and Y */
    case 0xC8: cmp8(s, s->x, fetch(s)); break;
    case 0x3E: cmp8(s, s->x, rd(s, dp(s, fetch(s)))); break;
    case 0x1E: cmp8(s, s->x, rd(s, fetch16(s))); break;
    case 0xAD: cmp8(s, s->y, fetch(s)); break;
    case 0x7E: cmp8(s, s->y, rd(s, dp(s, fetch(s)))); break;
    case 0x5E: cmp8(s, s->y, rd(s, fetch16(s))); break;

    /* 16-bit operations on YA with a direct-page word */
    case 0xBA:
      r = rd16dp(s, fetch(s));
      s->a = (uint8_t)(r & 0xFFu);
      s->y = (uint8_t)(r >> 8);
      set_nz16(s, r);
      break;
    case 0xDA: wr16dp(s, fetch(s), (uint16_t)(s->a | ((uint16_t)s->y << 8))); break;
    case 0x7A: /* ADDW */
      w = rd16dp(s, fetch(s));
      r = (uint32_t)(s->a | ((uint32_t)s->y << 8));
      set_flag(s, F_H, ((r & 0xFFFu) + (w & 0xFFFu)) > 0xFFFu);
      set_flag(s, F_V, (~(r ^ w) & (r ^ (r + w)) & 0x8000u) != 0);
      set_flag(s, F_C, (r + w) > 0xFFFFu);
      r = (r + w) & 0xFFFFu;
      s->a = (uint8_t)(r & 0xFFu);
      s->y = (uint8_t)(r >> 8);
      set_nz16(s, r);
      break;
    case 0x9A: /* SUBW */
      w = rd16dp(s, fetch(s));
      r = (uint32_t)(s->a | ((uint32_t)s->y << 8));
      set_flag(s, F_H, (r & 0xFFFu) >= (w & 0xFFFu));
      set_flag(s, F_V, ((r ^ w) & (r ^ (r - w)) & 0x8000u) != 0);
      set_flag(s, F_C, r >= w);
      r = (r - w) & 0xFFFFu;
      s->a = (uint8_t)(r & 0xFFu);
      s->y = (uint8_t)(r >> 8);
      set_nz16(s, r);
      break;
    case 0x5A: /* CMPW */
      w = rd16dp(s, fetch(s));
      r = (uint32_t)(s->a | ((uint32_t)s->y << 8));
      set_flag(s, F_C, r >= w);
      set_nz16(s, (r - w) & 0xFFFFu);
      break;
    case 0x3A: /* INCW */
      t = fetch(s);
      r = (uint32_t)(rd16dp(s, t) + 1u) & 0xFFFFu;
      wr16dp(s, t, (uint16_t)r);
      set_nz16(s, r);
      break;
    case 0x1A: /* DECW */
      t = fetch(s);
      r = (uint32_t)(rd16dp(s, t) - 1u) & 0xFFFFu;
      wr16dp(s, t, (uint16_t)r);
      set_nz16(s, r);
      break;

    case 0xCF: /* MUL YA: N and Z from Y */
      r = (uint32_t)s->y * s->a;
      s->a = (uint8_t)(r & 0xFFu);
      s->y = (uint8_t)(r >> 8);
      set_nz(s, s->y);
      break;
    case 0x9E: /* DIV YA,X */
      r = (uint32_t)(s->a | ((uint32_t)s->y << 8));
      w = s->x;
      set_flag(s, F_H, (s->y & 0xFu) >= (s->x & 0xFu));
      set_flag(s, F_V, s->y >= s->x);
      if ((uint32_t)s->y < (w << 1)) {
        s->a = (uint8_t)(r / w);
        s->y = (uint8_t)(r % w);
      } else {
        s->a = (uint8_t)(255u - (r - (w << 9)) / (256u - w));
        s->y = (uint8_t)(w + (r - (w << 9)) % (256u - w));
      }
      set_nz(s, s->a);
      break;
    case 0xDF: /* DAA */
      if ((s->psw & F_C) || s->a > 0x99u) { s->a = (uint8_t)(s->a + 0x60u); s->psw |= F_C; }
      if ((s->psw & F_H) || (s->a & 0xFu) > 9u) s->a = (uint8_t)(s->a + 6u);
      set_nz(s, s->a);
      break;
    case 0xBE: /* DAS */
      if (!(s->psw & F_C) || s->a > 0x99u) { s->a = (uint8_t)(s->a - 0x60u); s->psw = (uint8_t)(s->psw & ~F_C); }
      if (!(s->psw & F_H) || (s->a & 0xFu) > 9u) s->a = (uint8_t)(s->a - 6u);
      set_nz(s, s->a);
      break;
    case 0x9F: s->a = (uint8_t)((s->a << 4) | (s->a >> 4)); set_nz(s, s->a); break; /* XCN */

    /* single-bit and carry operations on an absolute 13-bit address plus bit number */
    case 0x0A: set_flag(s, F_C, (s->psw & F_C) | membit(s, fetch16(s))); break;
    case 0x2A: set_flag(s, F_C, (s->psw & F_C) | (membit(s, fetch16(s)) ^ 1u)); break;
    case 0x4A: set_flag(s, F_C, (s->psw & F_C) & membit(s, fetch16(s))); break;
    case 0x6A: set_flag(s, F_C, (s->psw & F_C) & (membit(s, fetch16(s)) ^ 1u)); break;
    case 0x8A: set_flag(s, F_C, (s->psw & F_C) ^ membit(s, fetch16(s))); break;
    case 0xAA: set_flag(s, F_C, membit(s, fetch16(s))); break;
    case 0xCA: membit_write(s, fetch16(s), (s->psw & F_C) ? 1u : 0u); break;
    case 0xEA:
      ea = fetch16(s);
      membit_write(s, ea, membit(s, ea) ^ 1u);
      break;

    case 0x0E: /* TSET1 !a */
    case 0x4E: /* TCLR1 !a */
      addr = fetch16(s);
      v = rd(s, addr);
      set_nz(s, (uint8_t)(s->a - v));
      wr(s, addr, (op == 0x0E) ? (uint8_t)(v | s->a) : (uint8_t)(v & ~s->a));
      break;

    /* stack */
    case 0x0D: push(s, s->psw); break;
    case 0x2D: push(s, s->a); break;
    case 0x4D: push(s, s->x); break;
    case 0x6D: push(s, s->y); break;
    case 0x8E: s->psw = pop(s); break;
    case 0xAE: s->a = pop(s); break;
    case 0xCE: s->x = pop(s); break;
    case 0xEE: s->y = pop(s); break;

    /* control transfer */
    case 0x0F: /* BRK */
      push(s, (uint8_t)(s->pc >> 8));
      push(s, (uint8_t)(s->pc & 0xFFu));
      push(s, s->psw);
      s->psw = (uint8_t)((s->psw | F_B) & ~F_I);
      s->pc = (uint16_t)(rd(s, 0xFFDEu) | ((uint16_t)rd(s, 0xFFDFu) << 8));
      break;
    case 0x1F: /* JMP [!a+X] */
      ea = (uint16_t)(fetch16(s) + s->x);
      s->pc = (uint16_t)(rd(s, ea) | ((uint16_t)rd(s, (uint16_t)(ea + 1u)) << 8));
      break;
    case 0x3F: /* CALL !a */
      ea = fetch16(s);
      push(s, (uint8_t)(s->pc >> 8));
      push(s, (uint8_t)(s->pc & 0xFFu));
      s->pc = ea;
      break;
    case 0x4F: /* PCALL u */
      t = fetch(s);
      push(s, (uint8_t)(s->pc >> 8));
      push(s, (uint8_t)(s->pc & 0xFFu));
      s->pc = (uint16_t)(0xFF00u + t);
      break;
    case 0x5F: s->pc = fetch16(s); break; /* JMP !a */
    case 0x6F: /* RET */
      t = pop(s);
      u = pop(s);
      s->pc = (uint16_t)(t | ((uint16_t)u << 8));
      break;
    case 0x7F: /* RETI */
      s->psw = pop(s);
      t = pop(s);
      u = pop(s);
      s->pc = (uint16_t)(t | ((uint16_t)u << 8));
      break;

    /* compare-and-branch, decrement-and-branch */
    case 0x2E:
      t = fetch(s);
      u = fetch(s);
      cyc += branch(s, u, s->a != rd(s, dp(s, t)));
      break;
    case 0xDE:
      t = fetch(s);
      u = fetch(s);
      cyc += branch(s, u, s->a != rd(s, dp(s, (uint8_t)(t + s->x))));
      break;
    case 0x6E:
      t = fetch(s);
      u = fetch(s);
      addr = dp(s, t);
      v = (uint8_t)(rd(s, addr) - 1u);
      wr(s, addr, v);
      cyc += branch(s, u, v != 0);
      break;
    case 0xFE:
      u = fetch(s);
      s->y = (uint8_t)(s->y - 1u);
      cyc += branch(s, u, s->y != 0);
      break;

    /* MOV: loads into A (N, Z) */
    case 0xE8: s->a = fetch(s); set_nz(s, s->a); break;
    case 0xE6: s->a = rd(s, dp(s, s->x)); set_nz(s, s->a); break;
    case 0xBF: s->a = rd(s, dp(s, s->x)); s->x = (uint8_t)(s->x + 1u); set_nz(s, s->a); break;
    case 0xE4: s->a = rd(s, dp(s, fetch(s))); set_nz(s, s->a); break;
    case 0xF4: s->a = rd(s, dp(s, (uint8_t)(fetch(s) + s->x))); set_nz(s, s->a); break;
    case 0xE5: s->a = rd(s, fetch16(s)); set_nz(s, s->a); break;
    case 0xF5: s->a = rd(s, (uint16_t)(fetch16(s) + s->x)); set_nz(s, s->a); break;
    case 0xF6: s->a = rd(s, (uint16_t)(fetch16(s) + s->y)); set_nz(s, s->a); break;
    case 0xE7: s->a = rd(s, dp_ptr(s, (uint8_t)(fetch(s) + s->x))); set_nz(s, s->a); break;
    case 0xF7: s->a = rd(s, (uint16_t)(dp_ptr(s, fetch(s)) + s->y)); set_nz(s, s->a); break;
    /* loads into X and Y */
    case 0xCD: s->x = fetch(s); set_nz(s, s->x); break;
    case 0xF8: s->x = rd(s, dp(s, fetch(s))); set_nz(s, s->x); break;
    case 0xF9: s->x = rd(s, dp(s, (uint8_t)(fetch(s) + s->y))); set_nz(s, s->x); break;
    case 0xE9: s->x = rd(s, fetch16(s)); set_nz(s, s->x); break;
    case 0x8D: s->y = fetch(s); set_nz(s, s->y); break;
    case 0xEB: s->y = rd(s, dp(s, fetch(s))); set_nz(s, s->y); break;
    case 0xFB: s->y = rd(s, dp(s, (uint8_t)(fetch(s) + s->x))); set_nz(s, s->y); break;
    case 0xEC: s->y = rd(s, fetch16(s)); set_nz(s, s->y); break;
    /* register to register */
    case 0x7D: s->a = s->x; set_nz(s, s->a); break;
    case 0xDD: s->a = s->y; set_nz(s, s->a); break;
    case 0x5D: s->x = s->a; set_nz(s, s->x); break;
    case 0xFD: s->y = s->a; set_nz(s, s->y); break;
    case 0x9D: s->x = s->sp; set_nz(s, s->x); break;
    case 0xBD: s->sp = s->x; break;
    /* stores (no flags) */
    case 0xC4: wr(s, dp(s, fetch(s)), s->a); break;
    case 0xD4: wr(s, dp(s, (uint8_t)(fetch(s) + s->x)), s->a); break;
    case 0xC5: wr(s, fetch16(s), s->a); break;
    case 0xD5: wr(s, (uint16_t)(fetch16(s) + s->x), s->a); break;
    case 0xD6: wr(s, (uint16_t)(fetch16(s) + s->y), s->a); break;
    case 0xC6: wr(s, dp(s, s->x), s->a); break;
    case 0xAF: wr(s, dp(s, s->x), s->a); s->x = (uint8_t)(s->x + 1u); break;
    case 0xC7: wr(s, dp_ptr(s, (uint8_t)(fetch(s) + s->x)), s->a); break;
    case 0xD7: wr(s, (uint16_t)(dp_ptr(s, fetch(s)) + s->y), s->a); break;
    case 0xD8: wr(s, dp(s, fetch(s)), s->x); break;
    case 0xD9: wr(s, dp(s, (uint8_t)(fetch(s) + s->y)), s->x); break;
    case 0xC9: wr(s, fetch16(s), s->x); break;
    case 0xCB: wr(s, dp(s, fetch(s)), s->y); break;
    case 0xDB: wr(s, dp(s, (uint8_t)(fetch(s) + s->x)), s->y); break;
    case 0xCC: wr(s, fetch16(s), s->y); break;
    case 0x8F: /* MOV d,#i : immediate comes first */
      u = fetch(s);
      wr(s, dp(s, fetch(s)), u);
      break;
    case 0xFA: /* MOV dd,ds : source comes first */
      t = fetch(s);
      u = rd(s, dp(s, t));
      wr(s, dp(s, fetch(s)), u);
      break;
    default: break; /* every opcode is covered above; keeps -Wswitch quiet */
  }
  s->cycles += cyc;
  if (!s->flat) timers_tick(s, cyc);
  return cyc;
}
