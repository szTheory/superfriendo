/*
 * ppu_cases.h - original PPU, multiply/divide and HDMA diagnostics (plans 06-02..06-04; D6-01..D6-04).
 * Included once by core_tests.c after its helpers (rd, CHECK, case_failf). Every guest is original in-test
 * 65816 machine code or a direct bus-register script; none carries third-party bytes. Expected values are
 * hand-derived constants (the arithmetic is in the comments), never the core's own output. Every case
 * carries a negative control: a mutated input whose changed result is asserted.
 */

/* A 32 KiB LoROM image: the program at $8000, a valid header, reset vector $8000. */
static uint8_t *ppu_image_new(const uint8_t *program, uint32_t program_bytes) {
  uint8_t *image = (uint8_t *)calloc(1u, SUPERFRIENDO_SNES_ROM_MIN_BYTES);
  uint32_t i;
  CHECK(image != NULL && program_bytes < 0x4000u);
  for (i = 0u; i < program_bytes; i++) image[i] = program[i];
  image[0x7FD5u] = 0x20u; /* LoROM, slow */
  image[0x7FD7u] = 5u;    /* 32 KiB */
  image[0x7FD9u] = 1u;    /* NTSC destination */
  image[0x7FDCu] = 0x34u; /* complement and checksum are bitwise complements */
  image[0x7FDDu] = 0x12u;
  image[0x7FDEu] = 0xCBu;
  image[0x7FDFu] = 0xEDu;
  image[0x7FFCu] = 0x00u; /* reset vector $8000 */
  image[0x7FFDu] = 0x80u;
  return image;
}

static superfriendo_core_snes *ppu_boot(uint8_t *image) {
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  CHECK(snes != NULL);
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, image, SUPERFRIENDO_SNES_ROM_MIN_BYTES);
  if (refusal != (const char *)0) case_failf("PPU diagnostic image refused: %s", refusal);
  return snes;
}

/* A machine whose CPU is stopped, for scripts that drive the registers through the bus. */
static superfriendo_core_snes *ppu_boot_stopped(uint8_t **image_out) {
  static const uint8_t stp[] = {0xDBu};
  uint8_t *image = ppu_image_new(stp, 1u);
  superfriendo_core_snes *snes = ppu_boot(image);
  snes->state.halt = SUPERFRIENDO_HALT_STP;
  *image_out = image;
  return snes;
}

static void pw(superfriendo_core_sys *s, uint32_t reg, uint32_t value) {
  superfriendo_core_bus_write(s, 0x002100u + (reg & 0xFFu), value, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
}

static void iow(superfriendo_core_sys *s, uint32_t reg, uint32_t value) {
  superfriendo_core_bus_write(s, reg & 0xFFFFu, value, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
}

/* Little program builder: LDA #imm, STA abs. */
static uint32_t gp_write(uint8_t *p, uint32_t at, uint32_t addr, uint32_t value) {
  p[at++] = 0xA9u;
  p[at++] = (uint8_t)value;
  p[at++] = 0x8Du;
  p[at++] = (uint8_t)addr;
  p[at++] = (uint8_t)(addr >> 8);
  return at;
}

/* LDA abs, STA abs (store into low WRAM through the bank-0 mirror). */
static uint32_t gp_copy(uint8_t *p, uint32_t at, uint32_t from, uint32_t to) {
  p[at++] = 0xADu;
  p[at++] = (uint8_t)from;
  p[at++] = (uint8_t)(from >> 8);
  p[at++] = 0x8Du;
  p[at++] = (uint8_t)to;
  p[at++] = (uint8_t)(to >> 8);
  return at;
}

/* ---- plan 06-02: multiply/divide ---- */

/* Guest: product, quotient/remainder, division by zero and a maximal product, each read back by the CPU. */
static uint32_t muldiv_program(uint8_t *p, uint32_t multiplicand, uint32_t divisor) {
  uint32_t at = 0u;
  at = gp_write(p, at, 0x4202u, multiplicand);
  at = gp_write(p, at, 0x4203u, 3u);
  at = gp_copy(p, at, 0x4216u, 0x1F00u);
  at = gp_copy(p, at, 0x4217u, 0x1F01u);
  at = gp_write(p, at, 0x4204u, 0xE8u); /* dividend $03E8 = 1000 */
  at = gp_write(p, at, 0x4205u, 0x03u);
  at = gp_write(p, at, 0x4206u, divisor);
  at = gp_copy(p, at, 0x4214u, 0x1F02u);
  at = gp_copy(p, at, 0x4215u, 0x1F03u);
  at = gp_copy(p, at, 0x4216u, 0x1F04u);
  at = gp_copy(p, at, 0x4217u, 0x1F05u);
  at = gp_write(p, at, 0x4206u, 0u); /* divide by zero */
  at = gp_copy(p, at, 0x4214u, 0x1F06u);
  at = gp_copy(p, at, 0x4215u, 0x1F07u);
  at = gp_copy(p, at, 0x4216u, 0x1F08u);
  at = gp_copy(p, at, 0x4217u, 0x1F09u);
  at = gp_write(p, at, 0x4202u, 0xFFu);
  at = gp_write(p, at, 0x4203u, 0xFFu);
  at = gp_copy(p, at, 0x4216u, 0x1F0Au);
  at = gp_copy(p, at, 0x4217u, 0x1F0Bu);
  p[at++] = 0xDBu; /* STP */
  return at;
}

static const uint8_t *muldiv_run(uint32_t multiplicand, uint32_t divisor, superfriendo_core_snes **snes_out, uint8_t **image_out) {
  uint8_t program[256];
  uint32_t n = muldiv_program(program, multiplicand, divisor);
  uint8_t *image = ppu_image_new(program, n);
  superfriendo_core_snes *snes = ppu_boot(image);
  CHECK(superfriendo_core_sys_run(&snes->state, (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * 20u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(snes->state.halt == SUPERFRIENDO_HALT_STP && snes->state.fault == SUPERFRIENDO_FAULT_NONE);
  *snes_out = snes;
  *image_out = image;
  return &snes->state.wram[0x1F00u];
}

/* A CPU guest multiplies and divides and stores the bytes it read from $4214-$4217 into WRAM. */
static void case_ppu_muldiv_guest(void) {
  /* 200*3 = 600 = $0258. 1000/7 = 142 ($008E) remainder 6. 1000/0 = $FFFF remainder = dividend $03E8.
   * 255*255 = 65025 = $FE01. */
  static const uint8_t expected[12] = {0x58u, 0x02u, 0x8Eu, 0x00u, 0x06u, 0x00u, 0xFFu, 0xFFu, 0xE8u, 0x03u, 0x01u, 0xFEu};
  /* Negative control input: divisor 8, 1000/8 = 125 ($007D) remainder 0. */
  static const uint8_t expected_div8[12] = {0x58u, 0x02u, 0x7Du, 0x00u, 0x00u, 0x00u, 0xFFu, 0xFFu, 0xE8u, 0x03u, 0x01u, 0xFEu};
  superfriendo_core_snes *snes;
  uint8_t *image;
  const uint8_t *w = muldiv_run(200u, 7u, &snes, &image);
  uint32_t i;
  for (i = 0u; i < 12u; i++) {
    if (w[i] != expected[i]) case_failf("WRAM $1F%02x expected %02x, got %02x", (unsigned)i, (unsigned)expected[i], (unsigned)w[i]);
  }
  free(snes);
  free(image);
  w = muldiv_run(200u, 8u, &snes, &image);
  for (i = 0u; i < 12u; i++) {
    if (w[i] != expected_div8[i]) case_failf("mutated WRAM $1F%02x expected %02x, got %02x", (unsigned)i, (unsigned)expected_div8[i], (unsigned)w[i]);
  }
  CHECK(memcmp(w, expected, 12u) != 0); /* the mutated divisor changed the result */
  free(snes);
  free(image);
}

/* Register rules through the checked bus read. */
static void case_ppu_muldiv_bus(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t r;
  iow(s, 0x4202u, 0x10u);
  iow(s, 0x4203u, 0x10u); /* 16*16 = 256 = $0100 */
  r = rd(s, 0x004216u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x00u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  r = rd(s, 0x004217u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x01u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  /* Writing the multiplicand alone does not start a multiplication. */
  iow(s, 0x4202u, 0x20u);
  r = rd(s, 0x004217u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x01u);
  /* 65535 / 255 = 257 ($0101) remainder 0. */
  iow(s, 0x4204u, 0xFFu);
  iow(s, 0x4205u, 0xFFu);
  iow(s, 0x4206u, 0xFFu);
  r = rd(s, 0x004214u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x01u);
  r = rd(s, 0x004215u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x01u);
  r = rd(s, 0x004216u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x00u);
  /* 65535 / 128 = 511 ($01FF) remainder 127 ($7F). */
  iow(s, 0x4206u, 0x80u);
  r = rd(s, 0x004214u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xFFu);
  r = rd(s, 0x004215u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x01u);
  r = rd(s, 0x004216u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x7Fu);
  /* Negative control: the wrong expectation (remainder 0 for divisor 128) differs from the value. */
  CHECK(SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x004216u)) != 0x00u);
  free(snes);
  free(image);
}

/* ---- plan 06-03: mode 1, scroll, OBJ/OAM, the PPU write log and per-line effect (D6-01, D6-03) ---- */

#define COL_RED 0x001Fu
#define COL_GREEN 0x03E0u
#define COL_BLUE 0x7C00u
#define COL_YELLOW 0x03FFu
#define COL_MAGENTA 0x7C1Fu
#define COL_CYAN 0x7FE0u
#define COL_WHITE 0x7FFFu

static uint32_t ppu_pixel(const superfriendo_core_sys *s, uint32_t x, uint32_t y) {
  uint32_t o = (y * SUPERFRIENDO_SNES_VISIBLE_WIDTH + x) * 2u;
  return (uint32_t)s->snes_framebuffer[o] | ((uint32_t)s->snes_framebuffer[o + 1u] << 8);
}

/* Run n frame boundaries (the first call also finishes the setup writes the script made). */
static void ppu_run_frames(superfriendo_core_sys *s, uint32_t n) {
  uint32_t i;
  for (i = 0u; i < n; i++) {
    uint64_t id = s->snes_frame_id;
    uint32_t guard;
    for (guard = 0u; guard < 4u && s->snes_frame_id == id; guard++)
      CHECK(superfriendo_core_sys_run(s, s->clock + (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD) == SUPERFRIENDO_RUN_TARGET);
    CHECK(s->snes_frame_id == id + 1u && s->fault == SUPERFRIENDO_FAULT_NONE);
  }
}

static void vram_put(superfriendo_core_sys *s, uint32_t word, uint32_t lo, uint32_t hi) {
  pw(s, 0x15u, 0x80u);
  pw(s, 0x16u, word & 0xFFu);
  pw(s, 0x17u, (word >> 8) & 0x7Fu);
  pw(s, 0x18u, lo);
  pw(s, 0x19u, hi);
}

static void cg_put(superfriendo_core_sys *s, uint32_t index, uint32_t rgb) {
  pw(s, 0x21u, index);
  pw(s, 0x22u, rgb & 0xFFu);
  pw(s, 0x22u, rgb >> 8);
}

/* Write a tile from 64 pixel values (row-major). bpp 4: planes 0,1 in words 0..7 and planes 2,3 in words 8..15. */
static void tile_put(superfriendo_core_sys *s, uint32_t byte_base, uint32_t tile, uint32_t bpp, const uint8_t *px) {
  uint32_t row;
  uint32_t col;
  uint32_t plane_pairs = bpp / 2u;
  uint32_t pair;
  for (pair = 0u; pair < plane_pairs; pair++) {
    for (row = 0u; row < 8u; row++) {
      uint32_t lo = 0u;
      uint32_t hi = 0u;
      for (col = 0u; col < 8u; col++) {
        uint32_t v = px[row * 8u + col];
        lo |= ((v >> (pair * 2u)) & 1u) << (7u - col);
        hi |= ((v >> (pair * 2u + 1u)) & 1u) << (7u - col);
      }
      vram_put(s, (byte_base + tile * bpp * 8u + pair * 16u + row * 2u) / 2u, lo, hi);
    }
  }
}

static void tile_solid(superfriendo_core_sys *s, uint32_t byte_base, uint32_t tile, uint32_t bpp, uint32_t pix) {
  uint8_t px[64];
  uint32_t i;
  for (i = 0u; i < 64u; i++) px[i] = (uint8_t)pix;
  tile_put(s, byte_base, tile, bpp, px);
}

/* A tile with only its top-left pixel set (asymmetric, exposes flips). */
static void tile_corner(superfriendo_core_sys *s, uint32_t byte_base, uint32_t tile, uint32_t bpp, uint32_t pix) {
  uint8_t px[64];
  uint32_t i;
  for (i = 0u; i < 64u; i++) px[i] = 0u;
  px[0] = (uint8_t)pix;
  tile_put(s, byte_base, tile, bpp, px);
}

static void ppu_basic_regs(superfriendo_core_sys *s, uint32_t bgmode, uint32_t tm) {
  pw(s, 0x00u, 0x80u); /* forced blank while loading */
  pw(s, 0x05u, bgmode);
  pw(s, 0x2Cu, tm);
}

/* Mode-1 BG diagnostic machine: layout in the comments of case_ppu_mode1_bg. */
static superfriendo_core_snes *ppu_mode1_bg_machine(uint32_t bgmode, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, bgmode, 0x07u);
  pw(s, 0x07u, 0x00u); /* BG1 map at word 0 */
  pw(s, 0x08u, 0x04u); /* BG2 map at word $0400 */
  pw(s, 0x09u, 0x08u); /* BG3 map at word $0800 */
  pw(s, 0x0Bu, 0x32u); /* BG1 characters at byte $4000, BG2 at $6000 */
  pw(s, 0x0Cu, 0x04u); /* BG3 characters at byte $8000 */
  cg_put(s, 0u, 0x4000u);
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_YELLOW);
  cg_put(s, 3u, COL_WHITE);
  tile_solid(s, 0x4000u, 1u, 4u, 1u);
  tile_corner(s, 0x4000u, 3u, 4u, 1u);
  tile_solid(s, 0x6000u, 2u, 4u, 2u);
  tile_solid(s, 0x8000u, 5u, 2u, 3u);
  vram_put(s, 0x0000u, 1u, 0u);          /* col 0: BG1 tile 1 */
  vram_put(s, 0x0400u, 2u, 0u);          /* col 0: BG2 tile 2 */
  vram_put(s, 0x0401u, 2u, 0u);          /* col 1: BG2 only */
  vram_put(s, 0x0802u, 5u, 0u);          /* col 2: BG3 only */
  vram_put(s, 0x0004u, 1u, 0u);          /* col 4: BG1 low ... */
  vram_put(s, 0x0404u, 2u, 0x20u);       /* ... under BG2 with the priority bit */
  vram_put(s, 0x0005u, 1u, 0u);          /* col 5: BG1 low ... */
  vram_put(s, 0x0805u, 5u, 0x20u);       /* ... under BG3 with the priority bit */
  vram_put(s, 0x0006u, 3u, 0u);          /* col 6: asymmetric tile */
  vram_put(s, 0x0007u, 3u, 0x40u);       /* col 7: horizontal flip */
  vram_put(s, 0x0008u, 3u, 0x80u);       /* col 8: vertical flip */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  return snes;
}

/* BG1-BG3 in mode 1: palette index, priority bit, BGMODE bit 3, flips and map placement. */
static void case_ppu_mode1_bg(void) {
  uint8_t *image;
  uint8_t *image2;
  superfriendo_core_snes *snes = ppu_mode1_bg_machine(0x01u, &image);
  superfriendo_core_snes *swapped = ppu_mode1_bg_machine(0x09u, &image2);
  superfriendo_core_sys *s = &snes->state;
  superfriendo_core_sys *w = &swapped->state;
  CHECK(ppu_pixel(s, 2u, 4u) == COL_RED);      /* BG1 low above BG2 low */
  CHECK(ppu_pixel(s, 10u, 4u) == COL_YELLOW);  /* BG2 alone */
  CHECK(ppu_pixel(s, 18u, 4u) == COL_WHITE);   /* BG3 alone */
  CHECK(ppu_pixel(s, 26u, 4u) == 0x4000u);     /* backdrop */
  CHECK(ppu_pixel(s, 34u, 4u) == COL_YELLOW);  /* BG2 high above BG1 low */
  CHECK(ppu_pixel(s, 42u, 4u) == COL_RED);     /* BG3 high is below BG1 low when BGMODE bit 3 is clear */
  CHECK(ppu_pixel(w, 42u, 4u) == COL_WHITE);   /* negative control: bit 3 set raises BG3 high above BG1 */
  CHECK(ppu_pixel(w, 34u, 4u) == COL_YELLOW && ppu_pixel(w, 2u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 48u, 0u) == COL_RED && ppu_pixel(s, 55u, 0u) == 0x4000u);
  CHECK(ppu_pixel(s, 56u, 0u) == 0x4000u && ppu_pixel(s, 63u, 0u) == COL_RED);
  CHECK(ppu_pixel(s, 64u, 0u) == 0x4000u && ppu_pixel(s, 64u, 7u) == COL_RED);
  CHECK(ppu_pixel(s, 255u, 223u) == 0x4000u);
  /* Wrong-expectation control: the BG3-high pixel is not white in the default priority order. */
  CHECK(ppu_pixel(s, 42u, 4u) != COL_WHITE);
  free(snes);
  free(swapped);
  free(image);
  free(image2);
}

/* ---- plan 22-01: Mode 1 16x16 BG tiles (BOOT-01) ----
 * BGMODE bits 4-6 select 16x16 per BG1-BG3 (bit 7 has no Mode 1 effect). The stored map entry is the
 * top-left 8x8 quadrant; the other quadrants follow +1/+16/+17 in tile-index space, wrapping mod 0x400.
 * Whole-cell H/V flip swaps the quadrant then mirrors inside the 8x8. A map screen covers 512x512 pixels
 * and bit 9 of the masked coordinate selects the screen. These are stated model rules, not hardware facts. */

/* Mode-1 machine with BG1/BG2/BG3 maps at words $0000/$0400/$0800 and characters at $4000/$6000/$8000. */
static superfriendo_core_snes *ppu_mode1_bg16_machine(uint32_t bgmode, uint32_t tm, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, bgmode, tm);
  pw(s, 0x07u, 0x00u); /* BG1 map at word 0 */
  pw(s, 0x08u, 0x04u); /* BG2 map at word $0400 */
  pw(s, 0x09u, 0x08u); /* BG3 map at word $0800 */
  pw(s, 0x0Bu, 0x32u); /* BG1 characters at byte $4000, BG2 at $6000 */
  pw(s, 0x0Cu, 0x04u); /* BG3 characters at byte $8000 */
  cg_put(s, 0u, 0x4000u); /* backdrop */
  return snes;
}

/* End forced blank and render the scene. */
static void ppu_mode1_bg16_finish(superfriendo_core_snes *snes) {
  pw(&snes->state, 0x00u, 0x0Fu);
  ppu_run_frames(&snes->state, 3u);
}

/* A 16x16 cell renders the four quadrants from one stored top-left entry and the 7/8 boundary pixels. */
static void case_ppu_mode1_bg16_quadrants(void) {
  uint8_t *image;
  uint8_t *image2;
  superfriendo_core_snes *snes = ppu_mode1_bg16_machine(0x11u, 0x01u, &image); /* mode 1 + BG1 16x16 */
  superfriendo_core_snes *control = ppu_mode1_bg16_machine(0x01u, 0x01u, &image2); /* BG1 8x8 control */
  superfriendo_core_sys *s = &snes->state;
  superfriendo_core_sys *c = &control->state;
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 3u, COL_BLUE);
  cg_put(s, 4u, COL_YELLOW);
  /* Stored entry tile 0x10 is the top-left quadrant; +1 = 0x11 top-right, +16 = 0x20 bottom-left,
   * +17 = 0x21 bottom-right. Solid 4bpp tiles at CGRAM pixels 1/2/3/4. */
  tile_solid(s, 0x4000u, 0x10u, 4u, 1u);
  tile_solid(s, 0x4000u, 0x11u, 4u, 2u);
  tile_solid(s, 0x4000u, 0x20u, 4u, 3u);
  tile_solid(s, 0x4000u, 0x21u, 4u, 4u);
  vram_put(s, 0x0000u, 0x10u, 0x00u); /* map word 0: tile 0x10, palette 0, no priority */
  ppu_mode1_bg16_finish(snes);
  /* Entry ((x)>>4 & 31, (y)>>4 & 31) = (0,0); quadrant ((x>>3)&1, (y>>3)&1). */
  CHECK(ppu_pixel(s, 2u, 2u) == COL_RED);      /* TL: qx=0,qy=0 -> tile 0x10 */
  CHECK(ppu_pixel(s, 10u, 2u) == COL_GREEN);   /* TR: qx=1,qy=0 -> tile 0x11 */
  CHECK(ppu_pixel(s, 2u, 10u) == COL_BLUE);    /* BL: qx=0,qy=1 -> tile 0x20 */
  CHECK(ppu_pixel(s, 10u, 10u) == COL_YELLOW); /* BR: qx=1,qy=1 -> tile 0x21 */
  /* Cell boundaries at local 7/8: the quadrant changes exactly between x/y 7 and 8. */
  CHECK(ppu_pixel(s, 7u, 7u) == COL_RED && ppu_pixel(s, 8u, 7u) == COL_GREEN);
  CHECK(ppu_pixel(s, 7u, 8u) == COL_BLUE && ppu_pixel(s, 8u, 8u) == COL_YELLOW);
  /* Changed-input control: BGMODE 0x01 leaves BG1 at 8x8, so x=10 reads map word 1 (empty) -> backdrop. */
  cg_put(c, 1u, COL_RED);
  tile_solid(c, 0x4000u, 0x10u, 4u, 1u);
  vram_put(c, 0x0000u, 0x10u, 0x00u);
  ppu_mode1_bg16_finish(control);
  CHECK(ppu_pixel(c, 2u, 2u) == COL_RED);  /* x 0..7 still reads map word 0 */
  CHECK(ppu_pixel(c, 10u, 2u) == 0x4000u); /* x 8..15 reads map word 1: no entry -> backdrop */
  CHECK(ppu_pixel(c, 10u, 2u) != COL_GREEN);
  free(snes);
  free(control);
  free(image);
  free(image2);
}

/* Quadrant tile indices wrap modulo 0x400: base 0x3FF yields 0x3FF/0x000/0x00F/0x010. */
static void case_ppu_mode1_bg16_wrap(void) {
  uint8_t *image;
  uint8_t *image2;
  superfriendo_core_snes *snes = ppu_mode1_bg16_machine(0x11u, 0x01u, &image);
  superfriendo_core_snes *control = ppu_mode1_bg16_machine(0x11u, 0x01u, &image2);
  superfriendo_core_sys *s = &snes->state;
  superfriendo_core_sys *c = &control->state;
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 3u, COL_BLUE);
  cg_put(s, 4u, COL_YELLOW);
  cg_put(s, 5u, COL_MAGENTA);
  cg_put(s, 6u, COL_CYAN);
  /* Base 0x3FF: TL 0x3FF (C1), TR (0x3FF+1)&0x3FF = 0x000 (C2), BL (0x3FF+16)&0x3FF = 0x00F (C3),
   * BR (0x3FF+17)&0x3FF = 0x010 (C4). */
  tile_solid(s, 0x4000u, 0x3FFu, 4u, 1u);
  tile_solid(s, 0x4000u, 0x000u, 4u, 2u);
  tile_solid(s, 0x4000u, 0x00Fu, 4u, 3u);
  tile_solid(s, 0x4000u, 0x010u, 4u, 4u);
  vram_put(s, 0x0000u, 0xFFu, 0x03u); /* map word 0: tile 0x3FF */
  ppu_mode1_bg16_finish(snes);
  CHECK(ppu_pixel(s, 2u, 2u) == COL_RED);      /* 0x3FF */
  CHECK(ppu_pixel(s, 10u, 2u) == COL_GREEN);   /* 0x000: the +1 wrapped past 0x3FF */
  CHECK(ppu_pixel(s, 2u, 10u) == COL_BLUE);    /* 0x00F: the +16 wrapped */
  CHECK(ppu_pixel(s, 10u, 10u) == COL_YELLOW); /* 0x010: the +17 wrapped */
  /* Control base 0x3FE: quadrants 0x3FE/0x3FF/0x00E/0x00F with different colours. */
  cg_put(c, 1u, COL_RED);
  cg_put(c, 2u, COL_GREEN);
  cg_put(c, 3u, COL_BLUE);
  cg_put(c, 4u, COL_YELLOW);
  cg_put(c, 5u, COL_MAGENTA);
  cg_put(c, 6u, COL_CYAN);
  tile_solid(c, 0x4000u, 0x3FFu, 4u, 1u);
  tile_solid(c, 0x4000u, 0x000u, 4u, 2u);
  tile_solid(c, 0x4000u, 0x00Fu, 4u, 3u);
  tile_solid(c, 0x4000u, 0x010u, 4u, 4u);
  tile_solid(c, 0x4000u, 0x3FEu, 4u, 5u);
  tile_solid(c, 0x4000u, 0x00Eu, 4u, 6u);
  vram_put(c, 0x0000u, 0xFEu, 0x03u); /* map word 0: tile 0x3FE */
  ppu_mode1_bg16_finish(control);
  CHECK(ppu_pixel(c, 2u, 2u) == COL_MAGENTA); /* 0x3FE */
  CHECK(ppu_pixel(c, 10u, 2u) == COL_RED);    /* 0x3FF */
  CHECK(ppu_pixel(c, 2u, 10u) == COL_CYAN);   /* 0x00E */
  CHECK(ppu_pixel(c, 10u, 10u) == COL_BLUE);  /* 0x00F */
  CHECK(ppu_pixel(c, 2u, 2u) != COL_RED);     /* the changed base tile changes the asserted pixel */
  free(snes);
  free(control);
  free(image);
  free(image2);
}

/* Whole-cell H/V flip: swap the quadrant, then mirror inside the 8x8. */
static void case_ppu_mode1_bg16_flip(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_mode1_bg16_machine(0x11u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 3u, COL_BLUE);
  cg_put(s, 4u, COL_YELLOW);
  /* Four corner-only tiles: TL 0x10 (C1), TR 0x11 (C2), BL 0x20 (C3), BR 0x21 (C4). */
  tile_corner(s, 0x4000u, 0x10u, 4u, 1u);
  tile_corner(s, 0x4000u, 0x11u, 4u, 2u);
  tile_corner(s, 0x4000u, 0x20u, 4u, 3u);
  tile_corner(s, 0x4000u, 0x21u, 4u, 4u);
  vram_put(s, 0x0000u, 0x10u, 0x00u); /* no flip */
  ppu_mode1_bg16_finish(snes);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);    /* TL corner at local (0,0) */
  CHECK(ppu_pixel(s, 8u, 0u) == COL_GREEN);  /* TR corner */
  CHECK(ppu_pixel(s, 0u, 8u) == COL_BLUE);   /* BL corner */
  CHECK(ppu_pixel(s, 8u, 8u) == COL_YELLOW); /* BR corner */
  CHECK(ppu_pixel(s, 7u, 0u) == 0x4000u);    /* no flip: TL cell col 7 is empty */
  /* H flip (0x4000): qx ^= 1 and cell_col = 7 - cell_col, so (7,0) samples the TR corner. */
  vram_put(s, 0x0000u, 0x10u, 0x40u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 7u, 0u) == COL_GREEN);
  CHECK(ppu_pixel(s, 0u, 0u) == 0x4000u); /* the mirrored local col 7 is empty */
  /* V flip (0x8000): qy ^= 1 and cell_row = 7 - cell_row, so (0,7) samples the BL corner. */
  vram_put(s, 0x0000u, 0x10u, 0x80u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 7u) == COL_BLUE);
  CHECK(ppu_pixel(s, 0u, 0u) == 0x4000u);
  /* HV flip (0xC000): (7,7) samples the BR corner. */
  vram_put(s, 0x0000u, 0x10u, 0xC0u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 7u, 7u) == COL_YELLOW);
  CHECK(ppu_pixel(s, 0u, 0u) == 0x4000u);
  free(snes);
  free(image);
}

/* 16x16 doubles each map screen to 512x512 pixels; bit 9 of the masked coordinate selects the screen. */
static void case_ppu_mode1_bg16_scroll_mapsize(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_mode1_bg16_machine(0x11u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 3u, COL_BLUE);
  tile_solid(s, 0x4000u, 0x10u, 4u, 1u);
  tile_solid(s, 0x4000u, 0x11u, 4u, 2u);
  tile_solid(s, 0x4000u, 0x12u, 4u, 3u);
  pw(s, 0x07u, 0x01u); /* BG1 map at word 0, 64x32 */
  vram_put(s, 0x0000u, 0x10u, 0x00u); /* screen 0, word 0: tile 0x10 */
  vram_put(s, 0x0400u, 0x11u, 0x00u); /* screen 1, word 0x400: tile 0x11 */
  ppu_mode1_bg16_finish(snes);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED); /* HOFS 0 -> screen 0 */
  /* HOFS = 512 (0x0200): xx = 512, bit 9 = 1 selects screen 1 (word 0x400). */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x02u);
  CHECK(s->snes_ppu_hofs[0] == 512u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_GREEN);
  /* Control: BG1SC 0x03 (64x64), HOFS = VOFS = 512 -> screen 3 (word 0xC00) entry C3. */
  pw(s, 0x07u, 0x03u);
  vram_put(s, 0xC00u, 0x12u, 0x00u);
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x02u);
  CHECK(s->snes_ppu_vofs[0] == 512u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_BLUE);
  CHECK(ppu_pixel(s, 0u, 0u) != COL_GREEN); /* the larger map and scroll select a different screen */
  free(snes);
  free(image);
}

/* 4bpp BG1 (palette 3 -> CGRAM 50) vs 8x8 BG2 and 2bpp BG3 (palette 3 -> CGRAM 14), with priority. */
static void case_ppu_mode1_bg16_palette_priority(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_mode1_bg16_machine(0x51u, 0x07u, &image); /* BG1 16x16, BG2 8x8, BG3 16x16 */
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 2u, COL_GREEN); /* BG2 palette 0 pixel 2 */
  cg_put(s, 14u, COL_BLUE); /* BG3 palette 3 pixel 2: 3*4+2 = 14 */
  cg_put(s, 50u, COL_RED);  /* BG1 palette 3 pixel 2: 3*16+2 = 50 */
  /* BG1 16x16 entry palette 3 (bits 12:10) priority 1 (bit 13): 0x40 | 0xC00 | 0x2000 = 0x2C40.
   * Base tile 0x40 keeps the written tiles clear of the 0/1/16/17 quadrants an empty entry resolves to. */
  tile_solid(s, 0x4000u, 0x40u, 4u, 2u);
  vram_put(s, 0x0000u, 0x40u, 0x2Cu);
  /* BG2 8x8 entry tile 0x60 priority 1: 0x60 | 0x2000 = 0x2060. */
  tile_solid(s, 0x6000u, 0x60u, 4u, 2u);
  vram_put(s, 0x0400u, 0x60u, 0x20u);
  /* BG3 16x16 cell at map word 0x801 (x 16..31), palette 3, tile 0x70: 0x70 | 0xC00 = 0x0C70. */
  tile_solid(s, 0x8000u, 0x70u, 2u, 2u);
  tile_solid(s, 0x8000u, 0x71u, 2u, 2u);
  tile_solid(s, 0x8000u, 0x80u, 2u, 2u);
  tile_solid(s, 0x8000u, 0x81u, 2u, 2u);
  vram_put(s, 0x0801u, 0x70u, 0x0Cu);
  ppu_mode1_bg16_finish(snes);
  /* At (0,0) BG1 priority 1 (rank 9) beats BG2 priority 1 (rank 8). */
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);
  /* Control: clear the BG1 entry priority bit (0x0C40) -> BG1 low (rank 6) loses to BG2 high (rank 8). */
  vram_put(s, 0x0000u, 0x40u, 0x0Cu);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_GREEN);
  CHECK(ppu_pixel(s, 0u, 0u) != COL_RED);
  /* BG3 2bpp palette 3 pixel 2 = CGRAM 14 in the top quadrants. The bottom quadrants are pinned by
   * ppu.mode1-bg16-quadrants and ppu.mode1-bg16-wrap; asserting them here would couple this palette/priority
   * case to the sys-m1-bg16-quadrant row, whose declared set stays the layout cases. */
  CHECK(ppu_pixel(s, 18u, 2u) == COL_BLUE);  /* TL 0x70 */
  CHECK(ppu_pixel(s, 26u, 2u) == COL_BLUE);  /* TR 0x71 */
  free(snes);
  free(image);
}

/* Mixed per-layer size bits: bit 4/5/6 choose BG1/BG2/BG3; bit 7 has no Mode 1 effect. */
static superfriendo_core_snes *ppu_mixed_scene(uint32_t bgmode, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_mode1_bg16_machine(bgmode, 0x07u, image);
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 3u, COL_BLUE);
  cg_put(s, 4u, COL_YELLOW);
  cg_put(s, 5u, COL_MAGENTA);
  cg_put(s, 6u, COL_CYAN);
  /* BG1 16x16 cell at (0,0): TL 0x10 -> C1, TR 0x11 -> C2. */
  tile_solid(s, 0x4000u, 0x10u, 4u, 1u);
  tile_solid(s, 0x4000u, 0x11u, 4u, 2u);
  vram_put(s, 0x0000u, 0x10u, 0x00u);
  /* BG2 cell at y=32: base 0x30 -> C3, TR 0x31 -> C4. */
  tile_solid(s, 0x6000u, 0x30u, 4u, 3u);
  tile_solid(s, 0x6000u, 0x31u, 4u, 4u);
  /* BG3 cell at y=64: base 0x50 -> C5, TR 0x51 -> C6 (2bpp, so palette 1 with pixels 1/2). */
  tile_solid(s, 0x8000u, 0x50u, 2u, 1u);
  tile_solid(s, 0x8000u, 0x51u, 2u, 2u);
  return snes;
}

static void case_ppu_mode1_bg16_mixed(void) {
  uint8_t *image;
  uint8_t *image2;
  uint8_t *image3;
  /* 0x51: BG1 16x16, BG2 8x8, BG3 16x16. */
  superfriendo_core_snes *snes = ppu_mixed_scene(0x51u, &image);
  /* 0x91: bit 7 set, BG1 16x16, BG2/BG3 8x8. */
  superfriendo_core_snes *bit7 = ppu_mixed_scene(0x91u, &image2);
  /* 0x71: control toggles bit 5 so BG2 becomes 16x16. */
  superfriendo_core_snes *control = ppu_mixed_scene(0x71u, &image3);
  superfriendo_core_sys *s = &snes->state;
  superfriendo_core_sys *b = &bit7->state;
  superfriendo_core_sys *c = &control->state;
  /* BG2 8x8 row (y>>3 = 4) and BG3 16x16 row (y>>4 = 4); BG3 entry palette 1 (0x400) -> CGRAM 4+1..2. */
  vram_put(s, 0x0480u, 0x30u, 0x00u);
  vram_put(s, 0x0880u, 0x50u, 0x04u);
  ppu_mode1_bg16_finish(snes);
  CHECK(ppu_pixel(s, 2u, 2u) == COL_RED);     /* BG1 16x16 TL */
  CHECK(ppu_pixel(s, 10u, 2u) == COL_GREEN);  /* BG1 16x16 TR */
  CHECK(ppu_pixel(s, 2u, 34u) == COL_BLUE);   /* BG2 8x8 base */
  CHECK(ppu_pixel(s, 10u, 34u) == 0x4000u);   /* BG2 8x8: x 8..15 reads empty word 0x481 */
  CHECK(ppu_pixel(s, 2u, 66u) == COL_MAGENTA);/* BG3 16x16 TL */
  CHECK(ppu_pixel(s, 10u, 66u) == COL_CYAN);  /* BG3 16x16 TR */
  /* 0x91: BG1 stays 16x16; bit 7 set does not make BG2/BG3 16x16. */
  vram_put(b, 0x0480u, 0x30u, 0x00u); /* BG2 8x8 row */
  vram_put(b, 0x0900u, 0x50u, 0x04u); /* BG3 8x8 row (y>>3 = 8) */
  ppu_mode1_bg16_finish(bit7);
  CHECK(ppu_pixel(b, 2u, 2u) == COL_RED);
  CHECK(ppu_pixel(b, 10u, 2u) == COL_GREEN);
  CHECK(ppu_pixel(b, 2u, 34u) == COL_BLUE);
  CHECK(ppu_pixel(b, 10u, 34u) == 0x4000u);
  CHECK(ppu_pixel(b, 2u, 66u) == COL_MAGENTA);
  CHECK(ppu_pixel(b, 10u, 66u) == 0x4000u); /* BG3 still 8x8 despite bit 7 */
  /* Control 0x71: bit 5 set makes BG2 16x16, so (10,34) becomes the TR quadrant tile 0x31. */
  vram_put(c, 0x0440u, 0x30u, 0x00u); /* BG2 16x16 row (y>>4 = 2) */
  vram_put(c, 0x0880u, 0x50u, 0x04u);
  ppu_mode1_bg16_finish(control);
  CHECK(ppu_pixel(c, 2u, 34u) == COL_BLUE);
  CHECK(ppu_pixel(c, 10u, 34u) == COL_YELLOW); /* toggling bit 5 changes the asserted pixel */
  CHECK(ppu_pixel(c, 10u, 34u) != 0x4000u);
  free(snes);
  free(bit7);
  free(control);
  free(image);
  free(image2);
  free(image3);
}

/* Scroll registers: write-twice latch through the renderer, the low-three-bit quirk and the 64x32 screen. */
static void case_ppu_scroll(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t r;
  uint32_t c;
  ppu_basic_regs(s, 0x01u, 0x01u);
  pw(s, 0x07u, 0x01u); /* BG1 map at word 0, 64x32 */
  pw(s, 0x0Bu, 0x02u); /* BG1 characters at byte $4000 */
  cg_put(s, 0u, 0x4000u);
  cg_put(s, 1u, COL_RED);
  cg_put(s, 17u, COL_GREEN);
  cg_put(s, 49u, COL_MAGENTA);
  tile_solid(s, 0x4000u, 1u, 4u, 1u);
  for (r = 0u; r < 4u; r++)
    for (c = 0u; c < 32u; c++) vram_put(s, r * 32u + c, 1u, (((c + r) & 1u) != 0u) ? 0x04u : 0u);
  vram_put(s, 0x0400u, 1u, 0x0Cu); /* second screen, col 0 row 0: palette 3 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED && ppu_pixel(s, 8u, 0u) == COL_GREEN && ppu_pixel(s, 0u, 8u) == COL_GREEN);
  /* HOFS = 8 (low byte first, then high byte): column 1 moves to x = 0. */
  pw(s, 0x0Du, 0x08u);
  pw(s, 0x0Du, 0x00u);
  CHECK(s->snes_ppu_hofs[0] == 8u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_GREEN && ppu_pixel(s, 8u, 0u) == COL_RED);
  /* VOFS = 8 as well: map (1,1) is palette 0 again. */
  pw(s, 0x0Eu, 0x08u);
  pw(s, 0x0Eu, 0x00u);
  CHECK(s->snes_ppu_vofs[0] == 8u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED && ppu_pixel(s, 8u, 0u) == COL_GREEN);
  /* HOFS = 256 selects the second screen of the 64x32 map. */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x01u);
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x00u);
  CHECK(s->snes_ppu_hofs[0] == 256u && s->snes_ppu_vofs[0] == 0u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_MAGENTA && ppu_pixel(s, 8u, 0u) == 0x4000u);
  /* Latch quirk: writing $07 then $00 keeps the low three bits of the previous horizontal write. */
  pw(s, 0x0Du, 0x07u);
  pw(s, 0x0Du, 0x00u);
  CHECK(s->snes_ppu_hofs[0] == 7u);
  /* The vertical register uses the previous byte of ANY scroll write: $12 to BG2VOFS, then $01 to BG1VOFS. */
  pw(s, 0x10u, 0x12u);
  pw(s, 0x0Eu, 0x01u);
  CHECK(s->snes_ppu_vofs[0] == 0x112u && s->snes_ppu_vofs[1] == 0x200u); /* ($12 << 8 | previous byte 0) & $3FF */
  /* Negative control: a single write (no second byte) cannot scroll; the pixel keeps the earlier value. */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Du, 0x08u); /* one write only: (8 << 8) & 0x3FF = 0 */
  CHECK(s->snes_ppu_hofs[0] == 0u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);
  free(snes);
  free(image);
}
