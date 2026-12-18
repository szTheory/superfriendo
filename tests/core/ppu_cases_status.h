/*
 * ppu_cases_status.h - $2137 SLHV latch and $213C/$213D/$213F counter-read diagnostics (plan 61-01; BEAM-02),
 * included by core_tests.c after ppu_cases_m7.h. Direct bus scripts on a stopped CPU; every expected value is
 * hand-derived from the model rules below (the arithmetic is in the comments), never read from a run.
 *
 * Beam arithmetic (master clocks; SUPERFRIENDO_SNES_LINE_CLOCKS = 1364):
 *   A PPU register read (bus row 2) takes 6 master clocks. snes_read_effect settles the beam to start + 6 BEFORE
 *   the latch runs, so a $2137 read started at horizontal h latches OPHCT = (h + 6) >> 2.
 *   $2137 latches H = snes_horizontal >> 2 (9 bits) and V = snes_line (9 bits) only when counter_latch (bit 18)
 *   is 0; a second $2137 read while latched does not overwrite the pair (the 0-to-1 transition rule).
 *   $213C/$213D return the selected byte of the latched counter: low byte first (selector 0), then the high byte
 *   as bit 8 in bit 0 of the byte; each read toggles its selector (bit 19 for OPHCT, bit 20 for OPVCT).
 *   $213F clears the latch and both selectors after its value is sampled (read-side reset).
 *   A peek (superfriendo_core_bus_peek) never enters snes_read_effect, so it cannot latch: the state is identical.
 */

/* The packed beam word: bits 8:0 H, 17:9 V, 18 latch, 19 OPHCT byte selector, 20 OPVCT byte selector. */
#define STATUS_BEAM_H(s) ((s)->snes_ppu_beam & 0x1FFu)
#define STATUS_BEAM_V(s) (((s)->snes_ppu_beam >> 9) & 0x1FFu)
#define STATUS_BEAM_LATCH(s) (((s)->snes_ppu_beam >> 18) & 1u)
#define STATUS_BEAM_RESET(s) (((s)->snes_ppu_beam >> 18) & 7u) /* bits 18, 19 and 20 all clear */

/* A stopped CPU advances at most to the next frame boundary per run call, so loop until the absolute target. */
static void status_run_to(superfriendo_core_sys *s, uint64_t target) {
  uint32_t guard = 0u;
  while (s->clock < target) {
    CHECK(superfriendo_core_sys_run(s, target) == SUPERFRIENDO_RUN_TARGET);
    if (++guard > 256u)
      case_failf("status_run_to made no progress (clock %llu target %llu)", (unsigned long long)s->clock, (unsigned long long)target);
  }
  CHECK(s->clock == target && s->fault == SUPERFRIENDO_FAULT_NONE);
}

/* The first start of `line` after the current clock on the s0 beam grid (the grid repeats every field). */
static uint64_t status_line_clock_after(const superfriendo_core_sys *s, uint32_t line) {
  uint64_t at = s0_line_event_clock(s, line);
  while (at <= s->clock) at += (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD;
  return at;
}

/* Pin the power-on beam to line 0 horizontal 0. The seeded poweron-v1 phase (0..357367) otherwise starts the
 * machine at an arbitrary line and horizontal; this case's clock arithmetic is derived from a line-0 start, so
 * phase0 (a model input, not derived state) is set to 0 with the matching timeline fields. */
static void status_pin_line0(superfriendo_core_sys *s) {
  s->phase0 = 0u;
  s->snes_line = 0u;
  s->snes_horizontal = 0u;
  s->snes_vblank = 0u;
  s->snes_next_line_clock = SUPERFRIENDO_SNES_LINE_CLOCKS;
  s->snes_event_cursor = 0u;
}

static void case_ppu_slhv_latch(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  uint8_t *before = (uint8_t *)malloc(sizeof(*s));
  uint64_t t5;
  CHECK(before != NULL);
  t5 = s0_line_event_clock(s, 5u);
  status_run_to(s, t5 + 400u);
  CHECK(s->snes_line == 5u && s->snes_horizontal == 400u);

  /* A peek cannot latch: it calls bus_device_word only, so the whole machine state is byte-identical after it. */
  memcpy(before, s, sizeof(*s));
  (void)superfriendo_core_bus_peek(s, 0x002137u);
  CHECK(memcmp(before, s, sizeof(*s)) == 0);
  CHECK(STATUS_BEAM_LATCH(s) == 0u);

  /* First $2137 read: settles to horizontal 406, so OPHCT = 406 >> 2 = 101 and OPVCT = snes_line = 5. */
  (void)rd(s, 0x002137u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->clock == t5 + 406u);
  CHECK(STATUS_BEAM_LATCH(s) == 1u && STATUS_BEAM_H(s) == 101u && STATUS_BEAM_V(s) == 5u);

  /* Advance 200 clocks to horizontal 606; the second $2137 read settles to 612 but must NOT overwrite the latched
   * pair (bit 18 already 1), so OPHCT stays 101 even though the live H is now 153. */
  status_run_to(s, s->clock + 200u);
  CHECK(s->snes_horizontal == 606u);
  (void)rd(s, 0x002137u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->clock == t5 + 612u);
  CHECK(STATUS_BEAM_LATCH(s) == 1u && STATUS_BEAM_H(s) == 101u);

  /* $213F clears the latch and both selectors after its value is sampled (settles to horizontal 618). */
  (void)rd(s, 0x00213Fu, SUPERFRIENDO_PIN_VDA);
  CHECK(s->clock == t5 + 618u);
  CHECK(STATUS_BEAM_RESET(s) == 0u);

  /* The guard is clear again: the next $2137 read settles to horizontal 624 and re-latches H = 624 >> 2 = 156. */
  (void)rd(s, 0x002137u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->clock == t5 + 624u);
  CHECK(STATUS_BEAM_LATCH(s) == 1u && STATUS_BEAM_H(s) == 156u && STATUS_BEAM_V(s) == 5u);
  free(before);
  free(snes);
  free(image);

  /* Control: a second machine latches at line 7 pre-read horizontal 800; the read settles to 806, OPHCT 201. */
  snes = ppu_boot_stopped(&image);
  s = &snes->state;
  status_run_to(s, s0_line_event_clock(s, 7u) + 800u);
  CHECK(s->snes_line == 7u && s->snes_horizontal == 800u);
  (void)rd(s, 0x002137u, SUPERFRIENDO_PIN_VDA);
  CHECK(STATUS_BEAM_LATCH(s) == 1u && STATUS_BEAM_H(s) == 201u && STATUS_BEAM_V(s) == 7u);
  free(snes);
  free(image);
}

static void case_ppu_ophct_opvct(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t read;
  uint64_t t5 = s0_line_event_clock(s, 5u);
  status_run_to(s, t5 + 400u);
  CHECK(s->snes_line == 5u && s->snes_horizontal == 400u);

  /* Latch at line 5 pre-read horizontal 400 (settles to 406): OPHCT = 101 = 0x65, OPVCT = 5 = 0x05. */
  (void)rd(s, 0x002137u, SUPERFRIENDO_PIN_VDA);
  CHECK(STATUS_BEAM_H(s) == 101u && STATUS_BEAM_V(s) == 5u);

  /* $213C: OPHCT low byte 0x65, then its high byte (bit 8 clear) as 0x00; the selector toggles each read. */
  read = rd(s, 0x00213Cu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x65u);
  read = rd(s, 0x00213Cu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x00u);

  /* $213D: OPVCT low byte 0x05, then its high byte (bit 8 clear) as 0x00. */
  read = rd(s, 0x00213Du, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x05u);
  read = rd(s, 0x00213Du, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x00u);

  /* $213F clears the latch and both selectors after its value is sampled. */
  (void)rd(s, 0x00213Fu, SUPERFRIENDO_PIN_VDA);
  CHECK(STATUS_BEAM_RESET(s) == 0u);

  /* Control: the reset clears bits 18/19/20 but not the latched counter bits, so a $213C read right after the
   * reset returns the last latched H low byte 0x65 with selector 0. It toggles bit 19; the following $213F puts
   * the selectors back to 0 for the re-latch below (each re-latch is preceded by a $213F because the 0-to-1 guard
   * would otherwise suppress it). */
  read = rd(s, 0x00213Cu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x65u);
  (void)rd(s, 0x00213Fu, SUPERFRIENDO_PIN_VDA);
  CHECK(STATUS_BEAM_RESET(s) == 0u);

  /* Re-latch later on line 5: advance to pre-read horizontal 1354; the $2137 read settles to 1360 so OPHCT =
   * 1360 >> 2 = 340 = 0x154, and $213C returns 0x54 then 0x01. */
  status_run_to(s, s->clock + (1354u - s->snes_horizontal));
  CHECK(s->snes_line == 5u && s->snes_horizontal == 1354u);
  (void)rd(s, 0x002137u, SUPERFRIENDO_PIN_VDA);
  CHECK(STATUS_BEAM_LATCH(s) == 1u && STATUS_BEAM_H(s) == 340u && STATUS_BEAM_V(s) == 5u);
  read = rd(s, 0x00213Cu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x54u);
  read = rd(s, 0x00213Cu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x01u);

  /* $213F clears again; advance to the next line 260 (the grid repeats every field) pre-read horizontal 400 and
   * latch: OPVCT = 260 = 0x104, OPHCT = 101, so $213D returns 0x04 then 0x01. */
  (void)rd(s, 0x00213Fu, SUPERFRIENDO_PIN_VDA);
  CHECK(STATUS_BEAM_RESET(s) == 0u);
  status_run_to(s, status_line_clock_after(s, 260u) + 400u);
  CHECK(s->snes_line == 260u && s->snes_horizontal == 400u);
  (void)rd(s, 0x002137u, SUPERFRIENDO_PIN_VDA);
  CHECK(STATUS_BEAM_LATCH(s) == 1u && STATUS_BEAM_V(s) == 260u && STATUS_BEAM_H(s) == 101u);
  read = rd(s, 0x00213Du, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x04u);
  read = rd(s, 0x00213Du, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x01u);
  free(snes);
  free(image);
}

/* $2134-$2136 return the low, middle and high bytes of the signed 16x8 product M7A * M7B-high, with no delay
 * and no side effect. Every expected value is hand-derived here; the $4202/$4203 CPU 8x8 path is the control
 * proving the two multiply paths differ. */
static void case_ppu_mul2134(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t r;

  /* M7A = +512 (0x0200), M7B high byte = +3 (0x0300): 512 * 3 = 1536 = 0x000600, so the low, middle and
   * high product bytes are 0x00, 0x06 and 0x00. */
  m7_w16(s, 0x1Bu, 0x0200u);
  m7_w16(s, 0x1Cu, 0x0300u);
  r = rd(s, 0x002134u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x00u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  r = rd(s, 0x002135u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x06u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  r = rd(s, 0x002136u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x00u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);

  /* Control A: the CPU $4202/$4203 path is a separate 8x8 product, 2 * 3 = 6 = 0x0006, so $4216/$4217
   * read 0x06/0x00 and cannot be confused with the PPU product above. */
  iow(s, 0x4202u, 0x02u);
  iow(s, 0x4203u, 0x03u);
  r = rd(s, 0x004216u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x06u);
  r = rd(s, 0x004217u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x00u);

  /* Control B: a negative M7B high byte takes the signed-8 extension. M7B = 0xFF00 (-1), so
   * 512 * -1 = -512 = 0xFFFFFE00 and the bytes are 0x00, 0xFE and 0xFF. */
  m7_w16(s, 0x1Cu, 0xFF00u);
  r = rd(s, 0x002134u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x00u);
  r = rd(s, 0x002135u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xFEu);
  r = rd(s, 0x002136u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xFFu);

  /* Control C: change only M7A to +256 (0x0100): 256 * 3 = 768 = 0x000300, so only the middle byte moves
   * from 0x06 to 0x03 and the low and high bytes stay 0x00. */
  m7_w16(s, 0x1Cu, 0x0300u);
  m7_w16(s, 0x1Bu, 0x0100u);
  r = rd(s, 0x002134u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x00u);
  r = rd(s, 0x002135u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x03u);
  r = rd(s, 0x002136u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x00u);

  free(snes);
  free(image);
}

/* $213E STAT77: snes_ppu_stat bit 0 (time-over) maps to register bit 7 and bit 1 (range-over) to bit 6; master/
 * slave bit 5 = 0, PPU1 open bus bit 4 = 0 and version nibble 1. The internal priority enable (bit 2) and base
 * (bits 9:3) are never exposed. PPU1 version 1 is a pinned model constant, not a hardware claim. */
static void case_ppu_stat77(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t r;

  /* No flags: version nibble 1 only. */
  s->snes_ppu_stat = 0u;
  r = rd(s, 0x00213Eu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x01u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);

  /* Time-over and range-over: 0x80 | 0x40 | 0x01 = 0xC1. */
  s->snes_ppu_stat = 0x003u;
  r = rd(s, 0x00213Eu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xC1u);

  /* Priority enable (bit 2) and a nonzero base (bits 9:3) never leak: 0x3FF still reads 0xC1. */
  s->snes_ppu_stat = 0x3FFu;
  r = rd(s, 0x00213Eu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xC1u);

  /* Control: time-over alone -> 0x80 | 0x01 = 0x81. */
  s->snes_ppu_stat = 0x001u;
  r = rd(s, 0x00213Eu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x81u);

  free(snes);
  free(image);
}

/* $213F STAT78: interlace field bit 7, counter-latch bit 6 (the $2137 latch), PPU2 open bus bit 5 = 0, the PAL
 * bit derived from snes_region at bit 4 and the pinned PPU2 version nibble 3. The $213F read samples its value
 * first, then clears the latch (read-side reset), so the latch bit reads 1 once and 0 on the next read. */
static void case_ppu_stat78(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t r;

  /* No latch, field 0, NTSC: version nibble 3 only (PPU2 version 3 is a pinned model constant). */
  CHECK(s->snes_field == 0u && STATUS_BEAM_LATCH(s) == 0u && s->snes_region == SUPERFRIENDO_SNES_REGION_NTSC);
  r = rd(s, 0x00213Fu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x03u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);

  /* A $2137 latch sets bit 6: 0x40 | 0x03 = 0x43. */
  (void)rd(s, 0x002137u, SUPERFRIENDO_PIN_VDA);
  CHECK(STATUS_BEAM_LATCH(s) == 1u);
  r = rd(s, 0x00213Fu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x43u);

  /* The $213F read's post-sample reset cleared the latch: the next read returns 0x03 again. */
  CHECK(STATUS_BEAM_LATCH(s) == 0u);
  r = rd(s, 0x00213Fu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x03u);

  /* Interlace field bit 7: snes_field = 1 -> 0x80 | 0x03 = 0x83 (the NTSC PAL bit stays 0). */
  s->snes_field = 1u;
  r = rd(s, 0x00213Fu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x83u);

  free(snes);
  free(image);
}

/* $4212 bit 6 is the line-granular H-blank model rule (plan 61-03; BEAM-04): set when snes_horizontal is at
 * least 1024 master clocks (SUPERFRIENDO_SNES_VISIBLE_WIDTH * 4), the last 340 clocks of the 1364-clock line,
 * and clear at power-on line 0 horizontal 0. The arm drives bits 7, 6 and 0 (0xC100), so the roadmap's 0x8140
 * test mask over the device word reads 0x8100 when clear and 0x8140 when set.
 *
 * Master-clock costs for the guest below: an opcode or operand fetch in slow LoROM bank 0 is 8, an internal or
 * I/O cycle is 6 (the 6-master-clock CPU:PPU ratio), and a WRAM write is 8; the reset sequence is
 * 8 + 6 + 8 + 8 + 8 + 8 + 8 = 54 clocks.
 *   first  LDA $4212 settles at 54 + 8 + 8 + 8 + 6                =  84  (< 1024: clear)
 *   second LDA $4212 settles at 84 + 32 (STA) + 45*14 (NOPs) + 30 = 776  (< 1024: clear, >= 512)
 *   third  LDA $4212 settles at 776 + 32 + 20*14 (NOPs) + 30      = 1118 (>= 1024: set)
 *   STP ends at 1118 + 32 (STA) + 20 = 1170 < 1364, so the beam never leaves line 0.
 * The three reads discriminate both alternatives: a 512-clock threshold would flip the middle read to set and a
 * 2048-clock threshold would leave the third read clear. */
static void case_ppu_hvboj_hblank(void) {
  uint8_t program[128];
  uint32_t n = 0u;
  uint32_t i;
  uint8_t *image;
  uint8_t *peek_image;
  superfriendo_core_snes *snes;
  superfriendo_core_snes *peek_snes;
  superfriendo_core_sys *s;
  superfriendo_core_sys *p;
  uint32_t peek;
  program[n++] = 0xADu; program[n++] = 0x12u; program[n++] = 0x42u; /* LDA $4212 */
  program[n++] = 0x8Du; program[n++] = 0x10u; program[n++] = 0x00u; /* STA $0010 */
  for (i = 0u; i < 45u; i++) program[n++] = 0xEAu;                   /* 45 NOPs */
  program[n++] = 0xADu; program[n++] = 0x12u; program[n++] = 0x42u; /* LDA $4212 */
  program[n++] = 0x8Du; program[n++] = 0x11u; program[n++] = 0x00u; /* STA $0011 */
  for (i = 0u; i < 20u; i++) program[n++] = 0xEAu;                   /* 20 NOPs */
  program[n++] = 0xADu; program[n++] = 0x12u; program[n++] = 0x42u; /* LDA $4212 */
  program[n++] = 0x8Du; program[n++] = 0x12u; program[n++] = 0x00u; /* STA $0012 */
  program[n++] = 0xDBu;                                              /* STP */

  image = ppu_image_new(program, n);
  snes = ppu_boot(image);
  s = &snes->state;
  status_pin_line0(s);
  status_run_to(s, 1300u);
  CHECK(s->halt == SUPERFRIENDO_HALT_STP && s->fault == SUPERFRIENDO_FAULT_NONE);
  CHECK(s->snes_line == 0u && s->snes_vblank == 0u);
  if ((s->wram[0x10u] & 0xC0u) != 0u || (s->wram[0x11u] & 0xC0u) != 0u || (s->wram[0x12u] & 0xC0u) != 0x40u)
    case_failf("$4212 guest expected bit6 clear/clear/set and bit7 clear, got %02x/%02x/%02x",
               (unsigned)s->wram[0x10u], (unsigned)s->wram[0x11u], (unsigned)s->wram[0x12u]);
  CHECK((s->wram[0x10u] & 0x40u) == 0u && (s->wram[0x10u] & 0x80u) == 0u);
  CHECK((s->wram[0x11u] & 0x40u) == 0u && (s->wram[0x11u] & 0x80u) == 0u);
  CHECK((s->wram[0x12u] & 0x40u) == 0x40u && (s->wram[0x12u] & 0x80u) == 0u);
  free(snes);
  free(image);
  /* The device word's driven mask and the 0x8140 test mask at the same three line-0 beam positions, through a
   * peek (no side effect, no beam settle). pend is cleared and the CPU halted, so only the beam advances. */
  peek_snes = ppu_boot_stopped(&peek_image);
  p = &peek_snes->state;
  CHECK(superfriendo_core_debug_set_regs(p, 0x8000u, 0x01FFu, 0x34u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  p->halt = SUPERFRIENDO_HALT_STP; /* no reset sequence: the clock and beam advance alone */
  status_pin_line0(p);
  status_run_to(p, 48u);
  peek = superfriendo_core_bus_peek(p, 0x004212u);
  if (SUPERFRIENDO_BUS_DRIVEN(peek) != 0xC1u || (peek & 0x8140u) != 0x8100u)
    case_failf("$4212 at horizontal 48 expected driven=C1 mask=8100, got pack=%08x", (unsigned)peek);
  status_run_to(p, 768u);
  peek = superfriendo_core_bus_peek(p, 0x004212u);
  if (SUPERFRIENDO_BUS_DRIVEN(peek) != 0xC1u || (peek & 0x8140u) != 0x8100u)
    case_failf("$4212 at horizontal 768 expected driven=C1 mask=8100, got pack=%08x", (unsigned)peek);
  status_run_to(p, 1176u);
  peek = superfriendo_core_bus_peek(p, 0x004212u);
  if (SUPERFRIENDO_BUS_DRIVEN(peek) != 0xC1u || (peek & 0x8140u) != 0x8140u)
    case_failf("$4212 at horizontal 1176 expected driven=C1 mask=8140, got pack=%08x", (unsigned)peek);
  CHECK(p->snes_line == 0u && p->snes_horizontal == 1176u);
  free(peek_snes);
  free(peek_image);
}

