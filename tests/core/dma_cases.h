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
 * image (the spec's declared fixed_vram_control_offset/fixed_oam_control_offset/decrement_control_offset); a
 * sub-run patches that one byte in the in-memory image before power-on, so only the declared control byte changes.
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
    case_failf("DMA guest run failed fault=%u clock=%llu pc=%04x", (unsigned)s->fault,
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
    image[DMA_CONTROL_OFFSET] = (uint8_t)controls[v];
    snes = dma_power_on_image(image, image_bytes);
    s = &snes->state;
    dma_run_guest(snes);
    for (w = 0u; w < 4u; w++) {
      uint32_t got = dma_vram_word(s, w);
      if (got != 0x1111u)
        case_failf("control 0x%02x VRAM word $%04x expected 0x1111, got 0x%04x", (unsigned)controls[v], (unsigned)w,
                   (unsigned)got);
    }
    if (dma_a1t(s) != 0x0200u)
      case_failf("control 0x%02x A1T expected 0x0200, got 0x%04x", (unsigned)controls[v], (unsigned)dma_a1t(s));
    free(snes);
  }
  free(image);
  printf("DMA fixed-vram controls=0x09,0x19,0x29,0x49 words=4 expected=0x1111 a1t=0x0200\n");
}
