/*
 * dsp_tests.c - sample-level tests of the standalone S-DSP model (plans 07-04, 07-05; APU-03). The Phase 14 source
 * cases cite docs/apu/source-map.md and show their rational input separately from model conversion; older model
 * regressions are derived by hand from docs/apu/dsp-model.md. No other emulator output is used. `CASE name` lines
 * must equal checks/dsp-tests.expected (checks/dsp-tests.sh).
 * -DSUPERFRIENDO_DSP_PLANT_FAILURE flips one oracle (the negative control of checks/dsp-tests.sh --control).
 *
 * Common setup ("steady voice"): sample directory at $0100 (DIR=$01), voice 0 SRCN 0 -> block at $0200, header
 * $C3 (range 12, filter 0, end+loop), sixteen nibbles of 4 = 8192 each, loop address = the same block. Pitch $1000
 * (one sample per output sample), GAIN direct $7F (envelope 2032), VOL $40, MVOL $7F, FLG $20 (echo writes off).
 * The first audible sample is the 6th (five key-on delay samples), then the 4-point filter ramps up.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dsp.h"

static superfriendo_core_dsp dsp;
static uint8_t ram[65536];
static int failed, case_failed;
#ifdef SUPERFRIENDO_DSP_TAP
static unsigned tap_case;
#endif

static void check(const char *name, int cond, const char *what, long a, long b) {
  if (!cond) {
#ifdef SUPERFRIENDO_DSP_TAP
    printf("# FAIL %s: %s (%ld vs %ld)\n", name, what, a, b);
#else
    printf("FAIL %s: %s (%ld vs %ld)\n", name, what, a, b);
#endif
    case_failed = 1;
  }
}
static void begin(void) { case_failed = 0; }
static void end(const char *name) {
#ifdef SUPERFRIENDO_DSP_TAP
  tap_case++;
  if (case_failed) { failed = 1; printf("not ok %u - %s\n", tap_case, name); }
  else printf("ok %u - %s\n", tap_case, name);
#else
  if (case_failed) failed = 1; else printf("CASE %s\n", name);
#endif
}

static void w(uint32_t a, uint8_t v) { superfriendo_core_dsp_write(&dsp, a, v); }
static void run(uint32_t n) { uint32_t i; for (i = 0; i < n; i++) superfriendo_core_dsp_sample(&dsp, ram); }
/* run one sample whose global counter (after its decrement) equals c */
static void run_counter(uint32_t c) { dsp.counter = c + 1u; superfriendo_core_dsp_sample(&dsp, ram); }

static void fresh(void) {
  memset(ram, 0, sizeof ram);
  superfriendo_core_dsp_init(&dsp);
}
static void block(uint32_t addr, uint8_t hdr, uint8_t first_byte, uint8_t rest) {
  uint32_t i;
  ram[addr] = hdr;
  for (i = 1; i < 9u; i++) ram[addr + i] = rest;
  ram[addr + 1u] = first_byte;
}
static void dir_entry(uint32_t n, uint32_t start, uint32_t loop) {
  ram[0x100u + n * 4u] = (uint8_t)(start & 0xFFu);
  ram[0x100u + n * 4u + 1u] = (uint8_t)(start >> 8);
  ram[0x100u + n * 4u + 2u] = (uint8_t)(loop & 0xFFu);
  ram[0x100u + n * 4u + 3u] = (uint8_t)(loop >> 8);
}
static void voice(uint32_t v, uint8_t srcn, uint16_t pitch, uint8_t vol, uint8_t gain) {
  w(v * 16u + 0u, vol); w(v * 16u + 1u, vol);
  w(v * 16u + 2u, (uint8_t)(pitch & 0xFFu)); w(v * 16u + 3u, (uint8_t)(pitch >> 8));
  w(v * 16u + 4u, srcn); w(v * 16u + 5u, 0); w(v * 16u + 6u, 0); w(v * 16u + 7u, gain);
}
static void steady_setup(void) {
  fresh();
  block(0x200, 0xC3, 0x44, 0x44);
  dir_entry(0, 0x200, 0x200);
  w(0x5D, 0x01); w(0x0C, 0x7F); w(0x1C, 0x7F); w(0x6C, 0x20);
  voice(0, 0, 0x1000, 0x40, 0x7F);
}
static void source_env_setup(uint8_t adsr1, uint8_t adsr2, uint8_t gain, uint8_t mode, int32_t env) {
  steady_setup();
  w(0x05, adsr1); w(0x06, adsr2); w(0x07, gain);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(5); /* pass the model's key-on delay before seeding one-event state */
  dsp.v_env[0] = env;
  dsp.v_mode[0] = mode;
}

static void t_silence(void) {
  uint32_t i;
  begin();
  fresh();
  for (i = 0; i < 100u; i++) { run(1); check("silence", dsp.out_l == 0 && dsp.out_r == 0, "silent output", dsp.out_l, 0); }
  check("silence", superfriendo_core_dsp_read(&dsp, SUPERFRIENDO_DSP_ENDX) == 0, "ENDX stays 0", 0, 0);
  end("silence");
}

static void t_brr_ranges(void) {
  begin();
  fresh();
  /* range 12, filter 0: nibble 7 -> (7<<12)>>1 = 14336; nibble F (-1) -> (-4096)>>1 = -2048; nibble 8 (-8) -> -32768>>1 = -16384; 0 -> 0 */
  block(0x200, 0xC0, 0x7F, 0x00); ram[0x202] = 0x80;
  /* Range 13 is outside the documented 0–12 domain; these retained outputs are model-only: nibble 7 -> 0, F -> -2048. */
  block(0x210, 0xD0, 0x7F, 0x00);
  /* range 0: nibble 7 -> (7*1)>>1 = 3; nibble F (-1) -> (-1)>>1 = -1 (arithmetic) */
  block(0x220, 0x00, 0x7F, 0x00);
  dir_entry(0, 0x200, 0x200); dir_entry(1, 0x210, 0x210); dir_entry(2, 0x220, 0x220);
  w(0x5D, 0x01);
  voice(0, 0, 0x1000, 0, 0); voice(1, 1, 0x1000, 0, 0); voice(2, 2, 0x1000, 0, 0);
  w(SUPERFRIENDO_DSP_KON, 0x07);
  run(1);
  check("brr-ranges", dsp.v_buf[0][0] == 14336 && dsp.v_buf[0][1] == -2048, "range 12 nibbles 7 and F", dsp.v_buf[0][0], 14336);
  check("brr-ranges", dsp.v_buf[0][2] == -16384 && dsp.v_buf[0][3] == 0, "range 12 nibbles 8 and 0", dsp.v_buf[0][2], -16384);
  check("brr-ranges", dsp.v_buf[1][0] == 0 && dsp.v_buf[1][1] == -2048, "range 13 invalid", dsp.v_buf[1][1], -2048);
  check("brr-ranges", dsp.v_buf[2][0] == 3 && dsp.v_buf[2][1] == -1, "range 0 rounds toward minus infinity", dsp.v_buf[2][1], -1);
  end("brr-ranges");
}

static void t_brr_source_range_edges(void) {
  static const struct { uint8_t range; int32_t positive, negative; } range_cases[] = {
    { 1, 7, -8 }, { 2, 14, -16 }, { 3, 28, -32 }, { 4, 56, -64 },
    { 5, 112, -128 }, { 6, 224, -256 }, { 7, 448, -512 }, { 8, 896, -1024 },
    { 9, 1792, -2048 }, { 10, 3584, -4096 }, { 11, 7168, -8192 }, { 12, 14336, -16384 }
  };
  char what[72];
  uint32_t i;
  int32_t expected_negative_half = -1;
  begin();
  fresh();
  /* M-BRR-1/2/3: $78 means +7 then -8. At r=0, R is +7/32768 and -8/32768;
     the model's 2^14 scale gives +7/2 and -4, then floor gives +3 and -4.
     The following $F0 gives -1/32768 and 0, or scaled -1/2 and 0; floor gives -1 and 0. */
  block(0x200, 0x00, 0x78, 0xF0);
  dir_entry(0, 0x200, 0x200);
  w(0x5D, 0x01);
  voice(0, 0, 0x1000, 0, 0);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(1);
  check("brr-source-range-edges", dsp.v_buf[0][0] == 3, "range 0 high $7: scaled +7/2 floors to +3", dsp.v_buf[0][0], 3);
  check("brr-source-range-edges", dsp.v_buf[0][1] == -4, "range 0 low $8: scaled -4 remains -4", dsp.v_buf[0][1], -4);
#ifdef SUPERFRIENDO_DSP_PLANT_BRR_SOURCE
  expected_negative_half = 0;
#endif
  check("brr-source-range-edges", dsp.v_buf[0][2] == expected_negative_half,
        "range 0 low $F: scaled -1/2 uses signed floor", dsp.v_buf[0][2], expected_negative_half);
  check("brr-source-range-edges", dsp.v_buf[0][3] == 0, "range 0 low $0 remains zero", dsp.v_buf[0][3], 0);
  /* M-BRR-2: for high +7 and low -8, R=d×2^(r-15); the separate 2^14 model scale
     yields +7×2^(r-1) and -8×2^(r-1). Range 12 is within the documented 0–12 domain. */
  for (i = 0; i < sizeof range_cases / sizeof range_cases[0]; i++) {
    fresh();
    block(0x200, (uint8_t)(range_cases[i].range << 4), 0x78, 0x00);
    dir_entry(0, 0x200, 0x200);
    w(0x5D, 0x01);
    voice(0, 0, 0x1000, 0, 0);
    w(SUPERFRIENDO_DSP_KON, 1);
    run(1);
    (void)snprintf(what, sizeof what, "range %u high $7 model value", range_cases[i].range);
    check("brr-source-range-edges", dsp.v_buf[0][0] == range_cases[i].positive, what,
          dsp.v_buf[0][0], range_cases[i].positive);
    (void)snprintf(what, sizeof what, "range %u low $8 model value", range_cases[i].range);
    check("brr-source-range-edges", dsp.v_buf[0][1] == range_cases[i].negative, what,
          dsp.v_buf[0][1], range_cases[i].negative);
  }
  end("brr-source-range-edges");
}

static void t_brr_source_filter_history(void) {
  static const int32_t filter1[] = { 2048, 3968 };
  static const int32_t filter2[] = { 1024, 1952, 2761 };
  static const int32_t filter3[] = { 4096, 7360, 9897 };
  begin();
  /* M-BRR-1/2: filter 1, range 12, $11 supplies R=1/8 at both positions. The source recurrence
     gives x0=1/8 and x1=1/8+(15/16)(1/8)=31/128; model scale 2^14 gives 2048 and 3968. */
  fresh();
  block(0x200, 0xC4, 0x11, 0x00);
  dir_entry(0, 0x200, 0x200);
  w(0x5D, 0x01);
  voice(0, 0, 0x1000, 0, 0);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(1);
  check("brr-source-filter-history", dsp.v_buf[0][0] == filter1[0], "filter 1 sample 0 = 1/8", dsp.v_buf[0][0], filter1[0]);
  check("brr-source-filter-history", dsp.v_buf[0][1] == filter1[1], "filter 1 sample 1 = 31/128", dsp.v_buf[0][1], filter1[1]);

  /* Filter 2, range 9, $40 then $00: R0=1/16; x1=(61/32)x0=1952/16384;
     x2=(61/32)(1952/16384)-(15/16)(1024/16384)=2761/16384. */
  fresh();
  block(0x200, 0x98, 0x40, 0x00);
  dir_entry(0, 0x200, 0x200);
  w(0x5D, 0x01);
  voice(0, 0, 0x1000, 0, 0);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(1);
  check("brr-source-filter-history", dsp.v_buf[0][0] == filter2[0], "filter 2 range 9 sample 0 = 1/16", dsp.v_buf[0][0], filter2[0]);
  check("brr-source-filter-history", dsp.v_buf[0][1] == filter2[1], "filter 2 range 9 sample 1 = 1952/16384", dsp.v_buf[0][1], filter2[1]);
  check("brr-source-filter-history", dsp.v_buf[0][2] == filter2[2], "filter 2 range 9 sample 2 = 2761/16384", dsp.v_buf[0][2], filter2[2]);

  /* Filter 3, range 11, $40 then $00: R0=1/4; x1=115/256 and
     x2=(115/64)(7360/16384)-(13/16)(4096/16384)=9897/16384. All asserted scaled values stay
     within signed 15-bit bounds, so the model clamp and wrap stages do not affect these values. */
  fresh();
  block(0x200, 0xBC, 0x40, 0x00);
  dir_entry(0, 0x200, 0x200);
  w(0x5D, 0x01);
  voice(0, 0, 0x1000, 0, 0);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(1);
  check("brr-source-filter-history", dsp.v_buf[0][0] == filter3[0], "filter 3 range 11 sample 0 = 1/4", dsp.v_buf[0][0], filter3[0]);
  check("brr-source-filter-history", dsp.v_buf[0][1] == filter3[1], "filter 3 range 11 sample 1 = 7360/16384", dsp.v_buf[0][1], filter3[1]);
  check("brr-source-filter-history", dsp.v_buf[0][2] == filter3[2], "filter 3 range 11 sample 2 = 9897/16384", dsp.v_buf[0][2], filter3[2]);
  end("brr-source-filter-history");
}

static void filter_case(const char *name, uint8_t hdr, const int32_t *want, uint32_t n) {
  uint32_t i;
  fresh();
  block(0x200, hdr, 0x40, 0x00); /* first nibble 4 -> 8192, the rest 0 */
  dir_entry(0, 0x200, 0x200);
  w(0x5D, 0x01);
  voice(0, 0, 0x1000, 0, 0);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(1);
  for (i = 0; i < n; i++) check(name, dsp.v_buf[0][i] == want[i], "decoded sample", dsp.v_buf[0][i], want[i]);
}
static void t_brr_filters(void) {
  /* filter 1: s = n + p1 + ((-p1)>>4). 8192; 8192-512=7680; 7680-480=7200; 7200-450=6750 */
  static const int32_t f1[] = { 8192, 7680, 7200, 6750 };
  /* filter 2: s = n + 2p1 + ((-3p1)>>5) - p2 + (p2>>4). s1 = 16384-768 = 15616. s2 = 31232-1464-8192+512 = 22088, which is
     above 16383 so the 15-bit wrap gives 22088-32768 = -10680 */
  static const int32_t f2[] = { 8192, 15616, -10680 };
  /* filter 3: s = n + 2p1 + ((-13p1)>>6) - p2 + ((3p2)>>4). s1 = 16384 - 1664 = 14720 */
  static const int32_t f3[] = { 8192, 14720 };
  begin();
  filter_case("brr-filters", 0xC4, f1, 4);
  filter_case("brr-filters", 0xC8, f2, 3);
  filter_case("brr-filters", 0xCC, f3, 2);
#ifdef SUPERFRIENDO_DSP_PLANT_FAILURE
  check("brr-filters", dsp.v_buf[0][1] == 14721, "planted wrong oracle", dsp.v_buf[0][1], 14721);
#endif
  end("brr-filters");
}

static void t_kernel(void) {
  uint32_t f, k;
  int32_t sum;
  begin();
  /* f=0: weights 341, 1365, 342, 0 (round(2048/6), round(2048*4/6), the remainder, 0) */
  check("kernel", superfriendo_core_dsp_kernel(0, 0) == 341 && superfriendo_core_dsp_kernel(0, 1) == 1365, "phase 0 weights 0 and 1", superfriendo_core_dsp_kernel(0, 0), 341);
  check("kernel", superfriendo_core_dsp_kernel(0, 2) == 342 && superfriendo_core_dsp_kernel(0, 3) == 0, "phase 0 weights 2 and 3", superfriendo_core_dsp_kernel(0, 2), 342);
  /* f=128: 43, 981, 981, 43 (t = 0.5: 1/48, 23/48 = 0.4792, 0.4792, 1/48 of 2048) */
  check("kernel", superfriendo_core_dsp_kernel(128, 0) == 43 && superfriendo_core_dsp_kernel(128, 1) == 981, "phase 128 weights 0 and 1", superfriendo_core_dsp_kernel(128, 1), 981);
  check("kernel", superfriendo_core_dsp_kernel(128, 2) == 981 && superfriendo_core_dsp_kernel(128, 3) == 43, "phase 128 weights 2 and 3", superfriendo_core_dsp_kernel(128, 2), 981);
  for (f = 0; f < 256u; f++) {
    sum = 0;
    for (k = 0; k < 4u; k++) sum += superfriendo_core_dsp_kernel(f, k);
    check("kernel", sum == 2048, "weights of one phase sum to 2048", sum, 2048);
  }
  end("kernel");
}

static void t_interp_hf_response(void) {
  /* The f=0 cubic B-spline kernel is a 32-point (32 kHz sample-rate) impulse response whose only nonzero taps are
     the four phase-0 weights 341, 1365, 342, 0; every later tap is zero. A single-bin DFT of that vector at
     k = 0,1,4,8,12,15 (DC and 1/4/8/12/15 kHz on the 32 kHz grid) characterizes the passband rolloff. The integer
     Q15 cos/sin table is round(32768*cos(2*pi*k*n/32)) / round(32768*sin(2*pi*k*n/32)) for the three nonzero taps.
     With sum(taps) = 2048 mapped to magnitude 32768, magnitude = sqrt(real^2 + imag^2) / 2048; the nearest integers
     are 32768/32558/29567/21840/14112/11122, i.e. 0/-0.056/-0.893/-3.524/-7.317/-9.385 dB. The 16 kHz (k=16) figure
     682/2048 = -9.551 dB is a stated model rule and is NOT asserted here. */
  static const int32_t k_bin[6] = { 0, 1, 4, 8, 12, 15 };
  static const int32_t cos_q15[6][3] = {
    { 32768,  32768,  32768 },  /* k=0  */
    { 32768,  32138,  30274 },  /* k=1  */
    { 32768,  23170,      0 },  /* k=4  */
    { 32768,      0, -32768 },  /* k=8  */
    { 32768, -23170,      0 },  /* k=12 */
    { 32768, -32138,  30274 }   /* k=15 */
  };
  static const int32_t sin_q15[6][3] = {
    {     0,      0,      0 },  /* k=0  */
    {     0,   6393,  12540 },  /* k=1  */
    {     0,  23170,  32768 },  /* k=4  */
    {     0,  32768,      0 },  /* k=8  */
    {     0,  23170, -32768 },  /* k=12 */
    {     0,   6393, -12540 }   /* k=15 */
  };
  static const int32_t expected_mag[6] = { 32768, 32558, 29567, 21840, 14112, 11122 };
  int32_t taps[32];
  uint32_t i, n;
  begin();
  /* The 32-point f=0 tap vector: the four B-spline weights, then zeros. */
  for (n = 0; n < 32u; n++) taps[n] = 0;
  for (n = 0; n < 4u; n++) taps[n] = superfriendo_core_dsp_kernel(0, n);
  for (i = 0; i < 6u; i++) {
    int64_t real_q15 = 0, imag_q15 = 0, mag2, lo, hi;
    int64_t expected_m = expected_mag[i];
    char what[32];
#ifdef SUPERFRIENDO_DSP_PLANT_INTERP_HF
    if (k_bin[i] == 8) expected_m = 21841; /* flipped expected magnitude for checks/dsp-tests.sh --control */
#endif
    /* taps[3..31] are zero, so the DFT sum runs over the three nonzero taps. */
    for (n = 0; n < 3u; n++) {
      real_q15 += (int64_t)taps[n] * cos_q15[i][n];
      imag_q15 -= (int64_t)taps[n] * sin_q15[i][n];
    }
    mag2 = real_q15 * real_q15 + imag_q15 * imag_q15;
    /* Assert a half-unit magnitude bound without a sqrt: magnitude in [M-0.5, M+0.5) is
       mag2 in [(2M-1)^2 * 1024^2, (2M+1)^2 * 1024^2) because 2048 = 2*1024. */
    lo = (2 * expected_m - 1) * (2 * expected_m - 1) * 1048576;
    hi = (2 * expected_m + 1) * (2 * expected_m + 1) * 1048576;
    (void)snprintf(what, sizeof what, "k=%d magnitude", (int)k_bin[i]);
    check("interp-hf-response", mag2 >= lo && mag2 < hi, what, (long)expected_mag[i], (long)expected_m);
  }
  end("interp-hf-response");
}

static void t_voice_output(void) {
  uint32_t i;
  static const int32_t want_l[] = { 0, 0, 0, 0, 0, 0, 1346, 6721, 8064, 8064 };
  begin();
  steady_setup();
  w(SUPERFRIENDO_DSP_KON, 1);
  /* samples 1-5: key-on delay, silent. 6: pos 0 phase 0 -> weight of the newest sample is 0 -> 0.
     7: pos 1: 8192*342>>11 = 1368, x2 = 2736, env 2032: 2736*2032>>11 = 2714, left (2714*64)>>7 = 1357, master (1357*127)>>7 = 1346.
     8: pos 2: 8192*(1365+342)>>11 = 6828, x2 = 13656, env: 13549, left 6774, master (6774*127)>>7 = 860298/128 = 6721.
     9: pos 3: the weights sum to 2048: 8192, x2 = 16384, env: 16256, left 8128, master 8064. 10: steady 8064. */
  for (i = 0; i < 10u; i++) {
    run(1);
    check("voice-output", dsp.out_l == want_l[i], "left output", dsp.out_l, want_l[i]);
    check("voice-output", dsp.out_r == want_l[i], "right output", dsp.out_r, want_l[i]);
  }
  check("voice-output", superfriendo_core_dsp_read(&dsp, 0x08) == 127, "ENVX = 2032>>4", superfriendo_core_dsp_read(&dsp, 0x08), 127);
  check("voice-output", superfriendo_core_dsp_read(&dsp, 0x09) == 63, "OUTX = 16256>>8", superfriendo_core_dsp_read(&dsp, 0x09), 63);
  /* negative right volume $C0 = -64: (16256*-64)>>7 = -8128; (-8128*127)>>7 = -8065 (rounds toward minus infinity) */
  w(0x01, 0xC0);
  run(1);
  check("voice-output", dsp.out_l == 8064 && dsp.out_r == -8065, "negative volume", dsp.out_r, -8065);
  end("voice-output");
}

static void t_adsr(void) {
  begin();
  steady_setup();
  w(0x05, 0x80 | 0x0F | (7 << 4)); /* ADSR on, attack rate 31, decay rate 30 (period 2) */
  w(0x06, 0x20);                   /* sustain level 1, sustain rate 0 */
  w(SUPERFRIENDO_DSP_KON, 1);
  run(5);
  run_counter(0x1000);             /* sample 6: attack, rate 31 fires every sample: 0 -> 1024 */
  check("adsr", dsp.v_env[0] == 1024 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_ATTACK, "attack step", dsp.v_env[0], 1024);
  run_counter(0x0FFF);             /* sample 7: 2048 >= 0x7E0 -> decay, clamped to 2047 */
  check("adsr", dsp.v_env[0] == 2047 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_DECAY, "attack ends in decay at 2047", dsp.v_env[0], 2047);
  run_counter(0x0FFE);             /* even counter: period-2 event: 2047 - (((2046)>>8)+1) = 2047 - 8 */
  check("adsr", dsp.v_env[0] == 2039, "decay event", dsp.v_env[0], 2039);
  run_counter(0x0FFD);             /* odd counter: no event */
  check("adsr", dsp.v_env[0] == 2039, "no decay without an event", dsp.v_env[0], 2039);
  run_counter(0x0FFC);             /* event: 2039 - (((2038)>>8)+1) = 2039 - 8 */
  check("adsr", dsp.v_env[0] == 2031, "second decay event", dsp.v_env[0], 2031);
  /* decay to sustain: SL = 2, env 767: 767 - ((766>>8)+1) = 764, 764>>8 = 2 <= 2 -> sustain */
  w(0x06, 0x40 | 0x1F);
  dsp.v_env[0] = 767; dsp.v_mode[0] = SUPERFRIENDO_DSP_MODE_DECAY;
  run_counter(0x0200);
  check("adsr", dsp.v_env[0] == 764 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_SUSTAIN, "decay reaches the sustain level", dsp.v_env[0], 764);
  /* sustain rate 31: 764 - ((763>>8)+1) = 764 - 3 = 761 */
  run_counter(0x0201);
  check("adsr", dsp.v_env[0] == 761, "sustain decrease", dsp.v_env[0], 761);
  /* attack end threshold (W1 gap closure). Attack rate 0 is hardware rate 1: period 2048, offset 0, so it fires when
     counter % 2048 == 0, e.g. at counter 2048, and adds +32. Starting at 0x7C0 = 1984 the step lands on
     2016 = 0x7E0 exactly, and "until >= 0x7E0" switches to decay. Starting at 1983 the step lands on 2015 = 0x7DF, one
     below the threshold, which must stay in attack. */
  steady_setup();
  w(0x05, 0x80); w(0x06, 0x00);    /* ADSR on, attack rate 0 (rate 1), decay rate 0 */
  w(SUPERFRIENDO_DSP_KON, 1);
  run(5);
  dsp.v_env[0] = 0x7BF;
  run_counter(2048);
  check("adsr", dsp.v_env[0] == 0x7DF && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_ATTACK, "0x7DF is below the attack end", dsp.v_env[0], 0x7DF);
  dsp.v_env[0] = 0x7C0;
  run_counter(2048);
  check("adsr", dsp.v_env[0] == 0x7E0 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_DECAY, "0x7E0 ends the attack", dsp.v_env[0], 0x7E0);
  end("adsr");
}

static void t_adsr_source_events(void) {
  uint8_t envx;
  begin();
  /* M-ENV-1: E=1/2, then one attack event gives 1/2+1/64=33/64;
     model scale 2048 converts this to 1056. */
  source_env_setup(0x80, 0, 0, SUPERFRIENDO_DSP_MODE_ATTACK, 1024);
  run_counter(2048);
  check("adsr-source-events", dsp.v_env[0] == 1056 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_ATTACK,
        "one attack event: 33/64 at model scale", dsp.v_env[0], 1056);
  envx = superfriendo_core_dsp_read(&dsp, 0x08);
  check("adsr-source-events", envx == 66 && (envx & 0x80u) == 0,
        "ENVX model conversion floor(1056/16), D7 zero", envx, 66);

  /* Counter 2049 does not fire rate 1; this selected no-event result is model scheduling only. */
  source_env_setup(0x80, 0, 0, SUPERFRIENDO_DSP_MODE_ATTACK, 1024);
  run_counter(2049);
  check("adsr-source-events", dsp.v_env[0] == 1024, "model no-event leaves attack at 1024", dsp.v_env[0], 1024);

  /* M-ENV-1: E=1/2 and one decay event gives (1/2)(255/256)=255/512;
     the repository's 2048 scale yields 1020 and its SL=3 transition reaches sustain. */
  source_env_setup(0xF0, 0x7F, 0, SUPERFRIENDO_DSP_MODE_DECAY, 1024);
  run_counter(2048);
  check("adsr-source-events", dsp.v_env[0] == 1020 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_SUSTAIN,
        "one decay event: 255/512, model transition to sustain", dsp.v_env[0], 1020);
  envx = superfriendo_core_dsp_read(&dsp, 0x08);
  check("adsr-source-events", envx == 63 && (envx & 0x80u) == 0,
        "ENVX model conversion floor(1020/16), D7 zero", envx, 63);

  /* M-ENV-1: sustain E=3/8 gives (3/8)(255/256)=765/2048 after one update. */
  source_env_setup(0x80, 0x7F, 0, SUPERFRIENDO_DSP_MODE_SUSTAIN, 768);
  run_counter(0x1000);
  check("adsr-source-events", dsp.v_env[0] == 765 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_SUSTAIN,
        "one sustain event: 765/2048", dsp.v_env[0], 765);
  envx = superfriendo_core_dsp_read(&dsp, 0x08);
  check("adsr-source-events", envx == 47 && (envx & 0x80u) == 0,
        "ENVX model conversion floor(765/16), D7 zero", envx, 47);
  end("adsr-source-events");
}

static void t_gain_and_release(void) {
  uint32_t i;
  begin();
  steady_setup();
  w(SUPERFRIENDO_DSP_KON, 1);
  run(5);
  w(0x07, 0x40); run(1);
  check("gain-and-release", dsp.v_env[0] == 1024 && superfriendo_core_dsp_read(&dsp, 0x08) == 64, "direct gain $40 -> 64*16", dsp.v_env[0], 1024);
  dsp.v_env[0] = 0; w(0x07, 0xDF); run(3); /* linear increase +32 per sample */
  check("gain-and-release", dsp.v_env[0] == 96, "linear increase", dsp.v_env[0], 96);
  dsp.v_env[0] = 1504; w(0x07, 0xFF); run(1); /* bent increase: below 0x600 +32 */
  check("gain-and-release", dsp.v_env[0] == 1536, "bent increase below $600", dsp.v_env[0], 1536);
  run(1);                                      /* at $600 the step is +8 */
  check("gain-and-release", dsp.v_env[0] == 1544, "bent increase from $600", dsp.v_env[0], 1544);
  dsp.v_env[0] = 100; w(0x07, 0x9F); run(3);   /* linear decrease 100 -> 68 -> 36 -> 4 */
  check("gain-and-release", dsp.v_env[0] == 4, "linear decrease", dsp.v_env[0], 4);
  run(1);
  check("gain-and-release", dsp.v_env[0] == 0, "linear decrease clamps at 0", dsp.v_env[0], 0);
  dsp.v_env[0] = 2047; w(0x07, 0xBF); run(1);  /* exponential: 2047 - (((2046)>>8)+1) = 2039 */
  check("gain-and-release", dsp.v_env[0] == 2039, "exponential decrease", dsp.v_env[0], 2039);
  dsp.v_env[0] = 256; run(1);                  /* 256 - (((255)>>8)+1) = 255 */
  check("gain-and-release", dsp.v_env[0] == 255, "exponential decrease step 1", dsp.v_env[0], 255);
  /* key off: release takes 8 per sample: 100 -> 92 ... 12 samples -> 4, the 13th clamps at 0 */
  dsp.v_env[0] = 100; w(SUPERFRIENDO_DSP_KOFF, 1);
  run(12);
  check("gain-and-release", dsp.v_env[0] == 4 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_RELEASE, "release steps", dsp.v_env[0], 4);
  run(1);
  check("gain-and-release", dsp.v_env[0] == 0, "release clamps at 0", dsp.v_env[0], 0);
  for (i = 0; i < 3u; i++) { run(1); check("gain-and-release", dsp.out_l == 0, "silent after release", dsp.out_l, 0); }
  end("gain-and-release");
}

static void t_gain_source_events(void) {
  uint8_t envx;
  int32_t expected_at_threshold = 1544;
#ifdef SUPERFRIENDO_DSP_PLANT_ENV_SOURCE
  expected_at_threshold = 1545;
#endif
  begin();
  /* M-ENV-2 direct GAIN selection; the model's 64×16 conversion is a convention. */
  source_env_setup(0, 0, 0x40, SUPERFRIENDO_DSP_MODE_ATTACK, 0);
  run_counter(0x1000);
  check("gain-source-events", dsp.v_env[0] == 1024, "direct GAIN $40 uses model scale 64*16", dsp.v_env[0], 1024);
  envx = superfriendo_core_dsp_read(&dsp, 0x08);
  check("gain-source-events", envx == 64 && (envx & 0x80u) == 0, "direct GAIN ENVX 64 and D7 zero", envx, 64);

  /* M-ENV-2 from E=1/2: 31/64×2048=992; (255/512)×2048=1020; 33/64×2048=1056. */
  source_env_setup(0, 0, 0x9F, SUPERFRIENDO_DSP_MODE_ATTACK, 1024);
  run_counter(0x1000);
  check("gain-source-events", dsp.v_env[0] == 992, "one linear decrease event", dsp.v_env[0], 992);
  envx = superfriendo_core_dsp_read(&dsp, 0x08);
  check("gain-source-events", envx == 62 && (envx & 0x80u) == 0, "linear decrease ENVX 62 and D7 zero", envx, 62);

  source_env_setup(0, 0, 0xBF, SUPERFRIENDO_DSP_MODE_ATTACK, 1024);
  run_counter(0x1000);
  check("gain-source-events", dsp.v_env[0] == 1020, "one exponential decrease event", dsp.v_env[0], 1020);
  envx = superfriendo_core_dsp_read(&dsp, 0x08);
  check("gain-source-events", envx == 63 && (envx & 0x80u) == 0, "exponential decrease ENVX 63 and D7 zero", envx, 63);

  source_env_setup(0, 0, 0xDF, SUPERFRIENDO_DSP_MODE_ATTACK, 1024);
  run_counter(0x1000);
  check("gain-source-events", dsp.v_env[0] == 1056, "one linear increase event", dsp.v_env[0], 1056);
  envx = superfriendo_core_dsp_read(&dsp, 0x08);
  check("gain-source-events", envx == 66 && (envx & 0x80u) == 0, "linear increase ENVX 66 and D7 zero", envx, 66);

  /* Bent increase: 1535/2048 is below 3/4, so +1/64 gives 1567/2048; ENVX is floor conversion. */
  source_env_setup(0, 0, 0xFF, SUPERFRIENDO_DSP_MODE_ATTACK, 0x5FF);
  run_counter(0x1000);
  check("gain-source-events", dsp.v_env[0] == 1567, "bent increase below normalized 3/4", dsp.v_env[0], 1567);
  envx = superfriendo_core_dsp_read(&dsp, 0x08);
  check("gain-source-events", envx == 97 && (envx & 0x80u) == 0, "bent ENVX below 3/4 is 97 and D7 zero", envx, 97);

  /* At exactly 3/4, the source formula's smaller +1/256 branch is observed through the repository's pre-event
     integer comparison (env < 0x600); this equality choice is a model convention, not a cadence claim. */
  source_env_setup(0, 0, 0xFF, SUPERFRIENDO_DSP_MODE_ATTACK, 0x600);
  run_counter(0x1000);
  check("gain-source-events", dsp.v_env[0] == expected_at_threshold,
        "bent increase at normalized 3/4 uses model equality branch", dsp.v_env[0], expected_at_threshold);
  envx = superfriendo_core_dsp_read(&dsp, 0x08);
  check("gain-source-events", envx == 96 && (envx & 0x80u) == 0, "bent ENVX at 3/4 is 96 and D7 zero", envx, 96);

  /* Release has no formula in the source map: retain these steps as repository model behavior only. */
  source_env_setup(0, 0, 0x40, SUPERFRIENDO_DSP_MODE_ATTACK, 24);
  w(SUPERFRIENDO_DSP_KOFF, 1);
  run(1);
  check("gain-source-events", dsp.v_env[0] == 16 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_RELEASE,
        "model release first step from 24", dsp.v_env[0], 16);
  check("gain-source-events", superfriendo_core_dsp_read(&dsp, 0x08) == 1, "model release ENVX at 16", superfriendo_core_dsp_read(&dsp, 0x08), 1);
  run(1);
  check("gain-source-events", dsp.v_env[0] == 8, "model release second step", dsp.v_env[0], 8);
  run(1);
  check("gain-source-events", dsp.v_env[0] == 0 && superfriendo_core_dsp_read(&dsp, 0x08) == 0,
        "model release floor and ENVX at zero", dsp.v_env[0], 0);
  end("gain-source-events");
}

static void t_endx_loop_end(void) {
  begin();
  steady_setup();
  block(0x200, 0xC1, 0x44, 0x44);     /* end, no loop */
  w(SUPERFRIENDO_DSP_KON, 1);
  /* audible samples start at 6 with counter 0; each adds $1000; after sample 21 (16 audible samples) the counter reaches $10000 */
  run(20);
  check("endx-loop-end", superfriendo_core_dsp_read(&dsp, SUPERFRIENDO_DSP_ENDX) == 0 && dsp.v_on[0] == 1, "block not finished after 20 samples", 0, 0);
  run(1);
  check("endx-loop-end", superfriendo_core_dsp_read(&dsp, SUPERFRIENDO_DSP_ENDX) == 1 && dsp.v_on[0] == 0 && dsp.v_env[0] == 0, "end without loop sets ENDX and stops the voice", superfriendo_core_dsp_read(&dsp, SUPERFRIENDO_DSP_ENDX), 1);
  w(SUPERFRIENDO_DSP_ENDX, 0x55);
  check("endx-loop-end", superfriendo_core_dsp_read(&dsp, SUPERFRIENDO_DSP_ENDX) == 0, "a write clears ENDX", 0, 0);

  steady_setup();
  block(0x200, 0xC3, 0x44, 0x44);     /* end + loop to $0220 */
  block(0x220, 0xC0, 0x44, 0x44);
  dir_entry(0, 0x200, 0x220);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(21);
  check("endx-loop-end", superfriendo_core_dsp_read(&dsp, SUPERFRIENDO_DSP_ENDX) == 1 && dsp.v_on[0] == 1 && dsp.v_addr[0] == 0x220u, "end with loop sets ENDX and jumps to the loop address", dsp.v_addr[0], 0x220);
  check("endx-loop-end", dsp.v_counter[0] == 0, "counter restarts at 0", dsp.v_counter[0], 0);
  /* a new key-on clears the voice's ENDX bit */
  w(SUPERFRIENDO_DSP_KON, 1);
  run(1);
  check("endx-loop-end", superfriendo_core_dsp_read(&dsp, SUPERFRIENDO_DSP_ENDX) == 0, "key-on clears ENDX", 0, 0);
  end("endx-loop-end");
}

static void t_pitch(void) {
  begin();
  steady_setup();
  w(0x02, 0x00); w(0x03, 0x08);       /* pitch $0800 */
  block(0x200, 0xC1, 0x44, 0x44);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(36);                            /* 16 samples at half speed last 32 audible samples: ENDX after sample 5 + 32 = 37 */
  check("pitch", superfriendo_core_dsp_read(&dsp, SUPERFRIENDO_DSP_ENDX) == 0, "half pitch: not finished at sample 36", 0, 0);
  run(1);
  check("pitch", superfriendo_core_dsp_read(&dsp, SUPERFRIENDO_DSP_ENDX) == 1, "half pitch: finished at sample 37", 0, 0);
  steady_setup();
  w(0x02, 0xFF); w(0x03, 0x7F);       /* the upper two bits are ignored: $3FFF */
  w(SUPERFRIENDO_DSP_KON, 1);
  run(6);
  check("pitch", dsp.v_counter[0] == 0x3FFFu, "pitch masked to 14 bits", dsp.v_counter[0], 0x3FFF);
  end("pitch");
}

static void t_pitch_modulation(void) {
  begin();
  steady_setup();
  voice(1, 0, 0x1000, 0x40, 0x7F);
  w(0x2D, 0x02);                      /* voice 1 is modulated by voice 0 */
  w(SUPERFRIENDO_DSP_KON, 3);
  /* voice 0 outputs (post-envelope): 0, 2714, 13549, 16256 at samples 6-9. voice 1 pitch = $1000 + (((out>>5)*$1000)>>10):
     6: 4096; 7: 84*4096>>10 = 336 -> 4432; 8: 423*4096>>10 = 1692 -> 5788; 9: 508*4096>>10 = 2032 -> 6128.
     counter after 6: 4096; 7: 8528; 8: 14316; 9: 20444; 10: 26572 */
  run(5);
  run(1); check("pitch-modulation", dsp.v_counter[1] == 4096u, "counter after sample 6", dsp.v_counter[1], 4096);
  run(1); check("pitch-modulation", dsp.v_counter[1] == 8528u, "counter after sample 7", dsp.v_counter[1], 8528);
  run(1); check("pitch-modulation", dsp.v_counter[1] == 14316u, "counter after sample 8", dsp.v_counter[1], 14316);
  run(1); check("pitch-modulation", dsp.v_counter[1] == 20444u, "counter after sample 9", dsp.v_counter[1], 20444);
  run(1); check("pitch-modulation", dsp.v_counter[1] == 26572u, "counter after sample 10", dsp.v_counter[1], 26572);
  /* the modulated pitch is capped at $3FFF (W1 gap closure). Voice 1 pitch $3F00 = 16128 with the same voice 0 outputs
     0, 2714, 13549, 16256 at samples 6-9: sample 6 adds 16128 (no modulation yet); sample 7: 84*16128>>10 = 1323, 17451 is
     over the cap so it adds 16383; sample 8: 423*16128>>10 = 6662, 22790 -> 16383; sample 9: 508*16128>>10 = 8001, 24129
     -> 16383. Counter after sample 9: 16128 + 3*16383 = 65277, still below $10000 (no block advance yet). */
  steady_setup();
  voice(1, 0, 0x3F00, 0x40, 0x7F);
  w(0x2D, 0x02);
  w(SUPERFRIENDO_DSP_KON, 3);
  run(6); check("pitch-modulation", dsp.v_counter[1] == 16128u, "capped: sample 6 is unmodulated", dsp.v_counter[1], 16128);
  run(1); check("pitch-modulation", dsp.v_counter[1] == 32511u, "capped: sample 7 adds 16383", dsp.v_counter[1], 32511);
  run(2); check("pitch-modulation", dsp.v_counter[1] == 65277u, "capped: sample 9 adds 16383", dsp.v_counter[1], 65277);
  end("pitch-modulation");
}

static void t_noise(void) {
  static const uint32_t want[] = { 0x2000, 0x1000, 0x0800, 0x0400, 0x0200, 0x0100, 0x0080, 0x0040, 0x0020, 0x0010,
                                   0x0008, 0x0004, 0x0002, 0x4001, 0x6000, 0x3000 };
  uint32_t i;
  begin();
  steady_setup();
  w(0x6C, 0x20 | 0x1F);               /* noise rate 31: one LFSR step per sample */
  w(0x3D, 0x01);                      /* voice 0 plays noise */
  w(SUPERFRIENDO_DSP_KON, 1);
  /* the register starts at $4000; each step shifts right and feeds bit0 xor bit1 into bit 14 */
  for (i = 0; i < 16u; i++) {
    run(1);
    check("noise", dsp.noise == want[i], "LFSR state", dsp.noise, want[i]);
    if (i == 5u) {
      /* sample 6 is the first audible one: noise $0100 -> sample $0200 = 512, env 2032: 512*2032>>11 = 508 */
      check("noise", dsp.v_prev_out[0] == 508, "noise voice output", dsp.v_prev_out[0], 508);
    }
  }
  end("noise");
}

static void echo_setup(void) {
  steady_setup();
  w(0x4D, 0x01);                      /* voice 0 feeds the echo */
  w(0x6D, 0x40);                      /* ESA $4000 */
  w(0x7D, 0x01);                      /* EDL 1: 2048 bytes = 512 stereo samples */
  w(0x6C, 0x00);                      /* echo writes on */
}
static void t_echo_write(void) {
  begin();
  echo_setup();
  w(SUPERFRIENDO_DSP_KON, 1);
  run(9);
  /* sample k writes at offset 4(k-1). sample 7: echo sum 1357 -> low bit cleared 1356 = $054C at offset 24;
     sample 9: 8128 = $1FC0 at offset 32, both channels */
  check("echo-write", ram[0x4018] == 0x4C && ram[0x4019] == 0x05, "sample 7 left", ram[0x4018], 0x4C);
  check("echo-write", ram[0x401A] == 0x4C && ram[0x401B] == 0x05, "sample 7 right", ram[0x401A], 0x4C);
  check("echo-write", ram[0x4020] == 0xC0 && ram[0x4021] == 0x1F && ram[0x4022] == 0xC0 && ram[0x4023] == 0x1F, "sample 9", ram[0x4020], 0xC0);
  /* FLG bit 5 turns the writes off */
  echo_setup();
  w(0x6C, 0x20);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(9);
  check("echo-write", ram[0x4020] == 0 && ram[0x4021] == 0, "echo writes disabled", ram[0x4020], 0);
  end("echo-write");
}

static void t_echo_fir(void) {
  begin();
  fresh();
  w(0x6D, 0x40); w(0x7D, 0x01); w(0x6C, 0x20);
  ram[0x4000] = 0x00; ram[0x4001] = 0x01;     /* left $0100 = 256 at offset 0, right 0 */
  w(0x7F, 0x40);                              /* COEF7 = 64 = unity */
  w(0x2C, 0x40);                              /* EVOL left 64 */
  run(1);
  /* hist = 256>>1 = 128; (128*64)>>6 = 128; <<1 = 256; (256*64)>>7 = 128 */
  check("echo-fir", dsp.out_l == 128 && dsp.out_r == 0, "unity tap", dsp.out_l, 128);
  w(0x6F, 0x20);                              /* COEF6 = 32 */
  fresh();
  w(0x6D, 0x40); w(0x7D, 0x01); w(0x6C, 0x20); w(0x7F, 0x40); w(0x6F, 0x20); w(0x2C, 0x40);
  ram[0x4000] = 0x00; ram[0x4001] = 0x01;
  run(2);
  /* sample 2: hist6 = 128, hist7 = 0: (128*32)>>6 = 64; <<1 = 128; (128*64)>>7 = 64 */
  check("echo-fir", dsp.out_l == 64, "second tap one sample later", dsp.out_l, 64);
  /* right channel alone (W1 gap closure): right $0100 at offset 2, EVOL right 64 and EVOL left 0: the same arithmetic as
     the left unity tap gives 128 on the right and nothing on the left, so a wrong right EVOL shift is seen */
  fresh();
  w(0x6D, 0x40); w(0x7D, 0x01); w(0x6C, 0x20); w(0x7F, 0x40); w(0x3C, 0x40);
  ram[0x4002] = 0x00; ram[0x4003] = 0x01;
  run(1);
  check("echo-fir", dsp.out_r == 128 && dsp.out_l == 0, "right unity tap", dsp.out_r, 128);
  /* master volume right alone: voice 0 output 16256 at sample 9, VOL 64: (16256*64)>>7 = 8128; MVOL right 64, left 0:
     (8128*64)>>7 = 4064 */
  steady_setup();
  w(0x1C, 0x40); w(0x0C, 0x00);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(9);
  check("echo-fir", dsp.out_r == 4064 && dsp.out_l == 0, "master right alone", dsp.out_r, 4064);
  end("echo-fir");
}

static void t_echo_feedback(void) {
  begin();
  fresh();
  w(0x6D, 0x40); w(0x7D, 0x01); w(0x6C, 0x00); w(0x7F, 0x40); w(0x2C, 0x40); w(0x0D, 0x40);
  ram[0x4000] = 0x00; ram[0x4001] = 0x01;
  run(1);
  /* feedback: (256*64)>>7 = 128 is written at offset 0 */
  check("echo-feedback", ram[0x4000] == 0x80 && ram[0x4001] == 0x00, "feedback write", ram[0x4000], 0x80);
  run(512);
  /* after 512 more samples the position has wrapped (2048 bytes); sample 513 reads 128: hist 64, (64*64)>>6 = 64, <<1 = 128, (128*64)>>7 = 64 */
  check("echo-feedback", dsp.out_l == 64, "the buffer wraps after EDL*2048 bytes", dsp.out_l, 64);
  /* EDL 0: a 4-byte buffer that is read and rewritten every sample: 256 -> 128 -> 64 -> 32 */
  fresh();
  w(0x6D, 0x40); w(0x7D, 0x00); w(0x6C, 0x00); w(0x7F, 0x40); w(0x0D, 0x40);
  ram[0x4000] = 0x00; ram[0x4001] = 0x01;
  run(3);
  check("echo-feedback", ram[0x4000] == 32 && ram[0x4001] == 0, "EDL 0 uses a 4-byte buffer", ram[0x4000], 32);
  /* right channel feedback (W1 gap closure): right $0100 at offset 2 gives (256*64)>>7 = 128 written at offset 2, and the
     left word at offset 0 stays 0 */
  fresh();
  w(0x6D, 0x40); w(0x7D, 0x01); w(0x6C, 0x00); w(0x7F, 0x40); w(0x3C, 0x40); w(0x0D, 0x40);
  ram[0x4002] = 0x00; ram[0x4003] = 0x01;
  run(1);
  check("echo-feedback", ram[0x4002] == 0x80 && ram[0x4003] == 0x00 && ram[0x4000] == 0 && ram[0x4001] == 0, "right feedback write", ram[0x4002], 0x80);
  end("echo-feedback");
}

static void t_master_flg(void) {
  uint32_t i;
  begin();
  steady_setup();
  voice(1, 0, 0x1000, 0x7F, 0x7F); voice(2, 0, 0x1000, 0x7F, 0x7F); voice(3, 0, 0x1000, 0x7F, 0x7F);
  voice(0, 0, 0x1000, 0x7F, 0x7F);
  w(SUPERFRIENDO_DSP_KON, 0x0F);
  run(9);
  /* each voice: (16256*127)>>7 = 16129; the running sum clamps at 32767; master (32767*127)>>7 = 32511 */
  check("master-flg", dsp.out_l == 32511 && dsp.out_r == 32511, "four voices clamp before the master volume", dsp.out_l, 32511);
  w(0x6C, 0x20 | 0x40);
  run(1);
  check("master-flg", dsp.out_l == 0 && dsp.out_r == 0 && dsp.v_on[0] == 1, "mute silences the output only", dsp.out_l, 0);
  w(0x6C, 0x20 | 0x80);
  run(1);
  check("master-flg", dsp.v_on[0] == 0 && dsp.v_on[3] == 0 && dsp.v_env[2] == 0, "soft reset stops every voice", dsp.v_on[0], 0);
  w(0x6C, 0x20);
  for (i = 0; i < 3u; i++) { run(1); check("master-flg", dsp.out_l == 0, "stays silent until a new key-on", dsp.out_l, 0); }
  end("master-flg");
}

static void t_registers(void) {
  begin();
  fresh();
  w(0x08, 0x55); w(0x19, 0x66);
  check("registers", superfriendo_core_dsp_read(&dsp, 0x08) == 0 && superfriendo_core_dsp_read(&dsp, 0x19) == 0, "ENVX and OUTX are read-only", 0, 0);
  w(0x0C, 0x12); w(0x100u + 0x0Du, 0x34);
  check("registers", superfriendo_core_dsp_read(&dsp, 0x0C) == 0x12 && superfriendo_core_dsp_read(&dsp, 0x0D) == 0x34, "writes read back; the address is masked to 7 bits", superfriendo_core_dsp_read(&dsp, 0x0D), 0x34);
  w(SUPERFRIENDO_DSP_ENDX, 0xFF);
  check("registers", superfriendo_core_dsp_read(&dsp, SUPERFRIENDO_DSP_ENDX) == 0, "ENDX write clears", 0, 0);
  end("registers");
}

static uint32_t digest_run(void) {
  uint32_t h = 2166136261u, i;
  steady_setup();
  w(0x4D, 0x01); w(0x6D, 0x40); w(0x7D, 0x01); w(0x6C, 0x1F); w(0x3D, 0x02); voice(1, 0, 0x0A00, 0x30, 0xE0); w(0x0D, 0x30); w(0x7F, 0x40); w(0x2C, 0x30);
  w(SUPERFRIENDO_DSP_KON, 3);
  for (i = 0; i < 3000u; i++) {
    superfriendo_core_dsp_sample(&dsp, ram);
    h = (h ^ (uint32_t)dsp.out_l) * 16777619u;
    h = (h ^ (uint32_t)dsp.out_r) * 16777619u;
  }
  return h;
}
static void t_determinism(void) {
  uint32_t a, b;
  begin();
  a = digest_run();
  b = digest_run();
  check("determinism", a == b && a != 2166136261u, "two runs from the same state give the same stream", a, b);
  end("determinism");
}

static void t_signed_voice_output(void) {
  int expected_outx = 255;
#ifdef SUPERFRIENDO_DSP_PLANT_SIGNED_VOICE
  expected_outx = 254;
#endif
  begin();
  fresh();
  /* Range 2 nibble F decodes to -2; at sample 7 phase zero the weighted sum is -684,
     floor(-684/2048)*2 = -2. The envelope product floor(-2*2032/2048) stays -2.
     Left voice/master floors are floor(-2*127/128) = -2 twice; right voice volume
     -128 yields +2, while right master volume is zero. */
  block(0x200, 0x20, 0xF0, 0x00);
  dir_entry(0, 0x200, 0x200);
  w(0x5D, 0x01); w(0x0C, 0x7F); w(0x1C, 0x00);
  w(0x4D, 0x01); w(0x6D, 0x40); w(0x7D, 0x01); w(0x6C, 0x00);
  voice(0, 0, 0x1000, 0x7F, 0x7F);
  w(0x01, 0x80);
  w(SUPERFRIENDO_DSP_KON, 1);
  run(7);
  check("signed-voice-output", superfriendo_core_dsp_read(&dsp, 0x00) == 0x7F, "left voice volume", superfriendo_core_dsp_read(&dsp, 0x00), 0x7F);
  check("signed-voice-output", superfriendo_core_dsp_read(&dsp, 0x01) == 0x80, "right voice volume", superfriendo_core_dsp_read(&dsp, 0x01), 0x80);
  check("signed-voice-output", dsp.v_prev_out[0] == -2, "post-envelope sample", dsp.v_prev_out[0], -2);
  check("signed-voice-output", dsp.out_l == -2 && dsp.out_r == 0, "mixed stereo output", dsp.out_l, -2);
  check("signed-voice-output", superfriendo_core_dsp_read(&dsp, 0x08) == 127, "ENVX at envelope 2032", superfriendo_core_dsp_read(&dsp, 0x08), 127);
  check("signed-voice-output", superfriendo_core_dsp_read(&dsp, 0x09) == (uint8_t)expected_outx,
        "negative OUTX byte", superfriendo_core_dsp_read(&dsp, 0x09), expected_outx);
  check("signed-voice-output", ram[0x4018] == 0xFE && ram[0x4019] == 0xFF &&
        ram[0x401A] == 0x02 && ram[0x401B] == 0x00, "negative echo slot is little-endian FE FF 02 00", ram[0x4018], 0xFE);
  end("signed-voice-output");
}

static void t_signed_envelope_zero(void) {
  uint8_t envx;
  begin();
  /* With E=0, floor((E-1)/256)+1 is zero; a clocked exponential decay must not
     make the envelope negative. The first decay event also reaches SL=0 sustain. */
  source_env_setup(0xF0, 0x1F, 0, SUPERFRIENDO_DSP_MODE_DECAY, 0);
  run_counter(0);
  check("signed-envelope-zero", dsp.v_env[0] == 0 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_SUSTAIN,
        "decay at zero remains zero and enters sustain", dsp.v_env[0], 0);
  check("signed-envelope-zero", superfriendo_core_dsp_read(&dsp, 0x08) == 0, "decay ENVX at zero", superfriendo_core_dsp_read(&dsp, 0x08), 0);

  source_env_setup(0xF0, 0x1F, 0, SUPERFRIENDO_DSP_MODE_SUSTAIN, 0);
  run_counter(0);
  check("signed-envelope-zero", dsp.v_env[0] == 0 && dsp.v_mode[0] == SUPERFRIENDO_DSP_MODE_SUSTAIN,
        "sustain exponential event at zero remains zero", dsp.v_env[0], 0);
  check("signed-envelope-zero", superfriendo_core_dsp_read(&dsp, 0x08) == 0, "sustain ENVX at zero", superfriendo_core_dsp_read(&dsp, 0x08), 0);

  source_env_setup(0, 0, 0xBF, SUPERFRIENDO_DSP_MODE_ATTACK, 0);
  run_counter(0);
  check("signed-envelope-zero", dsp.v_env[0] == 0, "exponential GAIN event at zero remains zero", dsp.v_env[0], 0);
  envx = superfriendo_core_dsp_read(&dsp, 0x08);
  check("signed-envelope-zero", envx == 0, "exponential GAIN ENVX at zero", envx, 0);

  /* From 257, floor((257-1)/256)+1 = 2, leaving envelope 255 and ENVX 15. */
  source_env_setup(0, 0, 0xBF, SUPERFRIENDO_DSP_MODE_ATTACK, 257);
  run_counter(0);
  check("signed-envelope-zero", dsp.v_env[0] == 255, "exponential GAIN crosses the 256 boundary", dsp.v_env[0], 255);
  check("signed-envelope-zero", superfriendo_core_dsp_read(&dsp, 0x08) == 15, "ENVX at 255", superfriendo_core_dsp_read(&dsp, 0x08), 15);
  end("signed-envelope-zero");
}

static void t_signed_pitch_noise(void) {
  begin();
  fresh();
  block(0x200, 0x20, 0x00, 0x00);
  dir_entry(0, 0x200, 0x200);
  w(0x5D, 0x01);
  voice(0, 0, 0x1000, 0, 0x7F);
  voice(1, 0, 0x1001, 0, 0x7F);
  w(0x3D, 0x01);                      /* voice 0 samples the held LFSR */
  w(0x2D, 0x02);                      /* voice 1 pitch-modulates from voice 0 */
  dsp.noise = 0x4001u;                /* rate zero holds 0x4001; doubled signed word is -32766 */
  w(SUPERFRIENDO_DSP_KON, 0x03);
  run(6);
  /* floor(-32766*2032/2048) = -32511; OUTX is uint8(floor(-32511/256)) = 0x81.
     PMON first floors -32511/32 to -1016, then floor(-1016*4097/1024) = -4065,
     leaving pitch 32 for the first counter advance. */
  check("signed-pitch-noise", dsp.v_prev_out[0] == -32511, "negative noise voice sample", dsp.v_prev_out[0], -32511);
  check("signed-pitch-noise", superfriendo_core_dsp_read(&dsp, 0x09) == 0x81, "negative noise OUTX byte", superfriendo_core_dsp_read(&dsp, 0x09), 0x81);
  check("signed-pitch-noise", dsp.v_counter[1] == 32u, "two floored negative PMON stages", dsp.v_counter[1], 32);
  check("signed-pitch-noise", dsp.noise == 0x4001u, "zero noise rate holds the LFSR", dsp.noise, 0x4001);
  end("signed-pitch-noise");
}

static void t_signed_echo(void) {
  begin();
  fresh();
  w(0x6D, 0x40); w(0x7D, 0x01);      /* echo words at ESA=$4000 */
  w(0x6F, 0xFF); w(0x7F, 0x3F);      /* COEF6=-1, COEF7=63 */
  w(0x0D, 0x41);                     /* EFB=65 */
  w(0x2C, 0x41); w(0x3C, 0x3F);      /* EVOLL=65, EVOLR=63 */
  ram[0x4000] = 0xFF; ram[0x4001] = 0xFF; /* signed little-endian -1 */
  ram[0x4002] = 0x00; ram[0x4003] = 0x80; /* signed little-endian -32768 */
  dsp.fir_l[7] = 1; dsp.fir_r[7] = -1; /* become older tap 6 after the history shift */
  run(1);
  /* The newest history is floor(-1/2)=-1 and floor(-32768/2)=-16384. The older
     tap and newest coefficient give FIR values -4 and -32256; EVOL floors to
     -3 and -15876. EFB floors to -3 and -16380, then unsigned low-bit clearing
     and byte extraction writes FC FF 04 C0. */
  check("signed-echo", dsp.fir_l[7] == -1 && dsp.fir_r[7] == -16384, "signed newest FIR history", dsp.fir_l[7], -1);
  check("signed-echo", dsp.out_l == -3 && dsp.out_r == -15876, "signed EVOL output", dsp.out_l, -3);
  check("signed-echo", ram[0x4000] == 0xFC && ram[0x4001] == 0xFF &&
        ram[0x4002] == 0x04 && ram[0x4003] == 0xC0, "signed feedback bytes FC FF 04 C0", ram[0x4000], 0xFC);
  end("signed-echo");
}

int main(void) {
#ifdef SUPERFRIENDO_DSP_TAP
  puts("TAP version 13");
#endif
  t_silence();
  t_brr_ranges();
  t_brr_source_range_edges();
  t_brr_source_filter_history();
  t_brr_filters();
  t_kernel();
  t_interp_hf_response();
  t_voice_output();
  t_adsr();
  t_adsr_source_events();
  t_gain_and_release();
  t_gain_source_events();
  t_endx_loop_end();
  t_pitch();
  t_pitch_modulation();
  t_noise();
  t_echo_write();
  t_echo_fir();
  t_echo_feedback();
  t_master_flg();
  t_registers();
  t_determinism();
  t_signed_voice_output();
  t_signed_envelope_zero();
  t_signed_pitch_noise();
  t_signed_echo();
#ifdef SUPERFRIENDO_DSP_TAP
  printf("1..%u\n", tap_case);
  return failed ? 1 : 0;
#else
  if (failed) { printf("FAIL-REASON: dsp.test-failed\n"); return 1; }
  return 0;
#endif
}
