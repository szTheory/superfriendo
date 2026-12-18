/*
 * dma_cases.h - general-DMA address-adjust cases (Phase 63; prefix dma.). Included once by core_tests.c after
 * header_cases.h, so load_dma_image, case_failf, CHECK and the snes envelope types are already visible.
 * Every expected value is a literal derived by hand from the register handlers and the authored guest operands;
 * the core's own output is never the oracle.
 *
 * The fixtures are the original generated images under fixtures/dma/ (fixtures/dma/dma-diag.spec, tools/gen-dma.c,
 * scripts/gen-dma.sh), regenerated into $CHECK_OUT/fixtures/dma-source/run-a by ensure_dma_fixtures. Each image is
 * a 32 KiB LoROM guest that programs channel 0 and triggers $420B; the case writes the 16-byte source block
 * $7E:0200..$020F = 11 22 33 44 55 66 77 88 99 AA BB CC DD EE FF 01 AFTER power-on, because power-on fills WRAM
 * from the seed. The guest never writes that block.
 *
 * The $4300 control byte is emitted as the first instruction's immediate operand, at file offset 0x0001 in every
 * image (the spec's declared fixed_vram_control_offset/fixed_oam_control_offset/decrement_control_offset). A base
 * run uses the image's declared control byte unchanged, so checks/dma-controls.sh can patch that one byte in a copy
 * of the live image and prove the case fails for its own reason; a sub-run patches that byte in the in-memory image
 * before power-on, so only the declared control byte changes.
 *
 * $43n0 bits 4-3 are the A-bus address step: 00 increment, 01 fixed, 10 decrement, 11 fixed. Bit 5 is unused and
 * bit 6 is HDMA-indirect only; general DMA ignores both. The adjust applies after each byte's write and is not
 * gated by the direction bit.
 */
#define DMA_CONTROL_OFFSET 1u /* the $4300 immediate operand, file offset 0x0001 in fixtures/dma/dma-diag.spec */

/* The authored 16-byte source block. Distinct bytes make fixed (one byte repeated) and increment (ascending)
 * distinguishable; 0x99 at $7E0208 is what the pre-fix increment reads for the decrement case's first word. */
static void dma_load_source_block(superfriendo_core_sys *s) {
  static const uint8_t block[16] = {
      0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u, 0x77u, 0x88u,
      0x99u, 0xAAu, 0xBBu, 0xCCu, 0xDDu, 0xEEu, 0xFFu, 0x01u};
  uint32_t i;
  for (i = 0u; i < 16u; i++) s->wram[0x0200u + i] = block[i];
}

static superfriendo_core_snes *dma_power_on_image(uint8_t *image, uint32_t image_bytes) {
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  if (snes == (superfriendo_core_snes *)0) case_failf("allocation failed");
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, image, image_bytes);
  if (refusal != (const char *)0) case_failf("generated DMA image refused: %s", refusal);
  return snes;
}

/* Write the source block after power-on, run the guest past its STP, and require a clean target. The guest
 * programs channel 0 and writes $420B early, so the DMA completes before the halt; a target below one frame
 * (357368 clocks) keeps the run from crossing a frame boundary. */
static void dma_run_guest(superfriendo_core_snes *snes) {
  superfriendo_core_sys *s = &snes->state;
  dma_load_source_block(s);
  if (superfriendo_core_sys_run(s, 90000u) != SUPERFRIENDO_RUN_TARGET || s->fault != SUPERFRIENDO_FAULT_NONE)
    case_failf("DMA guest run failed fault=%u clock=%llu pc=%04X", (unsigned)s->fault,
               (unsigned long long)s->clock, (unsigned)s->pc);
}

static uint32_t dma_vram_word(const superfriendo_core_sys *s, uint32_t word) {
  return (uint32_t)s->snes_vram[word * 2u] | ((uint32_t)s->snes_vram[word * 2u + 1u] << 8);
}

static uint32_t dma_a1t(const superfriendo_core_sys *s) {
  return (uint32_t)s->snes_dma_regs[0][2] | ((uint32_t)s->snes_dma_regs[0][3] << 8);
}

/* dma.fixed-vram (DMAD-01, DMAD-02, EVID-01): a fixed-source VRAM fill. The guest sets VMAIN 0x80 (word increment
 * after $2119, selector 0 => step 1), VRAM word $0000, BBAD $18, A1T $0200 bank $7E, count 8, then triggers $420B.
 * Mode 1 writes $2118 (low) then $2119 (high) per unit, so each pair forms one word at increasing word addresses
 * $0000..$0003. Adjust 01 (fixed) keeps A1T at $0200 for all eight reads, so every A read returns $7E0200 = 0x11 and
 * every word is 0x1111; A1T ends $0200. The sub-runs patch only the control byte: 0x19 (adjust 11 => fixed), 0x29
 * (bit 5 set, adjust 01 => fixed, bit 5 unused) and 0x49 (bit 6 set, adjust 01 => fixed, bit 6 ignored by general
 * DMA). All keep mode 1 (low three bits 001), so the B pattern and the words are unchanged.
 *
 * Pre-fix RED: the superseded rule reads bit 6 as fixed and bit 5 as decrement; with both clear, control 0x09
 * increments, so the A reads are $0200,$0201,... = 0x11,0x22,... and VRAM word $0000 = 0x2211. That is the control
 * signature the RED transcript must carry, not a setup failure. */
static void case_dma_fixed_vram(void) {
  static const uint32_t controls[4] = {0x09u, 0x19u, 0x29u, 0x49u};
  uint32_t image_bytes = 0u;
  uint8_t *image = load_dma_image("diag-dma-fixed-vram.sfc", &image_bytes);
  uint32_t v;
  for (v = 0u; v < 4u; v++) {
    superfriendo_core_snes *snes;
    superfriendo_core_sys *s;
    uint32_t w;
    /* v = 0 keeps the image's declared control byte (0x09) so the changed-control check can patch that byte in a
     * copy of the live image; the three sub-runs patch it in memory only. */
    if (v > 0u) image[DMA_CONTROL_OFFSET] = (uint8_t)controls[v];
    snes = dma_power_on_image(image, image_bytes);
    s = &snes->state;
    dma_run_guest(snes);
    for (w = 0u; w < 4u; w++) {
      uint32_t got = dma_vram_word(s, w);
      if (got != 0x1111u)
        case_failf("control 0x%02X VRAM word $%04X expected 0x1111, got 0x%04X", (unsigned)controls[v], (unsigned)w,
                   (unsigned)got);
    }
    if (dma_a1t(s) != 0x0200u)
      case_failf("control 0x%02X A1T expected 0x0200, got 0x%04X", (unsigned)controls[v], (unsigned)dma_a1t(s));
    free(snes);
  }
  free(image);
  printf("DMA fixed-vram controls=0x09,0x19,0x29,0x49 words=4 expected=0x1111 a1t=0x0200\n");
}

/* dma.fixed-oam (DMAD-01, DMAD-02, EVID-02): a fixed-source OAM fill. The guest sets forced blank ($2100 0x80),
 * OAM address $0000 ($2102/$2103), BBAD $04, A1T $0200 bank $7E, count 8, then triggers $420B. Mode 0 writes one
 * byte per unit to $2104; the $2104 handler latches on an even OAM address and stores the pair on an odd address,
 * so eight writes of the fixed 0x11 set OAM[0..7] = 0x11 and leave the OAM address at 8. Adjust 01 (fixed) keeps
 * A1T at $0200, so every A read returns $7E0200 = 0x11; an even count is required for the latch/store pairing.
 *
 * The 0x18 sub-run patches only the control byte to 0x18 (mode 0, adjust 11 => fixed, the roadmap literal); eight
 * fixed reads of $7E0200 = 0x11 give OAM[0..7] = 0x11, OAM address 8 and A1T stays $0200. The non-vacuity control
 * is sys-dma-adjust-3-fixed, which makes adjust 11 increment: the sub-run then reads OAM[1] = 0x22 while the base
 * 0x08 still passes, so the kill is attributable to this sub-run.
 *
 * Pre-fix RED: the superseded rule increments (bits 5/6 clear), so the A reads are $0200..$0207 = 11,22,33,44,
 * 55,66,77,88 and OAM[1] = 0x22. That is the control signature the RED transcript must carry. */
static void case_dma_fixed_oam(void) {
  uint32_t image_bytes = 0u;
  uint8_t *image = load_dma_image("diag-dma-fixed-oam.sfc", &image_bytes);
  superfriendo_core_snes *snes = dma_power_on_image(image, image_bytes);
  superfriendo_core_sys *s = &snes->state;
  uint32_t i;
  dma_run_guest(snes);
  for (i = 0u; i < 8u; i++) {
    uint32_t got = s->snes_oam[i];
    if (got != 0x11u) case_failf("OAM[%u] expected 0x11, got 0x%02X", (unsigned)i, (unsigned)got);
  }
  if (s->snes_ppu_oam_addr != 8u)
    case_failf("OAM address expected 8 after eight writes, got 0x%03X", (unsigned)s->snes_ppu_oam_addr);
  if (dma_a1t(s) != 0x0200u) case_failf("A1T expected 0x0200, got 0x%04X", (unsigned)dma_a1t(s));
  free(snes);

  /* 0x18 sub-run: mode 0, adjust 11 => fixed (the roadmap literal). Power on a fresh machine from the patched
   * image so the guest re-programs $4300 from the in-memory byte. Same expected values as the base 0x08 run. */
  image[DMA_CONTROL_OFFSET] = 0x18u;
  snes = dma_power_on_image(image, image_bytes);
  s = &snes->state;
  dma_run_guest(snes);
  for (i = 0u; i < 8u; i++)
    if (s->snes_oam[i] != 0x11u)
      case_failf("0x18 OAM[%u] expected 0x11, got 0x%02X", (unsigned)i, (unsigned)s->snes_oam[i]);
  if (s->snes_ppu_oam_addr != 8u)
    case_failf("0x18 OAM address expected 8, got 0x%03X", (unsigned)s->snes_ppu_oam_addr);
  if (dma_a1t(s) != 0x0200u) case_failf("0x18 A1T expected 0x0200, got 0x%04X", (unsigned)dma_a1t(s));
  free(snes);
  free(image);
  printf("DMA fixed-oam controls=0x08,0x18 oam=8 expected=0x11 a1t=0x0200\n");
}

/* dma.decrement (DMAD-01, DMAD-03, EVID-03): a descending-source VRAM fill. The guest sets VMAIN 0x80, VRAM word
 * $0100, BBAD $18, A1T $0207 bank $7E, count 8, then triggers $420B. Adjust 10 (decrement) advances A1T down after
 * each byte: the A reads are $0207..$0200 = 88 77 66 55 44 33 22 11, so mode 1 pairs them into VRAM words
 * $0100..$0103 = 0x7788,0x5566,0x3344,0x1122 and A1T ends $01FF. The $FFFF-wrap decrement is NOT exercised (the
 * source starts at $0207); a wrap fixture is deferred and recorded not_tested.
 *
 * The 0x10 sub-run runs FIRST: mode 0, adjust 10 => decrement (the roadmap literal). Mode 0 writes only $2118, and
 * VMAIN 0x80 increments only after $2119, so every write lands on word $0100's low byte; the eight descending reads
 * $0207..$0200 = 88 77 66 55 44 33 22 11 leave the surviving low byte 0x11 and A1T ends $01FF. Its non-vacuity
 * control is sys-dma-adjust-superseded; because this sub-run runs first, the mutant's first failure is attributable
 * to it (the base 0x11 run is also killed). The base run restores the image's declared control byte (not a hardcoded
 * 0x11) so checks/dma-controls.sh can still patch that byte in its copy of the live image.
 *
 * Pre-fix RED: the superseded rule increments, so the A reads are $0207,$0208,... = 0x88,0x99 (the source block
 * carries 0x99 at $7E0208), and VRAM word $0100 = 0x9988. That is the control signature the RED transcript must
 * carry. */
static void case_dma_decrement(void) {
  static const uint32_t expected[4] = {0x7788u, 0x5566u, 0x3344u, 0x1122u};
  uint32_t image_bytes = 0u;
  uint8_t *image = load_dma_image("diag-dma-decrement.sfc", &image_bytes);
  uint8_t declared = image[DMA_CONTROL_OFFSET];
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  uint32_t w;

  image[DMA_CONTROL_OFFSET] = 0x10u;
  snes = dma_power_on_image(image, image_bytes);
  s = &snes->state;
  dma_run_guest(snes);
  if (s->snes_vram[0x0100u * 2u] != 0x11u)
    case_failf("0x10 VRAM $0100 low byte expected 0x11, got 0x%02X", (unsigned)s->snes_vram[0x0100u * 2u]);
  if (dma_a1t(s) != 0x01FFu) case_failf("0x10 A1T expected 0x01FF, got 0x%04X", (unsigned)dma_a1t(s));
  free(snes);

  image[DMA_CONTROL_OFFSET] = declared;
  snes = dma_power_on_image(image, image_bytes);
  s = &snes->state;
  dma_run_guest(snes);
  for (w = 0u; w < 4u; w++) {
    uint32_t got = dma_vram_word(s, 0x0100u + w);
    if (got != expected[w])
      case_failf("VRAM word $%04X expected 0x%04X, got 0x%04X", (unsigned)(0x0100u + w), (unsigned)expected[w],
                 (unsigned)got);
  }
  if (dma_a1t(s) != 0x01FFu) case_failf("A1T expected 0x01FF, got 0x%04X", (unsigned)dma_a1t(s));
  free(snes);
  free(image);
  printf("DMA decrement controls=0x10,0x11 words=4 expected=0x7788..0x1122 a1t=0x01ff\n");
}

/* dma.adjust-unused-bits (DMAD-01, DMAD-04): bit 5 is unused and bit 6 is HDMA-indirect only, so neither may change
 * a general-DMA channel's A-bus step. This reuses the fixed-vram image and patches only the $4300 control byte:
 *   0x20 (bit 5 set, mode 0, adjust 00) must increment: A1T $0200 -> $0208 after eight bytes.
 *   0x40 (bit 6 set, mode 0, adjust 00) must increment too (the direct DMAD-04 pin: bit 6 must NOT force a fixed
 *        fill). Because the patch also selects mode 0, all eight writes go to $2118 and VMAIN 0x80 increments only
 *        after $2119, so only the last increment read survives at word $0000's low byte: the last source byte, 0x88.
 * Asserting A1T (not only VRAM) is the robust observable; the pre-fix 0x20 path decrements into unwritten WRAM.
 *
 * Pre-fix RED: the superseded rule reads bit 5 as decrement, so the 0x20 sub-run ends A1T at $01F8 (0x0200 - 8).
 * That is the control signature the RED transcript must carry. */
static void case_dma_adjust_unused_bits(void) {
  static const uint32_t controls[2] = {0x20u, 0x40u};
  uint32_t image_bytes = 0u;
  uint8_t *image = load_dma_image("diag-dma-fixed-vram.sfc", &image_bytes);
  uint32_t v;
  for (v = 0u; v < 2u; v++) {
    superfriendo_core_snes *snes;
    superfriendo_core_sys *s;
    image[DMA_CONTROL_OFFSET] = (uint8_t)controls[v];
    snes = dma_power_on_image(image, image_bytes);
    s = &snes->state;
    dma_run_guest(snes);
    if (dma_a1t(s) != 0x0208u)
      case_failf("control 0x%02X A1T expected 0x0208, got 0x%04X", (unsigned)controls[v], (unsigned)dma_a1t(s));
    if (controls[v] == 0x40u) {
      uint32_t got = s->snes_vram[0];
      if (got != 0x88u)
        case_failf("control 0x40 VRAM $0000 low byte expected 0x88, got 0x%02X", (unsigned)got);
    }
    free(snes);
  }
  free(image);
  printf("DMA adjust-unused-bits controls=0x20,0x40 a1t=0x0208\n");
}

