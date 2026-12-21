/*
 * firstframe_cases.h - original first-frame guest cases (Phase 70; prefix firstframe.). Included once by
 * core_tests.c after header_cases.h, so load_firstframe_image, case_failf, CHECK and the snes envelope types
 * are already visible. Every expected value is a literal derived by hand from the renderer, the interrupt
 * bookkeeping and the authored guest operands; the core's own output is never the oracle.
 *
 * The fixture is the original generated image under fixtures/first-frame/ (first-frame.spec, tools/gen-firstframe.c,
 * scripts/gen-firstframe.sh), regenerated into $CHECK_OUT/fixtures/firstframe-source/run-a by
 * ensure_firstframe_fixtures. It is a 32 KiB LoROM guest with the reset vector at file 0x7FFC = 0x8000, the native
 * and emulation NMI vectors at file 0x7FEA / 0x7FFA both 0x8100, the prologue at file 0x0000 and the NMI handler at
 * file 0x0100. The prologue sets forced blank ($2100=0x8F), writes the black backdrop (CGRAM[0]=0x0000) and the red
 * CGRAM[1]=0x001F, fills BG1 tile 0 with colour 1, points BG1's map entry 0 at tile 0, selects Mode 1 / BG1SC map
 * base 1 / BG12NBA char base 0, enables BG1 on the main screen ($212C=1), enables NMI ($4200=0x80) and spins.
 *
 * The visibility basis (Phase 70 CONTEXT, corrected 2026-12-20): with no layer enabled, a red CGRAM[0] would make
 * every pixel equal the frame-boundary backdrop and the locked v1.16 definition would declare the frame not visible.
 * The backdrop is black and the red sits in CGRAM[1] under an enabled BG1, so the third completed frame is a solid
 * non-backdrop red screen and pixel (0,0) is both the asserted 0x001F and the pixel that makes the frame visible.
 *
 * Hand-derived frame arithmetic (canonical seed 0x0123456789ABCDEF):
 *   phase0 = 258567 (seed-derived; a frame is 262 lines * 1364 clocks = 357368 clocks).
 *   The first completed frame publishes at 357368 - 258567 = 98801, the second at 456169 and the third at 813537.
 *   V-Blank starts 224 lines into each frame, so NMI #1 is at 46969, NMI #2 at 404337 (after frame 2's visible lines
 *   and before frame 2 publishes) and NMI #3 at 761705.
 *   Frames 1 and 2 render under forced blank ($2100=0x8F => every pixel 0x0000). The handler writes $2100=0x0F on
 *   count 2, so frame 3 is the first frame rendered at brightness 15: every pixel is CGRAM[1]=0x001F.
 *   Counts 1/2/3 and flags 0/1/1 at the three checkpoints; INIDISP 0x8F/0x0F/0x0F; pixel (0,0) 0x0000/0x0000/0x001F.
 *
 * The family has six images (Phase 70, plan 70-02). firstframe.nmi and firstframe.wai are the positive counterparts
 * (frames 1 and 2 black, frame 3 red 0x001F; counts 1/2/3; flags 0/1/1). The four controls each keep every completed
 * frame black (all pixels 0x0000 at frames 1, 2 and 3, proving the run-level none classification): brightness-zero
 * (handler clears to INIDISP 0x00) and never-clear (NMI disabled) stay spinning; stp (CPU halted before NMI #1) and
 * wai-control (WAI with NMI disabled) are halted.
 *
 * Convention: the core cases assert the 1-based completed-frame progression (frame 3 is the first visible). The
 * Phase 69 observe tool reports the same frame as the 0-based completed-frame ordinal 2. docs/checks.md states both.
 */
#define FIRSTFRAME_SEED 0x0123456789ABCDEFULL
#define FIRSTFRAME_PHASE0 258567u
#define FIRSTFRAME_FRAME1 98801u
#define FIRSTFRAME_FRAME2 456169u
#define FIRSTFRAME_FRAME3 813537u
#define FIRSTFRAME_SETTLE 1000u

/* Frame classification mirrored from the Phase 69 observe tool (fault > advancing > halted > spinning). The
 * firstframe_run_to helper already fails on a fault, so the fault arm is unreachable here; this helper is a
 * deliberate mirror of the tool's precedence, not a second authority (the Phase 69 self-test pins the tool). */
#define FIRSTFRAME_CATEGORY_ADVANCING 0
#define FIRSTFRAME_CATEGORY_HALTED 1
#define FIRSTFRAME_CATEGORY_SPINNING 2

static int firstframe_category(int visible, uint32_t halt) {
  if (visible) return FIRSTFRAME_CATEGORY_ADVANCING;
  if (halt != SUPERFRIENDO_HALT_RUN) return FIRSTFRAME_CATEGORY_HALTED;
  return FIRSTFRAME_CATEGORY_SPINNING;
}

static superfriendo_core_snes *firstframe_power_on_image(uint8_t *image, uint32_t image_bytes) {
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  if (snes == (superfriendo_core_snes *)0) case_failf("allocation failed");
  refusal = superfriendo_core_snes_power_on(snes, FIRSTFRAME_SEED, image, image_bytes);
  if (refusal != (const char *)0) case_failf("generated first-frame image refused: %s", refusal);
  return snes;
}

/* Advance to an absolute target and require a clean target (no fault). */
static void firstframe_run_to(superfriendo_core_snes *snes, uint64_t target) {
  superfriendo_core_sys *s = &snes->state;
  if (superfriendo_core_sys_run(s, target) != SUPERFRIENDO_RUN_TARGET || s->fault != SUPERFRIENDO_FAULT_NONE)
    case_failf("first-frame run to %llu failed fault=%u clock=%llu pc=%04X", (unsigned long long)target,
               (unsigned)s->fault, (unsigned long long)s->clock, (unsigned)s->pc);
}

static uint32_t firstframe_pixel(const superfriendo_core_sys *s, uint32_t x, uint32_t y) {
  size_t i = ((size_t)y * SUPERFRIENDO_SNES_VISIBLE_WIDTH + x) * 2u;
  return (uint32_t)s->snes_framebuffer[i] | ((uint32_t)s->snes_framebuffer[i + 1u] << 8);
}

/* 1 only when every pixel of the published frame equals value. */
static int firstframe_all_pixels(const superfriendo_core_sys *s, uint32_t value) {
  uint32_t x;
  uint32_t y;
  for (y = 0u; y < SUPERFRIENDO_SNES_VISIBLE_HEIGHT; y++)
    for (x = 0u; x < SUPERFRIENDO_SNES_VISIBLE_WIDTH; x++)
      if (firstframe_pixel(s, x, y) != value) return 0;
  return 1;
}

/* firstframe.nmi (FIXT-01) and firstframe.wai (FIXT-02): the positive images. The NMI handler clears forced blank on
 * its second entry, so the third completed frame is the first rendered at brightness 15. The WAI variant reaches the
 * same frame 3 because the NMI at 46969 wakes the CPU out of WAI (sched_wai_wake must accept the NMI edge). See the
 * header comment for the full hand derivation. */
static void firstframe_positive(const char *image_name, const char *label) {
  uint32_t image_bytes = 0u;
  uint8_t *image = load_firstframe_image(image_name, &image_bytes);
  superfriendo_core_snes *snes = firstframe_power_on_image(image, image_bytes);
  superfriendo_core_sys *s = &snes->state;

  if (s->phase0 != FIRSTFRAME_PHASE0)
    case_failf("phase0 expected %u, got %llu", (unsigned)FIRSTFRAME_PHASE0, (unsigned long long)s->phase0);

  /* Frame 1: published at 98801. NMI #1 (count 1) has fired; forced blank still on, so the frame is black. */
  firstframe_run_to(snes, (uint64_t)FIRSTFRAME_FRAME1 + FIRSTFRAME_SETTLE);
  if (s->snes_frame_id != 1u) case_failf("frame 1: snes_frame_id expected 1, got %llu", (unsigned long long)s->snes_frame_id);
  if (s->wram[0x0300u] != 1u) case_failf("frame 1: NMI count expected 1, got %u", (unsigned)s->wram[0x0300u]);
  if (s->wram[0x0301u] != 0u) case_failf("frame 1: cleared flag expected 0, got %u", (unsigned)s->wram[0x0301u]);
  if (s->snes_ppu_inidisp != 0x8Fu) case_failf("frame 1: INIDISP expected 0x8F, got 0x%02X", (unsigned)s->snes_ppu_inidisp);
  if (!firstframe_all_pixels(s, 0x0000u)) case_failf("frame 1: expected every pixel 0x0000 (forced blank)");
  if (s->halt != SUPERFRIENDO_HALT_RUN) case_failf("frame 1: halt expected RUN, got %u", (unsigned)s->halt);

  /* Frame 2: published at 456169. NMI #2 (count 2) fired at 404337 and wrote INIDISP 0x0F, but frame 2's visible
   * lines were already rendered under forced blank, so the frame is still black; the flag is now 1. */
  firstframe_run_to(snes, (uint64_t)FIRSTFRAME_FRAME2 + FIRSTFRAME_SETTLE);
  if (s->snes_frame_id != 2u) case_failf("frame 2: snes_frame_id expected 2, got %llu", (unsigned long long)s->snes_frame_id);
  if (s->wram[0x0300u] != 2u) case_failf("frame 2: NMI count expected 2, got %u", (unsigned)s->wram[0x0300u]);
  if (s->wram[0x0301u] != 1u) case_failf("frame 2: cleared flag expected 1, got %u", (unsigned)s->wram[0x0301u]);
  if (s->snes_ppu_inidisp != 0x0Fu) case_failf("frame 2: INIDISP expected 0x0F, got 0x%02X", (unsigned)s->snes_ppu_inidisp);
  if (!firstframe_all_pixels(s, 0x0000u)) case_failf("frame 2: expected every pixel 0x0000 (rendered under forced blank)");

  /* Frame 3: published at 813537. Rendered at brightness 15 with BG1 enabled, so every pixel is CGRAM[1]=0x001F and
   * pixel (0,0) is the non-backdrop value that makes the frame visible. */
  firstframe_run_to(snes, (uint64_t)FIRSTFRAME_FRAME3 + FIRSTFRAME_SETTLE);
  if (s->snes_frame_id != 3u) case_failf("frame 3: snes_frame_id expected 3, got %llu", (unsigned long long)s->snes_frame_id);
  if (s->wram[0x0300u] != 3u) case_failf("frame 3: NMI count expected 3, got %u", (unsigned)s->wram[0x0300u]);
  if (s->wram[0x0301u] != 1u) case_failf("frame 3: cleared flag expected 1, got %u", (unsigned)s->wram[0x0301u]);
  if (s->snes_ppu_inidisp != 0x0Fu) case_failf("frame 3: INIDISP expected 0x0F, got 0x%02X", (unsigned)s->snes_ppu_inidisp);
  if (firstframe_pixel(s, 0u, 0u) != 0x001Fu)
    case_failf("frame 3: pixel (0,0) expected 0x001F, got 0x%04X", (unsigned)firstframe_pixel(s, 0u, 0u));
  if (!firstframe_all_pixels(s, 0x001Fu)) case_failf("frame 3: expected every pixel 0x001F (solid red BG1)");
  if (s->halt != SUPERFRIENDO_HALT_RUN) case_failf("frame 3: halt expected RUN, got %u", (unsigned)s->halt);

  free(snes);
  free(image);
  printf("FIRSTFRAME %s phase0=%u frames=1,2,3 counts=1,2,3 flags=0,1,1 inidisp=0x8F,0x0F,0x0F pixel00=0x0000,0x0000,0x001F\n",
         label, (unsigned)FIRSTFRAME_PHASE0);
}

static void case_firstframe_nmi(void) { firstframe_positive("firstframe-nmi.sfc", "nmi"); }
static void case_firstframe_wai(void) { firstframe_positive("firstframe-wai.sfc", "wai"); }

/* The four controls share one body: no completed frame in the run is visible (every pixel 0x0000 at frames 1, 2 and 3,
 * proving the run-level `none` classification, not only the final frame), phase0 is the canonical seed value, and the
 * documented tuple holds. The category is computed from the observed visibility and halt, never hard-coded. */
static void firstframe_control(const char *image_name, const char *label, uint32_t want_count, uint32_t want_flag,
                               uint32_t want_inidisp, uint32_t want_halt, int want_category) {
  uint32_t image_bytes = 0u;
  uint8_t *image = load_firstframe_image(image_name, &image_bytes);
  superfriendo_core_snes *snes = firstframe_power_on_image(image, image_bytes);
  superfriendo_core_sys *s = &snes->state;
  int visible;
  int category;

  if (s->phase0 != FIRSTFRAME_PHASE0)
    case_failf("phase0 expected %u, got %llu", (unsigned)FIRSTFRAME_PHASE0, (unsigned long long)s->phase0);

  firstframe_run_to(snes, (uint64_t)FIRSTFRAME_FRAME1 + FIRSTFRAME_SETTLE);
  if (s->snes_frame_id != 1u) case_failf("frame 1: snes_frame_id expected 1, got %llu", (unsigned long long)s->snes_frame_id);
  if (!firstframe_all_pixels(s, 0x0000u)) case_failf("frame 1: expected every pixel 0x0000");

  firstframe_run_to(snes, (uint64_t)FIRSTFRAME_FRAME2 + FIRSTFRAME_SETTLE);
  if (s->snes_frame_id != 2u) case_failf("frame 2: snes_frame_id expected 2, got %llu", (unsigned long long)s->snes_frame_id);
  if (!firstframe_all_pixels(s, 0x0000u)) case_failf("frame 2: expected every pixel 0x0000");

  firstframe_run_to(snes, (uint64_t)FIRSTFRAME_FRAME3 + FIRSTFRAME_SETTLE);
  if (s->snes_frame_id != 3u) case_failf("frame 3: snes_frame_id expected 3, got %llu", (unsigned long long)s->snes_frame_id);
  if (!firstframe_all_pixels(s, 0x0000u)) case_failf("frame 3: expected every pixel 0x0000");
  if (s->wram[0x0300u] != want_count) case_failf("frame 3: NMI count expected %u, got %u", (unsigned)want_count, (unsigned)s->wram[0x0300u]);
  if (s->wram[0x0301u] != want_flag) case_failf("frame 3: cleared flag expected %u, got %u", (unsigned)want_flag, (unsigned)s->wram[0x0301u]);
  if (s->snes_ppu_inidisp != want_inidisp)
    case_failf("frame 3: INIDISP expected 0x%02X, got 0x%02X", (unsigned)want_inidisp, (unsigned)s->snes_ppu_inidisp);
  if (s->halt != want_halt) case_failf("frame 3: halt expected %u, got %u", (unsigned)want_halt, (unsigned)s->halt);

  visible = !firstframe_all_pixels(s, 0x0000u);
  category = firstframe_category(visible, s->halt);
  if (category != want_category)
    case_failf("frame 3: category expected %d, got %d (visible=%d halt=%u)", want_category, category, visible,
               (unsigned)s->halt);

  free(snes);
  free(image);
  printf("FIRSTFRAME %s frames=1,2,3 all=0x0000 counts=%u flags=%u inidisp=0x%02X halt=%u category=%d\n", label,
         (unsigned)want_count, (unsigned)want_flag, (unsigned)want_inidisp, (unsigned)want_halt, category);
}

/* firstframe.brightness-zero (FIXT-03): the handler clears to $2100=0x00, so the third frame renders at brightness 0.
 * The NMI path is intact (count 3, flag 1) but every pixel is 0x0000, proving the BG1 layer is visible only at
 * non-zero brightness. */
static void case_firstframe_brightness_zero(void) {
  firstframe_control("firstframe-nmi-bright0.sfc", "bright0", 3u, 1u, 0x00u, SUPERFRIENDO_HALT_RUN,
                     FIRSTFRAME_CATEGORY_SPINNING);
}

/* firstframe.never-clear (FIXT-03): the guest writes $4200=0x00, so no NMI is scheduled, the handler never runs and
 * forced blank is never cleared (count 0, flag 0, INIDISP 0x8F). The CPU keeps spinning. */
static void case_firstframe_never_clear(void) {
  firstframe_control("firstframe-nmi-never.sfc", "never", 0u, 0u, 0x8Fu, SUPERFRIENDO_HALT_RUN,
                     FIRSTFRAME_CATEGORY_SPINNING);
}

/* firstframe.stp (FIXT-03): STP at file 0x007A stops the CPU before NMI #1 at 46969, so the handler never runs
 * (count 0, flag 0, INIDISP 0x8F) and the CPU is halted. */
static void case_firstframe_stp(void) {
  firstframe_control("firstframe-nmi-stp.sfc", "stp", 0u, 0u, 0x8Fu, SUPERFRIENDO_HALT_STP,
                     FIRSTFRAME_CATEGORY_HALTED);
}

/* firstframe.wai-control (FIXT-03): the guest runs WAI with $4200=0x00, so no NMI can wake it (count 0, flag 0,
 * INIDISP 0x8F) and the CPU stays halted in WAI. */
static void case_firstframe_wai_control(void) {
  firstframe_control("firstframe-wai-control.sfc", "wai-control", 0u, 0u, 0x8Fu, SUPERFRIENDO_HALT_WAI,
                     FIRSTFRAME_CATEGORY_HALTED);
}
