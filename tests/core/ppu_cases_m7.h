/*
 * ppu_cases_m7.h - mode 7 BG1 diagnostics (plan 09-03; PPU-04), included by core_tests.c after ppu_cases_math.h.
 * Same rules as the other PPU case files: direct register scripts, hand-derived expectations (the arithmetic is
 * in the comments, derived from the rule table of the plan, never from a run) and a control in every case that
 * changes the input and asserts the changed pixel.
 *
 * Rule table (model level, R-M1..R-M7 of the plan):
 *   latch    $211B-$2120 store (d << 8) | m7_latch then m7_latch = d; $210D/$210E do the same for M7HOFS/M7VOFS in
 *            addition to the BG scroll path; $211B-$2120 never touch the BG latches.
 *   formats  A..D signed 16 (8.8); CX, CY, M7HOFS, M7VOFS signed 13.
 *   M7SEL    bit 0 flip X, bit 1 flip Y, bits 7-6: 0/1 wrap, 2 transparent outside, 3 tile 0 outside.
 *   pixel    Sx = x or 255-x, Sy = y or 255-y; ox = clip(HOFS-CX), oy = clip(VOFS-CY) where clip(n) is n & 1023 for
 *            n >= 0 and (n & 1023) - 1024 for n < 0; X = A*(Sx+ox) + B*(Sy+oy) + CX*256, Y = C*(Sx+ox) + D*(Sy+oy) +
 *            CY*256; px = floor(X/256), py = floor(Y/256); in bounds when 0..1023 both; tile = LOW byte of map word
 *            (py>>3)*128 + (px>>3); index = HIGH byte of word tile*64 + (py&7)*8 + (px&7).
 * Plane (every pixel case): tile(tx,ty) = 1 + ((tx + 2*ty) & 3); tile n (1..4) pixel (cx,cy) = n, or 8+n on the
 * diagonal cx == cy; tile 0 pixel = 13 + (cx & 1). P(px,py): n = 1 + (((px>>3) + 2*(py>>3)) & 3), diag -> 8+n else n.
 * CGRAM: 0 backdrop 0x4000, 1 RED, 2 GREEN, 3 BLUE, 4 YELLOW, 9 WHITE, 10 CYAN, 11 MAGENTA, 12 0x0421, 13 0x2108,
 * 14 0x5294.
 * Write order of m7_apply (stated because the shared latch makes it matter): latches are zeroed with $210D/$210E
 * writes of 0, then A, B, C, D, CX, CY ($211B..$2120, low byte then high byte), then M7HOFS, M7VOFS, then M7SEL.
 * The plane repeats every 32 px horizontally and 16 px vertically, so a position error that is a multiple of those
 * is invisible in wrap mode; cases that must see such an error run with M7SEL 0x80 (transparent outside).
 * Plan probe wording that was wrong (the rule table decides): none of the pixel probes; the mutant shapes
 * `x ^ 0x7F` (equivalent on this periodic plane) and several declared kill sets were wrong and are corrected in
 * checks/mutants.tsv.
 */

#define M7_BD 0x4000u

typedef struct {
  uint32_t a, b, c, d; /* raw 16-bit matrix */
  uint32_t cx, cy;     /* raw values written as two bytes (13 bits kept) */
  uint32_t hofs, vofs;
  uint32_t sel;
  uint32_t tm;
} m7_cfg;

static m7_cfg m7_cfg_new(void) {
  m7_cfg c;
  c.a = 0x0100u; c.b = 0u; c.c = 0u; c.d = 0x0100u;
  c.cx = 0u; c.cy = 0u; c.hofs = 0u; c.vofs = 0u;
  c.sel = 0u; c.tm = 0x01u;
  return c;
}

static uint32_t m7_col(uint32_t index) {
  switch (index) {
    case 1u: return COL_RED;
    case 2u: return COL_GREEN;
    case 3u: return COL_BLUE;
    case 4u: return COL_YELLOW;
    case 9u: return COL_WHITE;
    case 10u: return COL_CYAN;
    case 11u: return COL_MAGENTA;
    case 12u: return 0x0421u;
    case 13u: return 0x2108u;
    case 14u: return 0x5294u;
    default: return M7_BD;
  }
}

/* The shared plane, registers left at identity; display on, forced blank during the loads. */
static superfriendo_core_snes *m7_machine(uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t i;
  ppu_basic_regs(s, 0x07u, 0x01u);
  pw(s, 0x15u, 0x00u); /* map: low bytes, increment after $2118 */
  pw(s, 0x16u, 0x00u);
  pw(s, 0x17u, 0x00u);
  for (i = 0u; i < 16384u; i++) pw(s, 0x18u, 1u + (((i & 127u) + 2u * (i >> 7)) & 3u));
  pw(s, 0x15u, 0x80u); /* characters: high bytes, increment after $2119 */
  pw(s, 0x16u, 0x00u);
  pw(s, 0x17u, 0x00u);
  for (i = 0u; i < 64u; i++) pw(s, 0x19u, 13u + (i & 1u)); /* tile 0: pixel = 13 + (cx & 1), cx = i & 7 */
  for (i = 64u; i < 320u; i++) {
    uint32_t n = i >> 6;
    uint32_t cy = (i >> 3) & 7u;
    uint32_t cx = i & 7u;
    pw(s, 0x19u, cx == cy ? 8u + n : n);
  }
  cg_put(s, 0u, M7_BD);
  for (i = 1u; i < 15u; i++) cg_put(s, i, m7_col(i));
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  return snes;
}

static void m7_w16(superfriendo_core_sys *s, uint32_t reg, uint32_t v) {
  pw(s, reg, v & 0xFFu);
  pw(s, reg, (v >> 8) & 0xFFu);
}

static void m7_apply(superfriendo_core_sys *s, const m7_cfg *c) {
  pw(s, 0x0Du, 0u); /* every latch to zero (m7, BG offset, BG horizontal) */
  pw(s, 0x0Eu, 0u);
  m7_w16(s, 0x1Bu, c->a);
  m7_w16(s, 0x1Cu, c->b);
  m7_w16(s, 0x1Du, c->c);
  m7_w16(s, 0x1Eu, c->d);
  m7_w16(s, 0x1Fu, c->cx);
  m7_w16(s, 0x20u, c->cy);
  m7_w16(s, 0x0Du, c->hofs);
  m7_w16(s, 0x0Eu, c->vofs);
  pw(s, 0x1Au, c->sel);
  pw(s, 0x2Cu, c->tm);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 2u);
}

static void m7_at(const superfriendo_core_sys *s, uint32_t x, uint32_t y, uint32_t index) {
  uint32_t got = ppu_pixel(s, x, y);
  if (got != m7_col(index))
    case_failf("m7 pixel (%u,%u) expected index %u colour %04x got %04x", (unsigned)x, (unsigned)y, (unsigned)index,
               (unsigned)m7_col(index), (unsigned)got);
}

/* One machine, one configuration. */
#define M7_RUN(snes, image, s, cfg) \
  uint8_t *image; \
  superfriendo_core_snes *snes = m7_machine(&image); \
  superfriendo_core_sys *s = &snes->state; \
  m7_apply(s, &(cfg))

static void case_ppu_m7_latch(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x00u);
  CHECK(s->snes_ppu_m7_latch == 0u && s->snes_ppu_ofs_latch == 0u && s->snes_ppu_hofs_latch == 0u);
  pw(s, 0x1Bu, 0x40u); /* A = (0x40 << 8) | 0 = 0x4000, m7 latch 0x40 */
  CHECK(s->snes_ppu_m7[0] == 0x4000u && s->snes_ppu_m7_latch == 0x40u);
  CHECK(s->snes_ppu_ofs_latch == 0u && s->snes_ppu_hofs_latch == 0u); /* the BG latches did not move */
  pw(s, 0x0Du, 0x01u); /* M7HOFS = (1 << 8) | 0x40 = 0x0140; BG1 hofs = ((1<<8) | (0 & 0xF8) | (0 & 7)) & 0x3FF = 0x100 */
  CHECK(s->snes_ppu_m7hofs == 0x0140u);
  CHECK(s->snes_ppu_hofs[0] == 0x100u); /* had $211B touched the BG latch it would be 0x140 */
  CHECK(s->snes_ppu_m7_latch == 1u && s->snes_ppu_ofs_latch == 1u && s->snes_ppu_hofs_latch == 1u);
  pw(s, 0x1Bu, 0x02u); /* A = (0x02 << 8) | 0x01 = 0x0201, not 0x0240: the latch is shared with $210D */
  CHECK(s->snes_ppu_m7[0] == 0x0201u && s->snes_ppu_m7_latch == 2u);
  CHECK(s->snes_ppu_ofs_latch == 1u && s->snes_ppu_hofs_latch == 1u);
  pw(s, 0x20u, 0x33u);
  pw(s, 0x1Fu, 0x44u); /* $2120 and $211F leave the BG latches unchanged */
  CHECK(s->snes_ppu_ofs_latch == 1u && s->snes_ppu_hofs_latch == 1u && s->snes_ppu_m7_latch == 0x44u);
  CHECK(s->snes_ppu_m7y == 0x1302u && s->snes_ppu_m7x == 0x0433u); /* (0x33<<8)|0x02 = 0x3302 -> 13 bits 0x1302; (0x44<<8)|0x33 = 0x4433 -> 0x0433 */
  pw(s, 0x0Du, 0xFFu); /* M7HOFS = (0xFF << 8) | 0x44 = 0xFF44 -> 13 bits 0x1F44; BG1 = ((0xFF<<8)|0|1) & 0x3FF = 0x301 */
  CHECK(s->snes_ppu_m7hofs == 0x1F44u && s->snes_ppu_hofs[0] == 0x301u);
  pw(s, 0x0Du, 0x1Fu); /* M7HOFS = (0x1F << 8) | 0xFF = 0x1FFF (-1 as signed 13); BG1 = (0x1F00 | 0xF8 | 7) & 0x3FF = 0x3FF */
  CHECK(s->snes_ppu_m7hofs == 0x1FFFu && s->snes_ppu_hofs[0] == 0x3FFu);
  free(snes);
  free(image);
  /* Control: the same two $211B writes without the intermediate $210D write give A = (0x02 << 8) | 0x40 = 0x0240. */
  snes = ppu_boot_stopped(&image);
  s = &snes->state;
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x1Bu, 0x40u);
  pw(s, 0x1Bu, 0x02u);
  CHECK(s->snes_ppu_m7[0] == 0x0240u);
  free(snes);
  free(image);
}

static void case_ppu_m7_identity(void) {
  m7_cfg c = m7_cfg_new();
  M7_RUN(snes, image, s, c);
  m7_at(s, 0u, 0u, 9u);    /* P(0,0): n = 1, cx = cy -> 8+1 = 9 WHITE */
  m7_at(s, 1u, 0u, 1u);    /* P(1,0): n = 1, cx 1 cy 0 -> 1 RED */
  m7_at(s, 9u, 0u, 2u);    /* P(9,0): tx 1, n = 2, cx 1 cy 0 -> 2 GREEN */
  m7_at(s, 8u, 8u, 12u);   /* P(8,8): tx 1 ty 1, n = 1 + (3 & 3) = 4, diagonal -> 12 */
  m7_at(s, 17u, 3u, 3u);   /* P(17,3): tx 2, n = 3, cx 1 cy 3 -> 3 BLUE */
  m7_at(s, 255u, 223u, 10u); /* P(255,223): tx 31 ty 27, n = 1 + (85 & 3) = 2, cx = cy = 7 -> 10 CYAN */
  free(snes);
  free(image);
  /* Control: M7HOFS = 8 gives (0,0) = P(8,0): tx 1, n = 2, cx = cy = 0 -> 10 CYAN, not WHITE. */
  c.hofs = 8u;
  {
    M7_RUN(snes2, image2, s2, c);
    m7_at(s2, 0u, 0u, 10u);
    free(snes2);
    free(image2);
  }
}

static void case_ppu_m7_scale2x(void) {
  m7_cfg c = m7_cfg_new();
  c.a = 0x0200u; c.d = 0x0200u; /* px = 2*Sx, py = 2*Sy */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 9u);  /* P(0,0) WHITE */
    m7_at(s, 4u, 0u, 10u); /* P(8,0): n = 2, diagonal -> 10 CYAN */
    m7_at(s, 3u, 3u, 9u);  /* P(6,6): n = 1, diagonal -> 9 WHITE */
    m7_at(s, 2u, 1u, 1u);  /* P(4,2): n = 1, cx 4 cy 2 -> 1 RED */
    free(snes);
    free(image);
  }
  c.a = 0x0100u; c.d = 0x0100u; /* Control: (4,0) = P(4,0): n = 1, cx 4 cy 0 -> RED */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 4u, 0u, 1u);
    free(snes);
    free(image);
  }
}

static void case_ppu_m7_scale_half(void) {
  m7_cfg c = m7_cfg_new();
  c.a = 0x0080u; c.d = 0x0080u; /* px = floor(Sx/2) */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 1u, 0u, 9u);   /* X = 128 -> px 0: P(0,0) WHITE */
    m7_at(s, 3u, 5u, 1u);   /* X = 384 -> 1, Y = 640 -> 2: P(1,2) n = 1 -> RED */
    m7_at(s, 15u, 15u, 9u); /* X = 1920 -> 7: P(7,7) WHITE */
    m7_at(s, 16u, 16u, 12u); /* P(8,8): n = 4 diagonal -> 12 */
    m7_at(s, 17u, 17u, 12u); /* X = 2176 -> 8: P(8,8) -> 12 */
    free(snes);
    free(image);
  }
  c.a = 0x0100u; c.d = 0x0100u; /* Control: (16,16) = P(16,16): tx 2 ty 2, n = 1 + (6 & 3) = 3, diagonal -> 11 MAGENTA */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 16u, 16u, 11u);
    free(snes);
    free(image);
  }
}

static void case_ppu_m7_rotate90(void) {
  m7_cfg c = m7_cfg_new();
  c.a = 0u; c.d = 0u; c.b = 0x0100u; c.c = 0xFF00u; /* C = -256 */
  c.cx = 128u; c.cy = 128u; /* ox = oy = -128: px = Sy, py = 256 - Sx */
  c.sel = 0x80u;            /* transparent outside: every probe is in bounds, a wrong matrix sign leaves the plane */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 9u);    /* P(0,256): tx 0 ty 32, n = 1 + (64 & 3) = 1, diagonal (cx 0, cy 0) -> WHITE */
    m7_at(s, 10u, 0u, 1u);   /* P(0,246): n = 1 + (2*30 & 3) = 1, cx 0 cy 6 -> RED */
    m7_at(s, 255u, 0u, 1u);  /* P(0,1): cx 0 cy 1 -> RED */
    m7_at(s, 0u, 5u, 1u);    /* P(5,256): cx 5 cy 0 -> RED */
    m7_at(s, 100u, 20u, 9u); /* P(20,156): tx 2 ty 19, n = 1 + ((2+38) & 3) = 1, cx 4 cy 4 -> WHITE */
    free(snes);
    free(image);
  }
  c.a = 0x0100u; c.d = 0x0100u; c.b = 0u; c.c = 0u; /* Control: identity matrix, same centre: (10,0) = P(10,0) GREEN */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 10u, 0u, 2u);
    free(snes);
    free(image);
  }
}

static void case_ppu_m7_shear(void) {
  m7_cfg c = m7_cfg_new();
  c.b = 0x0040u; c.c = 0x0080u; /* px = Sx + floor(Sy/4), py = floor(Sx/2) + Sy */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 9u);   /* P(0,0) WHITE */
    m7_at(s, 8u, 4u, 4u);   /* P(9,8): tx 1 ty 1, n = 4, cx 1 cy 0 -> 4 YELLOW */
    m7_at(s, 5u, 3u, 9u);   /* P(5,5): n = 1, diagonal -> WHITE */
    m7_at(s, 13u, 9u, 12u); /* P(15,15): tx 1 ty 1, n = 4, diagonal -> 12 */
    m7_at(s, 10u, 0u, 2u);  /* P(10,5): tx 1 ty 0, n = 2, cx 2 cy 5 -> 2 GREEN */
    m7_at(s, 16u, 2u, 1u);  /* P(16,10): tx 2 ty 1, n = 1 + (4 & 3) = 1, cx 0 cy 2 -> RED */
    free(snes);
    free(image);
  }
  c.b = 0x0080u; c.c = 0x0040u; /* Control: swap B and C: px = Sx + floor(Sy/2) = 10, py = floor(Sx/4) + Sy = 6: P(10,6): n = 2, cx 2 cy 6 -> GREEN */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 8u, 4u, 2u);
    free(snes);
    free(image);
  }
}

static void case_ppu_m7_flip(void) {
  m7_cfg c = m7_cfg_new();
  c.sel = 0x01u; /* flip X: Sx = 255 - x */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 4u);   /* P(255,0): tx 31, n = 1 + (31 & 3) = 4, cx 7 cy 0 -> YELLOW */
    m7_at(s, 255u, 0u, 9u); /* P(0,0) WHITE */
    free(snes);
    free(image);
  }
  c.sel = 0x02u; /* flip Y: Sy = 255 - y */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 3u);   /* P(0,255): ty 31, n = 1 + (62 & 3) = 3, cx 0 cy 7 -> BLUE */
    m7_at(s, 0u, 223u, 9u); /* Sy = 32: P(0,32): ty 4, n = 1 + (8 & 3) = 1, diagonal -> WHITE */
    m7_at(s, 0u, 1u, 3u);   /* Sy = 254: P(0,254): ty 31, n = 3, cx 0 cy 6 -> 3 BLUE */
    free(snes);
    free(image);
  }
  c.sel = 0x03u; /* both */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 10u);  /* P(255,255): tx 31 ty 31, n = 1 + (93 & 3) = 2, diagonal -> 10 CYAN */
    free(snes);
    free(image);
  }
  c.sel = 0x00u; /* Control: (0,0) WHITE */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 9u);
    free(snes);
    free(image);
  }
}

static void case_ppu_m7_offset_clip(void) {
  m7_cfg c = m7_cfg_new();
  c.sel = 0x80u; /* transparent outside the plane */
  c.hofs = 1100u; /* ox = 1100 & 1023 = 76 */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 2u);   /* P(76,0): tx 9, n = 1 + (9 & 3) = 2, cx 4 cy 0 -> GREEN */
    m7_at(s, 255u, 0u, 2u); /* P(331,0): tx 41, n = 1 + (41 & 3) = 2, cx 3 -> GREEN */
    free(snes);
    free(image);
  }
  c.hofs = 0x1BB4u; /* -1100 as 13 bits: n < 0, ox = (-1100 & 1023) - 1024 = 948 - 1024 = -76 */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 100u, 0u, 12u); /* P(24,0): tx 3, n = 4, cx 0 cy 0 -> diagonal -> 12 */
    m7_at(s, 10u, 0u, 0u);   /* px = -66: outside -> backdrop */
    free(snes);
    free(image);
  }
  c.cx = 100u; c.hofs = 1200u; /* n = 1100, ox = 76, px = Sx + 76 + 100 */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 11u); /* P(176,0): tx 22, n = 1 + (22 & 3) = 3, cx 0 cy 0 -> 8+3 = 11 MAGENTA */
    free(snes);
    free(image);
  }
  c.cx = 0u; c.hofs = 1000u; /* n = 1000, ox = 1000, no wrap in the sum */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 23u, 0u, 4u);  /* px = 1023: tx 127, n = 1 + (127 & 3) = 4, cx 7 cy 0 -> 4 YELLOW */
    m7_at(s, 24u, 0u, 0u);  /* px = 1024: outside -> backdrop */
    m7_at(s, 30u, 0u, 0u);  /* px = 1030 -> backdrop */
    free(snes);
    free(image);
  }
  c.hofs = 0u; /* Control: (0,0) = P(0,0) WHITE */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 9u);
    free(snes);
    free(image);
  }
}

static void case_ppu_m7_wrap(void) {
  m7_cfg c = m7_cfg_new();
  c.hofs = 0x1FF8u; /* -8 */
  c.sel = 0x00u;
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 12u); /* px = -8 -> 1016: P(1016,0): tx 127, n = 4, diagonal (cx 0 cy 0) -> 12 */
    m7_at(s, 8u, 0u, 9u);  /* px 0 -> WHITE */
    free(snes);
    free(image);
  }
  c.sel = 0x40u; /* bit 6 only: the same wrap */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 12u);
    m7_at(s, 8u, 0u, 9u);
    free(snes);
    free(image);
  }
  c.sel = 0x00u; c.vofs = 0x1FF8u; /* VOFS = -8 as well */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 10u); /* P(1016,1016): tx 127 ty 127, n = 1 + (381 & 3) = 2, diagonal -> 10 CYAN */
    free(snes);
    free(image);
  }
  c.vofs = 0u; c.sel = 0x80u; /* Control: transparent outside makes (0,0) the backdrop */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 0u);
    free(snes);
    free(image);
  }
}

static void case_ppu_m7_transparent(void) {
  m7_cfg c = m7_cfg_new();
  c.hofs = 0x1FF8u; /* -8 */
  c.sel = 0x80u;
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 0u);  /* px = -8 -> transparent -> backdrop 0x4000 */
    m7_at(s, 8u, 0u, 9u);  /* px 0 -> WHITE */
    free(snes);
    free(image);
  }
  c.sel = 0x00u; /* Control: wrap makes (0,0) = P(1016,0) = 0x0421 */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 12u);
    free(snes);
    free(image);
  }
}

static void case_ppu_m7_tile0(void) {
  m7_cfg c = m7_cfg_new();
  c.hofs = 0x1FF8u; /* -8 */
  c.sel = 0xC0u;
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 13u); /* px = -8: tile 0 at (px & 7, py & 7) = (0,0) -> 13 -> 0x2108 */
    m7_at(s, 1u, 0u, 14u); /* px = -7: (1,0) -> 14 -> 0x5294 */
    m7_at(s, 8u, 0u, 9u);  /* in bounds: WHITE */
    free(snes);
    free(image);
  }
  c.sel = 0x80u; /* Control: backdrop at (0,0) and (1,0) */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 0u);
    m7_at(s, 1u, 0u, 0u);
    free(snes);
    free(image);
  }
}

static void case_ppu_m7_signext(void) {
  m7_cfg c = m7_cfg_new();
  c.cx = 0xFFFFu; c.hofs = 0xFFFFu; /* raw 0x1FFF = -1: ox = HOFS - CX = 0, px = Sx - 1 */
  {
    M7_RUN(snes, image, s, c);
    CHECK(s->snes_ppu_m7x == 0x1FFFu && s->snes_ppu_m7hofs == 0x1FFFu);
    m7_at(s, 1u, 0u, 9u);  /* P(0,0) WHITE */
    m7_at(s, 0u, 0u, 4u);  /* px = -1 -> 1023: P(1023,0): n = 4, cx 7 cy 0 -> YELLOW */
    free(snes);
    free(image);
  }
  c = m7_cfg_new();
  c.a = 0xFF00u; c.cx = 128u; /* A = -256: px = 256 - Sx */
  c.sel = 0x80u;              /* transparent outside: a lost sign extension leaves the plane (wrap alone would hide it, the plane repeats every 32 px) */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 255u, 0u, 1u); /* ox = -128: X = -256*(255-128) + 128*256 = 256 -> px 1: P(1,0) RED */
    m7_at(s, 0u, 0u, 9u);   /* px 256: P(256,0): tx 32, n = 1, diagonal -> WHITE */
    free(snes);
    free(image);
  }
  c.a = 0x0100u; /* Control: A = +256 gives (255,0) = P(255,0): n = 4, cx 7 -> YELLOW */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 255u, 0u, 4u);
    free(snes);
    free(image);
  }
}

static void case_ppu_m7_hdma_lines(void) {
  uint32_t enable;
  for (enable = 1u;; enable = 0u) {
    m7_cfg c = m7_cfg_new();
    M7_RUN(snes, image, s, c);
    uint32_t at = 0x1000u;
    s->wram[at++] = 0x04u; s->wram[at++] = 0x00u; s->wram[at++] = 0x01u; /* four lines A = 0x0100 */
    s->wram[at++] = 0x04u; s->wram[at++] = 0x00u; s->wram[at++] = 0x02u; /* four lines A = 0x0200 */
    s->wram[at++] = 0x00u;
    hdma_regs(s, 0u, 0x02u, 0x1Bu, 0x1000u, 0x7Eu, 0x7Eu);
    if (enable != 0u) iow(s, 0x420Cu, 0x01u);
    ppu_run_frames(s, 3u);
    m7_at(s, 4u, 2u, 1u); /* A = 0x0100: P(4,2): n = 1, cx 4 cy 2 -> RED */
    if (enable != 0u) {
      m7_at(s, 4u, 4u, 2u); /* A = 0x0200: P(8,4): tx 1 ty 0, n = 2, cx 0 cy 4 -> GREEN */
      m7_at(s, 4u, 5u, 2u); /* P(8,5): n = 2, cx 0 cy 5 -> GREEN */
    } else {
      m7_at(s, 4u, 5u, 1u); /* Control: no HDMA: P(4,5): n = 1, cx 4 cy 5 -> RED */
    }
    free(snes);
    free(image);
    if (enable == 0u) break;
  }
}

static void case_ppu_m7_layer_gates(void) {
  m7_cfg c = m7_cfg_new();
  c.tm = 0x00u; /* (a) layer off: backdrop */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 0u);
    free(snes);
    free(image);
  }
  c.tm = 0x01u; /* (b) windows: TMW 1, W12SEL 0x02 (window 1 enabled for BG1), W1 = [10,20] */
  {
    M7_RUN(snes, image, s, c);
    pw(s, 0x2Eu, 0x01u);
    pw(s, 0x23u, 0x02u);
    pw(s, 0x26u, 10u);
    pw(s, 0x27u, 20u);
    ppu_run_frames(s, 2u);
    m7_at(s, 5u, 0u, 1u);  /* outside the window: P(5,0): n = 1, cx 5 -> RED */
    m7_at(s, 15u, 0u, 0u); /* inside the window: masked -> backdrop */
    pw(s, 0x2Eu, 0x00u);   /* Control: TMW 0 leaves (15,0) = P(15,0): tx 1, n = 2, cx 7 cy 0 -> GREEN */
    ppu_run_frames(s, 2u);
    m7_at(s, 15u, 0u, 2u);
    free(snes);
    free(image);
  }
  {
    M7_RUN(snes, image, s, c); /* (c) colour math: add fixed (5,3,2) to RED (31,0,0) -> (31,3,2) = 31 + 96 + 2048 */
    pw(s, 0x31u, 0x01u);
    pw(s, 0x32u, 0x25u);
    pw(s, 0x32u, 0x43u);
    pw(s, 0x32u, 0x82u);
    ppu_run_frames(s, 2u);
    CHECK(ppu_pixel(s, 5u, 0u) == 0x087Fu);
    pw(s, 0x31u, 0x00u); /* Control: CGADSUB 0 leaves RED */
    ppu_run_frames(s, 2u);
    CHECK(ppu_pixel(s, 5u, 0u) == COL_RED);
    free(snes);
    free(image);
  }
}

/*
 * ppu.m7-floor-neg (plan 10-01; Phase 9 verification gap W1). Rule R-M6: px = floor(X / 256) with floor toward minus
 * infinity. Every earlier negative case gives X as an exact multiple of 256, so a truncating division passed them all.
 * Here A = D = 0x0080, B = C = CX = CY = 0 and M7SEL 0x80 (outside the plane is transparent, so px = -1 is the
 * backdrop while truncation would give px = 0). All probes are on row y = 0 unless stated; with VOFS = 0, oy = 0, iy = y.
 */
static void case_ppu_m7_floor_neg(void) {
  m7_cfg c = m7_cfg_new();
  c.a = 0x0080u; c.d = 0x0080u; c.sel = 0x80u;
  c.hofs = 0x1FFFu; /* -1: n = -1, clip(-1) = (-1 & 1023) - 1024 = -1, so ox = -1, ix = x - 1, X = 128 * (x - 1) */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 0u);   /* x = 0: X = -128, floor = -1, px = -1 outside -> backdrop (truncation: px 0, WHITE) */
    m7_at(s, 1u, 0u, 9u);   /* x = 1: X = 0, px = 0: P(0,0) n = 1 diagonal -> 9 WHITE (the unchanged control) */
    m7_at(s, 2u, 0u, 9u);   /* x = 2: X = 128, px = 0 -> WHITE */
    m7_at(s, 3u, 0u, 1u);   /* x = 3: X = 256, px = 1: P(1,0) n = 1, cx 1 cy 0 -> 1 RED */
    m7_at(s, 17u, 0u, 10u); /* x = 17: ix = 16, X = 2048, px = 8: P(8,0) tx 1, n = 2, diagonal -> 10 CYAN */
    free(snes);
    free(image);
  }
  c.hofs = 0x1FFDu; /* -3: ox = clip(-3) = -3, ix = x - 3 */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 2u, 0u, 0u);   /* x = 2: ix = -1, X = -128, px = -1 -> backdrop (truncation: WHITE) */
    m7_at(s, 0u, 0u, 0u);   /* x = 0: ix = -3, X = -384, floor = -2 (truncation -1): backdrop either way */
    m7_at(s, 4u, 0u, 9u);   /* x = 4: ix = 1, X = 128, px = 0 -> WHITE */
    free(snes);
    free(image);
  }
  c.hofs = 0u; c.vofs = 0x1FFFu; /* VOFS -1: oy = -1, iy = y - 1, Y = 128 * (y - 1), X = 128 * x */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 0u);   /* (0,0): iy = -1, Y = -128, py = -1 outside -> backdrop (truncation: py 0, WHITE) */
    m7_at(s, 0u, 1u, 9u);   /* (0,1): iy = 0, py = 0, px = 0 -> WHITE */
    m7_at(s, 0u, 3u, 1u);   /* (0,3): iy = 2, Y = 256, py = 1: P(0,1) n = 1, cx 0 cy 1 -> 1 RED */
    free(snes);
    free(image);
  }
  c.vofs = 0u; /* Control: no negative offset, (0,0) = P(0,0) WHITE */
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 9u);
    free(snes);
    free(image);
  }
}

/*
 * ppu.m7-floor-quarter (Phase 18; PPU-05): a non-half negative fraction distinguishes floor from truncation.
 * A = 0x0040 is +64 in 8.8, and M7HOFS = 0x1FFF is signed -1, so at (0,0) ix = clip(-1 - 0) = -1 and
 * X = 64 * -1 = -64. floor(-64 / 256) is -1, outside transparent Mode 7 and therefore backdrop 0x4000;
 * truncation toward zero gives px = 0, whose seeded P(0,0) pixel is WHITE. The changed-offset control sets
 * M7HOFS to zero, making X = 0 and px = 0 (WHITE).
 */
static void case_ppu_m7_floor_quarter(void) {
  m7_cfg c = m7_cfg_new();
  c.a = 0x0040u; c.sel = 0x80u; c.hofs = 0x1FFFu;
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 0u); /* X = -64: floor gives px -1 -> transparent backdrop; truncation gives WHITE. */
    free(snes);
    free(image);
  }
  c.hofs = 0u;
  {
    M7_RUN(snes, image, s, c);
    m7_at(s, 0u, 0u, 9u); /* Changed offset: X = 0, px = 0 -> seeded P(0,0) WHITE. */
    free(snes);
    free(image);
  }
}

/*
 * ppu.m7-row-1024 (Phase 18; PPU-06): with identity D=256, VOFS=801 and visible y=223, oy=801 and
 * iy=1024, so py=1024. Mode 7 map word (py>>3)*128 = 16384 is seeded to tile 1; if that row were
 * incorrectly treated as in-bounds, its (0,0) diagonal pixel would be WHITE. The model instead returns
 * the transparent-outside backdrop. Changing only VOFS to 800 yields py=1023; row 127 / column 0 uses
 * tile 3 and local pixel (0,7), which is BLUE.
 */
static void case_ppu_m7_row_1024(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = m7_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  m7_cfg c = m7_cfg_new();
  c.sel = 0x80u; c.vofs = 801u;
  vram_put(s, 16384u, 1u, 0u); /* Map row 128, x 0: tile 1 makes an erroneous inclusive fetch visible. */
  m7_apply(s, &c);
  m7_at(s, 0u, 223u, 0u); /* py=1024 is outside, so the selected transparent mode shows backdrop 0x4000. */
  c.vofs = 800u;
  m7_apply(s, &c);
  m7_at(s, 0u, 223u, 3u); /* py=1023: tile 3, pixel (0,7), BLUE. */
  free(snes);
  free(image);
}

/*
 * ppu.m7-center-y-sign (Phase 18; PPU-07): CY=4, VOFS=0 gives oy=clip(-4)=-4, iy=-4, then
 * Y=256*(-4)+4*256=0 and py=0. The opposite sign would give oy=4, Y=2048 and py=8. Seed row 0 / x 0
 * to tile 1 (WHITE diagonal) and row 1 / x 0 to tile 2 (CYAN diagonal), breaking the default 16-row
 * texture repetition. As the input control, VOFS=8 makes the current model select py=8 and CYAN.
 */
static void case_ppu_m7_center_y_sign(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = m7_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  m7_cfg c = m7_cfg_new();
  c.cy = 4u;
  /* The Mode 7 map low byte and character pixel share each VRAM word; write only $2118 so tile 2's high byte survives. */
  pw(s, 0x15u, 0x00u); /* increment after $2118 */
  pw(s, 0x16u, 0u); pw(s, 0x17u, 0u); pw(s, 0x18u, 1u); /* row 0 / x 0 -> tile 1 */
  pw(s, 0x16u, 128u); pw(s, 0x17u, 0u); pw(s, 0x18u, 2u); /* row 1 / x 0 -> tile 2 */
  m7_apply(s, &c);
  m7_at(s, 0u, 0u, 9u); /* iy=-4 and CY cancels it: py=0, tile 1 diagonal is WHITE. */
  c.vofs = 8u;
  m7_apply(s, &c);
  m7_at(s, 0u, 0u, 10u); /* Changed VOFS: iy=4, py=8, row 1 tile 2 diagonal is CYAN. */
  free(snes);
  free(image);
}

/*
 * ppu.m7-tm-bit1 (Phase 18; PPU-08): Mode 7 models BG1 and, under EXTBG, BG2, so TM bit 1 alone leaves the backdrop.
 * The control changes only TM to bit 0, selecting the seeded (0,0) WHITE pixel.
 */
static void case_ppu_m7_tm_bit1(void) {
  m7_cfg c = m7_cfg_new();
  c.tm = 0x02u;
  M7_RUN(snes, image, s, c);
  m7_at(s, 0u, 0u, 0u); /* TM bit 1 does not enable the modeled Mode 7 BG1 layer. */
  c.tm = 0x01u;
  m7_apply(s, &c);
  m7_at(s, 0u, 0u, 9u); /* Control: TM bit 0 selects P(0,0), WHITE. */
  free(snes);
  free(image);
}

/*
 * ppu.m7-tsw-gate (Phase 18; PPU-08): at (1,0), both Mode 7 screens select tile 1's non-diagonal
 * index 1 RED pixel, (31,0,0). W1=[1,1] masks the BG1 sub pixel only when TSW bit 0 is set, so the
 * subscreen operand is the fixed colour (5,3,2); subtracting gives (31-5, 0-3, 0-2) clamped to
 * (26,0,0)=0x001A. Clearing only TSW exposes the red subscreen pixel, so 31-31=0 and the result is black.
 */
static void case_ppu_m7_tsw_gate(void) {
  m7_cfg c = m7_cfg_new();
  M7_RUN(snes, image, s, c);
  pw(s, 0x2Du, 0x01u); /* TS: Mode 7 BG1 on the subscreen. */
  pw(s, 0x30u, 0x02u); /* CGWSEL: use the subscreen operand. */
  pw(s, 0x31u, 0x81u); /* BG1 enabled, subtract, no half. */
  pw(s, 0x23u, 0x02u); /* BG1 W1 enabled, not inverted. */
  pw(s, 0x26u, 1u); pw(s, 0x27u, 1u); /* W1 interval [1,1]. */
  pw(s, 0x2Fu, 0x01u); /* TSW: mask the sub BG1 pixel inside W1. */
  pw(s, 0x32u, 0x25u); pw(s, 0x32u, 0x43u); pw(s, 0x32u, 0x82u); /* fixed (5,3,2). */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 0u) == 0x001Au);
  pw(s, 0x2Fu, 0x00u); /* Control changes only TSW: real sub RED is exposed and RED-RED is black. */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 0u) == 0x0000u);
  free(snes);
  free(image);
}

/*
 * ppu.forceblank-bright (plan 10-01; HRD-04; Phase 69 WR-04). Every other forced-blank write in the cases is INIDISP 0x80, whose
 * brightness is 0, so dropping the forced-blank test from the render condition would change no asserted pixel. A forced blank with a
 * non-zero brightness must still render black: backdrop-only mode 1 machine (TM 0), CGRAM[0] = COL_RED, probe (5,5). Each row also
 * asserts superfriendo_core_snes_backdrop equals the rendered backdrop, so the helper's /15 floor cannot diverge from the renderer.
 *   0x8F: forced blank, brightness 15: black 0x0000 (a render that ignored the blank bit would give red 31 * 15 / 15 = 31).
 *   0x87: forced blank, brightness 7: black (such a render would give floor(31 * 7 / 15) = 14 = 0x000E).
 *   0x0F: display on, brightness 15: COL_RED (31 * 15 / 15 = 31, control).
 *   0x0E: display on, brightness 14: floor(31 * 14 / 15) = 28 = 0x001C (the non-zero /15 floor).
 *   0x01: display on, brightness 1: floor(31 * 1 / 15) = 2 = 0x0002 (a /16 or rounding implementation differs).
 *   0x00: display on, brightness 0: black (control: brightness 0 alone is black).
 */
static void case_ppu_forceblank_bright(void) {
  static const uint32_t inidisp[6] = {0x8Fu, 0x87u, 0x0Fu, 0x0Eu, 0x01u, 0x00u};
  static const uint32_t want[6] = {0x0000u, 0x0000u, COL_RED, 0x001Cu, 0x0002u, 0x0000u};
  uint32_t i;
  for (i = 0u; i < 6u; i++) {
    uint8_t *image;
    superfriendo_core_snes *snes = ppu_boot_stopped(&image);
    superfriendo_core_sys *s = &snes->state;
    ppu_basic_regs(s, 0x01u, 0x00u);
    cg_put(s, 0u, COL_RED);
    pw(s, 0x00u, inidisp[i]);
    ppu_run_frames(s, 3u);
    if (ppu_pixel(s, 5u, 5u) != want[i])
      case_failf("INIDISP %02x expected %04x got %04x", (unsigned)inidisp[i], (unsigned)want[i], (unsigned)ppu_pixel(s, 5u, 5u));
    if (superfriendo_core_snes_backdrop(s) != want[i])
      case_failf("INIDISP %02x backdrop helper %04x expected %04x", (unsigned)inidisp[i],
                 (unsigned)superfriendo_core_snes_backdrop(s), (unsigned)want[i]);
    if (superfriendo_core_snes_backdrop(s) != ppu_pixel(s, 5u, 5u))
      case_failf("INIDISP %02x backdrop helper %04x differs from rendered %04x", (unsigned)inidisp[i],
                 (unsigned)superfriendo_core_snes_backdrop(s), (unsigned)ppu_pixel(s, 5u, 5u));
    free(snes);
    free(image);
  }
}
