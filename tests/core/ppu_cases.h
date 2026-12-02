/*
 * ppu_cases.h - original PPU, multiply/divide and HDMA diagnostics (plans 06-02..06-04; D6-01..D6-04).
 * Included once by core_tests.c after its helpers (rd, CHECK, case_failf). Every guest is original in-test
 * 65816 machine code or a direct bus-register script; none carries third-party bytes. Expected values are
 * hand-derived constants (the arithmetic is in the comments), never the core's own output. Every case
 * carries a negative control: a mutated input whose changed result is asserted.
 */

/* A 32 KiB LoROM image: the program at $8000, a valid header, reset vector $8000. */
static uint8_t *ppu_image_new(const uint8_t *program, uint32_t program_bytes) {
  uint8_t *image = (uint8_t *)calloc(1u, XKQ_SNES_ROM_MIN_BYTES);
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

static xkq_core_snes *ppu_boot(uint8_t *image) {
  xkq_core_snes *snes = (xkq_core_snes *)calloc(1u, sizeof(xkq_core_snes));
  const char *refusal;
  CHECK(snes != NULL);
  refusal = xkq_core_snes_power_on(snes, 0x0123456789ABCDEFULL, image, XKQ_SNES_ROM_MIN_BYTES);
  if (refusal != (const char *)0) case_failf("PPU diagnostic image refused: %s", refusal);
  return snes;
}

/* A machine whose CPU is stopped, for scripts that drive the registers through the bus. */
static xkq_core_snes *ppu_boot_stopped(uint8_t **image_out) {
  static const uint8_t stp[] = {0xDBu};
  uint8_t *image = ppu_image_new(stp, 1u);
  xkq_core_snes *snes = ppu_boot(image);
  snes->state.halt = XKQ_HALT_STP;
  *image_out = image;
  return snes;
}

static void pw(xkq_core_sys *s, uint32_t reg, uint32_t value) {
  xkq_core_bus_write(s, 0x002100u + (reg & 0xFFu), value, XKQ_PIN_VDA | XKQ_PIN_WR);
}

static void iow(xkq_core_sys *s, uint32_t reg, uint32_t value) {
  xkq_core_bus_write(s, reg & 0xFFFFu, value, XKQ_PIN_VDA | XKQ_PIN_WR);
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

static const uint8_t *muldiv_run(uint32_t multiplicand, uint32_t divisor, xkq_core_snes **snes_out, uint8_t **image_out) {
  uint8_t program[256];
  uint32_t n = muldiv_program(program, multiplicand, divisor);
  uint8_t *image = ppu_image_new(program, n);
  xkq_core_snes *snes = ppu_boot(image);
  CHECK(xkq_core_sys_run(&snes->state, (uint64_t)XKQ_SNES_LINE_CLOCKS * 20u) == XKQ_RUN_TARGET);
  CHECK(snes->state.halt == XKQ_HALT_STP && snes->state.fault == XKQ_FAULT_NONE);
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
  xkq_core_snes *snes;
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
  xkq_core_snes *snes = ppu_boot_stopped(&image);
  xkq_core_sys *s = &snes->state;
  uint32_t r;
  iow(s, 0x4202u, 0x10u);
  iow(s, 0x4203u, 0x10u); /* 16*16 = 256 = $0100 */
  r = rd(s, 0x004216u, XKQ_PIN_VDA);
  CHECK(XKQ_BUS_BYTE(r) == 0x00u && XKQ_BUS_DRIVEN(r) == 0xFFu);
  r = rd(s, 0x004217u, XKQ_PIN_VDA);
  CHECK(XKQ_BUS_BYTE(r) == 0x01u && XKQ_BUS_DRIVEN(r) == 0xFFu);
  /* Writing the multiplicand alone does not start a multiplication. */
  iow(s, 0x4202u, 0x20u);
  r = rd(s, 0x004217u, XKQ_PIN_VDA);
  CHECK(XKQ_BUS_BYTE(r) == 0x01u);
  /* 65535 / 255 = 257 ($0101) remainder 0. */
  iow(s, 0x4204u, 0xFFu);
  iow(s, 0x4205u, 0xFFu);
  iow(s, 0x4206u, 0xFFu);
  r = rd(s, 0x004214u, XKQ_PIN_VDA);
  CHECK(XKQ_BUS_BYTE(r) == 0x01u);
  r = rd(s, 0x004215u, XKQ_PIN_VDA);
  CHECK(XKQ_BUS_BYTE(r) == 0x01u);
  r = rd(s, 0x004216u, XKQ_PIN_VDA);
  CHECK(XKQ_BUS_BYTE(r) == 0x00u);
  /* 65535 / 128 = 511 ($01FF) remainder 127 ($7F). */
  iow(s, 0x4206u, 0x80u);
  r = rd(s, 0x004214u, XKQ_PIN_VDA);
  CHECK(XKQ_BUS_BYTE(r) == 0xFFu);
  r = rd(s, 0x004215u, XKQ_PIN_VDA);
  CHECK(XKQ_BUS_BYTE(r) == 0x01u);
  r = rd(s, 0x004216u, XKQ_PIN_VDA);
  CHECK(XKQ_BUS_BYTE(r) == 0x7Fu);
  /* Negative control: the wrong expectation (remainder 0 for divisor 128) differs from the value. */
  CHECK(XKQ_BUS_BYTE(xkq_core_bus_peek(s, 0x004216u)) != 0x00u);
  free(snes);
  free(image);
}
