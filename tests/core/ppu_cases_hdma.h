/*
 * ppu_cases_hdma.h - HDMA diagnostics (plan 06-04; D6-04), included by core_tests.c after ppu_cases_obj.h.
 * Original in-test tables, register scripts and one CPU guest; hand-derived expectations; a negative control
 * in every case. HDMA writes go through the PPU register path, so the PPU write log shows each pattern.
 */

static void hdma_regs(superfriendo_core_sys *s, uint32_t c, uint32_t dmap, uint32_t bbad, uint32_t a1t, uint32_t bank, uint32_t dasb) {
  uint32_t base = 0x4300u + c * 16u;
  iow(s, base + 0u, dmap);
  iow(s, base + 1u, bbad);
  iow(s, base + 2u, a1t & 0xFFu);
  iow(s, base + 3u, a1t >> 8);
  iow(s, base + 4u, bank);
  iow(s, base + 7u, dasb);
}

/* A backdrop-only mode-0 machine with CGRAM entry 0 black, display on, ready for tables in WRAM. */
static superfriendo_core_snes *hdma_machine(uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, 0x01u, 0x00u);
  cg_put(s, 0u, 0u);
  pw(s, 0x00u, 0x0Fu);
  return snes;
}

static uint32_t hdma_last_reg(const superfriendo_core_sys *s, uint32_t back) {
  return s->snes_ppu_log[(s->snes_ppu_log_count - back) & (SUPERFRIENDO_SNES_PPU_LOG_ENTRIES - 1u)][1] & 0xFFu;
}

static uint32_t hdma_last_value(const superfriendo_core_sys *s, uint32_t back) {
  return (s->snes_ppu_log[(s->snes_ppu_log_count - back) & (SUPERFRIENDO_SNES_PPU_LOG_ENTRIES - 1u)][1] >> 8) & 0xFFu;
}

/* Run one pattern against a one-line table; returns the superfriendo_core_snes (caller frees) with log evidence in it. */
static superfriendo_core_snes *hdma_pattern_run(uint32_t dmap, uint8_t **image) {
  superfriendo_core_snes *snes = hdma_machine(image);
  superfriendo_core_sys *s = &snes->state;
  s->wram[0x1000u] = 0x01u; /* one line, not repeated */
  s->wram[0x1001u] = 0xA1u;
  s->wram[0x1002u] = 0xA2u;
  s->wram[0x1003u] = 0xA3u;
  s->wram[0x1004u] = 0xA4u;
  s->wram[0x1005u] = 0x00u; /* end of table */
  hdma_regs(s, 0u, dmap, 0x34u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  return snes;
}

/* Transfer patterns 0-7: the B-bus registers written, in order, are the hand-derived offsets from $2134.
 * Patterns 6 and 7 are aliases of 2 and 3 (same offsets, same byte count). */
static void case_ppu_hdma_patterns(void) {
  /* pattern: offsets  0: 0 | 1: 0,1 | 2: 0,0 | 3: 0,0,1,1 | 4: 0,1,2,3 | 5: 0,1,0,1 | 6: 0,0 | 7: 0,0,1,1 ; data A1..A4 in table order */
  static const uint32_t length[8] = {1u, 2u, 2u, 4u, 4u, 4u, 2u, 4u};
  static const uint32_t offsets[8][4] = {{0u, 0u, 0u, 0u}, {0u, 1u, 0u, 0u}, {0u, 0u, 0u, 0u}, {0u, 0u, 1u, 1u},
                                         {0u, 1u, 2u, 3u}, {0u, 1u, 0u, 1u}, {0u, 0u, 0u, 0u}, {0u, 0u, 1u, 1u}};
  uint32_t mode;
  uint32_t i;
  uint8_t *image;
  superfriendo_core_snes *snes;
  for (mode = 0u; mode < 8u; mode++) {
    superfriendo_core_sys *s;
    snes = hdma_pattern_run(mode, &image);
    s = &snes->state;
    for (i = 0u; i < length[mode]; i++) {
      uint32_t back = length[mode] - i;
      if (hdma_last_reg(s, back) != 0x34u + offsets[mode][i] || hdma_last_value(s, back) != 0xA1u + i)
        case_failf("pattern %u write %u expected reg %02x value %02x, got reg %02x value %02x", (unsigned)mode, (unsigned)i,
                   (unsigned)(0x34u + offsets[mode][i]), (unsigned)(0xA1u + i), (unsigned)hdma_last_reg(s, back),
                   (unsigned)hdma_last_value(s, back));
    }
    /* Exactly `length` writes happened in the last frame's line 0: the entry before them is not an HDMA write. */
    CHECK((s->snes_ppu_log[(s->snes_ppu_log_count - length[mode]) & (SUPERFRIENDO_SNES_PPU_LOG_ENTRIES - 1u)][0] & 0xFFFFu) == 0u);
    CHECK((s->snes_ppu_log[(s->snes_ppu_log_count - length[mode]) & (SUPERFRIENDO_SNES_PPU_LOG_ENTRIES - 1u)][0] >> 16) == 0u);
    free(snes);
    free(image);
  }
  /* Patterns 2 and 3 differ in their third write (reg $34 against $35): the contrast the control relies on. */
  snes = hdma_pattern_run(2u, &image);
  CHECK(hdma_last_reg(&snes->state, 1u) == 0x34u);
  free(snes);
  free(image);
  snes = hdma_pattern_run(3u, &image);
  CHECK(hdma_last_reg(&snes->state, 2u) == 0x35u);
  free(snes);
  free(image);
}

/* The B-to-A direction bit (DMAP bit 7) is a tested refusal: the channel ends at frame start and nothing is written.
 * Non-vacuity is carried by ppu.hdma-patterns, which runs the same one-line table with the direction bit clear and
 * sees four pattern-3 writes; this control repeats that shape and requires the write count to advance. */
static void case_ppu_hdma_btoa(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = hdma_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t before;
  s->wram[0x1000u] = 0x01u;
  s->wram[0x1001u] = 0xA1u;
  hdma_regs(s, 0u, 0x83u, 0x34u, 0x1000u, 0x7Eu, 0x7Eu); /* DMAP $83: pattern 3, direction B-to-A */
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 1u);
  before = s->snes_ppu_log_count;
  ppu_run_frames(s, 2u);
  CHECK(s->snes_ppu_log_count == before);
  free(snes);
  free(image);
  /* Control: the same table with the direction bit clear writes, so the silence above is the refusal. */
  snes = hdma_machine(&image);
  s = &snes->state;
  s->wram[0x1000u] = 0x01u;
  s->wram[0x1001u] = 0xA1u;
  hdma_regs(s, 0u, 0x03u, 0x34u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 1u);
  before = s->snes_ppu_log_count;
  ppu_run_frames(s, 2u);
  CHECK(s->snes_ppu_log_count > before);
  free(snes);
  free(image);
}

/* The mid-frame $43n0 guard: the DMAP control is latched at frame start, so a hostile mid-frame rewrite to pattern 5
 * changes nothing until the next frame start. Channel 0 runs pattern 3 (BBAD $34; offsets 0,0,1,1 -> registers
 * $34,$34,$35,$35) from a repeat table of ten lines, so the checked line (line 3, inside the block) transfers four
 * bytes. The direct data pointer advances four bytes per transfer and has passed the A1..A4 row by line 3, so the
 * assertion covers the offsets and the four-write count, never the data values. 0x1010 is cleared so the wrong-start
 * mutant (which reads its counter there, 0x10 from the high byte of the start) ends the channel instead of transferring. */
static void case_ppu_hdma_midframe_dmap(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = hdma_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t before;
  uint32_t i;
  s->wram[0x1000u] = 0x8Au; /* repeat, ten lines */
  s->wram[0x1001u] = 0xA1u;
  s->wram[0x1002u] = 0xA2u;
  s->wram[0x1003u] = 0xA3u;
  s->wram[0x1004u] = 0xA4u;
  s->wram[0x1005u] = 0x00u;
  s->wram[0x1010u] = 0x00u;
  hdma_regs(s, 0u, 0x03u, 0x34u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  CHECK(superfriendo_core_sys_run(s, s->clock + (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * 2u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_line >= 1u && s->snes_line <= 222u);
  before = s->snes_ppu_log_count;
  iow(s, 0x4300u, 0x05u); /* hostile mid-frame rewrite to pattern 5 */
  CHECK(superfriendo_core_sys_run(s, s->clock + (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_ppu_log_count == before + 4u);
  for (i = 0u; i < 4u; i++) {
    uint32_t want = i < 2u ? 0x34u : 0x35u; /* latched pattern 3 offsets 0,0,1,1 */
    if (hdma_last_reg(s, 4u - i) != want)
      case_failf("mid-frame latched write %u expected reg %02x got %02x", (unsigned)i, (unsigned)want, (unsigned)hdma_last_reg(s, 4u - i));
  }
  free(snes);
  free(image);
  /* Control: the same rewrite at a frame boundary (after line 0, before the next frame start) takes effect next
   * frame, where the writes follow pattern 5's offsets 0,1,0,1 ($34,$35,$34,$35). */
  snes = hdma_machine(&image);
  s = &snes->state;
  s->wram[0x1000u] = 0x8Au;
  s->wram[0x1001u] = 0xA1u;
  s->wram[0x1002u] = 0xA2u;
  s->wram[0x1003u] = 0xA3u;
  s->wram[0x1004u] = 0xA4u;
  s->wram[0x1005u] = 0x00u;
  s->wram[0x1010u] = 0x00u;
  hdma_regs(s, 0u, 0x03u, 0x34u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  iow(s, 0x4300u, 0x05u); /* after frame 3's line 0, before frame 4's start */
  ppu_run_frames(s, 1u);
  for (i = 0u; i < 4u; i++) {
    uint32_t want = (i & 1u) == 0u ? 0x34u : 0x35u; /* pattern 5 offsets 0,1,0,1 */
    if (hdma_last_reg(s, 4u - i) != want)
      case_failf("frame-boundary rewrite write %u expected reg %02x got %02x", (unsigned)i, (unsigned)want, (unsigned)hdma_last_reg(s, 4u - i));
  }
  free(snes);
  free(image);
}

/* The frame-start DMAP latch governs the entry parse, not only the per-line pattern: the indirect bit (DMAP bit 6)
 * decides in snes_hdma_next_entry whether the next entry is a counter byte alone (direct) or a counter plus a
 * two-byte data address (indirect). A mid-frame $43n0 rewrite that flips bit 6 must not move that parse.
 * Primary: a direct channel (DMAP $03) runs a three-line repeat block of RED at $1000 (one 4-byte data set per
 * line), then a one-line block at $100D whose four data bytes are GREEN. The rewrite to $43 lands after line 1; at
 * line 2's end the latched $03 reads the $100D counter and takes the four table bytes $100E-$1011 (00 00 E0 03) for
 * line 3. A live $43 read instead parses $100E-$100F as an indirect address ($0000) and line 3 writes four zero
 * bytes from $7E:0000. */
static void case_ppu_hdma_indirect_latch(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = hdma_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t at = 0x1000u;
  uint32_t i;
  s->wram[at++] = 0x83u; /* three lines, repeat */
  for (i = 0u; i < 3u; i++) {
    s->wram[at++] = 0x00u; s->wram[at++] = 0x00u; s->wram[at++] = COL_RED & 0xFFu; s->wram[at++] = COL_RED >> 8;
  }
  s->wram[at++] = 0x01u; /* one line, no repeat */
  s->wram[at++] = 0x00u; s->wram[at++] = 0x00u; s->wram[at++] = COL_GREEN & 0xFFu; s->wram[at++] = COL_GREEN >> 8;
  s->wram[at++] = 0x00u;
  hdma_regs(s, 0u, 0x03u, 0x21u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  CHECK(superfriendo_core_sys_run(s, s->clock + (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS) == SUPERFRIENDO_RUN_TARGET);
  iow(s, 0x4300u, 0x43u); /* hostile mid-frame rewrite: indirect bit set, the latched $03 still governs */
  CHECK(superfriendo_core_sys_run(s, s->clock + (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * 2u) == SUPERFRIENDO_RUN_TARGET);
  /* line 2 keeps the repeat block's third RED set, line 3 takes the latched-direct GREEN set; four writes each */
  for (i = 0u; i < 4u; i++) {
    uint32_t want_red = i < 2u ? 0x00u : (i == 2u ? (COL_RED & 0xFFu) : (COL_RED >> 8));
    uint32_t want = i < 2u ? 0x00u : (i == 2u ? (COL_GREEN & 0xFFu) : (COL_GREEN >> 8));
    if (hdma_last_value(s, 8u - i) != want_red)
      case_failf("latched direct line 2 byte %u expected %02x got %02x", (unsigned)i, (unsigned)want_red, (unsigned)hdma_last_value(s, 8u - i));
    if (hdma_last_value(s, 4u - i) != want)
      case_failf("latched direct line 3 byte %u expected %02x got %02x", (unsigned)i, (unsigned)want, (unsigned)hdma_last_value(s, 4u - i));
  }
  free(snes);
  free(image);
  /* Control: start indirect ($43) and rewrite $4300 to direct ($03) mid-frame. The latched $43 still reads the
   * two-byte address at $1004-$1005 ($3000) at line 2's end, so line 3 writes the GREEN set at $7E:3000. A live $03
   * read would instead take the four table bytes $1004-$1007 (00 30 00 00) for line 3. */
  snes = hdma_machine(&image);
  s = &snes->state;
  s->wram[0x1000u] = 0x83u;
  s->wram[0x1001u] = 0x00u;
  s->wram[0x1002u] = 0x20u; /* indirect data at $7E:2000 */
  s->wram[0x1003u] = 0x01u;
  s->wram[0x1004u] = 0x00u;
  s->wram[0x1005u] = 0x30u; /* indirect data at $7E:3000 */
  s->wram[0x1006u] = 0x00u;
  for (i = 0u; i < 3u; i++) {
    s->wram[0x2000u + i * 4u] = 0x00u; s->wram[0x2001u + i * 4u] = 0x00u;
    s->wram[0x2002u + i * 4u] = COL_RED & 0xFFu; s->wram[0x2003u + i * 4u] = COL_RED >> 8;
  }
  s->wram[0x3000u] = 0x00u; s->wram[0x3001u] = 0x00u;
  s->wram[0x3002u] = COL_GREEN & 0xFFu; s->wram[0x3003u] = COL_GREEN >> 8;
  hdma_regs(s, 0u, 0x43u, 0x21u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  CHECK(superfriendo_core_sys_run(s, s->clock + (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS) == SUPERFRIENDO_RUN_TARGET);
  iow(s, 0x4300u, 0x03u); /* hostile mid-frame rewrite: indirect bit clear, the latched $43 still governs */
  CHECK(superfriendo_core_sys_run(s, s->clock + (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * 2u) == SUPERFRIENDO_RUN_TARGET);
  for (i = 0u; i < 4u; i++) {
    uint32_t want = i < 2u ? 0x00u : (i == 2u ? (COL_GREEN & 0xFFu) : (COL_GREEN >> 8));
    if (hdma_last_value(s, 4u - i) != want)
      case_failf("latched indirect line 3 byte %u expected %02x got %02x", (unsigned)i, (unsigned)want, (unsigned)hdma_last_value(s, 4u - i));
  }
  free(snes);
  free(image);
}

/* Line counter and repeat bit through the picture: backdrop colour per line from a CGRAM table (pattern 3 writes
 * the address twice, then the two colour bytes). */
static void hdma_counter_table(superfriendo_core_sys *s, uint32_t repeat_byte) {
  static const uint16_t colors[5] = {COL_RED, COL_GREEN, COL_BLUE, COL_YELLOW, COL_MAGENTA};
  uint32_t at = 0x1000u;
  uint32_t k;
  s->wram[at++] = 0x05u; /* five lines, one transfer */
  s->wram[at++] = 0u; s->wram[at++] = 0u; s->wram[at++] = colors[0] & 0xFFu; s->wram[at++] = colors[0] >> 8;
  s->wram[at++] = (uint8_t)repeat_byte; /* three lines, a transfer on each when the repeat bit is set */
  for (k = 1u; k < 4u; k++) {
    s->wram[at++] = 0u; s->wram[at++] = 0u; s->wram[at++] = colors[k] & 0xFFu; s->wram[at++] = colors[k] >> 8;
  }
  s->wram[at++] = 0x02u; /* two lines */
  s->wram[at++] = 0u; s->wram[at++] = 0u; s->wram[at++] = colors[4] & 0xFFu; s->wram[at++] = colors[4] >> 8;
  s->wram[at++] = 0x00u;
}

static void case_ppu_hdma_counter(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = hdma_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t y;
  hdma_counter_table(s, 0x83u);
  hdma_regs(s, 0u, 0x03u, 0x21u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  for (y = 0u; y < 224u; y++) {
    uint32_t want = y < 5u ? COL_RED : (y == 5u ? COL_GREEN : (y == 6u ? COL_BLUE : (y == 7u ? COL_YELLOW : COL_MAGENTA)));
    if (ppu_pixel(s, 5u, y) != want) case_failf("repeat line %u expected %04x got %04x", (unsigned)y, (unsigned)want, (unsigned)ppu_pixel(s, 5u, y));
  }
  free(snes);
  free(image);
  /* Negative control: the same table with the repeat bit clear transfers once, then reads a zero counter and ends. */
  snes = hdma_machine(&image);
  s = &snes->state;
  hdma_counter_table(s, 0x03u);
  hdma_regs(s, 0u, 0x03u, 0x21u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  for (y = 0u; y < 224u; y++) {
    uint32_t want = y < 5u ? COL_RED : COL_GREEN;
    if (ppu_pixel(s, 5u, y) != want) case_failf("no-repeat line %u expected %04x got %04x", (unsigned)y, (unsigned)want, (unsigned)ppu_pixel(s, 5u, y));
  }
  free(snes);
  free(image);
}

/* Line counts at and above 0x40 and the repeat flag together (a mask on the counter must keep bits 0-6 as the count and
 * bit 7 as repeat). Table: [repeat_byte] 64 lines with a CGRAM transfer on every line when repeating (alternating red
 * and green), $7F = 127 lines of blue, $21 = 33 lines of yellow. 64 + 127 + 33 = 224 visible lines. With repeat_byte
 * $C0 the first block alternates; with $40 (the repeat bit clear, the same 64-line count) it transfers once. */
static void hdma_linecount_table(superfriendo_core_sys *s, uint32_t repeat_byte) {
  uint32_t at = 0x1000u;
  uint32_t k;
  uint32_t n = (repeat_byte & 0x80u) != 0u ? 64u : 1u;
  s->wram[at++] = (uint8_t)repeat_byte;
  for (k = 0u; k < n; k++) {
    uint32_t col = (k & 1u) == 0u ? COL_RED : COL_GREEN;
    s->wram[at++] = 0u; s->wram[at++] = 0u; s->wram[at++] = col & 0xFFu; s->wram[at++] = col >> 8;
  }
  s->wram[at++] = 0x7Fu;
  s->wram[at++] = 0u; s->wram[at++] = 0u; s->wram[at++] = COL_BLUE & 0xFFu; s->wram[at++] = COL_BLUE >> 8;
  s->wram[at++] = 0x21u;
  s->wram[at++] = 0u; s->wram[at++] = 0u; s->wram[at++] = COL_YELLOW & 0xFFu; s->wram[at++] = COL_YELLOW >> 8;
  s->wram[at++] = 0x00u;
}

static void case_ppu_hdma_linecount(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = hdma_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t y;
  hdma_linecount_table(s, 0xC0u);
  hdma_regs(s, 0u, 0x03u, 0x21u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  for (y = 0u; y < 224u; y++) {
    uint32_t want = y < 64u ? ((y & 1u) == 0u ? COL_RED : COL_GREEN) : (y < 191u ? COL_BLUE : COL_YELLOW);
    if (ppu_pixel(s, 5u, y) != want) case_failf("linecount line %u expected %04x got %04x", (unsigned)y, (unsigned)want, (unsigned)ppu_pixel(s, 5u, y));
  }
  free(snes);
  free(image);
  /* Negative control: count $40 without the repeat bit is the same 64 lines but one transfer (red for all of them);
   * the $7F entry still lasts 127 lines, so the boundaries at lines 64 and 191 do not move. */
  snes = hdma_machine(&image);
  s = &snes->state;
  hdma_linecount_table(s, 0x40u);
  hdma_regs(s, 0u, 0x03u, 0x21u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  for (y = 0u; y < 224u; y++) {
    uint32_t want = y < 64u ? COL_RED : (y < 191u ? COL_BLUE : COL_YELLOW);
    if (ppu_pixel(s, 5u, y) != want) case_failf("no-repeat linecount line %u expected %04x got %04x", (unsigned)y, (unsigned)want, (unsigned)ppu_pixel(s, 5u, y));
  }
  free(snes);
  free(image);
}

/* Two channels at once (CGRAM colour and INIDISP brightness) and the enable mask as the control. */
static uint32_t hdma_channels_run(uint32_t enable, uint32_t *late_pixel) {
  uint8_t *image;
  superfriendo_core_snes *snes = hdma_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t early;
  s->wram[0x1000u] = 0x01u; /* channel 0: one transfer of red */
  s->wram[0x1001u] = 0u; s->wram[0x1002u] = 0u; s->wram[0x1003u] = COL_RED & 0xFFu; s->wram[0x1004u] = COL_RED >> 8;
  s->wram[0x1005u] = 0x00u;
  s->wram[0x1100u] = 0x05u; /* channel 1: five lines at brightness 7, then five at 15 */
  s->wram[0x1101u] = 0x07u;
  s->wram[0x1102u] = 0x05u;
  s->wram[0x1103u] = 0x0Fu;
  s->wram[0x1104u] = 0x00u;
  hdma_regs(s, 0u, 0x03u, 0x21u, 0x1000u, 0x7Eu, 0x7Eu);
  hdma_regs(s, 1u, 0x00u, 0x00u, 0x1100u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, enable);
  ppu_run_frames(s, 3u);
  early = ppu_pixel(s, 5u, 0u);
  *late_pixel = ppu_pixel(s, 5u, 5u);
  free(snes);
  free(image);
  return early;
}

static void case_ppu_hdma_channels(void) {
  uint32_t late;
  uint32_t early = hdma_channels_run(0x03u, &late);
  /* Brightness 7 scales red 31 to floor(31 * 7 / 15) = 14; brightness 15 leaves it at 31. */
  CHECK(early == 0x000Eu && late == COL_RED);
  early = hdma_channels_run(0x01u, &late); /* control: channel 1 disabled, brightness stays 15 */
  CHECK(early == COL_RED && late == COL_RED);
}

/* Indirect tables: a two-line repeat entry reads two data sets through the pointer; the pointer advances. */
static uint32_t hdma_indirect_run(uint32_t first, uint32_t second, uint32_t *second_line, uint32_t *ptr_after) {
  uint8_t *image;
  superfriendo_core_snes *snes = hdma_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t line0;
  s->wram[0x1000u] = 0x82u; /* two lines, repeat, indirect */
  s->wram[0x1001u] = 0x00u;
  s->wram[0x1002u] = 0x20u; /* data at $7E:2000 */
  s->wram[0x1003u] = 0x00u;
  s->wram[0x2000u] = 0u; s->wram[0x2001u] = 0u; s->wram[0x2002u] = first & 0xFFu; s->wram[0x2003u] = first >> 8;
  s->wram[0x2004u] = 0u; s->wram[0x2005u] = 0u; s->wram[0x2006u] = second & 0xFFu; s->wram[0x2007u] = second >> 8;
  hdma_regs(s, 0u, 0x43u, 0x21u, 0x1000u, 0x7Eu, 0x7Eu);
  iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  line0 = ppu_pixel(s, 5u, 0u);
  *second_line = ppu_pixel(s, 5u, 1u);
  /* The run returned at the frame boundary, after line 0 of the new frame (pointer $2004); three lines later the
   * second data set has been read as well (pointer $2008). */
  CHECK(superfriendo_core_sys_run(s, s->clock + (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * 3u) == SUPERFRIENDO_RUN_TARGET);
  *ptr_after = s->snes_dma_regs[0][5] | (s->snes_dma_regs[0][6] << 8);
  free(snes);
  free(image);
  return line0;
}

static void case_ppu_hdma_indirect(void) {
  uint32_t second;
  uint32_t ptr;
  uint32_t first = hdma_indirect_run(COL_RED, COL_GREEN, &second, &ptr);
  if (first != COL_RED || second != COL_GREEN || ptr != 0x2008u)
    case_failf("indirect expected 001f/03e0/2008, got %04x/%04x/%04x", (unsigned)first, (unsigned)second, (unsigned)ptr);
  first = hdma_indirect_run(COL_BLUE, COL_YELLOW, &second, &ptr); /* control: different data, different picture */
  CHECK(first == COL_BLUE && second == COL_YELLOW && ptr == 0x2008u);
}

/* A CPU guest programs channel 0 with real register writes and a ROM table; `first_count` is the control knob. */
static superfriendo_core_snes *hdma_guest_run(uint32_t first_count, uint8_t **image_out) {
  uint8_t program[128];
  static const uint8_t table[11] = {0x00u, 0x00u, 0x00u, 0x1Fu, 0x00u, 0x04u, 0x00u, 0x00u, 0xE0u, 0x03u, 0x00u};
  uint32_t at = 0u;
  uint32_t i;
  uint8_t *image;
  superfriendo_core_snes *snes;
  at = gp_write(program, at, 0x4300u, 0x03u);
  at = gp_write(program, at, 0x4301u, 0x21u);
  at = gp_write(program, at, 0x4302u, 0x00u);
  at = gp_write(program, at, 0x4303u, 0x88u);
  at = gp_write(program, at, 0x4304u, 0x00u);
  at = gp_write(program, at, 0x2100u, 0x0Fu);
  at = gp_write(program, at, 0x420Cu, 0x01u);
  program[at++] = 0xDBu; /* STP */
  image = ppu_image_new(program, at);
  for (i = 0u; i < 11u; i++) image[0x0800u + i] = table[i];
  image[0x0800u] = (uint8_t)first_count;
  snes = ppu_boot(image);
  ppu_run_frames(&snes->state, 4u);
  *image_out = image;
  return snes;
}

static void case_ppu_hdma_guest(void) {
  uint8_t *image_a;
  uint8_t *image_b;
  superfriendo_core_snes *a = hdma_guest_run(4u, &image_a);
  superfriendo_core_snes *b = hdma_guest_run(8u, &image_b);
  uint32_t y;
  for (y = 0u; y < 224u; y++) {
    if (ppu_pixel(&a->state, 5u, y) != (y < 4u ? COL_RED : COL_GREEN))
      case_failf("guest table 4+4 line %u got %04x", (unsigned)y, (unsigned)ppu_pixel(&a->state, 5u, y));
    if (ppu_pixel(&b->state, 5u, y) != (y < 8u ? COL_RED : COL_GREEN))
      case_failf("guest table 8+4 line %u got %04x", (unsigned)y, (unsigned)ppu_pixel(&b->state, 5u, y));
  }
  CHECK(ppu_pixel(&a->state, 5u, 4u) != ppu_pixel(&b->state, 5u, 4u)); /* control: the first count moves the change */
  free(a);
  free(b);
  free(image_a);
  free(image_b);
}
