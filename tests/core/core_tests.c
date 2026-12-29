/*
 * superfriendo-core-tests - white-box cases for the machine core (plan 02-01; later plans add cases).
 * The oracle is hand-derived data and independent predicates written in this file, never the
 * core's own output (tests/bus/unmapped.expect carries its arithmetic in comments).
 *
 *   superfriendo-core-tests list                     print every case name, one per line
 *   superfriendo-core-tests case NAME [--root DIR]   run one case, print "CASE NAME ok"; DIR is the repository
 *                                           root that holds tests/bus/unmapped.expect (default ".")
 *   superfriendo-core-tests power-dump --seed HEX16  power the core on with the 64-bit value and print the derived
 *                                           state as `field=value` lines (checks/power-on-golden.sh compares
 *                                           them with fixtures/seed/golden-v1.tsv); the folds are computed
 *                                           here from the state, not by the core
 *   superfriendo-core-tests record [--seed HEX16] [--fill HH]
 *                                           the run record (D-28): power on with the canonical seed
 *                                           0123456789abcdef (seed_source=fixed) or the given one
 *                                           (cli); --fill is a test-only override applied here to WRAM
 *                                           after power-on, never by the core (power_on_override=fill:hh)
 *   superfriendo-core-tests sweep --seed HEX16 [--fill HH] [--plant uninit-read]
 *                                           execute the deterministic seed-sweep diagnostic program
 *   superfriendo-core-tests sweep --generate N        print the first N splitmix64 outputs of seed 0
 *
 * Exit: 0 pass; 1 an assertion failed (prints FAIL-REASON: coretest.CASE detail on stdout);
 * 2 usage or an unknown case.
 * Every bus read a case makes goes through the one checking helper rd(), which asserts the D-07 pack
 * invariant against the latches captured before the read; checks/core-tests.sh refuses any other
 * direct call of the bus read in this directory (coretest.unchecked-read).
 * The state block is heap allocated and never on the stack (131 KiB, plus the 16 MiB flat tail).
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "poweron_ref.h"
#include "sha256.h"
#include "sys.h"

/* ---- failure reporting ---- */

static const char *g_case = "?";
static const char *g_root = ".";
static int g_tap_mode;

static _Noreturn void case_failf(const char *fmt, ...) {
  va_list ap;
  if (g_tap_mode != 0) printf("TAP version 13\n1..1\nnot ok 1 - %s\n# ", g_case);
  printf("FAIL-REASON: coretest.%s ", g_case);
  va_start(ap, fmt);
  vprintf(fmt, ap);
  va_end(ap);
  printf("\n");
  exit(1);
}

static _Noreturn void case_fail(const char *what, int line) {
  case_failf("line %d: %s", line, what);
}

#define CHECK(c)                       \
  do {                                 \
    if (!(c)) case_fail(#c, __LINE__); \
  } while (0)

/* ---- state blocks ---- */

static superfriendo_core_sys *new_sys(void) {
  superfriendo_core_sys *s = (superfriendo_core_sys *)calloc(1u, sizeof(superfriendo_core_sys));
  if (s == NULL) case_failf("allocation failed");
  superfriendo_core_sys_init(s);
  return s;
}

/* A block with the 16 MiB flat tail the caller must provide (flat-mode caller promise). */
static superfriendo_core_sys *new_flat_block(void) {
  superfriendo_core_sys *s = (superfriendo_core_sys *)calloc(1u, sizeof(superfriendo_core_sys) + (size_t)SUPERFRIENDO_FLAT_BYTES);
  if (s == NULL) case_failf("allocation failed");
  superfriendo_core_sys_init(s);
  return s;
}

static superfriendo_core_sys *new_flat(void) {
  superfriendo_core_sys *s = new_flat_block();
  CHECK(superfriendo_core_debug_set_flat(s, SUPERFRIENDO_FLAT_BYTES) == 0u);
  return s;
}

static uint8_t *flat_mem(superfriendo_core_sys *s) {
  return (uint8_t *)(s + 1);
}

/* ---- power-on helpers (plan 02-02) ---- */

#define POWER_SEEDS 5u
static const uint64_t g_power_seeds[POWER_SEEDS] = {
    0x0000000000000000ull, 0x0123456789abcdefull, 0xffffffffffffffffull, 0x0000000000000001ull,
    0x8000000000000000ull};

static superfriendo_core_sys *new_powered(uint64_t seed) {
  superfriendo_core_sys *s = (superfriendo_core_sys *)calloc(1u, sizeof(superfriendo_core_sys));
  if (s == NULL) case_failf("allocation failed");
  superfriendo_core_sys_power_on(s, seed);
  return s;
}

static uint8_t *load_s0_image(const char *name, uint32_t *image_bytes) {
  const char *check_out = getenv("CHECK_OUT");
  char path[1024];
  FILE *fp;
  long end;
  uint8_t *image;
  size_t got;
  if (check_out == NULL || check_out[0] == '\0') check_out = "build/check/work";
  if (check_out[0] == '/') snprintf(path, sizeof path, "%s/fixtures/s0-source/run-a/%s", check_out, name);
  else snprintf(path, sizeof path, "%s/%s/fixtures/s0-source/run-a/%s", g_root, check_out, name);
  fp = fopen(path, "rb");
  if (fp == NULL) case_failf("cannot open generated S0 image %s", path);
  if (fseek(fp, 0L, SEEK_END) != 0 || (end = ftell(fp)) <= 0L || fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    case_failf("cannot size generated S0 image %s", path);
  }
  image = (uint8_t *)malloc((size_t)end);
  if (image == NULL) {
    fclose(fp);
    case_failf("allocation failed loading generated S0 image");
  }
  got = fread(image, 1u, (size_t)end, fp);
  if (fclose(fp) != 0 || got != (size_t)end) {
    free(image);
    case_failf("short read of generated S0 image %s", path);
  }
  *image_bytes = (uint32_t)end;
  return image;
}

/* The size fixtures live in their own directory (Phase 55, plan 55-02), so the S0 and cartridge loaders are unchanged. */
static uint8_t *load_size_image(const char *name, uint32_t *image_bytes) {
  const char *check_out = getenv("CHECK_OUT");
  char path[1024];
  FILE *fp;
  long end;
  uint8_t *image;
  size_t got;
  if (check_out == NULL || check_out[0] == '\0') check_out = "build/check/work";
  if (check_out[0] == '/') snprintf(path, sizeof path, "%s/fixtures/size-source/run-a/%s", check_out, name);
  else snprintf(path, sizeof path, "%s/%s/fixtures/size-source/run-a/%s", g_root, check_out, name);
  fp = fopen(path, "rb");
  if (fp == NULL) case_failf("cannot open generated size image %s", path);
  if (fseek(fp, 0L, SEEK_END) != 0 || (end = ftell(fp)) <= 0L || fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    case_failf("cannot size generated size image %s", path);
  }
  image = (uint8_t *)malloc((size_t)end);
  if (image == NULL) {
    fclose(fp);
    case_failf("allocation failed loading generated size image");
  }
  got = fread(image, 1u, (size_t)end, fp);
  if (fclose(fp) != 0 || got != (size_t)end) {
    free(image);
    case_failf("short read of generated size image %s", path);
  }
  *image_bytes = (uint32_t)end;
  return image;
}

/* The DMA fixtures live in their own directory (Phase 63, plan 63-01), so the S0, size and cartridge
 * loaders are unchanged. */
static uint8_t *load_dma_image(const char *name, uint32_t *image_bytes) {
  const char *check_out = getenv("CHECK_OUT");
  char path[1024];
  FILE *fp;
  long end;
  uint8_t *image;
  size_t got;
  if (check_out == NULL || check_out[0] == '\0') check_out = "build/check/work";
  if (check_out[0] == '/') snprintf(path, sizeof path, "%s/fixtures/dma-source/run-a/%s", check_out, name);
  else snprintf(path, sizeof path, "%s/%s/fixtures/dma-source/run-a/%s", g_root, check_out, name);
  fp = fopen(path, "rb");
  if (fp == NULL) case_failf("cannot open generated DMA image %s", path);
  if (fseek(fp, 0L, SEEK_END) != 0 || (end = ftell(fp)) <= 0L || fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    case_failf("cannot size generated DMA image %s", path);
  }
  image = (uint8_t *)malloc((size_t)end);
  if (image == NULL) {
    fclose(fp);
    case_failf("allocation failed loading generated DMA image");
  }
  got = fread(image, 1u, (size_t)end, fp);
  if (fclose(fp) != 0 || got != (size_t)end) {
    free(image);
    case_failf("short read of generated DMA image %s", path);
  }
  *image_bytes = (uint32_t)end;
  return image;
}

/* The first-frame fixtures live in their own directory (Phase 70, plan 70-01), so the S0, size, cartridge
 * and DMA loaders are unchanged. */
static uint8_t *load_firstframe_image(const char *name, uint32_t *image_bytes) {
  const char *check_out = getenv("CHECK_OUT");
  char path[1024];
  FILE *fp;
  long end;
  uint8_t *image;
  size_t got;
  if (check_out == NULL || check_out[0] == '\0') check_out = "build/check/work";
  if (check_out[0] == '/') snprintf(path, sizeof path, "%s/fixtures/firstframe-source/run-a/%s", check_out, name);
  else snprintf(path, sizeof path, "%s/%s/fixtures/firstframe-source/run-a/%s", g_root, check_out, name);
  fp = fopen(path, "rb");
  if (fp == NULL) case_failf("cannot open generated first-frame image %s", path);
  if (fseek(fp, 0L, SEEK_END) != 0 || (end = ftell(fp)) <= 0L || fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    case_failf("cannot size generated first-frame image %s", path);
  }
  image = (uint8_t *)malloc((size_t)end);
  if (image == NULL) {
    fclose(fp);
    case_failf("allocation failed loading generated first-frame image");
  }
  got = fread(image, 1u, (size_t)end, fp);
  if (fclose(fp) != 0 || got != (size_t)end) {
    free(image);
    case_failf("short read of generated first-frame image %s", path);
  }
  *image_bytes = (uint32_t)end;
  return image;
}

/* The apu-mix fixtures live in their own directory (Phase 74, plan 74-01), so the S0, size, cartridge, DMA and
 * first-frame loaders are unchanged. */
static uint8_t *load_apumix_image(const char *name, uint32_t *image_bytes) {
  const char *check_out = getenv("CHECK_OUT");
  char path[1024];
  FILE *fp;
  long end;
  uint8_t *image;
  size_t got;
  if (check_out == NULL || check_out[0] == '\0') check_out = "build/check/work";
  if (check_out[0] == '/') snprintf(path, sizeof path, "%s/fixtures/apumix-source/run-a/%s", check_out, name);
  else snprintf(path, sizeof path, "%s/%s/fixtures/apumix-source/run-a/%s", g_root, check_out, name);
  fp = fopen(path, "rb");
  if (fp == NULL) case_failf("cannot open generated apumix image %s", path);
  if (fseek(fp, 0L, SEEK_END) != 0 || (end = ftell(fp)) <= 0L || fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    case_failf("cannot size generated apumix image %s", path);
  }
  image = (uint8_t *)malloc((size_t)end);
  if (image == NULL) {
    fclose(fp);
    case_failf("allocation failed loading generated apumix image");
  }
  got = fread(image, 1u, (size_t)end, fp);
  if (fclose(fp) != 0 || got != (size_t)end) {
    free(image);
    case_failf("short read of generated apumix image %s", path);
  }
  *image_bytes = (uint32_t)end;
  return image;
}

/* ---- the checking read ---- */

/* 0 when the pack satisfies the D-07 invariant, else a reason code:
 * 1 bits 20-31 set, 2 reserved source, 3 undriven bits differ from the latch the source selects.
 * byte == (device & driven) | (latch[src] & ~driven) is checked in its testable form: the undriven
 * bits of the byte equal the undriven bits of the selected latch. */
static uint32_t pack_check(uint32_t pack, uint32_t l_cpu, uint32_t l_ppu1, uint32_t l_ppu2, uint32_t l_cpuint) {
  uint32_t byte = pack & 0xFFu;
  uint32_t driven = (pack >> 8) & 0xFFu;
  uint32_t src = (pack >> 16) & 7u;
  uint32_t latch = 0u;
  if ((pack >> 20) != 0u) return 1u;
  if (src == 6u || src == 7u) return 2u;
  if (src == 0u) latch = l_cpu;
  else if (src == 1u) latch = l_ppu1;
  else if (src == 2u) latch = l_ppu2;
  else if (src == 3u) latch = 0x00u;
  else if (src == 4u) latch = 0xFFu;
  else latch = l_cpuint;
  if ((byte & ~driven & 0xFFu) != (latch & ~driven & 0xFFu)) return 3u;
  return 0u;
}

static uint32_t rd(superfriendo_core_sys *s, uint32_t addr24, uint32_t pins) { /* checked-read helper */
  uint32_t l_cpu = s->latch_cpu;
  uint32_t l_ppu1 = s->latch_ppu1;
  uint32_t l_ppu2 = s->latch_ppu2;
  uint32_t l_cpuint = s->latch_cpuint;
  uint32_t pack = superfriendo_core_bus_read(s, addr24, pins);
  uint32_t reason = pack_check(pack, l_cpu, l_ppu1, l_ppu2, l_cpuint);
  if (reason != 0u) case_failf("pack-invariant addr=%06x pack=%08x reason=%u", (unsigned)addr24, (unsigned)pack, (unsigned)reason);
  return pack;
}

/* ---- small helpers ---- */

static uint32_t lcg_next(uint32_t *x) {
  *x = *x * 1664525u + 1013904223u;
  return *x;
}

/* ====================================================================== cases ==== */

static void case_unmapped_read(void) {
  superfriendo_core_sys *s = new_sys();
  uint32_t r = rd(s, 0x003000u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == s->latch_cpu);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0u);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(r) == 0u);
  CHECK(SUPERFRIENDO_BUS_SRC(r) == SUPERFRIENDO_SRC_CPU);
  CHECK((r & SUPERFRIENDO_BUS_NOMEM) == 0u);
  CHECK(s->clock == 6u);
  CHECK(s->accesses == 1u);
  CHECK(s->latch_cpu == 0u);
  CHECK(s->trace_count == 1u);
  CHECK(s->trace[0].t_start == 0u);
  CHECK(s->trace[0].w0 == (0x003000u | (1u << 24)));
  CHECK(s->trace[0].w1 == 0x100u);
  CHECK(s->trace[0].cost == 6u);
  CHECK(s->trace[0].stall == 0u);
  free(s);
}

static void case_pack_invariant(void) {
  superfriendo_core_sys *s = new_sys();
  uint32_t x = 12345u;
  uint32_t i;
  uint32_t pins;
  uint32_t addr;
  uint32_t r;
  for (i = 0u; i < 4096u; i++) {
    superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPU, lcg_next(&x) >> 24);
    superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU1, lcg_next(&x) >> 24);
    superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU2, lcg_next(&x) >> 24);
    superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPUINT, lcg_next(&x) >> 24);
    addr = lcg_next(&x) >> 8;
    pins = (lcg_next(&x) >> 20) & 7u; /* 0..7: includes the NOMEM case */
    r = rd(s, addr, pins);
    CHECK((r & SUPERFRIENDO_BUS_NOMEM) == 0u || pins == 0u);
    CHECK((r >> 20) == 0u);
  }
  free(s);
}

static void case_checked_read_fires(void) {
  /* latch_cpu = 5A, the others 0 */
  CHECK(pack_check(0x00u, 0x5Au, 0u, 0u, 0u) != 0u);                     /* byte 00, driven 00, src CPU: the latch was ignored */
  CHECK(pack_check(0x5Au | (1u << 20), 0x5Au, 0u, 0u, 0u) != 0u);        /* a reserved high bit set */
  CHECK(pack_check(0x5Au | (6u << 16), 0x5Au, 0u, 0u, 0u) != 0u);        /* reserved source 6 */
  CHECK(pack_check(0x5Au | (0u << 8) | (0u << 16), 0x5Au, 0u, 0u, 0u) == 0u); /* the correct pack */
  CHECK(pack_check(0x35u | (0x0Fu << 8), 0x3Cu, 0u, 0u, 0u) == 0u);       /* partial drive: undriven F0 from the latch */
  CHECK(pack_check(0x45u | (0x0Fu << 8), 0x3Cu, 0u, 0u, 0u) != 0u);       /* same pack with a wrong undriven nibble */
  CHECK(pack_check(0x10u | (0xEFu << 8) | (1u << 16), 0x5Au, 0x11u, 0u, 0u) == 0u);
  CHECK(pack_check(0x10u | (0xEFu << 8) | (2u << 16), 0x5Au, 0x11u, 0u, 0u) != 0u); /* wrong owner: ppu2 is 0 */
}

/* ---- tests/bus/unmapped.expect ---- */

static unsigned long parse_num(const char *f, int base, int line) {
  char *end = NULL;
  unsigned long v;
  if (f == NULL || f[0] == '\0') case_failf("unmapped.expect line %d: empty field", line);
  v = strtoul(f, &end, base);
  if (end == f || *end != '\0') case_failf("unmapped.expect line %d: bad number '%s'", line, f);
  return v;
}

static void case_unmapped_table(void) {
  static char buf[16384];
  char path[1024];
  char *fields[9];
  char *p;
  char *line;
  char *next;
  FILE *fp;
  size_t n;
  uint32_t rows = 0u;
  int lineno = 0;
  superfriendo_core_sys *s = new_sys();
  snprintf(path, sizeof path, "%s/tests/bus/unmapped.expect", g_root);
  fp = fopen(path, "rb");
  if (fp == NULL) case_failf("cannot open %s", path);
  n = fread(buf, 1u, sizeof buf - 1u, fp);
  fclose(fp);
  buf[n] = '\0';
  for (line = buf; line != NULL && *line != '\0'; line = next) {
    int k = 0;
    uint64_t clock0;
    uint32_t addr;
    uint32_t cost;
    uint32_t latch;
    next = strchr(line, '\n');
    if (next != NULL) *next++ = '\0';
    lineno++;
    if (line[0] == '#' || line[0] == '\0') continue;
    p = line;
    while (k < 9) {
      fields[k++] = p;
      p = strchr(p, '\t');
      if (p == NULL) break;
      *p++ = '\0';
    }
    if (k < 9) case_failf("unmapped.expect line %d: %d columns, need 9", lineno, k);
    addr = (uint32_t)parse_num(fields[1], 16, lineno);
    cost = (uint32_t)parse_num(fields[6], 10, lineno);
    latch = (uint32_t)parse_num(fields[7], 16, lineno);
    clock0 = s->clock;
    if (fields[0][0] == 'r') {
      uint32_t r = rd(s, addr, SUPERFRIENDO_PIN_VDA);
      if (SUPERFRIENDO_BUS_BYTE(r) != (uint32_t)parse_num(fields[3], 16, lineno)) case_failf("line %d: byte %02x", lineno, (unsigned)SUPERFRIENDO_BUS_BYTE(r));
      if (SUPERFRIENDO_BUS_DRIVEN(r) != (uint32_t)parse_num(fields[4], 16, lineno)) case_failf("line %d: driven %02x", lineno, (unsigned)SUPERFRIENDO_BUS_DRIVEN(r));
      if (SUPERFRIENDO_BUS_SRC(r) != (uint32_t)parse_num(fields[5], 10, lineno)) case_failf("line %d: src %u", lineno, (unsigned)SUPERFRIENDO_BUS_SRC(r));
    } else if (fields[0][0] == 'w') {
      superfriendo_core_bus_write(s, addr, (uint32_t)parse_num(fields[2], 16, lineno), 0u);
    } else if (fields[0][0] == 'i') {
      superfriendo_core_bus_idle(s, addr);
    } else {
      case_failf("unmapped.expect line %d: unknown op '%s'", lineno, fields[0]);
    }
    if (s->clock - clock0 != (uint64_t)cost) case_failf("line %d: cost %u", lineno, (unsigned)(s->clock - clock0));
    if (s->latch_cpu != latch) case_failf("line %d: latch %02x", lineno, (unsigned)s->latch_cpu);
    rows++;
  }
  CHECK(rows >= 14u);
  CHECK(s->accesses == (uint64_t)rows);
  free(s);
}

static void case_latch_owners(void) {
  superfriendo_core_sys *s = new_sys();
  uint32_t r;
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPU, 0x5Au);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU1, 0x11u);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU2, 0x22u);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPUINT, 0x33u);
  superfriendo_core_bus_write(s, 0x7E0000u, 0x77u, 0u);
  CHECK(s->latch_cpu == 0x77u);
  CHECK(s->latch_ppu1 == 0x11u);
  CHECK(s->latch_ppu2 == 0x22u);
  CHECK(s->latch_cpuint == 0x33u);
  r = rd(s, 0x003000u, SUPERFRIENDO_PIN_VDA); /* an unmapped read returns the CPU latch, driven 0, source CPU */
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x77u && SUPERFRIENDO_BUS_DRIVEN(r) == 0u && SUPERFRIENDO_BUS_SRC(r) == SUPERFRIENDO_SRC_CPU);
  superfriendo_core_bus_idle(s, 0x000000u);
  CHECK(s->latch_cpu == 0x77u && s->latch_ppu1 == 0x11u && s->latch_ppu2 == 0x22u && s->latch_cpuint == 0x33u);
  free(s);
}

static void case_merge(void) {
  superfriendo_core_sys *s = new_sys();
  uint32_t r;
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU1, 0x11u);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU2, 0x66u);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPU, 0x3Cu);
  /* value 00, driven EF, undriven bit 4 from ppu1 11: 11 & 10 = 10 */
  r = superfriendo_core_bus_merge(s, 0x00u | (0xEFu << 8), SUPERFRIENDO_SRC_PPU1);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x10u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xEFu && SUPERFRIENDO_BUS_SRC(r) == SUPERFRIENDO_SRC_PPU1);
  /* value A5, driven 0F, undriven F0 from cpu 3C: (A5 & 0F) | (3C & F0) = 05 | 30 = 35 */
  r = superfriendo_core_bus_merge(s, 0xA5u | (0x0Fu << 8), SUPERFRIENDO_SRC_CPU);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x35u && SUPERFRIENDO_BUS_DRIVEN(r) == 0x0Fu && SUPERFRIENDO_BUS_SRC(r) == SUPERFRIENDO_SRC_CPU);
  /* value 00, driven 00: ppu1 supplies all 8 bits, 11 (the CPU latch 3C must not show) */
  r = superfriendo_core_bus_merge(s, 0x00u, SUPERFRIENDO_SRC_PPU1);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x11u && SUPERFRIENDO_BUS_SRC(r) == SUPERFRIENDO_SRC_PPU1);
  r = superfriendo_core_bus_merge(s, 0x00u, SUPERFRIENDO_SRC_PPU2); /* fully undriven: ppu2 supplies all 8 bits */
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x66u && SUPERFRIENDO_BUS_SRC(r) == SUPERFRIENDO_SRC_PPU2);
  r = superfriendo_core_bus_merge(s, 0x00u, SUPERFRIENDO_SRC_ONES);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xFFu);
  r = superfriendo_core_bus_merge(s, 0xFFu, SUPERFRIENDO_SRC_ZERO); /* value FF, driven 00: zero supplies everything */
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x00u);
  r = superfriendo_core_bus_merge(s, 0x80u | (0xFFu << 8), SUPERFRIENDO_SRC_CPU); /* fully driven: the latch is ignored */
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x80u);
  free(s);
}

/* An independent predicate for the access cost (written from the public speed-class tables as an
 * if/else chain per bank class, structurally unlike the const region table in the core). */
static uint32_t oracle_cost(uint32_t bank, uint32_t off, uint32_t memsel) {
  uint32_t fast_mem2 = (memsel & 1u) != 0u ? 6u : 8u;
  if (bank >= 0x40u && bank <= 0x7Du) return 8u;
  if (bank == 0x7Eu || bank == 0x7Fu) return 8u;
  if (bank >= 0xC0u) return fast_mem2;
  /* system banks $00-$3F and $80-$BF */
  if (off < 0x2000u) return 8u;
  if (off < 0x4000u) return 6u;
  if (off < 0x4200u) return 12u;
  if (off < 0x6000u) return 6u;
  if (off < 0x8000u) return 8u;
  if (bank >= 0x80u) return fast_mem2;
  return 8u;
}

static void case_speed_oracle(void) {
  superfriendo_core_sys *s = new_sys();
  uint32_t bank;
  uint32_t page;
  uint32_t m;
  uint32_t k;
  for (m = 0u; m < 2u; m++) {
    s->memsel = m;
    for (bank = 0u; bank < 256u; bank++) {
      for (page = 0u; page < 256u; page++) {
        for (k = 0u; k < 2u; k++) {
          uint32_t off = (page << 8) | (k == 0u ? 0x00u : 0xFFu);
          uint32_t addr = (bank << 16) | off;
          uint32_t want = oracle_cost(bank, off, m);
          if (superfriendo_core_bus_cost(s, addr, SUPERFRIENDO_PIN_VDA) != want) case_failf("read cost at %06x memsel %u", (unsigned)addr, (unsigned)m);
          if (superfriendo_core_bus_cost(s, addr, SUPERFRIENDO_PIN_WR) != want) case_failf("write cost at %06x memsel %u", (unsigned)addr, (unsigned)m);
          if (superfriendo_core_bus_cost(s, addr, 0u) != 6u) case_failf("idle cost at %06x", (unsigned)addr);
        }
      }
    }
  }
  free(s);
}

static void case_memsel(void) {
  superfriendo_core_sys *s = new_sys();
  uint32_t r;
  CHECK(superfriendo_core_bus_cost(s, 0x808000u, SUPERFRIENDO_PIN_VDA) == 8u);
  superfriendo_core_bus_write(s, 0x00420Du, 0x01u, 0u);
  CHECK(s->memsel == 1u);
  CHECK(superfriendo_core_bus_cost(s, 0x808000u, SUPERFRIENDO_PIN_VDA) == 6u);
  CHECK(superfriendo_core_bus_cost(s, 0xC00000u, SUPERFRIENDO_PIN_VDA) == 6u);
  CHECK(superfriendo_core_bus_cost(s, 0x008000u, SUPERFRIENDO_PIN_VDA) == 8u);
  CHECK(superfriendo_core_bus_cost(s, 0x400000u, SUPERFRIENDO_PIN_VDA) == 8u);
  r = rd(s, 0x00420Du, SUPERFRIENDO_PIN_VDA); /* write-only: undriven, the CPU latch shows */
  CHECK(SUPERFRIENDO_BUS_DRIVEN(r) == 0u && SUPERFRIENDO_BUS_BYTE(r) == 0x01u);
  superfriendo_core_bus_write(s, 0x80420Du, 0x02u, 0u); /* bit 0 only: 02 clears MEMSEL (mirror in bank 80) */
  CHECK(s->memsel == 0u);
  CHECK(superfriendo_core_bus_cost(s, 0xC00000u, SUPERFRIENDO_PIN_VDA) == 8u);
  free(s);
}

static void case_idle_nomem(void) {
  superfriendo_core_sys *s = new_sys();
  uint32_t r;
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPU, 0x5Au);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU1, 0x11u);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU2, 0x22u);
  superfriendo_core_bus_idle(s, 0x7E0000u);
  CHECK(s->clock == 6u && s->accesses == 1u);
  CHECK(s->trace[0].cost == 6u && (s->trace[0].w1 & 0x100u) == 0u && s->trace[0].w0 == 0x7E0000u);
  CHECK(s->latch_cpu == 0x5Au && s->latch_ppu1 == 0x11u && s->latch_ppu2 == 0x22u);
  superfriendo_core_bus_idle(s, SUPERFRIENDO_BUS_NO_ADDR);
  CHECK(s->trace[1].w0 == 0x00FFFFFFu && s->trace[1].cost == 6u);
  r = rd(s, 0x7E0000u, 0u); /* a read with none of VDA, VPA, VPB touches no memory */
  CHECK((r & SUPERFRIENDO_BUS_NOMEM) != 0u && SUPERFRIENDO_BUS_BYTE(r) == 0x5Au && SUPERFRIENDO_BUS_DRIVEN(r) == 0u);
  CHECK(s->clock == 18u && (s->trace[2].w1 & 0x100u) == 0u);
  CHECK(s->latch_cpu == 0x5Au);
  free(s);
}

static void case_peek_no_effect(void) {
  superfriendo_core_sys *s = new_sys();
  superfriendo_core_sys *snap = (superfriendo_core_sys *)malloc(sizeof(superfriendo_core_sys));
  uint32_t r;
  if (snap == NULL) case_failf("allocation failed");
  superfriendo_core_bus_write(s, 0x7E0020u, 0x99u, 0u);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU1, 0x11u);
  memcpy(snap, s, sizeof(superfriendo_core_sys));
  r = superfriendo_core_bus_peek(s, 0x7E0020u);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x99u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  r = superfriendo_core_bus_peek(s, 0x003000u);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x99u && SUPERFRIENDO_BUS_DRIVEN(r) == 0u); /* the CPU latch, from the earlier write */
  CHECK(memcmp(snap, s, sizeof(superfriendo_core_sys)) == 0);
  free(snap);
  free(s);
}

static void case_hold_basic(void) {
  superfriendo_core_sys *s = new_sys();
  superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_EXT0, 100u);
  (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->trace[0].t_start == 100u && s->trace[0].stall == 100u);
  CHECK(s->clock == 108u && s->stall_total == 100u && s->hold_owner == SUPERFRIENDO_HOLD_EXT0);
  (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA); /* the hold is spent: no further stall */
  CHECK(s->trace[1].t_start == 108u && s->trace[1].stall == 0u && s->stall_total == 100u);
  free(s);
}

static void case_hold_monotone(void) {
  superfriendo_core_sys *s = new_sys();
  uint32_t i;
  superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_EXT0, 200u);
  superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_EXT1, 150u);
  CHECK(s->hold_until == 200u && s->hold_owner == SUPERFRIENDO_HOLD_EXT0);
  superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_DMA, 300u);
  CHECK(s->hold_until == 300u && s->hold_owner == SUPERFRIENDO_HOLD_DMA);
  free(s);
  s = new_sys();
  for (i = 0u; i < 3u; i++) (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->clock == 24u);
  superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_REFRESH, 10u); /* earlier than the clock: a no-op */
  superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_REFRESH, 24u); /* equal to the clock: a no-op */
  CHECK(s->hold_until == 0u && s->hold_owner == SUPERFRIENDO_HOLD_NONE);
  (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->trace[3].t_start == 24u && s->trace[3].stall == 0u && s->stall_total == 0u);
  free(s);
}

static void run_sequence(superfriendo_core_sys *s, uint32_t with_hold) {
  if (with_hold != 0u) superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_EXT0, 500u);
  superfriendo_core_bus_write(s, 0x7E0001u, 0x11u, 0u);
  (void)rd(s, 0x003000u, SUPERFRIENDO_PIN_VDA);
  if (with_hold != 0u) superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_DMA, s->clock + 77u);
  (void)rd(s, 0x003000u, SUPERFRIENDO_PIN_VDA); /* shows the CPU latch the hold left behind (a hold must not touch it) */
  superfriendo_core_bus_idle(s, 0x000100u);
  (void)rd(s, 0x7E0001u, SUPERFRIENDO_PIN_VDA);
}

static void case_hold_no_latch_effect(void) {
  superfriendo_core_sys *a = new_sys();
  superfriendo_core_sys *b = new_sys();
  uint32_t i;
  run_sequence(a, 0u);
  run_sequence(b, 1u);
  CHECK(a->trace_count == 5u && b->trace_count == 5u);
  for (i = 0u; i < 5u; i++) {
    CHECK(a->trace[i].w0 == b->trace[i].w0);
    CHECK(a->trace[i].w1 == b->trace[i].w1);
    CHECK(a->trace[i].cost == b->trace[i].cost);
  }
  CHECK(a->latch_cpu == b->latch_cpu && a->latch_ppu1 == b->latch_ppu1 && a->latch_ppu2 == b->latch_ppu2 &&
        a->latch_cpuint == b->latch_cpuint);
  CHECK(a->stall_total == 0u && b->stall_total > 0u);
  CHECK(a->trace[0].t_start != b->trace[0].t_start);
  CHECK(b->trace[0].stall == 500u);
  free(a);
  free(b);
}

static void case_trace_record(void) {
  superfriendo_core_sys *s = new_sys();
  /* pins8 in the vector letter order: d bit 0, p bit 1, v bit 2, write bit 3, l bit 7 */
  superfriendo_core_bus_write(s, 0x7E0100u, 0xABu, SUPERFRIENDO_PIN_WR | SUPERFRIENDO_PIN_MLB);
  CHECK(s->trace[0].t_start == 0u && s->trace[0].cost == 8u && s->trace[0].stall == 0u);
  CHECK(s->trace[0].w0 == 0x887E0100u); /* write bit 3 + l bit 7 = 88 */
  CHECK(s->trace[0].w1 == 0x00FF01ABu); /* value AB, has_value 1, driven FF, src 0 */
  (void)rd(s, 0x7E0100u, SUPERFRIENDO_PIN_VPA | SUPERFRIENDO_PIN_VPB);
  CHECK(s->trace[1].t_start == 8u && s->trace[1].w0 == 0x067E0100u && s->trace[1].w1 == 0x00FF01ABu);
  (void)rd(s, 0x7E0100u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_MLB);
  CHECK(s->trace[2].w0 == 0x817E0100u);
  superfriendo_core_bus_idle(s, SUPERFRIENDO_BUS_NO_ADDR);
  CHECK(s->trace[3].t_start == 24u && s->trace[3].w0 == 0x00FFFFFFu && s->trace[3].w1 == 0u && s->trace[3].cost == 6u);
  CHECK(s->trace_count == 4u && s->clock == 30u && s->accesses == 4u);
  free(s);
  /* the full pin-byte layout (plan 02-04): bits 4-6 (e, m, x) come from the CPU's per-instruction snapshot and are
   * 0 for every access made outside a CPU step; bits 0-3 and 7 come exactly from the pins passed */
  s = new_flat();
  CHECK(s->pins_emx == 0u);
  (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->trace[0].w0 >> 24 == 0x01u); /* d */
  superfriendo_core_bus_write(s, 0x7E0000u, 0x5Au, SUPERFRIENDO_PIN_WR | SUPERFRIENDO_PIN_MLB);
  CHECK(s->trace[1].w0 >> 24 == 0x88u); /* write + l */
  superfriendo_core_bus_idle(s, SUPERFRIENDO_BUS_NO_ADDR);
  CHECK(s->trace[2].w0 >> 24 == 0x00u);
  /* a NOP step in emulation mode: both records carry e, m and x ($70) */
  CHECK(superfriendo_core_debug_set_regs(s, 0x2000u, 0x01FDu, 0x34u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  flat_mem(s)[0x2000] = 0xEAu;
  superfriendo_core_debug_trace_mark(s);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->trace_count - s->trace_mark == 2u);
  CHECK(s->trace[3].w0 >> 24 == 0x73u); /* d p + e m x */
  CHECK(s->trace[4].w0 >> 24 == 0x70u); /* the internal cycle: no d, no p, read, + e m x */
  CHECK(s->pins_emx == 0u);             /* cleared when the step returned */
  (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->trace[5].w0 >> 24 == 0x01u); /* bits 4-6 are 0 again */
  /* native, M = 0 and X = 1: only x */
  CHECK(superfriendo_core_debug_set_regs(s, 0x2000u, 0x1FFFu, 0x10u, 0u, 0u, 0u, 0u, 0u, 0u, 0u) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->trace[6].w0 >> 24 == 0x43u && s->trace[7].w0 >> 24 == 0x40u);
  free(s);
}

static void case_trace_overflow_sticky(void) {
  superfriendo_core_sys *s = new_sys();
  uint32_t i;
  for (i = 0u; i < 32u; i++) (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->trace_overflow == 0u && s->trace_count == 32u);
  (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA); /* the 33rd record since the mark */
  CHECK(s->trace_overflow == 1u && s->trace_count == 33u);
  CHECK(s->trace[0].t_start == 32u * 8u); /* record 32 wrapped onto slot 0 */
  superfriendo_core_debug_trace_mark(s);
  CHECK(s->trace_mark == 33u && s->trace_overflow == 1u);
  (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->trace_overflow == 1u);
  free(s);
  s = new_sys();
  for (i = 0u; i < 20u; i++) (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA);
  superfriendo_core_debug_trace_mark(s);
  for (i = 0u; i < 32u; i++) (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA); /* exactly 32 past the mark */
  CHECK(s->trace_overflow == 0u);
  (void)rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->trace_overflow == 1u);
  free(s);
}

static void case_flat_refuse_small_tail(void) {
  superfriendo_core_sys *s = new_sys();
  CHECK(superfriendo_core_debug_set_flat(s, SUPERFRIENDO_FLAT_BYTES - 1u) == 1u);
  CHECK(s->flat_mode == 0u && s->flat_bytes == 0u);
  CHECK(superfriendo_core_debug_set_flat(s, 0u) == 1u && s->flat_mode == 0u);
  free(s);
  s = new_flat_block();
  (void)rd(s, 0x000000u, SUPERFRIENDO_PIN_VDA);
  CHECK(superfriendo_core_debug_set_flat(s, SUPERFRIENDO_FLAT_BYTES) == 1u); /* after the first access */
  CHECK(s->flat_mode == 0u && s->flat_bytes == 0u);
  free(s);
  s = new_flat_block();
  CHECK(superfriendo_core_debug_set_flat(s, SUPERFRIENDO_FLAT_BYTES) == 0u);
  CHECK(s->flat_mode == 1u && s->flat_bytes == SUPERFRIENDO_FLAT_BYTES);
  free(s);
}

static void case_flat_costs(void) {
  superfriendo_core_sys *s = new_flat();
  uint32_t r;
  r = rd(s, 0x003000u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu && SUPERFRIENDO_BUS_SRC(r) == SUPERFRIENDO_SRC_CPU && s->clock == 8u);
  (void)rd(s, 0x003001u, SUPERFRIENDO_PIN_VPA);
  CHECK(s->clock == 16u);
  (void)rd(s, 0x003002u, SUPERFRIENDO_PIN_VPB);
  CHECK(s->clock == 24u);
  superfriendo_core_bus_write(s, 0xFFFFFFu, 0x5Cu, 0u);
  CHECK(s->clock == 32u && flat_mem(s)[0xFFFFFFu] == 0x5Cu);
  superfriendo_core_bus_write(s, 0x1000005u, 0x6Du, 0u); /* the address is masked to 24 bits */
  CHECK(flat_mem(s)[5] == 0x6Du && s->clock == 40u);
  r = rd(s, 0xFFFFFFu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x5Cu && s->latch_cpu == 0x5Cu);
  superfriendo_core_bus_idle(s, 0x003000u);
  CHECK(s->clock == 54u);
  free(s);
}

static void case_flat_rmw_dummy_write(void) {
  superfriendo_core_sys *s = new_flat();
  flat_mem(s)[0x1234] = 0x10u;
  superfriendo_core_bus_write(s, 0x001234u, 0x20u, SUPERFRIENDO_PIN_WR | SUPERFRIENDO_PIN_MLB); /* WR and MLB only: no VDA, VPA or VPB */
  CHECK(flat_mem(s)[0x1234] == 0x20u);
  CHECK(s->clock == 8u && s->trace[0].cost == 8u);
  CHECK((s->trace[0].w1 & 0x100u) != 0u && (s->trace[0].w1 & 0xFFu) == 0x20u);
  CHECK(s->trace[0].w0 == 0x88001234u);
  CHECK(s->latch_cpu == 0x20u);
  free(s);
}

static void case_flat_nomem_read(void) {
  superfriendo_core_sys *s = new_flat();
  uint32_t r;
  flat_mem(s)[0x40] = 0x77u;
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPU, 0x5Au);
  r = rd(s, 0x000040u, 0u);
  CHECK((r & SUPERFRIENDO_BUS_NOMEM) != 0u && SUPERFRIENDO_BUS_BYTE(r) == 0x5Au && SUPERFRIENDO_BUS_DRIVEN(r) == 0u);
  CHECK(s->clock == 6u && s->trace[0].cost == 6u && (s->trace[0].w1 & 0x100u) == 0u);
  CHECK(flat_mem(s)[0x40] == 0x77u && s->latch_cpu == 0x5Au);
  r = rd(s, 0x000040u, SUPERFRIENDO_PIN_VDA);
  CHECK((r & SUPERFRIENDO_BUS_NOMEM) == 0u && SUPERFRIENDO_BUS_BYTE(r) == 0x77u && s->latch_cpu == 0x77u && s->clock == 14u);
  free(s);
}

static void case_init_writes_every_byte(void) {
  superfriendo_core_sys *a = (superfriendo_core_sys *)malloc(sizeof(superfriendo_core_sys));
  superfriendo_core_sys *b = (superfriendo_core_sys *)malloc(sizeof(superfriendo_core_sys));
  if (a == NULL || b == NULL) case_failf("allocation failed");
  memset(a, 0x00, sizeof(superfriendo_core_sys));
  memset(b, 0xA5, sizeof(superfriendo_core_sys));
  superfriendo_core_sys_init(a);
  superfriendo_core_sys_init(b);
  CHECK(memcmp(a, b, sizeof(superfriendo_core_sys)) == 0);
  free(a);
  free(b);
}

static void case_size_align(void) {
  superfriendo_core_sys *s = new_sys();
  CHECK(sizeof(superfriendo_core_sys) % 16u == 0u);
  CHECK(_Alignof(superfriendo_core_sys) <= 16u);
  CHECK(((uintptr_t)(s + 1)) % 16u == 0u); /* the flat tail starts 16-byte aligned */
  free(s);
}

static void case_hooks_off(void) {
  superfriendo_core_sys *s = new_sys();
  CHECK(s->flat_mode == 0u && s->flat_bytes == 0u);
  CHECK(s->trace_mark == 0u && s->trace_count == 0u && s->trace_overflow == 0u);
  CHECK(s->hold_owner == SUPERFRIENDO_HOLD_NONE && s->hold_until == 0u);
  CHECK(s->latch_cpu == 0u && s->latch_ppu1 == 0u && s->latch_ppu2 == 0u && s->latch_cpuint == 0u);
  CHECK(s->memsel == 0u && s->clock == 0u && s->accesses == 0u && s->stall_total == 0u);
  CHECK(s->inj_ordinal == 0u && s->inj_len == 0u && s->sync_policy == 0u);
  CHECK(s->probe_enabled == 0u && s->probe_base == 0u && s->probe_clock == 0u);
  CHECK(s->probe_lfsr == 0xACE1u && s->probe_div == 1u);
  /* the CPU hooks (plan 02-04): not halted, nothing pending, no fault, no snapshot, no interrupt line */
  CHECK(s->halt == 0u && s->pend == 0u && s->pins_emx == 0u && s->fault == 0u);
  CHECK(s->poll_clock == ~(uint64_t)0u && s->nmi_edge_at == ~(uint64_t)0u && s->irq_assert_at == ~(uint64_t)0u);
  free(s);
  { /* every hook is also off after power-on, for every seed */
    uint32_t n;
    for (n = 0u; n < POWER_SEEDS; n++) {
      s = new_powered(g_power_seeds[n]);
      CHECK(s->flat_mode == 0u && s->flat_bytes == 0u);
      CHECK(s->trace_mark == 0u && s->trace_count == 0u && s->trace_overflow == 0u);
      CHECK(s->hold_owner == SUPERFRIENDO_HOLD_NONE && s->hold_until == 0u);
      CHECK(s->inj_ordinal == 0u && s->inj_len == 0u && s->sync_policy == 0u);
      CHECK(s->probe_enabled == 0u && s->probe_base == 0u && s->probe_clock == 0u);
      CHECK(s->probe_lfsr == 0xACE1u && s->probe_div == 1u);
      CHECK(s->latch_cpuint == 0u && s->memsel == 0u);
      /* pend bit 0 is the reset request: power-on state, not a debug hook (plan 02-12, D-20); bit 0 only */
      CHECK(s->halt == 0u && s->pend == 1u && s->pins_emx == 0u && s->fault == 0u);
      CHECK(s->nmi_edge_at == ~(uint64_t)0u && s->irq_assert_at == ~(uint64_t)0u);
      /* the register setter drops the request, so a vector never runs a reset */
      CHECK(superfriendo_core_debug_set_regs(s, 0u, 0x01FFu, 0x34u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
      CHECK(s->pend == 0u);
      free(s);
    }
  }
}

/* ---- power-on (plan 02-02): no case here reads the bus ---- */

/* The two folds of the golden file, computed here from the state. */
static void wram_folds(const superfriendo_core_sys *s, uint64_t *fold_xor, uint64_t *fold_sum) {
  uint64_t fx = 0u;
  uint64_t fs = 0u;
  uint32_t i;
  uint32_t k;
  for (k = 0u; k < SUPERFRIENDO_WRAM_BYTES / 8u; k++) {
    uint64_t w = 0u;
    uint32_t b;
    for (b = 0u; b < 8u; b++) w |= (uint64_t)s->wram[8u * k + b] << (8u * b);
    fx ^= w;
  }
  for (i = 0u; i < SUPERFRIENDO_WRAM_BYTES; i++) fs += (uint64_t)(i + 1u) * (uint64_t)s->wram[i];
  *fold_xor = fx;
  *fold_sum = fs;
}

static void case_power_splitmix_published(void) {
  /* output j of state 0 and of state 1234567, from the published splitmix64 vectors */
  static const uint64_t v0[4] = {0xE220A8397B1DCDAFull, 0x6E789E6AA1B965F4ull, 0x06C45D188009454Full,
                                 0xF88BB8A8724C81ECull};
  static const uint64_t v1[5] = {6457827717110365317ull, 3203168211198807973ull, 9817491932198370423ull,
                                 4593380528125082431ull, 16408922859458223821ull};
  uint64_t j;
  for (j = 0u; j < 4u; j++) CHECK(ref_splitmix(0u, j) == v0[j]);
  for (j = 0u; j < 5u; j++) CHECK(ref_splitmix(1234567u, j) == v1[j]);
}

static void case_power_ref_crosscheck(void) {
  uint32_t n;
  for (n = 0u; n < POWER_SEEDS; n++) {
    uint64_t seed = g_power_seeds[n];
    superfriendo_core_sys *s = new_powered(seed);
    ref_cpu_regs r;
    uint32_t i;
    for (i = 0u; i < SUPERFRIENDO_WRAM_BYTES; i++) {
      if ((uint32_t)s->wram[i] != ref_region_byte(seed, 1u, SUPERFRIENDO_WRAM_BYTES, i)) {
        case_failf("wram byte %u differs for seed %016llx", (unsigned)i, (unsigned long long)seed);
      }
    }
    ref_cpu(seed, &r);
    CHECK(s->c == r.a && s->x == r.x && s->y == r.y && s->s == r.s && s->p == r.p);
    CHECK(s->d == r.d && s->pc == r.pc && s->dbr == r.dbr && s->pbr == r.pbr && s->e == r.e);
    CHECK(s->phase0 == ref_phase0(seed));
    CHECK(s->latch_cpu == ref_latch(seed, 0u));
    CHECK(s->latch_ppu1 == ref_latch(seed, 1u));
    CHECK(s->latch_ppu2 == ref_latch(seed, 2u));
    CHECK(s->latch_cpuint == 0u);
    free(s);
  }
}

static void case_power_region_coupling(void) {
  uint32_t n;
  for (n = 0u; n < 3u; n++) {
    uint64_t seed = g_power_seeds[n];
    superfriendo_core_sys *s = new_powered(seed);
    uint64_t before[4][16];
    uint32_t tag;
    uint32_t j;
    uint32_t i;
    /* a region is computed from (seed, tag) alone: its size changes no byte */
    for (i = 0u; i < 65536u; i++) {
      if ((uint32_t)s->wram[i] != ref_region_byte(seed, 1u, 65536u, i)) {
        case_failf("size-65536 region byte %u differs for seed %016llx", (unsigned)i, (unsigned long long)seed);
      }
    }
    for (tag = 1u; tag <= 4u; tag++) {
      for (j = 0u; j < 16u; j++) before[tag - 1u][j] = ref_word(seed, tag, j);
    }
    /* deriving a fake tag 99 and the reserved tags changes no byte of tags 1..4, and a fake tag is not a copy */
    for (tag = 5u; tag <= 15u; tag++) (void)ref_word(seed, tag, 0u);
    CHECK(ref_word(seed, 99u, 0u) != ref_word(seed, 1u, 0u));
    CHECK(ref_word(seed, 99u, 0u) != ref_word(seed, 2u, 0u));
    for (tag = 1u; tag <= 4u; tag++) {
      for (j = 0u; j < 16u; j++) CHECK(ref_word(seed, tag, j) == before[tag - 1u][j]);
    }
    /* the four populated tags are four different streams */
    for (tag = 1u; tag <= 4u; tag++) {
      uint32_t other;
      for (other = tag + 1u; other <= 4u; other++) CHECK(before[tag - 1u][0] != before[other - 1u][0]);
    }
    free(s);
  }
}

static void case_power_wram_not_zero_seed0(void) {
  superfriendo_core_sys *s = new_powered(0u);
  uint32_t i;
  uint32_t nonzero = 0u;
  for (i = 0u; i < SUPERFRIENDO_WRAM_BYTES; i++) {
    if (s->wram[i] != 0u) nonzero++;
  }
  CHECK(nonzero != 0u);
  CHECK(nonzero > SUPERFRIENDO_WRAM_BYTES / 2u); /* a uniform stream: about 255/256 of the bytes are non-zero */
  free(s);
}

static void case_power_same_seed_equal(void) {
  superfriendo_core_sys *a = new_powered(0x0123456789abcdefull);
  superfriendo_core_sys *b = new_powered(0x0123456789abcdefull);
  CHECK(memcmp(a, b, sizeof(superfriendo_core_sys)) == 0);
  free(a);
  free(b);
}

static void case_power_diff_seed_differ(void) {
  superfriendo_core_sys *a = new_powered(0x0123456789abcdefull);
  superfriendo_core_sys *b = new_powered(0x0123456789abcdeeull);
  uint64_t ax;
  uint64_t as;
  uint64_t bx;
  uint64_t bs;
  wram_folds(a, &ax, &as);
  wram_folds(b, &bx, &bs);
  CHECK(ax != bx);
  CHECK(as != bs);
  CHECK(memcmp(a->wram, b->wram, SUPERFRIENDO_WRAM_BYTES) != 0);
  CHECK(a->phase0 != b->phase0);
  CHECK(a->c != b->c || a->x != b->x || a->y != b->y || a->s != b->s || a->p != b->p);
  free(a);
  free(b);
}

static void case_power_poison_fill(void) {
  static const uint8_t fills[6] = {0x00u, 0xFFu, 0x55u, 0xAAu, 0xA5u, 0x5Au};
  superfriendo_core_sys *want = new_powered(0x0123456789abcdefull);
  superfriendo_core_sys *s = (superfriendo_core_sys *)malloc(sizeof(superfriendo_core_sys));
  uint32_t n;
  if (s == NULL) case_failf("allocation failed");
  for (n = 0u; n < 6u; n++) {
    memset(s, fills[n], sizeof(superfriendo_core_sys));
    superfriendo_core_sys_power_on(s, 0x0123456789abcdefull);
    if (memcmp(s, want, sizeof(superfriendo_core_sys)) != 0) case_failf("fill %02x leaks into the powered-on state", (unsigned)fills[n]);
  }
  free(s);
  free(want);
}

static void case_power_known_values(void) {
  uint32_t n;
  for (n = 0u; n < POWER_SEEDS; n++) {
    superfriendo_core_sys *s = new_powered(g_power_seeds[n]);
    CHECK(s->d == 0u && s->dbr == 0u && s->pbr == 0u && s->pc == 0u);
    CHECK((s->s >> 8) == 0x01u && s->s <= 0x01FFu);
    CHECK(s->x <= 0xFFu && s->y <= 0xFFu); /* XH = YH = 0 */
    CHECK(s->c <= 0xFFFFu);
    CHECK(s->e == 1u);
    CHECK((s->p & 0x20u) != 0u && (s->p & 0x10u) != 0u && (s->p & 0x04u) != 0u && (s->p & 0x08u) == 0u);
    CHECK(s->p <= 0xFFu);
    CHECK(s->memsel == 0u && s->latch_cpuint == 0u);
    CHECK(s->phase0 < 357368u);
    CHECK(s->latch_cpu <= 0xFFu && s->latch_ppu1 <= 0xFFu && s->latch_ppu2 <= 0xFFu);
    free(s);
  }
}

static void case_power_clock_zero(void) {
  uint32_t n;
  for (n = 0u; n < POWER_SEEDS; n++) {
    superfriendo_core_sys *s = new_powered(g_power_seeds[n]);
    CHECK(s->clock == 0u && s->accesses == 0u && s->hold_until == 0u && s->stall_total == 0u);
    free(s);
  }
}

/* ---- docs/cpu/opcodes.tsv against the generated tables (plan 02-03, D-18) ---- */

/* ---- the CPU skeleton (plan 02-04) ---- */

static void case_cpu_fault_sticky(void) {
  superfriendo_core_sys *s = new_flat();
  uint64_t clock_at_fault;
  /* Invalid E/M/X state raises invariant fault 2 before any bus access. */
  CHECK(superfriendo_core_debug_set_regs(s, 0x1000u, 0x01FDu, 0x00u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  CHECK(s->e == 1u && s->p == 0u);
  clock_at_fault = s->clock;
  CHECK((superfriendo_core_cpu_invariants(s) & 1u) != 0u);
  CHECK(s->fault == 2u);
  /* The first NONE -> fault transition froze the stage and the live registers at assignment. */
  CHECK(s->fault_code == SUPERFRIENDO_FAULT_INVARIANT && s->fault_stage == SUPERFRIENDO_FAULT_STAGE_CPU_INVARIANT);
  CHECK(s->fault_pc == 0x1000u && s->fault_pbr == 0u);
  CHECK(s->fault_opcode == 0u && s->fault_clock == clock_at_fault);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_FAULT);
  CHECK(s->fault == 2u && s->trace_count == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_FAULT);
  CHECK(s->trace_count == 0u && s->fault == 2u);
  /* An accepted register load recovers the faulted CPU. */
  CHECK(superfriendo_core_debug_set_regs(s, 0x1000u, 0x01FDu, 0x34u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  CHECK(s->fault == 0u);
  /* Recovery zeroes the whole record, the live opcode and every captured field. */
  CHECK(s->fault_code == 0u && s->fault_stage == 0u && s->fault_pc == 0u && s->fault_pbr == 0u);
  CHECK(s->fault_opcode == 0u && s->fault_clock == 0u && s->cpu_opcode == 0u);
  free(s);
}

/* Case fault.first-only: the provenance record freezes the FIRST NONE -> fault transition while the sticky
 * s->fault keeps the LAST assignment. A scheduler time-range fault is raised first through the bus; a direct
 * superfriendo_core_cpu_invariants call (not gated on an existing fault, unlike the scheduler) then raises an
 * invariant. The sticky code changes; the frozen stage, clock, opcode and registers do not. */
static void case_fault_first_only(void) {
  superfriendo_core_sys *s = new_sys();
  uint64_t clock_at_fault;
  uint32_t pc_at_fault;
  uint32_t pbr_at_fault;
  s->clock = UINT64_MAX - 3u;
  s->wram[0] = 0xA5u;
  clock_at_fault = s->clock;
  superfriendo_core_bus_write(s, 0u, 0x5Au, SUPERFRIENDO_PIN_VDA); /* SCHED: the clock cannot advance to cover the access */
  CHECK(s->fault == SUPERFRIENDO_FAULT_TIME_RANGE);
  CHECK(s->fault_code == SUPERFRIENDO_FAULT_TIME_RANGE && s->fault_stage == SUPERFRIENDO_FAULT_STAGE_SCHED);
  CHECK(s->fault_clock == clock_at_fault && s->fault_opcode == 0u);
  pc_at_fault = s->fault_pc;
  pbr_at_fault = s->fault_pbr;
  /* A second fault must not overwrite the frozen first record. */
  s->pc = 0x10000u; /* out of range, written directly: the setter refuses it */
  CHECK((superfriendo_core_cpu_invariants(s) & 8u) != 0u);
  CHECK(s->fault == SUPERFRIENDO_FAULT_INVARIANT);       /* sticky: last assignment wins */
  CHECK(s->fault_code == SUPERFRIENDO_FAULT_TIME_RANGE); /* first transition frozen */
  CHECK(s->fault_stage == SUPERFRIENDO_FAULT_STAGE_SCHED);
  CHECK(s->fault_clock == clock_at_fault && s->fault_opcode == 0u);
  CHECK(s->fault_pc == pc_at_fault && s->fault_pbr == pbr_at_fault);
  free(s);
}

/* Case fault.unimplemented-stage: superfriendo_core_fault_set is the seam under test, called directly because no real
 * opcode reaches SUPERFRIENDO_FAULT_UNIMPLEMENTED. checks/cpu-implemented.txt lists all 256 opcodes and pins
 * unimplemented=0, so this stage is exercised through the helper rather than a fabricated opcode. */
static void case_fault_unimplemented_stage(void) {
  superfriendo_core_sys *s = new_sys();
  s->pc = 0x1234u;
  s->pbr = 0x05u;
  s->clock = 0xABCDEFu;
  s->cpu_opcode = 0xEAu;
  superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_UNIMPLEMENTED, SUPERFRIENDO_FAULT_STAGE_CPU_UNIMPLEMENTED);
  CHECK(s->fault == SUPERFRIENDO_FAULT_UNIMPLEMENTED);
  CHECK(s->fault_code == SUPERFRIENDO_FAULT_UNIMPLEMENTED && s->fault_stage == SUPERFRIENDO_FAULT_STAGE_CPU_UNIMPLEMENTED);
  CHECK(s->fault_pc == 0x1234u && s->fault_pbr == 0x05u);
  CHECK(s->fault_opcode == 0xEAu && s->fault_clock == 0xABCDEFu);
  free(s);
}

static void case_cpu_pins_snapshot(void) {
  superfriendo_core_sys *s = new_flat();
  flat_mem(s)[0x3000] = 0xEAu;
  /* emulation mode: e, m and x set in both records */
  CHECK(superfriendo_core_debug_set_regs(s, 0x3000u, 0x01FDu, 0x34u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->trace_count == 2u);
  CHECK((s->trace[0].w0 >> 28) == 0x7u && (s->trace[1].w0 >> 28) == 0x7u);
  /* native M = X = 0: all three clear */
  CHECK(superfriendo_core_debug_set_regs(s, 0x3000u, 0x1FFFu, 0x00u, 0u, 0u, 0u, 0u, 0u, 0u, 0u) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK((s->trace[2].w0 >> 28) == 0x0u && (s->trace[3].w0 >> 28) == 0x0u);
  /* native M = 1, X = 0: m only */
  CHECK(superfriendo_core_debug_set_regs(s, 0x3000u, 0x1FFFu, 0x20u, 0u, 0u, 0u, 0u, 0u, 0u, 0u) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK((s->trace[4].w0 >> 28) == 0x2u && (s->trace[5].w0 >> 28) == 0x2u);
  free(s);
}

static void case_cpu_emulation_sh_forced(void) {
  superfriendo_core_sys *s = new_flat();
  flat_mem(s)[0x3000] = 0xEAu;
  /* e = 1: a stale high byte of S becomes $01 and the low byte is kept (SingleStepTests 65816 "ea e" shape) */
  CHECK(superfriendo_core_debug_set_regs(s, 0x3000u, 0xE6B2u, 0x34u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->s == 0x01B2u);
  /* e = 0: S is never touched by a NOP */
  CHECK(superfriendo_core_debug_set_regs(s, 0x3000u, 0xE6B2u, 0x34u, 0u, 0u, 0u, 0u, 0u, 0u, 0u) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->s == 0xE6B2u);
  free(s);
}

static void case_cpu_set_regs_range(void) {
  superfriendo_core_sys *s = new_flat();
  CHECK(superfriendo_core_debug_set_regs(s, 0x1234u, 0x01F0u, 0x35u, 0xABCDu, 0x12u, 0x34u, 0x05u, 0x0200u, 0x03u, 1u) == 0u);
  CHECK(s->pc == 0x1234u && s->s == 0x01F0u && s->p == 0x35u && s->c == 0xABCDu && s->x == 0x12u && s->y == 0x34u);
  CHECK(s->dbr == 0x05u && s->d == 0x0200u && s->pbr == 0x03u && s->e == 1u);
  s->halt = 2u;
  s->pend = 7u;
  s->fault = 1u;
  CHECK(superfriendo_core_debug_set_regs(s, 0x0100u, 0x0200u, 0x00u, 0u, 0u, 0u, 0u, 0u, 0u, 0u) == 0u);
  CHECK(s->halt == 0u && s->pend == 0u && s->fault == 0u);
  /* out-of-range arguments are refused and change nothing */
  s->halt = 1u;
  CHECK(superfriendo_core_debug_set_regs(s, 65536u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u) == 1u);
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0u, 256u, 0u, 0u, 0u, 0u, 0u, 0u, 0u) == 1u);
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 2u) == 1u);
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0u, 0u, 0u, 0u, 0u, 256u, 0u, 0u, 0u) == 1u);
  CHECK(s->pc == 0x0100u && s->s == 0x0200u && s->p == 0u && s->e == 0u && s->halt == 1u);
  free(s);
}

static void case_cpu_invariants(void) {
  superfriendo_core_sys *s = new_flat();
  /* a consistent emulation state and a consistent native state */
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0x01FFu, 0x34u, 0u, 0x12u, 0x34u, 0u, 0u, 0u, 1u) == 0u);
  CHECK(superfriendo_core_cpu_invariants(s) == 0u && s->fault == 0u);
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0x0555u, 0x00u, 0u, 0x1234u, 0x5678u, 0u, 0u, 0u, 0u) == 0u);
  CHECK(superfriendo_core_cpu_invariants(s) == 0u && s->fault == 0u);
  /* E = 1 with M clear: bit 1, and the fault is set */
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0x01FFu, 0x14u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  CHECK(superfriendo_core_cpu_invariants(s) == 1u && s->fault == SUPERFRIENDO_FAULT_INVARIANT);
  /* E = 1 with X clear */
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0x01FFu, 0x24u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  CHECK(superfriendo_core_cpu_invariants(s) == 1u);
  /* E = 1 with the stack page not 1: bit 2 */
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0x0200u, 0x34u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  CHECK(superfriendo_core_cpu_invariants(s) == 2u);
  /* native with the X flag set and a non-zero index high byte: bit 4 */
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0x0200u, 0x10u, 0u, 0x0100u, 0u, 0u, 0u, 0u, 0u) == 0u);
  CHECK(superfriendo_core_cpu_invariants(s) == 4u);
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0x0200u, 0x10u, 0u, 0u, 0x0100u, 0u, 0u, 0u, 0u) == 0u);
  CHECK(superfriendo_core_cpu_invariants(s) == 4u);
  /* a register out of range (written directly, the setter refuses it): bit 8 */
  CHECK(superfriendo_core_debug_set_regs(s, 0u, 0x0200u, 0x00u, 0u, 0u, 0u, 0u, 0u, 0u, 0u) == 0u);
  s->pc = 0x10000u;
  CHECK(superfriendo_core_cpu_invariants(s) == 8u && s->fault == SUPERFRIENDO_FAULT_INVARIANT);
  free(s);
}

static void case_cpu_state_roundtrip(void) {
  uint8_t buf[SUPERFRIENDO_CPU_STATE_BYTES + 8u];
  superfriendo_core_sys *a = new_flat();
  superfriendo_core_sys *b = new_flat();
  uint32_t i;
  CHECK(superfriendo_core_debug_set_regs(a, 0x1234u, 0x01F0u, 0x35u, 0xABCDu, 0x12u, 0x34u, 0x05u, 0x0200u, 0x03u, 1u) == 0u);
  a->halt = 1u;
  a->pend = 5u;
  a->pins_emx = 0x50u;
  a->fault = 2u;
  a->poll_clock = 0x0102030405060708ull;
  a->nmi_edge_at = 0x1112131415161718ull;
  a->irq_assert_at = ~(uint64_t)0u;
  CHECK(SUPERFRIENDO_CPU_STATE_BYTES == 80u);
  CHECK(superfriendo_core_cpu_write_state(a, buf, SUPERFRIENDO_CPU_STATE_BYTES - 1u) == 0u); /* too small a buffer */
  CHECK(superfriendo_core_cpu_write_state(a, buf, sizeof buf) == SUPERFRIENDO_CPU_STATE_BYTES);
  CHECK(buf[0] == 0xCDu && buf[1] == 0xABu && buf[2] == 0u && buf[3] == 0u); /* little endian: A = $ABCD first */
  CHECK(superfriendo_core_cpu_read_state(b, buf, SUPERFRIENDO_CPU_STATE_BYTES) == 0u);
  CHECK(b->c == a->c && b->x == a->x && b->y == a->y && b->s == a->s && b->d == a->d && b->pc == a->pc);
  CHECK(b->dbr == a->dbr && b->pbr == a->pbr && b->p == a->p && b->e == a->e);
  CHECK(b->halt == 1u && b->pend == 5u && b->pins_emx == 0x50u && b->fault == 2u);
  CHECK(b->poll_clock == a->poll_clock && b->nmi_edge_at == a->nmi_edge_at && b->irq_assert_at == a->irq_assert_at);
  /* a refused buffer changes nothing: e = 2 (offset 36), a wrong length, a high byte of S out of range */
  {
    superfriendo_core_sys *c = new_flat();
    CHECK(superfriendo_core_debug_set_regs(c, 0x0001u, 0x0002u, 0x03u, 0x0004u, 0x0005u, 0x0006u, 0x07u, 0x0008u, 0x09u, 0u) == 0u);
    buf[36] = 2u;
    CHECK(superfriendo_core_cpu_read_state(c, buf, SUPERFRIENDO_CPU_STATE_BYTES) == 1u);
    CHECK(c->pc == 0x0001u && c->s == 0x0002u && c->p == 0x03u && c->e == 0u && c->fault == 0u);
    buf[36] = 1u;
    CHECK(superfriendo_core_cpu_read_state(c, buf, SUPERFRIENDO_CPU_STATE_BYTES - 1u) == 1u);
    CHECK(superfriendo_core_cpu_read_state(c, buf, SUPERFRIENDO_CPU_STATE_BYTES + 1u) == 1u);
    buf[14] = 1u; /* S = $01_01F0 + ... : byte 2 of S (offset 12 + 2) makes S exceed 16 bits */
    CHECK(superfriendo_core_cpu_read_state(c, buf, SUPERFRIENDO_CPU_STATE_BYTES) == 1u);
    CHECK(c->s == 0x0002u);
    free(c);
  }
  for (i = 0u; i < sizeof buf; i++) buf[i] = 0u;
  CHECK(superfriendo_core_cpu_read_state(b, buf, SUPERFRIENDO_CPU_STATE_BYTES) == 0u && b->pc == 0u && b->fault == 0u && b->nmi_edge_at == 0u);
  free(a);
  free(b);
}

/* Every row of the document, parsed here by the harness, must equal the packed value the core's
 * generated tables return: document -> generator -> core object, end to end. */
static void case_cpu_opinfo_matches_tsv(void) {
  static char buf[32768];
  static uint8_t seen[256];
  char path[1024];
  char *fields[11];
  char *line;
  char *next;
  char *p;
  FILE *fp;
  size_t n;
  uint32_t rows = 0u;
  int lineno = 0;
  snprintf(path, sizeof path, "%s/docs/cpu/opcodes.tsv", g_root);
  fp = fopen(path, "rb");
  if (fp == NULL) case_failf("cannot open %s", path);
  n = fread(buf, 1u, sizeof buf - 1u, fp);
  fclose(fp);
  buf[n] = '\0';
  CHECK(n < sizeof buf - 1u); /* the whole file fit */
  for (line = buf; line != NULL && *line != '\0'; line = next) {
    int k = 0;
    uint32_t op;
    uint32_t info;
    uint32_t cls;
    uint32_t wid;
    next = strchr(line, '\n');
    if (next != NULL) *next++ = '\0';
    lineno++;
    if (lineno == 1) {
      CHECK(strcmp(line, "opcode\tmnemonic\tmode\tgroup\tbytes\tcycles\twidth\tclass\tflags\tpage\tnote") == 0);
      continue;
    }
    if (line[0] == '\0') continue;
    p = line;
    while (k < 11) {
      fields[k++] = p;
      p = strchr(p, '\t');
      if (p == NULL) break;
      *p++ = '\0';
    }
    if (k < 11) case_failf("opcodes.tsv line %d: %d columns, need 11", lineno, k);
    CHECK(strlen(fields[0]) == 2u);
    op = (uint32_t)strtoul(fields[0], NULL, 16);
    CHECK(op < 256u && seen[op] == 0u);
    seen[op] = 1u;
    info = superfriendo_core_cpu_opinfo(op);
    if (strcmp(superfriendo_core_cpu_mnemonic_name(info & 0xFFu), fields[1]) != 0)
      case_failf("opcode %s: mnemonic table '%s', document '%s'", fields[0], superfriendo_core_cpu_mnemonic_name(info & 0xFFu), fields[1]);
    if (strcmp(superfriendo_core_cpu_mode_name((info >> 8) & 0xFFu), fields[2]) != 0)
      case_failf("opcode %s: mode table '%s', document '%s'", fields[0], superfriendo_core_cpu_mode_name((info >> 8) & 0xFFu), fields[2]);
    if (((info >> 16) & 0xFu) != (uint32_t)strtoul(fields[4], NULL, 10))
      case_failf("opcode %s: bytes table %u, document %s", fields[0], (unsigned)((info >> 16) & 0xFu), fields[4]);
    if (((info >> 20) & 0x1Fu) != (uint32_t)strtoul(fields[5], NULL, 10))
      case_failf("opcode %s: cycles table %u, document %s", fields[0], (unsigned)((info >> 20) & 0x1Fu), fields[5]);
    wid = strcmp(fields[6], "m") == 0 ? 1u : (strcmp(fields[6], "x") == 0 ? 2u : 0u);
    CHECK(wid != 0u || strcmp(fields[6], "-") == 0);
    if (((info >> 28) & 3u) != wid) case_failf("opcode %s: width table %u, document %s", fields[0], (unsigned)((info >> 28) & 3u), fields[6]);
    if (strcmp(fields[7], "R") == 0) cls = 0u;
    else if (strcmp(fields[7], "W") == 0) cls = 1u;
    else if (strcmp(fields[7], "RMW") == 0) cls = 2u;
    else if (strcmp(fields[7], "A") == 0) cls = 3u;
    else if (strcmp(fields[7], "S") == 0) cls = 4u;
    else cls = 99u;
    CHECK(cls != 99u);
    if (((info >> 25) & 7u) != cls) case_failf("opcode %s: class table %u, document %s", fields[0], (unsigned)((info >> 25) & 7u), fields[7]);
    rows++;
  }
  CHECK(rows == 256u);
  CHECK(superfriendo_core_cpu_mnemonic_name(92u)[0] == '\0' && superfriendo_core_cpu_mode_name(24u)[0] == '\0');
  CHECK(superfriendo_core_cpu_opinfo(0x1A4u) == superfriendo_core_cpu_opinfo(0xA4u)); /* the opcode is masked to 8 bits */
}

/* ---- reset sequence and mode/flag instructions (plan 02-12; CPU-01 group (i), D-20) ---- */

#define CPU_W0_WRITE_BIT (1u << 27) /* pins8 bit 3 of the trace word w0 */

/* A powered flat machine: power_on first (it runs init and so clears the flat flag), then flat mode. */
static superfriendo_core_sys *new_powered_flat(uint64_t seed) {
  superfriendo_core_sys *s = new_flat_block();
  superfriendo_core_sys_power_on(s, seed);
  CHECK(superfriendo_core_debug_set_flat(s, SUPERFRIENDO_FLAT_BYTES) == 0u);
  return s;
}

static void case_cpu_hand_reset_reads_not_writes(void) {
  superfriendo_core_sys *s = new_powered(0x0123456789abcdefull);
  uint64_t fx0;
  uint64_t fs0;
  uint64_t fx1;
  uint64_t fs1;
  uint32_t i;
  wram_folds(s, &fx0, &fs0);
  CHECK(s->pend == SUPERFRIENDO_PEND_RESET);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->trace_count == 7u);
  for (i = 0u; i < 7u; i++) CHECK((s->trace[i].w0 & CPU_W0_WRITE_BIT) == 0u);
  wram_folds(s, &fx1, &fs1);
  CHECK(fx0 == fx1 && fs0 == fs1);
  CHECK(s->pend == 0u);
  /* the two vector cycles read $00FFFC and $00FFFD, which no device of the Phase 2 map drives: driven 0, source CPU */
  CHECK(s->trace[5].w0 == (0x75000000u | 0x00FFFCu) && s->trace[6].w0 == (0x75000000u | 0x00FFFDu));
  CHECK((s->trace[5].w1 >> 16) == 0u && (s->trace[6].w1 >> 16) == 0u);
  free(s);
}

static void case_cpu_hand_reset_vector(void) {
  superfriendo_core_sys *s = new_powered_flat(0x0123456789abcdefull);
  uint32_t sl = s->s & 0xFFu;
  flat_mem(s)[0xFFFC] = 0x34u;
  flat_mem(s)[0xFFFD] = 0x12u;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->pc == 0x1234u && s->pbr == 0u);
  CHECK(s->trace_count == 7u);
  /* cycle 1: d p at PBR:PC (PC is 0 after power-on); cycle 2: no pins, same address; E, M and X are 1 throughout */
  CHECK(s->trace[0].w0 == (0x73000000u | 0x000000u));
  CHECK(s->trace[1].w0 == (0x70000000u | 0x000000u));
  /* cycles 3-5: stack reads (pin d) at 0:S, S-1, S-2 of page 1 */
  CHECK(s->trace[2].w0 == (0x71000000u | (0x0100u | sl)));
  CHECK(s->trace[3].w0 == (0x71000000u | (0x0100u | ((sl - 1u) & 0xFFu))));
  CHECK(s->trace[4].w0 == (0x71000000u | (0x0100u | ((sl - 2u) & 0xFFu))));
  /* cycles 6-7: the vector bytes carry VPB (bit 2) with d */
  CHECK(s->trace[5].w0 == (0x75000000u | 0x00FFFCu));
  CHECK(s->trace[6].w0 == (0x75000000u | 0x00FFFDu));
  CHECK((s->trace[5].w1 & 0xFFu) == 0x34u && (s->trace[6].w1 & 0xFFu) == 0x12u);
  free(s);
}

static void case_cpu_hand_reset_registers(void) {
  uint32_t n;
  superfriendo_core_sys *s;
  for (n = 0u; n < POWER_SEEDS; n++) {
    uint32_t sl;
    uint32_t c0;
    uint32_t p0;
    uint32_t b;
    s = new_powered(g_power_seeds[n]);
    sl = s->s & 0xFFu;
    c0 = s->c;
    p0 = s->p;
    b = s->wram[0x0100u | ((sl - 2u) & 0xFFu)]; /* the last stack byte read, which stays on the bus (open bus) */
    CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
    /* both vector bytes come from the undriven $00FFFC/$00FFFD rows, so each is the CPU latch: the byte just read */
    CHECK(s->pc == (b | (b << 8)));
    CHECK(s->s == (0x0100u | ((sl - 3u) & 0xFFu)));
    CHECK(s->d == 0u && s->dbr == 0u && s->pbr == 0u && s->e == 1u);
    CHECK((s->p & 0x34u) == 0x34u && (s->p & 0x08u) == 0u); /* M = X = 1, I = 1, D flag 0 */
    CHECK((s->p & 0xC3u) == (p0 & 0xC3u));                  /* N V Z C are not touched by RES */
    CHECK(s->x <= 0xFFu && s->y <= 0xFFu && s->c == c0);
    CHECK(s->halt == 0u && s->pend == 0u && s->fault == 0u && s->pins_emx == 0u);
    free(s);
  }
  /* S wraps inside page 1: SL = 1 ends at $01FE; reset also clears WAI/STP and only its own request bit */
  s = new_powered(0u);
  s->s = 0x0101u;
  s->halt = SUPERFRIENDO_HALT_STP;
  s->pend = SUPERFRIENDO_PEND_RESET | SUPERFRIENDO_PEND_NMI;
  s->d = 0x1234u;
  s->dbr = 7u;
  s->pbr = 5u;
  s->e = 0u;
  s->p = 0xCBu;
  s->x = 0x1234u;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->s == 0x01FEu && s->halt == 0u && s->pend == SUPERFRIENDO_PEND_NMI);
  CHECK(s->d == 0u && s->dbr == 0u && s->pbr == 0u && s->e == 1u && s->x == 0x34u);
  CHECK(s->p == 0xC3u + 0x34u);
  free(s);
}

/* Run one instruction from the given state with the code bytes at $00:3000; returns the machine (flat, E/M/X as given). */
static superfriendo_core_sys *run_one(uint32_t b0, uint32_t b1, uint32_t p, uint32_t e, uint32_t sp, uint32_t x, uint32_t y) {
  superfriendo_core_sys *s = new_flat();
  flat_mem(s)[0x3000] = (uint8_t)b0;
  flat_mem(s)[0x3001] = (uint8_t)b1;
  CHECK(superfriendo_core_debug_set_regs(s, 0x3000u, sp, p, 0xABCDu, x, y, 0x12u, 0x0200u, 0x00u, e) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  return s;
}

static void case_cpu_hand_flag_ops(void) {
  static const uint8_t ops[7] = {0x18u, 0x38u, 0x58u, 0x78u, 0xB8u, 0xD8u, 0xF8u};
  static const uint8_t bits[7] = {0x01u, 0x01u, 0x04u, 0x04u, 0x40u, 0x08u, 0x08u};
  static const uint8_t is_set[7] = {0u, 1u, 0u, 1u, 0u, 0u, 1u};
  uint32_t i;
  for (i = 0u; i < 7u; i++) {
    uint32_t from = is_set[i] != 0u ? 0x00u : 0xFFu;
    uint32_t want = is_set[i] != 0u ? (uint32_t)bits[i] : (0xFFu & ~(uint32_t)bits[i]);
    superfriendo_core_sys *s = run_one(ops[i], 0u, from, 0u, 0x1FFFu, 0u, 0u);
    CHECK(s->p == want); /* exactly its own bit changed */
    CHECK(s->pc == 0x3001u && s->trace_count == 2u && s->e == 0u);
    CHECK(s->c == 0xABCDu && s->s == 0x1FFFu && s->d == 0x0200u && s->dbr == 0x12u);
    free(s);
    /* the same instruction in emulation mode changes the same bit and keeps M = X = 1 */
    from = is_set[i] != 0u ? 0x30u : 0xFFu;
    want = is_set[i] != 0u ? (0x30u | (uint32_t)bits[i]) : (0xFFu & ~(uint32_t)bits[i]);
    s = run_one(ops[i], 0u, from, 1u, 0x01FFu, 0x12u, 0x34u);
    CHECK(s->p == want && s->e == 1u && s->pc == 0x3001u);
    free(s);
  }
}

static void case_cpu_hand_xce_to_emulation(void) {
  /* native, carry 1, M = X = 0: XCE enters emulation; carry takes the old E (0) */
  superfriendo_core_sys *s = run_one(0xFBu, 0u, 0x01u, 0u, 0x1FFFu, 0x1234u, 0x5678u);
  CHECK(s->e == 1u);
  CHECK((s->p & 0x01u) == 0u);
  CHECK((s->p & 0x30u) == 0x30u);
  CHECK(s->x == 0x34u && s->y == 0x78u && s->s == 0x01FFu);
  CHECK(s->c == 0xABCDu && s->pc == 0x3001u && s->trace_count == 2u);
  /* the pins of both cycles show the pre-instruction E = M = X = 0 */
  CHECK((s->trace[0].w0 >> 28) == 0x0u && (s->trace[1].w0 >> 28) == 0x0u);
  free(s);
  /* native with M = X = 1, carry 1: the flags stay 1 */
  s = run_one(0xFBu, 0u, 0x31u, 0u, 0x0555u, 0x0012u, 0x0034u);
  CHECK(s->e == 1u && s->p == 0x30u && s->s == 0x0155u && s->x == 0x12u && s->y == 0x34u);
  /* the pre-instruction pins here are E = 0, M = X = 1: $6 in the top nibble of the pin byte */
  CHECK((s->trace[0].w0 >> 28) == 0x6u && (s->trace[1].w0 >> 28) == 0x6u);
  free(s);
}

static void case_cpu_hand_xce_to_native(void) {
  /* emulation, carry 0: XCE enters native; carry takes the old E (1); M = X = 1 stay */
  superfriendo_core_sys *s = run_one(0xFBu, 0u, 0x34u, 1u, 0x01FFu, 0x12u, 0x34u);
  CHECK(s->e == 0u);
  CHECK(s->p == 0x35u);
  CHECK(s->s == 0x01FFu && s->x == 0x12u && s->y == 0x34u && s->pc == 0x3001u);
  /* the pins show the pre-instruction E = M = X = 1 */
  CHECK((s->trace[0].w0 >> 28) == 0x7u && (s->trace[1].w0 >> 28) == 0x7u);
  free(s);
  /* emulation, carry 1: XCE stays in emulation and the carry becomes 1 again (swap of two ones) */
  s = run_one(0xFBu, 0u, 0x35u, 1u, 0x01FFu, 0u, 0u);
  CHECK(s->e == 1u && s->p == 0x35u);
  free(s);
  /* native, carry 0: XCE stays native and the carry stays 0 */
  s = run_one(0xFBu, 0u, 0x00u, 0u, 0x0555u, 0x1234u, 0u);
  CHECK(s->e == 0u && s->p == 0x00u && s->x == 0x1234u && s->s == 0x0555u);
  free(s);
}

static void case_cpu_hand_sep_x_clears_high(void) {
  /* native M = X = 0: SEP #$10 sets X and zeroes both index high bytes; SEP #$20 leaves them */
  superfriendo_core_sys *s = run_one(0xE2u, 0x10u, 0x00u, 0u, 0x1FFFu, 0x1234u, 0x5678u);
  CHECK(s->p == 0x10u && s->x == 0x34u && s->y == 0x78u && s->pc == 0x3002u && s->trace_count == 3u);
  /* a later REP #$10 clears the flag and does not restore the high bytes */
  flat_mem(s)[0x3002] = 0xC2u;
  flat_mem(s)[0x3003] = 0x10u;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->p == 0x00u && s->x == 0x34u && s->y == 0x78u && s->pc == 0x3004u);
  free(s);
  s = run_one(0xE2u, 0x20u, 0x00u, 0u, 0x1FFFu, 0x1234u, 0x5678u);
  CHECK(s->p == 0x20u && s->x == 0x1234u && s->y == 0x5678u);
  free(s);
}

static void case_cpu_hand_rep_emulation_mx_stay(void) {
  superfriendo_core_sys *s = run_one(0xC2u, 0x30u, 0x37u, 1u, 0x01FFu, 0x12u, 0x34u);
  CHECK(s->e == 1u && s->p == 0x37u); /* M and X stay 1 in emulation mode */
  free(s);
  s = run_one(0xC2u, 0xFFu, 0xFFu, 1u, 0x01FFu, 0x12u, 0x34u);
  CHECK(s->e == 1u && s->p == 0x30u && s->pc == 0x3002u && s->s == 0x01FFu && s->x == 0x12u);
  free(s);
  /* SEP #$00 and REP #$00 change nothing */
  s = run_one(0xE2u, 0x00u, 0x34u, 1u, 0x01FFu, 0x12u, 0x34u);
  CHECK(s->p == 0x34u);
  free(s);
}

static void case_cpu_hand_pins_pre_instruction(void) {
  /* native, P = $FF (M = X = 1, X and Y below 256): REP #$DA clears X among others; every cycle still shows the
   * pre-instruction m and x (bits 5 and 6 of the pin byte), while P changes only after the last cycle */
  superfriendo_core_sys *s = run_one(0xC2u, 0xDAu, 0xFFu, 0u, 0x1FFFu, 0x12u, 0x34u);
  CHECK(s->p == 0x25u);
  CHECK(s->trace_count == 3u);
  CHECK(s->trace[0].w0 == (0x63000000u | 0x003000u)); /* d p m x */
  CHECK(s->trace[1].w0 == (0x62000000u | 0x003001u)); /* p m x */
  CHECK(s->trace[2].w0 == (0x60000000u | 0x003001u)); /* m x */
  free(s);
}


/* ---- recipe-shape oracle (plan 02-13; D-19 (2)) ----
 * For every opcode listed in checks/cpu-implemented.txt and 16 deterministic states (E, M, X and the low byte of
 * D varied), the trace the step produces has exactly as many records as the opcode's recipe group has present
 * cycles under the state's conditions, and each record's d, p, v, write and l bits equal the recipe row's pins.
 * The oracle is docs/cpu/recipes.tsv and docs/cpu/opcodes.tsv read by this harness; it never calls the core's
 * generated tables or address helpers. It shares a source with the executor (the transcriber of the table and
 * the author of the executor are the same), so agreement shows the executor follows the table, not that the table
 * is right. It counts records and pins only: it does not look at addresses, values or the clock. Conditions it
 * evaluates: - m16 x16 dl px e0 e1; later CPU plans extend rs_cond when taken arrives with its mode. In a mixed
 * read/write group (rows noted rwb=1/0) the recorded direction is r and a class W opcode writes at those cycles, so
 * the oracle flips bit 3 there. px is derived from the opcode's mode and the operand bytes the harness placed (the
 * program bytes at $3001 and $3002, with the whole of bank 0 zeroed so that every direct pointer reads as 0). */

#define RS_MAX_ROWS 400u
#define RS_STATES 16u

typedef struct rs_row {
  char group[8];
  uint32_t seq;
  uint32_t bits; /* pin byte bits: d 1, p 2, v 4, write 8, l 128 */
  char cond[16];
  uint32_t rwb10; /* the row's note is rwb=1/0 */
} rs_row;

static rs_row g_rs_rows[RS_MAX_ROWS];

static void rs_read(const char *rel, char *buf, size_t cap) {
  char path[1024];
  FILE *fp;
  size_t n;
  snprintf(path, sizeof path, "%s/%s", g_root, rel);
  fp = fopen(path, "rb");
  if (fp == NULL) case_failf("cannot open %s", path);
  n = fread(buf, 1u, cap - 1u, fp);
  fclose(fp);
  if (n >= cap - 1u) case_failf("%s does not fit its buffer", path);
  buf[n] = '\0';
}

/* Split one line at tabs into at most max fields (in place); returns the field count. */
static int rs_split(char *line, char **f, int max) {
  int k = 0;
  char *p = line;
  while (k < max) {
    f[k++] = p;
    p = strchr(p, '\t');
    if (p == NULL) break;
    *p++ = '\0';
  }
  return k;
}

/* The five-character pin string d p v r/w l of recipes.tsv as the pin byte of a trace record (bits 0-3 and 7). */
static uint32_t rs_pins(const char *pins) {
  uint32_t bits = 0u;
  if (strlen(pins) != 5u) case_failf("recipes.tsv pin string '%s' is not five characters", pins);
  if (pins[0] == 'd') bits |= 1u; else if (pins[0] != '-') case_failf("recipes.tsv pin string '%s'", pins);
  if (pins[1] == 'p') bits |= 2u; else if (pins[1] != '-') case_failf("recipes.tsv pin string '%s'", pins);
  if (pins[2] == 'v') bits |= 4u; else if (pins[2] != '-') case_failf("recipes.tsv pin string '%s'", pins);
  if (pins[3] == 'w') bits |= 8u; else if (pins[3] != 'r') case_failf("recipes.tsv pin string '%s'", pins);
  if (pins[4] == 'l') bits |= 128u; else if (pins[4] != '-') case_failf("recipes.tsv pin string '%s'", pins);
  return bits;
}

/* Does the recipe row's condition hold in the state? width is the opcode's width column ('m', 'x' or '-'). */
static uint32_t rs_branch_taken(uint32_t op, uint32_t p) {
  if (op == 0x10u) return (p & 0x80u) == 0u ? 1u : 0u; /* BPL */
  if (op == 0x30u) return (p & 0x80u) != 0u ? 1u : 0u; /* BMI */
  if (op == 0x50u) return (p & 0x40u) == 0u ? 1u : 0u; /* BVC */
  if (op == 0x70u) return (p & 0x40u) != 0u ? 1u : 0u; /* BVS */
  if (op == 0x90u) return (p & 0x01u) == 0u ? 1u : 0u; /* BCC */
  if (op == 0xB0u) return (p & 0x01u) != 0u ? 1u : 0u; /* BCS */
  if (op == 0xD0u) return (p & 0x02u) == 0u ? 1u : 0u; /* BNE */
  if (op == 0xF0u) return (p & 0x02u) != 0u ? 1u : 0u; /* BEQ */
  if (op == 0x80u) return 1u;                           /* BRA */
  return 0u;
}

static int rs_cond(const char *cond, uint32_t e, uint32_t m, uint32_t x, uint32_t dl, uint32_t px, uint32_t taken,
                   uint32_t taken_px_e1, char width) {
  if (strcmp(cond, "-") == 0) return 1;
  if (strcmp(cond, "m16") == 0) {
    if (width == 'm') return m == 0u;
    if (width == 'x') return x == 0u;
    case_failf("condition m16 on an opcode whose width column is '%c'", width);
  }
  if (strcmp(cond, "x16") == 0) return x == 0u;
  if (strcmp(cond, "dl") == 0) return dl != 0u;
  if (strcmp(cond, "px") == 0) return px != 0u;
  if (strcmp(cond, "e0") == 0) return e == 0u;
  if (strcmp(cond, "e1") == 0) return e == 1u;
  if (strcmp(cond, "taken") == 0) return taken != 0u;
  if (strcmp(cond, "taken-px-e1") == 0) return taken_px_e1 != 0u;
  case_failf("the recipe-shape oracle does not evaluate condition '%s' yet", cond);
}

static void case_cpu_recipe_shape(void) {
  static char rbuf[65536];
  static char obuf[32768];
  static char ibuf[4096];
  static char ogroup[256][8];
  static char owidth[256];
  static char oclass[256];
  static char omode[256][8];
  static uint8_t oseen[256];
  uint8_t impl[256];
  uint32_t impl_n = 0u;
  uint32_t row_n = 0u;
  uint32_t i;
  uint32_t t;
  uint64_t lcg = 0x5EED13C0FFEE0001ull;
  char *line;
  char *next;
  char *f[11];
  int lineno;
  superfriendo_core_sys *s;

  /* the implemented list: `op=XX` lines (two uppercase hex digits), everything else is a comment or a pin count */
  rs_read("checks/cpu-implemented.txt", ibuf, sizeof ibuf);
  for (line = ibuf; line != NULL && *line != '\0'; line = next) {
    next = strchr(line, '\n');
    if (next != NULL) *next++ = '\0';
    if (strncmp(line, "op=", 3u) == 0) {
      uint32_t op;
      CHECK(strlen(line) == 5u);
      op = (uint32_t)strtoul(line + 3, NULL, 16);
      CHECK(op < 256u);
      impl[impl_n++] = (uint8_t)op;
    }
  }
  CHECK(impl_n == 256u);

  /* opcodes.tsv: group and width per opcode */
  rs_read("docs/cpu/opcodes.tsv", obuf, sizeof obuf);
  lineno = 0;
  for (line = obuf; line != NULL && *line != '\0'; line = next) {
    uint32_t op;
    next = strchr(line, '\n');
    if (next != NULL) *next++ = '\0';
    lineno++;
    if (lineno == 1 || line[0] == '\0') continue;
    if (rs_split(line, f, 11) < 11) case_failf("opcodes.tsv line %d: fewer than 11 columns", lineno);
    op = (uint32_t)strtoul(f[0], NULL, 16);
    CHECK(op < 256u && strlen(f[3]) < 8u);
    snprintf(ogroup[op], sizeof ogroup[op], "%s", f[3]);
    owidth[op] = f[6][0];
    oclass[op] = f[7][0];
    CHECK(strlen(f[2]) < 8u);
    snprintf(omode[op], sizeof omode[op], "%s", f[2]);
    oseen[op] = 1u;
  }

  /* recipes.tsv: group seq pins addr data cond note */
  rs_read("docs/cpu/recipes.tsv", rbuf, sizeof rbuf);
  lineno = 0;
  for (line = rbuf; line != NULL && *line != '\0'; line = next) {
    next = strchr(line, '\n');
    if (next != NULL) *next++ = '\0';
    lineno++;
    if (lineno == 1 || line[0] == '\0') continue;
    if (rs_split(line, f, 7) < 7) case_failf("recipes.tsv line %d: fewer than 7 columns", lineno);
    CHECK(row_n < RS_MAX_ROWS && strlen(f[0]) < 8u && strlen(f[5]) < 16u);
    snprintf(g_rs_rows[row_n].group, sizeof g_rs_rows[row_n].group, "%s", f[0]);
    g_rs_rows[row_n].seq = (uint32_t)strtoul(f[1], NULL, 10);
    g_rs_rows[row_n].bits = rs_pins(f[2]);
    g_rs_rows[row_n].rwb10 = strcmp(f[6], "rwb=1/0") == 0 ? 1u : 0u;
    snprintf(g_rs_rows[row_n].cond, sizeof g_rs_rows[row_n].cond, "%s", f[5]);
    CHECK(g_rs_rows[row_n].seq >= 1u && g_rs_rows[row_n].seq <= 31u);
    row_n++;
  }
  CHECK(row_n > 0u);

  s = new_flat();
  for (i = 0u; i < impl_n; i++) {
    uint32_t op = impl[i];
    const char *g;
    CHECK(oseen[op] != 0u);
    g = ogroup[op];
    for (t = 0u; t < RS_STATES; t++) {
      uint32_t e;
      uint32_t m;
      uint32_t x;
      uint32_t dl;
      uint32_t p;
      uint32_t d;
      uint32_t sp;
      uint32_t xr;
      uint32_t yr;
      uint32_t want_n = 0u;
      uint32_t px = 0u;
      uint32_t taken = 0u;
      uint32_t taken_px_e1 = 0u;
      uint32_t base16 = 0u;
      uint32_t idx = 0u;
      uint32_t want[32];
      uint32_t seq;
      uint32_t got_n;
      uint32_t mark;
      uint32_t k;
      lcg = lcg * 6364136223846793005ull + 1442695040888963407ull;
      e = (uint32_t)(lcg >> 60) & 1u;
      p = (uint32_t)(lcg >> 40) & 0xFFu;
      if (e == 1u) p |= 0x30u;
      m = (p >> 5) & 1u;
      x = (p >> 4) & 1u;
      dl = (t % 4u == 0u) ? 0u : (uint32_t)(lcg >> 32) & 0xFFu; /* some states have a zero low byte of D */
      d = (((uint32_t)(lcg >> 16) & 0xFFu) << 8) | dl;
      sp = e == 1u ? (0x0100u | ((uint32_t)(lcg >> 24) & 0xFFu)) : (0x1000u | ((uint32_t)(lcg >> 24) & 0x0FFFu));
      xr = (uint32_t)(lcg >> 8) & 0xFFFFu;
      yr = (uint32_t)(lcg >> 48) & 0xFFFFu;
      if (e == 1u || x == 1u) {
        xr &= 0xFFu;
        yr &= 0xFFu;
      }
      /* the page-crossing condition of the indexed read modes, from the operand the harness places below: a,x and
       * a,y add the register to the absolute operand (byte at $3001, high byte 0), (d),y adds Y to a zero pointer */
      if (strcmp(omode[op], "a,x") == 0 || strcmp(omode[op], "a,y") == 0 || strcmp(omode[op], "(d),y") == 0) {
        idx = strcmp(omode[op], "a,x") == 0 ? xr : yr;
        base16 = strcmp(omode[op], "(d),y") == 0 ? 0u : (uint32_t)(lcg >> 56) & 0xFFu;
        px = (((base16 + idx) ^ base16) & 0x1FF00u) != 0u ? 1u : 0u;
      }
      if (strcmp(omode[op], "r") == 0) {
        uint32_t offset = (uint32_t)(lcg >> 56) & 0xFFu;
        uint32_t base = 0x3002u;
        uint32_t disp = offset < 0x80u ? offset : (offset | 0xFFFFFF00u);
        uint32_t target = (base + disp) & 0xFFFFu;
        taken = rs_branch_taken(op, p);
        px = ((base ^ target) & 0xFF00u) != 0u ? 1u : 0u;
        taken_px_e1 = (e == 1u && taken != 0u && px != 0u) ? 1u : 0u;
      }
      /* the expected cycles: for each seq, present when at least one of its rows applies; two applicable rows
       * of one seq must give the same pin byte */
      for (seq = 1u; seq <= 31u; seq++) {
        int have = 0;
        uint32_t bits = 0u;
        for (k = 0u; k < row_n; k++) {
          if (g_rs_rows[k].seq != seq || strcmp(g_rs_rows[k].group, g) != 0) continue;
          if (!rs_cond(g_rs_rows[k].cond, e, m, x, dl, px, taken, taken_px_e1, owidth[op])) continue;
          if (have && bits != g_rs_rows[k].bits) case_failf("group %s seq %u: two applicable rows disagree", g, (unsigned)seq);
          have = 1;
          bits = g_rs_rows[k].bits;
          if (g_rs_rows[k].rwb10 != 0u && oclass[op] == 'W') bits |= 8u;
        }
        if (have) want[want_n++] = bits;
      }
      CHECK(want_n >= 1u);
      for (k = 0u; k < 0x10000u; k++) flat_mem(s)[k] = 0u; /* bank 0 zero: every direct pointer reads as 0 */
      flat_mem(s)[0x3000] = (uint8_t)op;
      flat_mem(s)[0x3001] = (uint8_t)(lcg >> 56);
      CHECK(superfriendo_core_debug_set_regs(s, 0x3000u, sp, p, 0xABCDu, xr, yr, 0x12u, d, 0x00u, e) == 0u);
      superfriendo_core_debug_trace_mark(s);
      mark = (uint32_t)s->trace_mark;
      CHECK(superfriendo_core_cpu_step(s) == ((op == 0x44u || op == 0x54u) ? SUPERFRIENDO_STEP_CONTINUE : SUPERFRIENDO_STEP_DONE));
      got_n = (uint32_t)(s->trace_count - s->trace_mark);
      if (got_n != want_n)
        case_failf("opcode %02X state %u: %u cycles traced, the recipe group %s has %u", (unsigned)op, (unsigned)t, (unsigned)got_n, g,
                   (unsigned)want_n);
      for (k = 0u; k < want_n; k++) {
        uint32_t got = (s->trace[(mark + k) & (SUPERFRIENDO_TRACE_RECORDS - 1u)].w0 >> 24) & 0x8Fu;
        if (got != want[k])
          case_failf("opcode %02X state %u cycle %u: pin bits %02X, the recipe says %02X", (unsigned)op, (unsigned)t, (unsigned)(k + 1u),
                     (unsigned)got, (unsigned)want[k]);
      }
    }
  }
  free(s);
}

/* ---- group 1 hand cases (plan 02-07; CPU-01, D-19 (3)) ----
 * Every expected address, value, pin byte and clock below is derived in the comments from the datasheet rules in
 * docs/cpu/design.md (Wrap rules, Access classes and IO-cycle rules) and from the flat-mode costs (a bus access 8
 * master clocks, an internal cycle with no VDA, VPA or VPB 6), never from a run of the core. The pin byte of a
 * trace record is its top byte: d 01, p 02, v 04, write 08, e 10, m 20, x 40, l 80, with e, m, x taken from the
 * machine state before the instruction: E = 1 gives 70, native M = 1 X = 0 gives 20, native M = 0 X = 0 gives 00,
 * native M = 0 X = 1 gives 40. The program starts at $00:3000; A starts as $ABCD, so an 8-bit load shows $AB in the
 * high byte afterwards. Decoy bytes sit where a wrong wrap would read. */

static superfriendo_core_sys *g1_new(const uint8_t *code, uint32_t n, uint32_t p, uint32_t e, uint32_t sp, uint32_t x, uint32_t y,
                            uint32_t dbr, uint32_t d) {
  superfriendo_core_sys *s = new_flat();
  uint32_t i;
  for (i = 0u; i < n; i++) flat_mem(s)[0x3000u + i] = code[i];
  CHECK(superfriendo_core_debug_set_regs(s, 0x3000u, sp, p, 0xABCDu, x, y, dbr, d, 0x00u, e) == 0u);
  return s;
}

static void g1_step(superfriendo_core_sys *s) {
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
}

/* The k-th cycle of the instruction touched `addr` with the pin byte `pins` (the top byte of w0). */
#define G1C(s, k, addr, pins)                                          \
  do {                                                                 \
    CHECK(((s)->trace[(k)].w0 & 0xFFFFFFu) == (uint32_t)(addr));       \
    CHECK(((s)->trace[(k)].w0 >> 24) == (uint32_t)(pins));             \
  } while (0)

/* Table 5-7 group 22a / ADR 0003 S13: interrupt entry is hand-derived because Phase 2 has no pin oracle. */
static void hand_interrupt_entry(uint32_t nmi, uint32_t e) {
  static const uint8_t code[2] = {0xEAu, 0xEAu};
  uint32_t p = e != 0u ? 0x38u : 0x28u;
  uint32_t sp = e != 0u ? 0x01FDu : 0x1000u;
  uint32_t vector = nmi != 0u ? (e != 0u ? 0xFFFAu : 0xFFEAu) : (e != 0u ? 0xFFFEu : 0xFFEEu);
  uint32_t mode = e != 0u ? 0x70u : 0x20u;
  uint32_t cycles = e != 0u ? 7u : 8u;
  uint32_t mark;
  superfriendo_core_sys *s = g1_new(code, 2u, p, e, sp, 0u, 0u, 0u, 0u);
  flat_mem(s)[vector] = 0x78u;
  flat_mem(s)[vector + 1u] = 0x56u;
  g1_step(s);
  if (nmi != 0u) superfriendo_core_sched_nmi(s, s->poll_clock);
  else superfriendo_core_sched_irq(s, s->poll_clock);
  mark = (uint32_t)s->trace_count;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->trace_count == (uint64_t)mark + cycles);
  CHECK(s->pc == 0x5678u && s->pbr == 0u);
  CHECK((s->p & 0x0Cu) == 0x04u);
  G1C(s, mark, 0x003001u, mode | 0x03u); /* discarded opcode-fetch-shaped read */
  G1C(s, mark + 1u, 0x003001u, mode);     /* internal cycle */
  if (e == 0u) {
    G1C(s, mark + 2u, 0x001000u, mode | 0x09u);
    G1C(s, mark + 3u, 0x000FFFu, mode | 0x09u);
    G1C(s, mark + 4u, 0x000FFEu, mode | 0x09u);
    G1C(s, mark + 5u, 0x000FFDu, mode | 0x09u);
    CHECK(flat_mem(s)[0x001000u] == 0u && flat_mem(s)[0x000FFFu] == 0x30u);
    CHECK(flat_mem(s)[0x000FFEu] == 0x01u && flat_mem(s)[0x000FFDu] == p);
    CHECK(s->s == 0x0FFCu);
  } else {
    G1C(s, mark + 2u, 0x0001FDu, mode | 0x09u);
    G1C(s, mark + 3u, 0x0001FCu, mode | 0x09u);
    G1C(s, mark + 4u, 0x0001FBu, mode | 0x09u);
    CHECK(flat_mem(s)[0x0001FDu] == 0x30u && flat_mem(s)[0x0001FCu] == 0x01u);
    CHECK(flat_mem(s)[0x0001FBu] == (p & ~0x10u));
    CHECK(s->s == 0x01FAu);
  }
  G1C(s, mark + cycles - 2u, vector, mode | 0x05u);
  G1C(s, mark + cycles - 1u, vector + 1u, mode | 0x05u);
  free(s);
}

/* Table 5-7 group 22a / ADR 0003 S13: NMI native entry, 8 hand-derived cycles. */
static void case_cpu_hand_nmi_entry_native(void) { hand_interrupt_entry(1u, 0u); }

/* Table 5-7 group 22a / ADR 0003 S13: NMI emulation entry, 7 hand-derived cycles. */
static void case_cpu_hand_nmi_entry_emulation(void) { hand_interrupt_entry(1u, 1u); }

/* Table 5-7 group 22a / ADR 0003 S13: IRQ native entry, 8 hand-derived cycles. */
static void case_cpu_hand_irq_entry_native(void) { hand_interrupt_entry(0u, 0u); }

/* Table 5-7 group 22a / ADR 0003 S13: IRQ emulation entry clears pushed bit 4. */
static void case_cpu_hand_irq_entry_emulation(void) { hand_interrupt_entry(0u, 1u); }

/* Datasheet Tables 5-2/5-3 and Table 5-7 group 22j: COP vector addresses are hand-derived. */
static void case_cpu_hand_cop_vectors(void) {
  static const uint8_t code[2] = {0x02u, 0x5Au};
  uint32_t e;
  for (e = 0u; e <= 1u; e++) {
    uint32_t vector = e != 0u ? 0xFFF4u : 0xFFE4u;
    uint32_t mode = e != 0u ? 0x70u : 0x20u;
    superfriendo_core_sys *s = g1_new(code, 2u, e != 0u ? 0x34u : 0x20u, e, e != 0u ? 0x01FDu : 0x1000u, 0u, 0u, 0u, 0u);
    flat_mem(s)[vector] = (uint8_t)(0x40u + e);
    flat_mem(s)[vector + 1u] = 0x56u;
    g1_step(s);
    CHECK(s->pc == (0x5640u + e) && s->pbr == 0u);
    G1C(s, s->trace_count - 2u, vector, mode | 0x05u);
    G1C(s, s->trace_count - 1u, vector + 1u, mode | 0x05u);
    free(s);
  }
}

/* ADR 0003 S13: NMI has priority over an IRQ sampled at the same poll. */
static void case_cpu_hand_nmi_beats_irq(void) {
  static const uint8_t code[2] = {0xEAu, 0xEAu};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x20u, 0u, 0x1000u, 0u, 0u, 0u, 0u);
  flat_mem(s)[0xFFEAu] = 0x34u; flat_mem(s)[0xFFEBu] = 0x12u;
  flat_mem(s)[0xFFEEu] = 0x78u; flat_mem(s)[0xFFEFu] = 0x56u;
  g1_step(s);
  superfriendo_core_sched_irq(s, s->poll_clock);
  superfriendo_core_sched_nmi(s, s->poll_clock);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->pc == 0x1234u && s->fault == 0u);
  free(s);
}

/* ADR 0003 S13: I at the CLI poll is its old value; the IRQ follows the next instruction. */
static void case_cpu_hand_irq_masked(void) {
  static const uint8_t code[3] = {0x58u, 0xEAu, 0xEAu};
  superfriendo_core_sys *s = g1_new(code, 3u, 0x24u, 0u, 0x1000u, 0u, 0u, 0u, 0u);
  flat_mem(s)[0xFFEEu] = 0x78u; flat_mem(s)[0xFFEFu] = 0x56u;
  g1_step(s);
  CHECK((s->p & 0x04u) == 0u && s->pc == 0x3001u);
  superfriendo_core_sched_irq(s, s->poll_clock);
  g1_step(s);
  CHECK(s->pc == 0x3002u && (s->pend & SUPERFRIENDO_PEND_IRQ) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->pc == 0x5678u && s->fault == 0u);
  free(s);
}

/* ADR 0003 S13: RTI's restored I value is visible to the next poll. */
static void case_cpu_hand_rti_new_i(void) {
  static const uint8_t code[1] = {0x40u};
  superfriendo_core_sys *s = g1_new(code, 1u, 0x24u, 0u, 0x1000u, 0u, 0u, 0u, 0u);
  flat_mem(s)[0x1001u] = 0x20u; flat_mem(s)[0x1002u] = 0x01u;
  flat_mem(s)[0x1003u] = 0x30u; flat_mem(s)[0x1004u] = 0x00u;
  flat_mem(s)[0xFFEEu] = 0x78u; flat_mem(s)[0xFFEFu] = 0x56u;
  superfriendo_core_sched_irq(s, 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->pc == 0x3001u && (s->p & 0x04u) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->pc == 0x5678u && s->fault == 0u);
  free(s);
}

/* ADR 0003 S14 and S13: WAI wakes and vectors an unmasked IRQ asserted at idle-step start. */
static void case_cpu_hand_wai_wake_i0(void) {
  static const uint8_t code[2] = {0xCBu, 0xEAu};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x20u, 0u, 0x1000u, 0u, 0u, 0u, 0u);
  flat_mem(s)[0xFFEEu] = 0x78u; flat_mem(s)[0xFFEFu] = 0x56u;
  g1_step(s);
  CHECK(s->halt == SUPERFRIENDO_HALT_WAI);
  superfriendo_core_sched_irq(s, s->clock);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->halt == SUPERFRIENDO_HALT_RUN && s->pc == 0x5678u && s->fault == 0u);
  free(s);
}

/* ADR 0003 S14: STP remains halted until power_on starts the reset sequence. */
static void case_cpu_hand_stp_until_reset(void) {
  static const uint8_t code[1] = {0xDBu};
  superfriendo_core_sys *s = g1_new(code, 1u, 0x34u, 1u, 0x01FDu, 0u, 0u, 0u, 0u);
  g1_step(s);
  CHECK(s->halt == SUPERFRIENDO_HALT_STP);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_HALTED);
  superfriendo_core_sys_power_on(s, 0x0123456789abcdefull);
  CHECK(superfriendo_core_debug_set_flat(s, SUPERFRIENDO_FLAT_BYTES) == 0u);
  flat_mem(s)[0xFFFCu] = 0x78u; flat_mem(s)[0xFFFDu] = 0x56u;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->halt == SUPERFRIENDO_HALT_RUN && s->pc == 0x5678u);
  free(s);
}

/* Table 5-7 group 22h / ADR 0003 S13: IRQ between MVN iterations pushes the opcode PC; RTI resumes it. */
static void case_cpu_hand_mvn_interrupt_between(void) {
  static const uint8_t code[3] = {0x54u, 0x7Fu, 0x7Eu};
  superfriendo_core_sys *s = g1_new(code, 3u, 0x20u, 0u, 0x1000u, 0u, 0u, 0u, 0u);
  flat_mem(s)[0x7E0000u] = 0xA5u; flat_mem(s)[0x7E0001u] = 0x5Au;
  flat_mem(s)[0xFFEEu] = 0x00u; flat_mem(s)[0xFFEFu] = 0x40u;
  flat_mem(s)[0x4000u] = 0x40u;
  s->c = 1u;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_CONTINUE);
  CHECK(s->pc == 0x3000u && s->c == 0u && flat_mem(s)[0x7F0000u] == 0xA5u);
  superfriendo_core_sched_irq(s, s->poll_clock);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->pc == 0x4000u && flat_mem(s)[0x1000u] == 0x00u && flat_mem(s)[0x0FFFu] == 0x30u);
  CHECK(flat_mem(s)[0x0FFEu] == 0x00u && flat_mem(s)[0x0FFDu] == 0x20u);
  superfriendo_core_sched_irq(s, ~(uint64_t)0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->pc == 0x3000u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->pc == 0x3003u && s->c == 0xFFFFu && flat_mem(s)[0x7F0001u] == 0x5Au);
  free(s);
}

/* Table 5-7 group 22h: MVN uses X width for both indexes but full 16-bit C for termination. */
static void case_cpu_hand_mvn_x1_wrap(void) {
  static const uint8_t code[3] = {0x54u, 0x7Fu, 0x7Eu};
  superfriendo_core_sys *s = g1_new(code, 3u, 0x30u, 0u, 0x1000u, 0x00FFu, 0x00FFu, 0u, 0u);
  flat_mem(s)[0x7E00FFu] = 0xA5u; flat_mem(s)[0x7E0000u] = 0x5Au;
  s->c = 1u;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_CONTINUE);
  CHECK(s->x == 0u && s->y == 0u && s->c == 0u && flat_mem(s)[0x7F00FFu] == 0xA5u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->x == 1u && s->y == 1u && s->c == 0xFFFFu && s->pc == 0x3003u);
  CHECK(flat_mem(s)[0x7F0000u] == 0x5Au);
  free(s);
}

/* ---- group 3 hand cases (plan 02-09; CPU-01, D-19 (3)) ----
 * Addresses and values below follow the bus recipes and 65C816 wrap rules, not a core-produced trace. */

static void case_cpu_hand_stack_old_style_wrap(void) {
  static const uint8_t code[1] = {0x48u}; /* PHA */
  superfriendo_core_sys *s = g1_new(code, 1u, 0x34u, 1u, 0x0100u, 0u, 0u, 0u, 0u);
  g1_step(s);
  /* Old-style E=1 push addresses page 1 at $0100, then wraps S to $01FF. */
  CHECK(s->s == 0x01FFu && flat_mem(s)[0x0100u] == 0xCDu);
  CHECK(s->trace_count == 3u);
  G1C(s, 2u, 0x000100u, 0x79u);
  free(s);
}

static void case_cpu_hand_regress_ab_plb_page(void) {
  static const uint8_t code[1] = {0xABu}; /* PLB */
  superfriendo_core_sys *s = g1_new(code, 1u, 0x34u, 1u, 0x01FFu, 0u, 0u, 0u, 0u);
  flat_mem(s)[0x0100u] = 0x13u;
  flat_mem(s)[0x0200u] = 0x5Au;
  g1_step(s);
  if (s->dbr != 0x5Au || s->trace_count != 4u || (s->trace[3].w0 & 0xFFFFFFu) != 0x000200u) {
    case_failf("expected DBR=$5A cycle[3].addr=$000200, got DBR=$%02X cycle[3].addr=$%06X", (unsigned)s->dbr,
               (unsigned)(s->trace[3].w0 & 0xFFFFFFu));
  }
  /* WDC W65C816S Table 5-7 group 22b says PLB reads 0,S+1; §7.1's E-mode page and exception list distinguishes
   * PLB from the multi-byte operations allowed to cross it. With S=$01FF, the one-byte address is $0200. */
  CHECK(s->s == 0x0100u && s->pc == 0x3001u);
  G1C(s, 3u, 0x000200u, 0x71u);
  free(s);
}

static void case_cpu_hand_stack_new_style_below_page(void) {
  static const uint8_t pea[3] = {0xF4u, 0x34u, 0x12u};
  static const uint8_t phd[1] = {0x0Bu};
  superfriendo_core_sys *s = g1_new(pea, 3u, 0x34u, 1u, 0x0100u, 0u, 0u, 0u, 0u);
  g1_step(s);
  /* New-style PEA uses S=$0100 then $00FF; S=$00FE is restored to $01FE at the E=1 boundary. */
  CHECK(s->s == 0x01FEu && flat_mem(s)[0x0100u] == 0x12u && flat_mem(s)[0x00FFu] == 0x34u);
  CHECK(s->trace_count == 5u);
  G1C(s, 3u, 0x000100u, 0x79u);
  G1C(s, 4u, 0x0000FFu, 0x79u);
  free(s);

  s = g1_new(phd, 1u, 0x34u, 1u, 0x0100u, 0u, 0u, 0u, 0x5678u);
  g1_step(s);
  /* PHD is also new-style and pushes the high byte first. */
  CHECK(s->s == 0x01FEu && flat_mem(s)[0x0100u] == 0x56u && flat_mem(s)[0x00FFu] == 0x78u);
  CHECK(s->trace_count == 4u);
  G1C(s, 2u, 0x000100u, 0x79u);
  G1C(s, 3u, 0x0000FFu, 0x79u);
  free(s);
}

static void case_cpu_hand_jsl_e1(void) {
  static const uint8_t code[4] = {0x22u, 0xCDu, 0xABu, 0x55u};
  superfriendo_core_sys *s = new_flat();
  flat_mem(s)[0x021234u] = code[0];
  flat_mem(s)[0x021235u] = code[1];
  flat_mem(s)[0x021236u] = code[2];
  flat_mem(s)[0x021237u] = code[3];
  CHECK(superfriendo_core_debug_set_regs(s, 0x1234u, 0x0101u, 0x34u, 0xABCDu, 0u, 0u, 0u, 0u, 0x02u, 1u) == 0u);
  g1_step(s);
  /* JSL pushes PBR=$02, then PC+3=$1237 high-first across $0100->$00FF. */
  CHECK(s->pbr == 0x55u && s->pc == 0xABCDu && s->s == 0x01FEu);
  CHECK(flat_mem(s)[0x0101u] == 0x02u && flat_mem(s)[0x0100u] == 0x12u && flat_mem(s)[0x00FFu] == 0x37u);
  CHECK(s->trace_count == 8u);
  G1C(s, 3u, 0x000101u, 0x79u);
  G1C(s, 4u, 0x000101u, 0x70u);
  G1C(s, 5u, 0x021237u, 0x72u);
  G1C(s, 6u, 0x000100u, 0x79u);
  G1C(s, 7u, 0x0000FFu, 0x79u);
  free(s);
}

static void case_cpu_hand_branch_taken_px_e1(void) {
  static const uint8_t code[2] = {0xD0u, 0xFEu}; /* BNE -2 */
  superfriendo_core_sys *s = g1_new(code, 2u, 0x34u, 1u, 0x01FDu, 0u, 0u, 0u, 0u);
  flat_mem(s)[0x30FEu] = code[0];
  flat_mem(s)[0x30FFu] = code[1];
  CHECK(superfriendo_core_debug_set_regs(s, 0x30FEu, 0x01FDu, 0x34u, 0xABCDu, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  g1_step(s);
  /* From $30FE, PC+2=$3100 and displacement -2 returns to $30FE: E=1 page cross is 4 cycles. */
  CHECK(s->pc == 0x30FEu && s->trace_count == 4u);
  G1C(s, 2u, 0x0030FFu, 0x70u);
  G1C(s, 3u, 0x0030FFu, 0x70u);
  free(s);

  s = g1_new(code, 2u, 0x00u, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
  flat_mem(s)[0x30FEu] = code[0];
  flat_mem(s)[0x30FFu] = code[1];
  CHECK(superfriendo_core_debug_set_regs(s, 0x30FEu, 0x1FFFu, 0x00u, 0xABCDu, 0u, 0u, 0u, 0u, 0u, 0u) == 0u);
  g1_step(s);
  /* Native mode has no emulation page-cross cycle: taken branch is 3 cycles. */
  CHECK(s->pc == 0x30FEu && s->trace_count == 3u);
  free(s);

  s = g1_new(code, 2u, 0x02u, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
  flat_mem(s)[0x30FEu] = code[0];
  flat_mem(s)[0x30FFu] = code[1];
  CHECK(superfriendo_core_debug_set_regs(s, 0x30FEu, 0x1FFFu, 0x02u, 0xABCDu, 0u, 0u, 0u, 0u, 0u, 0u) == 0u);
  g1_step(s);
  /* Z=1 makes BNE not taken: it stops at PC+2 with only opcode and offset cycles. */
  CHECK(s->pc == 0x3100u && s->trace_count == 2u);
  free(s);
}

static void case_cpu_hand_jmp_ind_bank0(void) {
  static const uint8_t code[3] = {0x6Cu, 0x34u, 0x12u}; /* JMP ($1234) */
  superfriendo_core_sys *s = new_flat();
  flat_mem(s)[0x123000u] = code[0];
  flat_mem(s)[0x123001u] = code[1];
  flat_mem(s)[0x123002u] = code[2];
  flat_mem(s)[0x001234u] = 0x78u;
  flat_mem(s)[0x001235u] = 0x56u;
  flat_mem(s)[0x121234u] = 0xAAu; /* decoys prove the pointer is read from bank 0 */
  flat_mem(s)[0x121235u] = 0xBBu;
  CHECK(superfriendo_core_debug_set_regs(s, 0x3000u, 0x1FFFu, 0x00u, 0xABCDu, 0u, 0u, 0u, 0u, 0x12u, 0u) == 0u);
  g1_step(s);
  CHECK(s->pc == 0x5678u && s->pbr == 0x12u && s->trace_count == 5u);
  G1C(s, 3u, 0x001234u, 0x01u);
  G1C(s, 4u, 0x001235u, 0x01u);
  free(s);
}

static void case_cpu_hand_jmp_ind_x_pbr(void) {
  static const uint8_t code[3] = {0x7Cu, 0x34u, 0x12u}; /* JMP ($1234,X) */
  superfriendo_core_sys *s = new_flat();
  flat_mem(s)[0x123000u] = code[0];
  flat_mem(s)[0x123001u] = code[1];
  flat_mem(s)[0x123002u] = code[2];
  flat_mem(s)[0x121236u] = 0xBCu;
  flat_mem(s)[0x121237u] = 0x9Au;
  flat_mem(s)[0x001236u] = 0xAAu; /* decoys prove the indexed pointer stays in PBR */
  flat_mem(s)[0x001237u] = 0xBBu;
  CHECK(superfriendo_core_debug_set_regs(s, 0x3000u, 0x1FFFu, 0x00u, 0xABCDu, 0x0002u, 0u, 0u, 0u, 0x12u, 0u) == 0u);
  g1_step(s);
  CHECK(s->pc == 0x9ABCu && s->pbr == 0x12u && s->trace_count == 6u);
  G1C(s, 3u, 0x123002u, 0x00u);
  G1C(s, 4u, 0x121236u, 0x01u);
  G1C(s, 5u, 0x121237u, 0x01u);
  free(s);
}

static void case_cpu_hand_pc_wraps_in_bank(void) {
  superfriendo_core_sys *s = new_flat();
  flat_mem(s)[0x12FFFFu] = 0xEAu;
  CHECK(superfriendo_core_debug_set_regs(s, 0xFFFFu, 0x1FFFu, 0x00u, 0xABCDu, 0u, 0u, 0u, 0u, 0x12u, 0u) == 0u);
  g1_step(s);
  /* The opcode fetch wraps PC within bank $12; the following internal cycle is at $12:0000. */
  CHECK(s->pc == 0x0000u && s->pbr == 0x12u && s->trace_count == 2u);
  G1C(s, 0u, 0x12FFFFu, 0x03u);
  G1C(s, 1u, 0x120000u, 0x00u);
  free(s);
}

static void case_cpu_hand_plp_x1_clears_high(void) {
  static const uint8_t code[1] = {0x28u}; /* PLP */
  superfriendo_core_sys *s = g1_new(code, 1u, 0x00u, 0u, 0x1FFEu, 0x1234u, 0x5678u, 0u, 0u);
  flat_mem(s)[0x1FFFu] = 0x10u; /* pulled P sets X */
  g1_step(s);
  /* PLP's X=1 clears the index high bytes; it does not restore their former high bytes later. */
  CHECK(s->p == 0x10u && s->x == 0x0034u && s->y == 0x0078u && s->s == 0x1FFFu);
  free(s);
}

static void case_cpu_hand_xba_nz_low(void) {
  static const uint8_t code[1] = {0xEBu}; /* XBA is 16-bit regardless of M */
  uint32_t m;
  uint32_t input;
  uint32_t want_p;
  superfriendo_core_sys *s;
  for (m = 0u; m <= 1u; m++) {
    for (input = 0u; input <= 1u; input++) {
      uint32_t p = m != 0u ? 0x20u : 0x00u;
      uint32_t a = input != 0u ? 0x0080u : 0x8000u;
      want_p = input != 0u ? (p | 0x02u) : (p | 0x80u);
      s = g1_new(code, 1u, p, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
      s->c = a;
      g1_step(s);
      /* New low byte is $80 for input $8000 (N), or $00 for input $0080 (Z). */
      CHECK(s->c == (input != 0u ? 0x8000u : 0x0080u));
      CHECK(s->p == want_p && s->trace_count == 3u);
      free(s);
    }
  }
}

static void case_cpu_hand_adc_decimal_valid(void) {
  static const uint8_t code_red[2] = {0x69u, 0x27u};
  static const uint8_t code_8[2] = {0x69u, 0x01u};
  static const uint8_t code_16[3] = {0x69u, 0x01u, 0x00u};
  superfriendo_core_sys *s = g1_new(code_red, 2u, 0x28u, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
  s->c = 0x1238u;
  (void)superfriendo_core_cpu_step(s);
  /* D = 1, C = 0: low 8 + 7 = 15, corrected to 5 with carry; high 3 + 2 + 1 = 6. */
  if (s->c != 0x1265u || s->pc != 0x3002u || s->p != 0x28u)
    case_failf("expected A=$1265 PC=$3002 P=$28, got A=$%04X PC=$%04X P=$%02X", (unsigned)s->c, (unsigned)s->pc, (unsigned)s->p);
  free(s);

  s = g1_new(code_8, 2u, 0x28u, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
  s->c = 0xAB19u;
  g1_step(s);
  /* The plan's valid 8-bit case: $19 + $01 = $20, no decimal carry. */
  CHECK(s->c == 0xAB20u && s->p == 0x28u);
  free(s);

  s = g1_new(code_16, 3u, 0x08u, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
  s->c = 0x0999u;
  g1_step(s);
  /* The valid 16-bit case: $0999 + $0001 = $1000, with no final carry. */
  CHECK(s->c == 0x1000u && s->p == 0x08u);
  free(s);
}

static void case_cpu_hand_adc_decimal_invalid(void) {
  static const uint8_t code[2] = {0x69u, 0x01u};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x28u, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
  s->c = 0x000Fu;
  g1_step(s);
  /* Invalid low digit F + 1 = 16, corrected by the per-digit rule to 6 with carry; high digit becomes 1. */
  CHECK(s->c == 0x0016u && s->p == 0x28u);
  free(s);
}

static void case_cpu_hand_sbc_decimal(void) {
  static const uint8_t code[2] = {0xE9u, 0x01u};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x29u, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
  s->c = 0x0020u;
  g1_step(s);
  /* D = 1, C = 1: $20 - $01 = $19; binary subtraction keeps C set and V clear. */
  CHECK(s->c == 0x0019u && s->p == 0x29u);
  free(s);
}

static void case_cpu_hand_adc_16bit_zero(void) {
  static const uint8_t code[3] = {0x69u, 0x01u, 0x00u};
  superfriendo_core_sys *s = g1_new(code, 3u, 0x00u, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
  s->c = 0xFFFFu;
  g1_step(s);
  /* Binary 16-bit $FFFF + 1 = $0000 sets C and Z, clears N and V. */
  CHECK(s->c == 0x0000u && s->p == 0x03u && s->pc == 0x3003u);
  free(s);
}

static void case_cpu_hand_bit_imm_z_only(void) {
  static const uint8_t code[2] = {0x89u, 0xC0u};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x20u, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
  s->c = 0xAB00u;
  g1_step(s);
  /* Immediate BIT uses A & operand only for Z; the operand's N/V bits do not copy into P. */
  CHECK(s->c == 0xAB00u && s->p == 0x22u);
  free(s);
}

static void case_cpu_hand_tsb_trb_z(void) {
  static const uint8_t tsb[2] = {0x04u, 0x40u};
  static const uint8_t trb[2] = {0x14u, 0x40u};
  superfriendo_core_sys *s = g1_new(tsb, 2u, 0x20u, 0u, 0x1FFFu, 0u, 0u, 0u, 0x0200u);
  s->c = 0xAB0Fu;
  flat_mem(s)[0x0240u] = 0xF0u;
  g1_step(s);
  /* TSB sets Z from old memory & A ($F0 & $0F = 0), then stores their OR. */
  CHECK(flat_mem(s)[0x0240u] == 0xFFu && s->p == 0x22u);
  free(s);

  s = g1_new(trb, 2u, 0x20u, 0u, 0x1FFFu, 0u, 0u, 0u, 0x0200u);
  s->c = 0xAB0Fu;
  flat_mem(s)[0x0240u] = 0xFFu;
  g1_step(s);
  /* TRB tests old $FF & $0F (nonzero), clears only A's bits, and leaves Z clear. */
  CHECK(flat_mem(s)[0x0240u] == 0xF0u && s->p == 0x20u);
  free(s);
}

static void case_cpu_hand_rmw_e1_dummy_write(void) {
  static const uint8_t code[3] = {0x0Eu, 0x00u, 0x20u};
  superfriendo_core_sys *s = g1_new(code, 3u, 0x35u, 1u, 0x01FDu, 0u, 0u, 0u, 0u);
  flat_mem(s)[0x2000u] = 0x40u;
  g1_step(s);
  CHECK(s->trace_count == 6u);
  G1C(s, 4u, 0x002000u, 0xF8u); /* E=1 modify cycle writes old data with MLB and no VDA. */
  CHECK((s->trace[4].w1 & 0x1FFu) == 0x140u && ((s->trace[4].w1 >> 16) & 0xFFu) == 0xFFu);
  G1C(s, 5u, 0x002000u, 0xF9u);
  CHECK((s->trace[5].w1 & 0x1FFu) == 0x180u && flat_mem(s)[0x2000u] == 0x80u && s->p == 0xB4u);
  free(s);
}

static void case_cpu_hand_rmw_16bit_high_first(void) {
  static const uint8_t code[3] = {0xEEu, 0x00u, 0x20u};
  superfriendo_core_sys *s = g1_new(code, 3u, 0x00u, 0u, 0x1FFFu, 0u, 0u, 0u, 0u);
  flat_mem(s)[0x2000u] = 0xFFu;
  flat_mem(s)[0x2001u] = 0x00u;
  g1_step(s);
  CHECK(s->trace_count == 8u && flat_mem(s)[0x2000u] == 0x00u && flat_mem(s)[0x2001u] == 0x01u);
  G1C(s, 6u, 0x002001u, 0x89u); /* native 16-bit RMW writes high byte first */
  G1C(s, 7u, 0x002000u, 0x89u);
  CHECK((s->trace[6].w1 & 0x1FFu) == 0x101u && (s->trace[7].w1 & 0x1FFu) == 0x100u);
  CHECK(((s->trace[6].w1 >> 16) & 0xFFu) == 0xFFu && ((s->trace[7].w1 >> 16) & 0xFFu) == 0xFFu);
  CHECK(s->pc == 0x3003u && s->p == 0x00u);
  free(s);
}

static void case_cpu_hand_dp_wrap_ind(void) {
  /* LDA ($FF), E = 1, D = $0200 (DL = 0), DBR = $05: the pointer low byte is at $0200 + $FF = $02FF; the high byte
   * wraps inside the direct page to $0200 (not $0300, the decoy $99). Pointer $1234 -> data at $05:1234 = $A5
   * (decoy at $05:9934 = $77). 5 cycles x 8 = 40 clocks. A = $ABCD -> $ABA5; N = 1: P $34 -> $B4. PC + 2. */
  static const uint8_t code[2] = {0xB2u, 0xFFu};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x34u, 1u, 0x01FDu, 0u, 0u, 0x05u, 0x0200u);
  flat_mem(s)[0x02FF] = 0x34u;
  flat_mem(s)[0x0200] = 0x12u;
  flat_mem(s)[0x0300] = 0x99u;
  flat_mem(s)[0x051234] = 0xA5u;
  flat_mem(s)[0x059934] = 0x77u;
  g1_step(s);
  CHECK(s->trace_count == 5u && s->clock == 40u);
  G1C(s, 0, 0x003000, 0x73);
  G1C(s, 1, 0x003001, 0x72);
  G1C(s, 2, 0x0002FF, 0x71);
  G1C(s, 3, 0x000200, 0x71);
  G1C(s, 4, 0x051234, 0x71);
  CHECK(s->c == 0xABA5u && s->p == 0xB4u && s->pc == 0x3002u);
  free(s);
}

static void case_cpu_hand_dp_wrap_ind_y(void) {
  /* LDA ($FF),Y, E = 1, D = $0400, DBR = $07, Y = $20: low pointer byte at $04FF = $E8, high byte wraps to $0400 =
   * $30 (decoy $0500 = $99). Pointer $30E8 + Y $20 = $3108 crosses a page, so the indexing internal cycle is present
   * at the uncorrected address $07:3008 (high byte $30, low byte ($E8 + $20) AND $FF = $08), then the data at
   * $07:3108 = $5C. 6 cycles: 5 x 8 + 6 = 46 clocks. A -> $AB5C; N = 0, Z = 0: P stays $34. */
  static const uint8_t code[2] = {0xB1u, 0xFFu};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x34u, 1u, 0x01FDu, 0u, 0x20u, 0x07u, 0x0400u);
  flat_mem(s)[0x04FF] = 0xE8u;
  flat_mem(s)[0x0400] = 0x30u;
  flat_mem(s)[0x0500] = 0x99u;
  flat_mem(s)[0x073108] = 0x5Cu;
  g1_step(s);
  CHECK(s->trace_count == 6u && s->clock == 46u);
  G1C(s, 0, 0x003000, 0x73);
  G1C(s, 1, 0x003001, 0x72);
  G1C(s, 2, 0x0004FF, 0x71);
  G1C(s, 3, 0x000400, 0x71);
  G1C(s, 4, 0x073008, 0x70);
  G1C(s, 5, 0x073108, 0x71);
  CHECK(s->c == 0xAB5Cu && s->p == 0x34u && s->pc == 0x3002u);
  free(s);
}

static void case_cpu_hand_dp_wrap_x_ind(void) {
  /* LDA ($E0,X), E = 1, D = $0500, X = $1F, DBR = $08: offset $E0 + $1F = $FF, so the pointer low byte is at $05FF =
   * $11 and the high byte at ($FF + 1) AND $FF = $00 -> $0500 = $22 (decoy $0600 = $99). Pointer $2211 -> data at
   * $08:2211 = $3C. Cycles: opcode, offset, internal at PC+1, low, high, data = 6: 5 x 8 + 6 = 46 clocks. A -> $AB3C. */
  static const uint8_t code[2] = {0xA1u, 0xE0u};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x34u, 1u, 0x01FDu, 0x1Fu, 0u, 0x08u, 0x0500u);
  flat_mem(s)[0x05FF] = 0x11u;
  flat_mem(s)[0x0500] = 0x22u;
  flat_mem(s)[0x0600] = 0x99u;
  flat_mem(s)[0x082211] = 0x3Cu;
  g1_step(s);
  CHECK(s->trace_count == 6u && s->clock == 46u);
  G1C(s, 0, 0x003000, 0x73);
  G1C(s, 1, 0x003001, 0x72);
  G1C(s, 2, 0x003001, 0x70);
  G1C(s, 3, 0x0005FF, 0x71);
  G1C(s, 4, 0x000500, 0x71);
  G1C(s, 5, 0x082211, 0x71);
  CHECK(s->c == 0xAB3Cu && s->p == 0x34u && s->pc == 0x3002u);
  free(s);
}

static void case_cpu_hand_dp_nowrap_long(void) {
  /* LDA [$FF], E = 1, D = $0500: the 24-bit pointer bytes are at $05FF, $0600 and $0601, continuing into the next page
   * (datasheet 7.2; decoys $0500 and $0501 stay 0): $00, $C0, $03 -> pointer $03:C000, data $6D. 6 cycles x 8 = 48
   * clocks. A -> $AB6D; N = 0: P stays $34. */
  static const uint8_t code[2] = {0xA7u, 0xFFu};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x34u, 1u, 0x01FDu, 0u, 0u, 0x00u, 0x0500u);
  flat_mem(s)[0x05FF] = 0x00u;
  flat_mem(s)[0x0600] = 0xC0u;
  flat_mem(s)[0x0601] = 0x03u;
  flat_mem(s)[0x03C000] = 0x6Du;
  g1_step(s);
  CHECK(s->trace_count == 6u && s->clock == 48u);
  G1C(s, 2, 0x0005FF, 0x71);
  G1C(s, 3, 0x000600, 0x71);
  G1C(s, 4, 0x000601, 0x71);
  G1C(s, 5, 0x03C000, 0x71);
  CHECK(s->c == 0xAB6Du && s->p == 0x34u && s->pc == 0x3002u);
  free(s);
}

static void case_cpu_hand_dp_nowrap_long_y(void) {
  /* LDA [$FF],Y, E = 1, D = $0700, Y = $30: pointer bytes at $07FF = $F0, $0800 = $20, $0801 = $04 -> $04:20F0; plus
   * Y = $04:2120 (a long pointer plus index has no internal cycle in group 14), data $81. 6 cycles x 8 = 48 clocks.
   * A -> $AB81; N = 1: P $34 -> $B4. */
  static const uint8_t code[2] = {0xB7u, 0xFFu};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x34u, 1u, 0x01FDu, 0u, 0x30u, 0x00u, 0x0700u);
  flat_mem(s)[0x07FF] = 0xF0u;
  flat_mem(s)[0x0800] = 0x20u;
  flat_mem(s)[0x0801] = 0x04u;
  flat_mem(s)[0x042120] = 0x81u;
  g1_step(s);
  CHECK(s->trace_count == 6u && s->clock == 48u);
  G1C(s, 2, 0x0007FF, 0x71);
  G1C(s, 3, 0x000800, 0x71);
  G1C(s, 4, 0x000801, 0x71);
  G1C(s, 5, 0x042120, 0x71);
  CHECK(s->c == 0xAB81u && s->p == 0xB4u && s->pc == 0x3002u);
  free(s);
}

static void case_cpu_hand_dp_x_page_wrap(void) {
  /* LDA $F0,X with E = 1, X = $20. D = $0600 (DL = 0): the offset sum $F0 + $20 = $110 wraps inside the page to $10,
   * address $0610 = $31 (decoy $0710 = $99); cycles opcode, offset, internal at PC+1, data = 4: three accesses x 8 +
   * one internal cycle x 6 = 30 clocks. A -> $AB31. */
  static const uint8_t code[2] = {0xB5u, 0xF0u};
  superfriendo_core_sys *s = g1_new(code, 2u, 0x34u, 1u, 0x01FDu, 0x20u, 0u, 0x00u, 0x0600u);
  flat_mem(s)[0x0610] = 0x31u;
  flat_mem(s)[0x0710] = 0x99u;
  g1_step(s);
  CHECK(s->trace_count == 4u && s->clock == 30u);
  G1C(s, 2, 0x003001, 0x70);
  G1C(s, 3, 0x000610, 0x71);
  CHECK(s->c == 0xAB31u && s->pc == 0x3002u);
  free(s);
  /* D = $0601 (DL = 1): the full 16-bit sum $0601 + $F0 + $20 = $0711 is used (data $42) and the DL internal cycle
   * is added: 5 cycles, three accesses (opcode, offset, data) x 8 + two internal x 6 = 36 clocks. */
  s = g1_new(code, 2u, 0x34u, 1u, 0x01FDu, 0x20u, 0u, 0x00u, 0x0601u);
  flat_mem(s)[0x0711] = 0x42u;
  flat_mem(s)[0x0611] = 0x99u;
  g1_step(s);
  CHECK(s->trace_count == 5u && s->clock == 36u);
  G1C(s, 2, 0x003001, 0x70);
  G1C(s, 3, 0x003001, 0x70);
  G1C(s, 4, 0x000711, 0x71);
  CHECK(s->c == 0xAB42u && s->pc == 0x3002u);
  free(s);
}

static void case_cpu_hand_abs_x_bank_carry(void) {
  /* LDA $FFF0,X, native, M = 1, X = 0 (X is 16 bit), X = $0020, DBR = $FF: $FF:FFF0 + $20 = $1000010 modulo 2^24 =
   * $00:0010 (absolute data wraps at 24 bits; decoy $FF:0010 = $99), data $5E. Cycles: opcode, low, high, indexing
   * internal (X = 0, always) at the uncorrected address $FF:FF10 (high byte $FF, low ($F0 + $20) AND $FF = $10), data =
   * 5: 4 x 8 + 6 = 38 clocks. Pin byte: m only = $20. A -> $AB5E. */
  static const uint8_t code[3] = {0xBDu, 0xF0u, 0xFFu};
  superfriendo_core_sys *s = g1_new(code, 3u, 0x20u, 0u, 0x1FFFu, 0x0020u, 0u, 0xFFu, 0u);
  flat_mem(s)[0x000010] = 0x5Eu;
  flat_mem(s)[0xFF0010] = 0x99u;
  g1_step(s);
  CHECK(s->trace_count == 5u && s->clock == 38u);
  G1C(s, 0, 0x003000, 0x23);
  G1C(s, 1, 0x003001, 0x22);
  G1C(s, 2, 0x003002, 0x22);
  G1C(s, 3, 0xFFFF10, 0x20);
  G1C(s, 4, 0x000010, 0x21);
  CHECK(s->c == 0xAB5Eu && s->pc == 0x3003u);
  free(s);
}

static void case_cpu_hand_index_io_cycle(void) {
  static const uint8_t lda_a[3] = {0xBDu, 0x00u, 0x20u};
  static const uint8_t lda_b[3] = {0xBDu, 0x90u, 0x20u};
  static const uint8_t sta_a[3] = {0x9Du, 0x00u, 0x20u};
  superfriendo_core_sys *s;
  /* (a) LDA $2000,X with E = 1, X = $10: no page crossing, X is 8 bit, so no indexing cycle: 4 accesses = 32 clocks;
   * data at $2010 = $66. */
  s = g1_new(lda_a, 3u, 0x34u, 1u, 0x01FDu, 0x10u, 0u, 0x00u, 0u);
  flat_mem(s)[0x2010] = 0x66u;
  g1_step(s);
  CHECK(s->trace_count == 4u && s->clock == 32u);
  G1C(s, 1, 0x003001, 0x72); /* the operand low byte is fetched at PC+1 before the high byte at PC+2 */
  G1C(s, 2, 0x003002, 0x72);
  G1C(s, 3, 0x002010, 0x71);
  CHECK(s->c == 0xAB66u);
  free(s);
  /* (b) LDA $2090,X with X = $80: $2090 + $80 = $2110 crosses a page: one internal cycle at the uncorrected
   * address $20:(($90 + $80) AND $FF) = $2010, then data at $2110 = $77: 5 cycles, 4 x 8 + 6 = 38 clocks. */
  s = g1_new(lda_b, 3u, 0x34u, 1u, 0x01FDu, 0x80u, 0u, 0x00u, 0u);
  flat_mem(s)[0x2110] = 0x77u;
  flat_mem(s)[0x2010] = 0x99u;
  g1_step(s);
  CHECK(s->trace_count == 5u && s->clock == 38u);
  G1C(s, 1, 0x003001, 0x72);
  G1C(s, 2, 0x003002, 0x72);
  G1C(s, 3, 0x002010, 0x70);
  G1C(s, 4, 0x002110, 0x71);
  CHECK(s->c == 0xAB77u);
  free(s);
  /* (c) native, M = 1, X = 0 (16-bit index), X = $0001: no crossing but the cycle is present (X = 0): internal at
   * $2001 then data at $2001 = $55: 5 cycles, 38 clocks. */
  s = g1_new(lda_a, 3u, 0x20u, 0u, 0x1FFFu, 0x0001u, 0u, 0x00u, 0u);
  flat_mem(s)[0x2001] = 0x55u;
  g1_step(s);
  CHECK(s->trace_count == 5u && s->clock == 38u);
  G1C(s, 1, 0x003001, 0x22);
  G1C(s, 2, 0x003002, 0x22);
  G1C(s, 3, 0x002001, 0x20);
  G1C(s, 4, 0x002001, 0x21);
  CHECK(s->c == 0xAB55u);
  free(s);
  /* (d) STA $2000,X with E = 1, X = $01 (no crossing): a write always has the indexing cycle: internal at $2001, then
   * the write of A low = $CD to $2001 (pin byte $79 = e m x d write): 5 cycles, 38 clocks. */
  s = g1_new(sta_a, 3u, 0x34u, 1u, 0x01FDu, 0x01u, 0u, 0x00u, 0u);
  g1_step(s);
  CHECK(s->trace_count == 5u && s->clock == 38u);
  G1C(s, 1, 0x003001, 0x72);
  G1C(s, 2, 0x003002, 0x72);
  G1C(s, 3, 0x002001, 0x70);
  G1C(s, 4, 0x002001, 0x79);
  CHECK(flat_mem(s)[0x2001] == 0xCDu && s->c == 0xABCDu);
  free(s);
}

static void case_cpu_hand_dl_extra_cycle(void) {
  static const uint8_t lda_d[2] = {0xA5u, 0x10u};
  static const uint8_t lda_d16[2] = {0xA5u, 0xFFu};
  superfriendo_core_sys *s;
  /* LDA $10, native M = 1, D = $0200: 3 accesses = 24 clocks, data at $0210 = $42. */
  s = g1_new(lda_d, 2u, 0x20u, 0u, 0x1FFFu, 0u, 0u, 0x00u, 0x0200u);
  flat_mem(s)[0x0210] = 0x42u;
  g1_step(s);
  CHECK(s->trace_count == 3u && s->clock == 24u);
  CHECK(s->c == 0xAB42u);
  free(s);
  /* D = $0201 (DL = 1): one more internal cycle at PC+1 ($3001), 2 accesses before + 1 internal + data: 8 + 8 + 6 + 8
   * = 30 clocks; data at $0201 + $10 = $0211 = $43. */
  s = g1_new(lda_d, 2u, 0x20u, 0u, 0x1FFFu, 0u, 0u, 0x00u, 0x0201u);
  flat_mem(s)[0x0211] = 0x43u;
  g1_step(s);
  CHECK(s->trace_count == 4u && s->clock == 30u);
  G1C(s, 2, 0x003001, 0x20);
  G1C(s, 3, 0x000211, 0x21);
  CHECK(s->c == 0xAB43u);
  free(s);
  /* LDA $FF with M = 0 (16-bit), D = $0200: low byte at $02FF = $34, high byte at $0300 = $12 (native: no page wrap):
   * A = $1234, 4 accesses = 32 clocks, N = 0, Z = 0. */
  s = g1_new(lda_d16, 2u, 0x00u, 0u, 0x1FFFu, 0u, 0u, 0x00u, 0x0200u);
  flat_mem(s)[0x02FF] = 0x34u;
  flat_mem(s)[0x0300] = 0x12u;
  g1_step(s);
  CHECK(s->trace_count == 4u && s->clock == 32u);
  G1C(s, 2, 0x0002FF, 0x01);
  G1C(s, 3, 0x000300, 0x01);
  CHECK(s->c == 0x1234u && s->p == 0x00u);
  free(s);
}

static void case_cpu_hand_txs_emulation(void) {
  static const uint8_t txs[1] = {0x9Au};
  static const uint8_t tcs[1] = {0x1Bu};
  superfriendo_core_sys *s;
  /* TXS, E = 1, X = $00: only the low byte of S is written and the high byte stays $01: S = $0100 (not $0000); no flag
   * is touched (P $34 would become $36 if Z were set from X = 0). 2 cycles, PC + 1. */
  s = g1_new(txs, 1u, 0x34u, 1u, 0x01FDu, 0x00u, 0u, 0x00u, 0u);
  g1_step(s);
  CHECK(s->s == 0x0100u && s->p == 0x34u && s->trace_count == 2u && s->pc == 0x3001u);
  free(s);
  /* TXS, native M = X = 0, X = $1234: S = $1234 whole, P unchanged. */
  s = g1_new(txs, 1u, 0x00u, 0u, 0x1FFFu, 0x1234u, 0u, 0x00u, 0u);
  g1_step(s);
  CHECK(s->s == 0x1234u && s->p == 0x00u);
  free(s);
  /* TXS, native X = 1, X = $80: the index high byte is 0, so S = $0080; N unchanged (P $10 stays). */
  s = g1_new(txs, 1u, 0x10u, 0u, 0x1FFFu, 0x80u, 0u, 0x00u, 0u);
  g1_step(s);
  CHECK(s->s == 0x0080u && s->p == 0x10u);
  free(s);
  /* TCS, E = 1, C = $ABCD: SL = $CD, S = $01CD; native M = 1, C = $ABCD: all 16 bits, S = $ABCD (TCS ignores M). */
  s = g1_new(tcs, 1u, 0x34u, 1u, 0x01FDu, 0u, 0u, 0x00u, 0u);
  g1_step(s);
  CHECK(s->s == 0x01CDu && s->p == 0x34u);
  free(s);
  s = g1_new(tcs, 1u, 0x20u, 0u, 0x1FFFu, 0u, 0u, 0x00u, 0u);
  g1_step(s);
  CHECK(s->s == 0xABCDu && s->p == 0x20u);
  free(s);
}

static void case_cpu_hand_tcd_16bit(void) {
  static const uint8_t tcd[1] = {0x5Bu};
  static const uint8_t tdc[1] = {0x7Bu};
  static const uint8_t tsc[1] = {0x3Bu};
  superfriendo_core_sys *s;
  /* TCD with M = 1 still moves all 16 bits: C = $ABCD -> D = $ABCD; N is bit 15 of the 16-bit result = 1, Z = 0:
   * P $20 -> $A0 (an 8-bit reading of $CD would also give N = 1, so the Z test below separates the widths). */
  s = g1_new(tcd, 1u, 0x20u, 0u, 0x1FFFu, 0u, 0u, 0x00u, 0x0200u);
  s->c = 0xAB00u;
  g1_step(s);
  CHECK(s->d == 0xAB00u && s->p == 0xA0u); /* low byte 0, 16-bit result nonzero: Z stays 0 */
  free(s);
  /* TDC with M = 1, D = $0000: C = $0000 whole (the high byte is overwritten), Z = 1, N = 0: P $20 -> $22. */
  s = g1_new(tdc, 1u, 0x20u, 0u, 0x1FFFu, 0u, 0u, 0x00u, 0x0000u);
  g1_step(s);
  CHECK(s->c == 0x0000u && s->p == 0x22u);
  free(s);
  /* TSC, native M = 1, S = $1FFE: C = $1FFE (16 bit); N = 0, Z = 0. In emulation mode S = $01FE gives C = $01FE. */
  s = g1_new(tsc, 1u, 0x20u, 0u, 0x1FFEu, 0u, 0u, 0x00u, 0u);
  g1_step(s);
  CHECK(s->c == 0x1FFEu && s->p == 0x20u);
  free(s);
  s = g1_new(tsc, 1u, 0x34u, 1u, 0x01FEu, 0u, 0u, 0x00u, 0u);
  g1_step(s);
  CHECK(s->c == 0x01FEu && s->p == 0x34u);
  free(s);
}

static void case_cpu_hand_x1_transfer_zero_high(void) {
  static const uint8_t tax[1] = {0xAAu};
  static const uint8_t tay[1] = {0xA8u};
  static const uint8_t txa[1] = {0x8Au};
  static const uint8_t tsx[1] = {0xBAu};
  static const uint8_t txy[1] = {0x9Bu};
  superfriendo_core_sys *s;
  /* native X = 1 (P $10, M = 0): TAX takes only the low byte of C ($AB80 -> $80), N from bit 7 = 1, Z = 0 */
  s = g1_new(tax, 1u, 0x10u, 0u, 0x1FFFu, 0x34u, 0u, 0x00u, 0u);
  s->c = 0xAB80u;
  g1_step(s);
  CHECK(s->x == 0x0080u && s->p == 0x90u);
  free(s);
  /* TAY with C = $1200 -> Y = $00 (not $1200), Z = 1: P $10 -> $12 */
  s = g1_new(tay, 1u, 0x10u, 0u, 0x1FFFu, 0u, 0x56u, 0x00u, 0u);
  s->c = 0x1200u;
  g1_step(s);
  CHECK(s->y == 0x0000u && s->p == 0x12u);
  free(s);
  /* TXA with M = 0 and X = 1: C = $009A (the index register has a zero high byte; C is 16 bit), N = bit 15 = 0, Z = 0 */
  s = g1_new(txa, 1u, 0x10u, 0u, 0x1FFFu, 0x9Au, 0u, 0x00u, 0u);
  s->c = 0xFFFFu;
  g1_step(s);
  CHECK(s->c == 0x009Au && s->p == 0x10u);
  free(s);
  /* TSX with X = 1, S = $1F85: X = $85 (low byte), N = 1: P $10 -> $90 */
  s = g1_new(tsx, 1u, 0x10u, 0u, 0x1F85u, 0u, 0u, 0x00u, 0u);
  g1_step(s);
  CHECK(s->x == 0x0085u && s->p == 0x90u);
  free(s);
  /* TXY with X = 1, X = $7F: Y = $7F */
  s = g1_new(txy, 1u, 0x10u, 0u, 0x1FFFu, 0x7Fu, 0u, 0x00u, 0u);
  g1_step(s);
  CHECK(s->y == 0x007Fu && s->p == 0x10u);
  free(s);
  /* contrast, X = 0 (P $00): TAX moves all 16 bits and N is bit 15: $AB80 -> N = 1; $0080 -> X = $0080, N = 0 */
  s = g1_new(tax, 1u, 0x00u, 0u, 0x1FFFu, 0u, 0u, 0x00u, 0u);
  s->c = 0xAB80u;
  g1_step(s);
  CHECK(s->x == 0xAB80u && s->p == 0x80u);
  free(s);
  s = g1_new(tax, 1u, 0x00u, 0u, 0x1FFFu, 0u, 0u, 0x00u, 0u);
  s->c = 0x0080u;
  g1_step(s);
  CHECK(s->x == 0x0080u && s->p == 0x00u);
  free(s);
}

/* The latch after the operand fetch is the last bus value, so a read of an unmapped CPU-bus area returns the high byte
 * of the operand address just fetched (the CPU-level form of the area C rule, docs/cpu/design.md; unmapped $2200-$3FFF
 * and $4000-$41FF read undriven, tests/bus/unmapped.expect). The program runs from WRAM ($7E:1000, a fast-slow
 * 8-clock row) and loads from bank 0. Costs: three accesses of 8 = 24, plus the data access: $3000 is in the 6-clock
 * row (total 30), $4100 in the 12-clock row (total 36). */
static void bus_open_bus_run(uint32_t addr, uint32_t want_a_low, uint32_t want_clocks) {
  superfriendo_core_sys *s = new_powered(0x0123456789abcdefull);
  uint64_t t0;
  uint32_t mark;
  s->wram[0x1000] = 0xADu; /* LDA absolute */
  s->wram[0x1001] = (uint8_t)(addr & 0xFFu);
  s->wram[0x1002] = (uint8_t)((addr >> 8) & 0xFFu);
  CHECK(superfriendo_core_debug_set_regs(s, 0x1000u, 0x01FDu, 0x34u, 0x1100u, 0u, 0u, 0x00u, 0u, 0x7Eu, 1u) == 0u);
  t0 = s->clock;
  mark = (uint32_t)s->trace_count;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK((uint32_t)(s->trace_count - mark) == 4u);
  CHECK(s->clock - t0 == (uint64_t)want_clocks);
  CHECK((s->c & 0xFFu) == want_a_low && (s->c >> 8) == 0x11u);
  /* the data cycle (the fourth record) drives no bits (bits 16-23 of w1 are the driven mask) */
  CHECK(((s->trace[(mark + 3u) & (SUPERFRIENDO_TRACE_RECORDS - 1u)].w1 >> 16) & 0xFFu) == 0u);
  CHECK((s->trace[(mark + 3u) & (SUPERFRIENDO_TRACE_RECORDS - 1u)].w0 & 0xFFFFFFu) == addr);
  free(s);
}

static void case_bus_cpu_open_bus_lda(void) {
  bus_open_bus_run(0x3000u, 0x30u, 30u); /* A low = $30: the high operand byte, still on the bus */
  bus_open_bus_run(0x4100u, 0x41u, 36u);
}

/* ---- scheduler tracer cases (plan 02-05; D-11, D-13..D-17) ---- */

static superfriendo_core_sys *sched_new(const uint8_t *code, uint32_t n) {
  superfriendo_core_sys *s = new_sys();
  uint32_t i;
  superfriendo_core_sys_power_on(s, 0x0123456789abcdefull);
  for (i = 0u; i < n; i++) s->wram[0x0100u + i] = code[i];
  CHECK(superfriendo_core_debug_set_regs(s, 0x0100u, 0x01FDu, 0x34u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  return s;
}

static void sched_three_nops(superfriendo_core_sys *s) {
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
}

static void case_sched_stall_baseline(void) {
  static const uint8_t code[3] = {0xEAu, 0xEAu, 0xEAu};
  static const uint32_t addr[6] = {0x000100u, 0x000101u, 0x000101u, 0x000102u, 0x000102u, 0x000103u};
  superfriendo_core_sys *s = sched_new(code, 3u);
  uint32_t i;
  sched_three_nops(s);
  CHECK(s->clock == 42u && s->stall_total == 0u && s->trace_count == 6u);
  for (i = 0u; i < 6u; i++) CHECK((s->trace[i].w0 & 0xFFFFFFu) == addr[i]);
  CHECK(s->trace[1].cost == 6u && s->trace[3].cost == 6u && s->trace[5].cost == 6u);
  free(s);
}

static void case_sched_stall_a(void) {
  static const uint8_t code[3] = {0xEAu, 0xEAu, 0xEAu};
  superfriendo_core_sys *base = sched_new(code, 3u);
  superfriendo_core_sys *held = sched_new(code, 3u);
  uint32_t i;
  sched_three_nops(base);
  superfriendo_core_bus_hold(held, SUPERFRIENDO_HOLD_EXT0, 100u);
  sched_three_nops(held);
  CHECK(base->clock == 42u && held->clock == 142u && held->stall_total == 100u);
  CHECK(held->trace[0].t_start == 100u);
  for (i = 0u; i < 6u; i++) {
    CHECK(base->trace[i].w0 == held->trace[i].w0);
    CHECK(base->trace[i].w1 == held->trace[i].w1);
  }
  free(base);
  free(held);
}

static void case_sched_stall_b(void) {
  static const uint8_t code[3] = {0xEAu, 0xEAu, 0xEAu};
  superfriendo_core_sys *s = sched_new(code, 3u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->clock == 14u);
  superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_EXT0, 64u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->trace[2].t_start == 64u && s->trace[2].stall == 50u);
  CHECK(s->clock == 78u && s->stall_total == 50u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->clock == 92u);
  free(s);
}

static void case_sched_stall_c(void) {
  static const uint8_t code[3] = {0xEAu, 0xEAu, 0xEAu};
  superfriendo_core_sys *s = sched_new(code, 3u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_EXT0, 10u); /* elapsed clock 14 is already beyond the requested hold */
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->clock == 42u && s->stall_total == 0u);
  free(s);
}

static void case_bus_stall_width(void) {
  superfriendo_core_sys *s = new_sys();
  CHECK(superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_EXT0, (uint64_t)UINT32_MAX + 1u) == SUPERFRIENDO_REQUEST_REFUSED);
  CHECK(s->hold_until == 0u && s->hold_owner == SUPERFRIENDO_HOLD_NONE);
  CHECK(s->fault == 0u);
  CHECK(superfriendo_core_debug_arm_stall(s, 0u, (uint64_t)UINT32_MAX + 1u) == SUPERFRIENDO_REQUEST_REFUSED);
  CHECK(s->inj_ordinal == 0u && s->inj_len == 0u);
  CHECK(superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_EXT0, (uint64_t)UINT32_MAX) == SUPERFRIENDO_REQUEST_OK);
  CHECK(s->hold_until == (uint64_t)UINT32_MAX && s->hold_owner == SUPERFRIENDO_HOLD_EXT0);
  superfriendo_core_bus_idle(s, SUPERFRIENDO_BUS_NO_ADDR);
  CHECK(s->clock == (uint64_t)UINT32_MAX + 6u);
  CHECK(s->stall_total == (uint64_t)UINT32_MAX);
  CHECK(s->trace_count == 1u && s->trace[0].stall == UINT32_MAX);
  CHECK(s->fault == 0u);
  free(s);
}

static void case_bus_clock_refusal(void) {
  superfriendo_core_sys *s = new_sys();
  uint64_t clock;
  uint64_t accesses;
  uint64_t stall_total;
  uint64_t trace_count;
  uint64_t trace_fold;
  s->clock = UINT64_MAX - 3u;
  s->wram[0] = 0xA5u;
  clock = s->clock;
  accesses = s->accesses;
  stall_total = s->stall_total;
  trace_count = s->trace_count;
  trace_fold = s->trace_fold;
  superfriendo_core_bus_write(s, 0u, 0x5Au, SUPERFRIENDO_PIN_VDA);
  CHECK(s->fault != 0u);
  CHECK(s->fault == SUPERFRIENDO_FAULT_TIME_RANGE && s->fault_stage == SUPERFRIENDO_FAULT_STAGE_SCHED);
  CHECK(s->fault_clock == clock && s->fault_opcode == 0u);
  CHECK(s->clock == clock && s->accesses == accesses && s->stall_total == stall_total);
  CHECK(s->hold_until == 0u && s->hold_owner == SUPERFRIENDO_HOLD_NONE);
  CHECK(s->wram[0] == 0xA5u && s->latch_cpu == 0u);
  CHECK(s->trace_count == trace_count && s->trace_fold == trace_fold);
  CHECK(superfriendo_core_sys_run(s, SUPERFRIENDO_RUN_TARGET_MAX) == SUPERFRIENDO_RUN_FAULT);
  free(s);
}

static void case_sched_inject_mid_instruction(void) {
  static const uint8_t code[3] = {0xEAu, 0xEAu, 0xEAu};
  superfriendo_core_sys *s = sched_new(code, 3u);
  superfriendo_core_debug_arm_stall(s, 1u, 10u); /* access ordinal 1 is NOP's second, internal cycle */
  sched_three_nops(s);
  CHECK(s->trace[1].t_start == 18u && s->trace[1].stall == 10u);
  CHECK(s->clock == 52u && s->stall_total == 10u && s->inj_len == 0u);
  free(s);
}

static void case_sched_inject_time_refusal(void) {
  superfriendo_core_sys *s = new_sys();
  uint64_t clock;
  uint64_t accesses;
  uint64_t stall_total;
  uint64_t trace_count;
  uint64_t trace_fold;
  CHECK(superfriendo_core_debug_arm_stall(s, 0u, 8u) == SUPERFRIENDO_REQUEST_OK);
  s->clock = UINT64_MAX - 3u;
  clock = s->clock;
  accesses = s->accesses;
  stall_total = s->stall_total;
  trace_count = s->trace_count;
  trace_fold = s->trace_fold;
  superfriendo_core_bus_idle(s, SUPERFRIENDO_BUS_NO_ADDR);
  CHECK(s->fault != 0u);
  CHECK(s->fault == SUPERFRIENDO_FAULT_TIME_RANGE && s->fault_stage == SUPERFRIENDO_FAULT_STAGE_SCHED);
  CHECK(s->fault_clock == clock && s->fault_opcode == 0u);
  CHECK(s->clock == clock && s->accesses == accesses && s->stall_total == stall_total);
  CHECK(s->hold_until == 0u && s->hold_owner == SUPERFRIENDO_HOLD_NONE && s->inj_len == 8u);
  CHECK(s->trace_count == trace_count && s->trace_fold == trace_fold);
  free(s);
}

static void case_sched_wai_idle(void) {
  static const uint8_t code[2] = {0xCBu, 0xEAu};
  superfriendo_core_sys *s = sched_new(code, 2u);
  uint64_t mark;
  uint32_t i;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->halt == SUPERFRIENDO_HALT_WAI && s->clock == 20u && s->pc == 0x0101u);
  mark = s->trace_count;
  CHECK(superfriendo_core_sys_run(s, s->clock + 60u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->halt == SUPERFRIENDO_HALT_WAI && s->trace_count - mark == 10u && s->clock == 80u);
  for (i = (uint32_t)mark; i < s->trace_count; i++) {
    CHECK(s->trace[i].cost == 6u && s->trace[i].w1 == 0u);
    CHECK((s->trace[i].w0 & 0xFFFFFFu) == 0xFFFFFFu);
  }
  free(s);
}

static void case_sched_hold_during_wai(void) {
  static const uint8_t code[2] = {0xCBu, 0xEAu};
  superfriendo_core_sys *s = sched_new(code, 2u);
  uint64_t target;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  target = s->clock + 60u;
  superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_EXT0, s->clock + 50u);
  CHECK(superfriendo_core_sys_run(s, target) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->trace_count == 5u && s->trace[3].stall == 50u);
  free(s);
}

static void case_sched_wai_wake_i1(void) {
  static const uint8_t code[2] = {0xCBu, 0xEAu};
  superfriendo_core_sys *s = sched_new(code, 2u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  superfriendo_core_sched_irq(s, s->clock);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->halt == SUPERFRIENDO_HALT_RUN && s->pc == 0x0102u && s->fault == 0u);
  free(s);
}

static void case_sched_stp_halt(void) {
  static const uint8_t code[1] = {0xDBu};
  superfriendo_core_sys *s = sched_new(code, 1u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(s->halt == SUPERFRIENDO_HALT_STP && s->clock == 20u && s->trace_count == 3u);
  CHECK(superfriendo_core_sys_run(s, 1000u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == 1000u && s->trace_count == 3u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_HALTED);
  free(s);
}

static void case_sched_time_guard(void) {
  static const uint8_t code[1] = {0xDBu};
  superfriendo_core_sys *s = sched_new(code, 1u);
  uint8_t *before = (uint8_t *)malloc(SUPERFRIENDO_SYS_STATE_BYTES);
  uint8_t *after = (uint8_t *)malloc(SUPERFRIENDO_SYS_STATE_BYTES);
  if (before == NULL || after == NULL) case_failf("allocation failed");
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(superfriendo_core_sys_write_state(s, before, SUPERFRIENDO_SYS_STATE_BYTES) == SUPERFRIENDO_SYS_STATE_BYTES);
  CHECK(superfriendo_core_sys_run(s, ((uint64_t)1u << 62) + 1u) == SUPERFRIENDO_RUN_REFUSED);
  CHECK(superfriendo_core_sys_write_state(s, after, SUPERFRIENDO_SYS_STATE_BYTES) == SUPERFRIENDO_SYS_STATE_BYTES);
  CHECK(memcmp(before, after, SUPERFRIENDO_SYS_STATE_BYTES) == 0);
  free(before);
  free(after);
  free(s);
}

static superfriendo_core_sys *sched_equiv_new(const uint8_t *code, uint32_t n, uint32_t with_probe) {
  superfriendo_core_sys *s = new_sys();
  uint32_t i;
  superfriendo_core_sys_power_on(s, 0x0123456789abcdefull);
  for (i = 0u; i < n; i++) s->wram[0x0200u + i] = code[i];
  CHECK(superfriendo_core_debug_set_regs(s, 0x0200u, 0x01FDu, 0x34u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  if (with_probe != 0u) superfriendo_core_debug_enable_probe(s, 0x005F00u);
  return s;
}

static void sched_run_chunks(superfriendo_core_sys *s, uint32_t chunk) {
  uint64_t target = 0u;
  if (chunk == 0u) {
    CHECK(superfriendo_core_sys_run(s, 20000u) == SUPERFRIENDO_RUN_TARGET);
    return;
  }
  while (target < 20000u) {
    if (20000u - target < (uint64_t)chunk) target = 20000u;
    else target += (uint64_t)chunk;
    CHECK(superfriendo_core_sys_run(s, target) == SUPERFRIENDO_RUN_TARGET);
  }
}

static void case_sched_equivalence(uint32_t which) {
  static const uint8_t p1[] = {0xC2u, 0x10u, 0xE2u, 0x30u, 0xA9u, 0x42u, 0x8Du, 0x00u, 0x03u,
                               0xA2u, 0x01u, 0xAAu, 0xE8u, 0x8Au, 0x8Du, 0x01u, 0x03u, 0xDBu};
  static const uint8_t p2[] = {0xADu, 0x00u, 0x5Fu, 0x8Du, 0x00u, 0x03u, 0xADu, 0x01u, 0x5Fu, 0x8Du, 0x01u,
                               0x03u, 0xA9u, 0x05u, 0x8Du, 0x00u, 0x5Fu, 0xEAu, 0xEAu, 0xEAu, 0xADu, 0x00u,
                               0x5Fu, 0x8Du, 0x02u, 0x03u, 0xDBu};
  static const uint32_t chunks[4] = {0u, 1u, 7u, 1364u};
  static const char *chunk_names[4] = {"whole", "1", "7", "1364"};
  const uint8_t *code = which == 2u ? p2 : p1;
  uint32_t n = which == 2u ? (uint32_t)sizeof p2 : (uint32_t)sizeof p1;
  uint8_t *reference = (uint8_t *)malloc(SUPERFRIENDO_SYS_STATE_BYTES);
  uint8_t *state = (uint8_t *)malloc(SUPERFRIENDO_SYS_STATE_BYTES);
  uint8_t reference_digest[32];
  uint8_t digest[32];
  uint64_t reference_trace_count = 0u;
  uint64_t reference_trace_fold = 0u;
  uint32_t have_reference = 0u;
  uint32_t policy;
  uint32_t c;
  if (reference == NULL || state == NULL) case_failf("allocation failed");
  for (policy = 0u; policy <= 1u; policy++) {
    for (c = 0u; c < 4u; c++) {
      superfriendo_core_sys *s = sched_equiv_new(code, n, which == 2u ? 1u : 0u);
      char hex[65];
      CHECK(superfriendo_core_debug_set_sync_policy(s, policy) == 0u);
      if (which == 3u) {
        CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
        CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
        superfriendo_core_debug_arm_stall(s, s->accesses + 1u, 25u);
      }
      sched_run_chunks(s, chunks[c]);
      CHECK(s->clock == 20000u);
      CHECK(superfriendo_core_sys_write_state(s, state, SUPERFRIENDO_SYS_STATE_BYTES) == SUPERFRIENDO_SYS_STATE_BYTES);
      sha256_oneshot(state, SUPERFRIENDO_SYS_STATE_BYTES, digest);
      sha256_hex(digest, hex);
      if (have_reference == 0u) {
        memcpy(reference, state, SUPERFRIENDO_SYS_STATE_BYTES);
        memcpy(reference_digest, digest, 32u);
        reference_trace_count = s->trace_count;
        reference_trace_fold = s->trace_fold;
        have_reference = 1u;
      } else {
        CHECK(memcmp(reference, state, SUPERFRIENDO_SYS_STATE_BYTES) == 0);
        CHECK(memcmp(reference_digest, digest, 32u) == 0);
        CHECK(reference_trace_count == s->trace_count && reference_trace_fold == s->trace_fold);
      }
      printf("RUN case=sched.equiv-p%u sync_policy=%s chunk=%s clock=%llu trace_count=%llu sha256=%s\n", (unsigned)which,
             policy == 0u ? "lazy" : "eager_access", chunk_names[c], (unsigned long long)s->clock,
             (unsigned long long)s->trace_count, hex);
      free(s);
    }
  }
  free(reference);
  free(state);
}

static void case_sched_equiv_p1(void) { case_sched_equivalence(1u); }
static void case_sched_equiv_p2(void) { case_sched_equivalence(2u); }
static void case_sched_equiv_p3(void) { case_sched_equivalence(3u); }

static void case_sched_settle_end_of_run(void) {
  static const uint8_t code[1] = {0xDBu};
  superfriendo_core_sys *s = sched_equiv_new(code, 1u, 1u);
  CHECK(superfriendo_core_debug_set_sync_policy(s, 0u) == 0u);
  CHECK(superfriendo_core_sys_run(s, 100u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->probe_clock + (uint64_t)s->probe_div * 8u > s->clock);
  free(s);
}

static void case_sched_policy_refused_after_run(void) {
  static const uint8_t code[1] = {0xEAu};
  superfriendo_core_sys *s = sched_new(code, 1u);
  CHECK(superfriendo_core_debug_set_sync_policy(s, 2u) == 1u && s->sync_policy == 0u);
  CHECK(superfriendo_core_debug_set_sync_policy(s, 1u) == 0u && s->sync_policy == 1u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK(superfriendo_core_debug_set_sync_policy(s, 0u) == 1u && s->sync_policy == 1u);
  free(s);
}

static void case_sched_poll_sample(void) {
  static const uint8_t code[2] = {0xEAu, 0xEAu};
  superfriendo_core_sys *s = sched_new(code, 2u);
  uint64_t mark;
  CHECK(superfriendo_core_debug_set_regs(s, 0x0100u, 0x01FDu, 0x30u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  superfriendo_core_sched_irq(s, s->poll_clock);
  mark = s->trace_count;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK((s->pend & SUPERFRIENDO_PEND_IRQ) == 0u && s->fault == 0u && s->trace_count == mark + 7u);
  free(s);
  s = sched_new(code, 2u);
  CHECK(superfriendo_core_debug_set_regs(s, 0x0100u, 0x01FDu, 0x30u, 0u, 0u, 0u, 0u, 0u, 0u, 1u) == 0u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  superfriendo_core_sched_irq(s, s->poll_clock + 1u);
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK((s->pend & SUPERFRIENDO_PEND_IRQ) == 0u && s->fault == 0u && s->pc == 0x0102u);
  mark = s->trace_count;
  CHECK(superfriendo_core_cpu_step(s) == SUPERFRIENDO_STEP_DONE);
  CHECK((s->pend & SUPERFRIENDO_PEND_IRQ) == 0u && s->fault == 0u && s->trace_count == mark + 7u);
  free(s);
}

static void s0_expect_guest(const char *name, uint32_t expected_verdict, uint32_t expected_failure_bits,
                            uint32_t expected_region) {
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image(name, &image_bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  superfriendo_core_sys *s;
  const char *refusal;
  uint32_t run_status;
  uint32_t version;
  uint32_t verdict;
  uint32_t failure_bits;
  uint64_t vblank_clock = 0u;
  uint64_t frame_clock = 0u;
  if (snes == NULL) case_failf("allocation failed for SNES envelope");
  CHECK(image_bytes == 32768u);
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, image, image_bytes);
  if (refusal != (const char *)0) case_failf("generated image refused: %s", refusal);
  s = &snes->state;
  CHECK(s->snes_enabled == 1u && snes->rom.bytes == image && snes->rom.byte_count == image_bytes);
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0A52u, 0u) == SUPERFRIENDO_SNES_INPUT_OK);
  if (expected_verdict == 0x600Du) {
    const uint64_t line_clocks = 1364u;
    const uint64_t field_clocks = 1364u * 262u;
    uint32_t start_line = (uint32_t)(s->phase0 / line_clocks);
    uint32_t lines_to_vblank = (224u + 262u - start_line) % 262u;
    if (lines_to_vblank == 0u) lines_to_vblank = 262u;
    vblank_clock = line_clocks - (s->phase0 % line_clocks) +
                    (uint64_t)(lines_to_vblank - 1u) * line_clocks;
    frame_clock = field_clocks - s->phase0;
    CHECK(vblank_clock < frame_clock && frame_clock < SUPERFRIENDO_RUN_TARGET_MAX - 100u);
    run_status = superfriendo_core_sys_run(s, vblank_clock);
    CHECK(run_status == SUPERFRIENDO_RUN_TARGET && s->fault == SUPERFRIENDO_FAULT_NONE);
    if (s->snes_line != 224u || s->snes_vblank != 1u || s->snes_frame_id != 0u)
      case_failf("after guest DMA yield expected vblank line=224/frame=0, got line=%u vblank=%u frame=%llu clock=%llu edge=%llu",
                 (unsigned)s->snes_line, (unsigned)s->snes_vblank, (unsigned long long)s->snes_frame_id,
                 (unsigned long long)s->clock, (unsigned long long)vblank_clock);
    printf("S0-SOURCE image=%s event=vblank-start line=224 expected_clock=%llu observed_clock=%llu frame_id=%llu vblank=%u\n",
           name, (unsigned long long)vblank_clock, (unsigned long long)s->clock,
           (unsigned long long)s->snes_frame_id, (unsigned)s->snes_vblank);
  }
  run_status = superfriendo_core_sys_run(s, 90000u);
  if (run_status != SUPERFRIENDO_RUN_TARGET || s->fault != SUPERFRIENDO_FAULT_NONE)
    case_failf("guest run status=%u fault=%u halt=%u clock=%llu pc=%04x pbr=%02x accesses=%llu",
               (unsigned)run_status, (unsigned)s->fault, (unsigned)s->halt, (unsigned long long)s->clock,
               (unsigned)s->pc, (unsigned)s->pbr, (unsigned long long)s->accesses);
  CHECK(s->accesses > 7u && s->trace_count == s->accesses);
  version = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F00u));
  verdict = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F01u)) |
            (SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F02u)) << 8);
  failure_bits = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F03u)) |
                 (SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F04u)) << 8);
  CHECK(version == 1u && verdict == expected_verdict && failure_bits == expected_failure_bits);
  printf("S0-GUEST image=%s seed=0123456789abcdef target=90000 clock=%llu accesses=%llu verdict=%04x failure_bits=%04x bounded-run=complete\n",
         name, (unsigned long long)s->clock, (unsigned long long)s->accesses, (unsigned)verdict, (unsigned)failure_bits);
  if (expected_verdict == 0x600Du) {
    run_status = superfriendo_core_sys_run(s, frame_clock + 100u);
    CHECK(run_status == SUPERFRIENDO_RUN_TARGET && s->fault == SUPERFRIENDO_FAULT_NONE);
    CHECK(s->snes_frame_id == 1u && s->snes_frame_clock == frame_clock && s->snes_frame_time == frame_clock);
    CHECK(s->clock >= frame_clock && s->clock - frame_clock <= 24u);
    printf("S0-SOURCE image=%s event=frame-wrap line=0 expected_clock=%llu observed_clock=%llu frame_id=%llu frame_time=%llu\n",
           name, (unsigned long long)frame_clock, (unsigned long long)s->clock,
           (unsigned long long)s->snes_frame_id, (unsigned long long)s->snes_frame_time);
  }
  /* The header region byte read back through LoROM: $C0:FFD9 -> file 0x7FD9. */
  CHECK(SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0xC0FFD9u)) == expected_region);
  free(snes);
  free(image);
}

static void case_s0_guest_pass(void) { s0_expect_guest("diag-s0-pass.sfc", 0x600Du, 0u, 1u); }
static void case_s0_guest_fail(void) { s0_expect_guest("diag-s0-fail.sfc", 0xDEADu, 1u, 1u); }
static void case_s0_guest_region_ntsc(void) { s0_expect_guest("diag-s0-region-0d.sfc", 0x600Du, 0u, 0x0Du); }
static void case_s0_guest_region_inferred(void) { s0_expect_guest("diag-s0-region-ff.sfc", 0x600Du, 0u, 0xFFu); }

/* The size-and-mapping guest proof (Phase 55, plan 55-02; SIZE-01, SIZE-02, SIZE-04). It runs the minimal generated guest
 * and reads its versioned WRAM report at $7E:1F00, then the two tag bytes through the bus at $21:8000 (index 0x108000)
 * and $61:8000 (index 0x308000 -> file 0x208000). It does not reuse s0_expect_guest (which asserts a 32768-byte image and
 * the S0 vblank/DMA path) and it must never be pointed at `s0-guest --expect pass` (D-08). The machine and image are
 * returned to the caller, which inspects rom.* and cart.admit.* and frees them; this helper frees neither. */
static void size_expect_guest(const char *name, uint32_t expected_verdict, uint32_t expected_failure_bits,
                              uint32_t tag_108000, uint32_t tag_208000, superfriendo_core_snes **out,
                              uint8_t **image_out) {
  uint32_t image_bytes = 0u;
  uint8_t *image = load_size_image(name, &image_bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  superfriendo_core_sys *s;
  const char *refusal;
  uint32_t run_status;
  uint32_t version;
  uint32_t verdict;
  uint32_t failure_bits;
  if (snes == NULL) case_failf("allocation failed for the size envelope");
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, image, image_bytes);
  if (refusal != (const char *)0) case_failf("generated size image %s refused: %s", name, refusal);
  s = &snes->state;
  run_status = superfriendo_core_sys_run(s, 90000u);
  if (run_status != SUPERFRIENDO_RUN_TARGET || s->fault != SUPERFRIENDO_FAULT_NONE)
    case_failf("size guest %s run status=%u fault=%u halt=%u clock=%llu pc=%04x pbr=%02x", name, (unsigned)run_status,
               (unsigned)s->fault, (unsigned)s->halt, (unsigned long long)s->clock, (unsigned)s->pc, (unsigned)s->pbr);
  version = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F00u));
  verdict = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F01u)) |
            (SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F02u)) << 8);
  failure_bits = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F03u)) |
                 (SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F04u)) << 8);
  CHECK(version == 1u && verdict == expected_verdict && failure_bits == expected_failure_bits);
  CHECK(SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x218000u)) == tag_108000); /* $21:8000 -> file 0x108000 */
  CHECK(SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x618000u)) == tag_208000); /* $61:8000 -> file 0x208000 */
  printf("SIZE-GUEST image=%s seed=0123456789abcdef target=90000 clock=%llu accesses=%llu verdict=%04x failure_bits=%04x bounded-run=complete\n",
         name, (unsigned long long)s->clock, (unsigned long long)s->accesses, (unsigned)verdict, (unsigned)failure_bits);
  *out = snes;
  *image_out = image;
}

static void s0_expect_loader_refusal(superfriendo_core_snes *snes, const uint8_t *before, const uint8_t *rom,
                                     uint32_t byte_count, const char *expected) {
  const char *actual = superfriendo_core_snes_validate(rom, byte_count);
  if (actual == (const char *)0 || strcmp(actual, expected) != 0)
    case_failf("validate expected %s, got %s", expected, actual == (const char *)0 ? "accepted" : actual);
  actual = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, rom, byte_count);
  if (actual == (const char *)0 || strcmp(actual, expected) != 0)
    case_failf("power_on expected %s, got %s", expected, actual == (const char *)0 ? "accepted" : actual);
  CHECK(memcmp(snes, before, sizeof(*snes)) == 0);
}

/* REGION-02: a zero-filled 32 KiB image never yields a declared region. The mode byte gate refuses it as
 * snes.header-missing before any region read, and the refused envelope stays byte-identical. */
static void case_s0_region_zero_header(void) {
  uint8_t *zero = (uint8_t *)calloc(1u, SUPERFRIENDO_SNES_ROM_MIN_BYTES);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  uint8_t *before = (uint8_t *)malloc(sizeof(superfriendo_core_snes));
  uint32_t i;
  CHECK(zero != NULL && snes != NULL && before != NULL);
  memset(snes, 0xA5, sizeof(*snes));
  memcpy(before, snes, sizeof(*snes));
  s0_expect_loader_refusal(snes, before, zero, SUPERFRIENDO_SNES_ROM_MIN_BYTES, "snes.header-missing");
  for (i = 0u; i < sizeof(*snes); i++) CHECK(((const uint8_t *)snes)[i] == 0xA5u);
  free(before);
  free(snes);
  free(zero);
}

static void case_s0_loader_refusals(void) {
  uint32_t pass_bytes = 0u;
  uint32_t copier_bytes = 0u;
  uint32_t nonpow2_bytes = 0u;
  uint32_t region_bytes = 0u;
  uint32_t i;
  uint8_t *pass = load_s0_image("diag-s0-pass.sfc", &pass_bytes);
  uint8_t *copier = load_s0_image("diag-s0-copier.sfc", &copier_bytes);
  uint8_t *nonpow2 = load_s0_image("diag-s0-nonpow2.sfc", &nonpow2_bytes);
  uint8_t *region = load_s0_image("diag-s0-region-ambiguous.sfc", &region_bytes);
  uint8_t *bad_reset = (uint8_t *)malloc(SUPERFRIENDO_SNES_ROM_MIN_BYTES);
  uint8_t *dual_header = (uint8_t *)calloc(1u, 65536u);
  uint8_t *over_cap = (uint8_t *)calloc(1u, SUPERFRIENDO_SNES_ROM_MAX_BYTES + 1u);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  uint8_t *before = (uint8_t *)malloc(sizeof(superfriendo_core_snes));
  CHECK(pass_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES && copier_bytes == pass_bytes + 512u);
  CHECK(nonpow2_bytes == pass_bytes + 1u && region_bytes == pass_bytes);
  CHECK(bad_reset != NULL && dual_header != NULL && over_cap != NULL && snes != NULL && before != NULL);
  memcpy(bad_reset, pass, pass_bytes);
  bad_reset[0x7FFCu] = 0xFFu;
  bad_reset[0x7FFDu] = 0x7Fu;
  CHECK(memcpy(dual_header, pass, pass_bytes) == dual_header);
  dual_header[0x7FD7u] = 6u;
  CHECK(memcpy(dual_header + 0xFFC0u, dual_header + 0x7FC0u, 0x40u) == dual_header + 0xFFC0u);
  memset(snes, 0xA5, sizeof(*snes));
  /* SIZE-04: the 512-byte copier prefix is stripped before every size and header gate, so the 32 KiB copier image is
   * admitted and the stored ROM view starts at the stripped content (source_bytes 32768, mapped_bytes 32768). */
  CHECK(superfriendo_core_snes_validate(copier, copier_bytes) == (const char *)0);
  CHECK(superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, copier, copier_bytes) == (const char *)0);
  CHECK(snes->rom.bytes == copier + 512u && snes->rom.byte_count == 32768u);
  CHECK(snes->cart.admit.source_bytes == 32768u && snes->cart.admit.mapped_bytes == 32768u);
  memset(snes, 0xA5, sizeof(*snes));
  memcpy(before, snes, sizeof(*snes));
  s0_expect_loader_refusal(snes, before, (const uint8_t *)0, 0u, "snes.null-content");
  /* SIZE-03: 0x8001 is a two-power sum, so it passes the shape gate and refuses against next_pow2 65536. */
  s0_expect_loader_refusal(snes, before, nonpow2, nonpow2_bytes, "snes.declared-size-mismatch");
  s0_expect_loader_refusal(snes, before, region, region_bytes, "snes.region-ambiguous");
  s0_expect_loader_refusal(snes, before, pass, pass_bytes - 1u, "snes.size-too-small");
  s0_expect_loader_refusal(snes, before, bad_reset, pass_bytes, "snes.reset-vector-invalid");
  s0_expect_loader_refusal(snes, before, dual_header, 65536u, "snes.header-ambiguous");
  s0_expect_loader_refusal(snes, before, over_cap, SUPERFRIENDO_SNES_ROM_MAX_BYTES + 1u, "snes.size-over-cap");
  for (i = 0u; i < sizeof(*snes); i++) CHECK(((const uint8_t *)snes)[i] == 0xA5u);
  free(before);
  free(snes);
  free(over_cap);
  free(dual_header);
  free(bad_reset);
  free(region);
  free(nonpow2);
  free(copier);
  free(pass);
}

static void case_s0_rom_boundaries(void) {
  uint32_t image_bytes = 0u;
  uint32_t i;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  uint8_t *rom = (uint8_t *)malloc(SUPERFRIENDO_SNES_ROM_MAX_BYTES);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  superfriendo_core_sys *s;
  const char *refusal;
  uint32_t r;
  CHECK(image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES && rom != NULL && snes != NULL);
  for (i = 0u; i < SUPERFRIENDO_SNES_ROM_MAX_BYTES; i++) rom[i] = (uint8_t)(i * 29u + 17u);
  memcpy(rom, image, image_bytes);
  for (i = 0u; i < 0x40u; i++) rom[0xFFC0u + i] = 0u;
  rom[0x7FD7u] = 12u;
  rom[0] = 0xA5u;
  rom[0x200000u] = 0xD3u;
  rom[0x3EFFFFu] = 0xE7u;
  rom[SUPERFRIENDO_SNES_ROM_MAX_BYTES - 1u] = 0x5Au;
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, rom, SUPERFRIENDO_SNES_ROM_MAX_BYTES);
  if (refusal != (const char *)0) case_failf("4 MiB boundary fixture refused: %s", refusal);
  s = &snes->state;
  r = rd(s, 0x008000u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xA5u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  r = rd(s, 0x808000u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xA5u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  r = rd(s, 0x7DFFFFu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xE7u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  r = rd(s, 0xFFFFFFu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x5Au && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  s->wram[0] = 0x77u;
  r = rd(s, 0x7E0000u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x77u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  r = rd(s, 0x400000u, SUPERFRIENDO_PIN_VDA);
  if (SUPERFRIENDO_BUS_BYTE(r) != 0xD3u || SUPERFRIENDO_BUS_DRIVEN(r) != 0xFFu)
    case_failf("LoROM 40:0000 expected d3/ff, got %02x/%02x", (unsigned)SUPERFRIENDO_BUS_BYTE(r), (unsigned)SUPERFRIENDO_BUS_DRIVEN(r));
  r = rd(s, 0xC00000u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xD3u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  superfriendo_core_bus_write(s, 0xC00000u, 0x19u, SUPERFRIENDO_PIN_WR);
  CHECK(rom[0x200000u] == 0xD3u);
  r = rd(s, 0xC00000u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xD3u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  free(snes);
  free(rom);
  free(image);
}

static void case_s0_view_state(void) {
  uint32_t image_bytes = 0u;
  uint32_t copy_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  uint8_t *copy = load_s0_image("diag-s0-fail.sfc", &copy_bytes);
  uint8_t *a_state = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *b_state = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *bare_state = (uint8_t *)malloc(SUPERFRIENDO_SYS_STATE_BYTES);
  superfriendo_core_snes *a = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  superfriendo_core_snes *b = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  superfriendo_core_sys *bare = new_powered(0x0123456789ABCDEFULL);
  uint32_t i;
  uint32_t r;
  const char *refusal;
  CHECK(a_state != NULL && b_state != NULL && bare_state != NULL && a != NULL && b != NULL);
  CHECK(image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES && copy_bytes == image_bytes && memcmp(image, copy, image_bytes) != 0);
  refusal = superfriendo_core_snes_power_on(a, 0x0123456789ABCDEFULL, image, image_bytes);
  if (refusal != (const char *)0) case_failf("first view refused: %s", refusal);
  refusal = superfriendo_core_snes_power_on(b, 0x0123456789ABCDEFULL, copy, image_bytes);
  if (refusal != (const char *)0) case_failf("second view refused: %s", refusal);
  CHECK(a->rom.bytes == image && b->rom.bytes == copy && a->rom.bytes != b->rom.bytes);
  CHECK(superfriendo_core_snes_queue_input(&a->state, 0u, 0x0A52u, 0u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&b->state, 0u, 0x0A52u, 0u) == SUPERFRIENDO_SNES_INPUT_OK);
  memset(a_state, 0x5Cu, SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_sys_write_state(&a->state, a_state, SUPERFRIENDO_SNES_STATE_BYTES - 1u) == 0u);
  CHECK(superfriendo_core_sys_write_state(&a->state, a_state, SUPERFRIENDO_SYS_STATE_BYTES) == 0u);
  for (i = 0u; i < SUPERFRIENDO_SNES_STATE_BYTES; i++) CHECK(a_state[i] == 0x5Cu);
  CHECK(superfriendo_core_sys_write_state(&a->state, a_state, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_sys_write_state(&b->state, b_state, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_sys_write_state(bare, bare_state, SUPERFRIENDO_SYS_STATE_BYTES) == SUPERFRIENDO_SYS_STATE_BYTES);
  CHECK(memcmp(a_state, b_state, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  CHECK(memcmp(a_state, bare_state, SUPERFRIENDO_SYS_STATE_BYTES) == 0);
  CHECK(a_state[SUPERFRIENDO_SYS_STATE_BYTES] == 1u);
  for (i = 1u; i < 4u; i++) CHECK(a_state[SUPERFRIENDO_SYS_STATE_BYTES + i] == 0u);
  /* This view-state run now crosses the long guest DMA and reaches its
     independently asserted completion/report checkpoint before comparing the
     two cartridge views. */
  for (i = 1000u; i <= 90000u; i += 1000u) {
    CHECK(superfriendo_core_sys_run(&a->state, i) == SUPERFRIENDO_RUN_TARGET);
    CHECK(superfriendo_core_sys_run(&b->state, i) == SUPERFRIENDO_RUN_TARGET);
  }
  CHECK(a->state.fault == SUPERFRIENDO_FAULT_NONE && b->state.fault == SUPERFRIENDO_FAULT_NONE);
  CHECK(SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(&a->state, 0x7E1F01u)) == 0x0Du);
  CHECK(SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(&a->state, 0x7E1F02u)) == 0x60u);
  CHECK(SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(&b->state, 0x7E1F01u)) == 0xADu);
  CHECK(SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(&b->state, 0x7E1F02u)) == 0xDEu);
  CHECK((SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(&a->state, 0x7E1F0Fu)) & 1u) == 1u);
  CHECK((SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(&b->state, 0x7E1F0Fu)) & 1u) == 1u);
  CHECK(&a->state != &b->state && a->rom.bytes != b->rom.bytes);
  CHECK(superfriendo_core_debug_set_flat(&a->state, SUPERFRIENDO_FLAT_BYTES) == 1u);
  CHECK(a->state.snes_enabled == 1u && a->state.flat_mode == 0u);
  superfriendo_core_sys_init(&a->state);
  CHECK(a->state.snes_enabled == 0u && a->rom.bytes == image);
  r = superfriendo_core_bus_peek(&a->state, 0x008000u);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0u && SUPERFRIENDO_BUS_DRIVEN(r) == 0u && SUPERFRIENDO_BUS_SRC(r) == SUPERFRIENDO_SRC_CPU);
  free(bare);
  free(b);
  free(a);
  free(bare_state);
  free(b_state);
  free(a_state);
  free(copy);
  free(image);
}

static uint32_t s0_bytes_are_zero(const uint8_t *bytes, size_t count) {
  size_t i;
  for (i = 0u; i < count; i++) {
    if (bytes[i] != 0u) return 0u;
  }
  return 1u;
}

static void case_s0_seed_regions(void) {
  const uint64_t expected_trace_fold = 0xcbf29ce484222325ull;
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  uint8_t *actual = (uint8_t *)malloc((size_t)SUPERFRIENDO_SNES_STATE_BYTES + 1u);
  uint8_t *clean_state = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *expected = (uint8_t *)malloc(SUPERFRIENDO_SYS_STATE_BYTES);
  uint32_t seed_index;
  CHECK(image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES && actual != NULL && clean_state != NULL && expected != NULL);
  CHECK(SUPERFRIENDO_SYS_STATE_BYTES == 131296u);
  CHECK(SUPERFRIENDO_SNES_STATE_EXTENSION_BYTES == 181668u + SUPERFRIENDO_SNES_PPU2_STATE_BYTES + SUPERFRIENDO_SNES_HDMA_STATE_BYTES + SUPERFRIENDO_SNES_APU_STATE_BYTES);
  CHECK(SUPERFRIENDO_SNES_STATE_BYTES == 312964u + SUPERFRIENDO_SNES_PPU2_STATE_BYTES + SUPERFRIENDO_SNES_HDMA_STATE_BYTES + SUPERFRIENDO_SNES_APU_STATE_BYTES);

  for (seed_index = 0u; seed_index < POWER_SEEDS; seed_index++) {
    const uint64_t seed = g_power_seeds[seed_index];
    superfriendo_core_sys *reference = new_powered(seed);
    superfriendo_core_snes *clean = (superfriendo_core_snes *)calloc(1u, sizeof(*clean));
    superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(*snes));
    const char *refusal;
    uint32_t i;
    CHECK(clean != NULL && snes != NULL);
    refusal = superfriendo_core_snes_power_on(clean, seed, image, image_bytes);
    if (refusal != (const char *)0) case_failf("zeroed S0 envelope refused: %s", refusal);
    memset(snes, 0xA5, sizeof(*snes));
    refusal = superfriendo_core_snes_power_on(snes, seed, image, image_bytes);
    if (refusal != (const char *)0) case_failf("poisoned S0 envelope refused: %s", refusal);
    CHECK(snes->rom.bytes == image && snes->rom.byte_count == image_bytes);
    CHECK(snes->state.snes_enabled == 1u && snes->state.snes_region == SUPERFRIENDO_SNES_REGION_NTSC);
    CHECK(snes->state.trace_count == 0u && snes->state.trace_mark == 0u &&
          snes->state.trace_fold == expected_trace_fold && snes->state.trace_overflow == 0u);
    CHECK(snes->state.snes_input_count == 0u && snes->state.snes_input_head == 0u &&
          snes->state.snes_input_has_last == 0u && snes->state.snes_input_last_at == 0u);
    CHECK(snes->state.snes_audio_epoch == 0u && snes->state.snes_audio_clock == 0u &&
          snes->state.snes_audio_samples_total == 0u && snes->state.snes_audio_remainder == 0u &&
          snes->state.snes_audio_reserved == 0u);
    CHECK(s0_bytes_are_zero(snes->state.snes_framebuffer, sizeof(snes->state.snes_framebuffer)) != 0u);
    CHECK(s0_bytes_are_zero(snes->state.snes_vram, sizeof(snes->state.snes_vram)) != 0u);
    CHECK(s0_bytes_are_zero(snes->state.snes_cgram, sizeof(snes->state.snes_cgram)) != 0u);
    CHECK(s0_bytes_are_zero((const uint8_t *)snes->state.snes_input_at, sizeof(snes->state.snes_input_at)) != 0u);
    CHECK(s0_bytes_are_zero((const uint8_t *)snes->state.snes_input_state, sizeof(snes->state.snes_input_state)) != 0u);
    CHECK(s0_bytes_are_zero((const uint8_t *)snes->state.snes_dma_regs, sizeof(snes->state.snes_dma_regs)) != 0u);
    CHECK(s0_bytes_are_zero((const uint8_t *)snes->state.snes_dma_remaining, sizeof(snes->state.snes_dma_remaining)) != 0u);
    CHECK(s0_bytes_are_zero((const uint8_t *)snes->state.trace, sizeof(snes->state.trace)) != 0u);
    CHECK(superfriendo_core_sys_write_state(reference, expected, SUPERFRIENDO_SYS_STATE_BYTES) == SUPERFRIENDO_SYS_STATE_BYTES);
    CHECK(superfriendo_core_sys_write_state(&clean->state, clean_state, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
    memset(actual, 0x5Cu, (size_t)SUPERFRIENDO_SNES_STATE_BYTES + 1u);
    CHECK(superfriendo_core_sys_write_state(&snes->state, actual, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
    CHECK(memcmp(actual, clean_state, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
    CHECK(memcmp(actual, expected, SUPERFRIENDO_SYS_STATE_BYTES) == 0);
    CHECK(actual[SUPERFRIENDO_SNES_STATE_BYTES] == 0x5Cu);
    for (i = 0u; i < SUPERFRIENDO_SNES_PPU_VRAM_BYTES; i++) CHECK(snes->state.snes_vram[i] == 0u);
    printf("S0-SEED seed=%016llx phase0=%llu wrambytes=%u frame=%u vram=%u cgram=%u audio_epoch=%llu\n",
           (unsigned long long)seed, (unsigned long long)snes->state.phase0, (unsigned)SUPERFRIENDO_WRAM_BYTES,
           (unsigned)SUPERFRIENDO_SNES_FRAME_BYTES, (unsigned)SUPERFRIENDO_SNES_PPU_VRAM_BYTES,
           (unsigned)SUPERFRIENDO_SNES_PPU_CGRAM_BYTES, (unsigned long long)snes->state.snes_audio_epoch);
    free(snes);
    free(clean);
    free(reference);
  }
  free(expected);
  free(clean_state);
  free(actual);
  free(image);
}

static void case_s0_mode_isolation(void) {
  const uint64_t seed = 0x0123456789ABCDEFULL;
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  superfriendo_core_sys *bare = new_powered(seed);
  superfriendo_core_sys *flat = new_flat_block();
  superfriendo_core_sys *fresh = new_sys();
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(*snes));
  uint8_t *bare_state = (uint8_t *)malloc(SUPERFRIENDO_SYS_STATE_BYTES);
  uint8_t *flat_before = (uint8_t *)malloc(SUPERFRIENDO_SYS_STATE_BYTES);
  uint8_t *flat_after = (uint8_t *)malloc(SUPERFRIENDO_SYS_STATE_BYTES);
  uint8_t *snes_state = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *flat_tail = flat_mem(flat);
  const char *refusal;
  CHECK(snes != NULL && bare_state != NULL && flat_before != NULL && flat_after != NULL && snes_state != NULL);
  CHECK(image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES);
  superfriendo_core_sys_power_on(flat, seed);
  CHECK(superfriendo_core_debug_set_flat(flat, SUPERFRIENDO_FLAT_BYTES) == 0u);
  refusal = superfriendo_core_snes_power_on(snes, seed, image, image_bytes);
  if (refusal != (const char *)0) case_failf("mode-isolation S0 envelope refused: %s", refusal);
  CHECK(superfriendo_core_sys_write_state(bare, bare_state, SUPERFRIENDO_SYS_STATE_BYTES) == SUPERFRIENDO_SYS_STATE_BYTES);
  CHECK(superfriendo_core_sys_write_state(flat, flat_before, SUPERFRIENDO_SYS_STATE_BYTES) == SUPERFRIENDO_SYS_STATE_BYTES);
  CHECK(superfriendo_core_sys_write_state(&snes->state, snes_state, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(bare_state, snes_state, SUPERFRIENDO_SYS_STATE_BYTES) == 0);
  CHECK(superfriendo_core_sys_write_state(&snes->state, snes_state, SUPERFRIENDO_SYS_STATE_BYTES) == 0u);
  CHECK(snes->state.snes_enabled == 1u && snes->state.flat_mode == 0u &&
        snes->rom.bytes == image && snes->rom.byte_count == image_bytes);

  flat_tail[0] = 0x39u;
  flat_tail[SUPERFRIENDO_FLAT_BYTES - 1u] = 0xA7u;
  CHECK(superfriendo_core_sys_write_state(flat, flat_after, SUPERFRIENDO_SYS_STATE_BYTES) == SUPERFRIENDO_SYS_STATE_BYTES);
  CHECK(memcmp(flat_before, flat_after, SUPERFRIENDO_SYS_STATE_BYTES) == 0);
  CHECK(flat_tail[0] == 0x39u && flat_tail[SUPERFRIENDO_FLAT_BYTES - 1u] == 0xA7u);

  superfriendo_core_sys_init(&snes->state);
  CHECK(snes->state.snes_enabled == 0u && snes->state.flat_mode == 0u);
  CHECK(snes->rom.bytes == image && snes->rom.byte_count == image_bytes);
  CHECK(superfriendo_core_sys_write_state(&snes->state, snes_state, SUPERFRIENDO_SYS_STATE_BYTES) == SUPERFRIENDO_SYS_STATE_BYTES);
  CHECK(superfriendo_core_sys_write_state(fresh, bare_state, SUPERFRIENDO_SYS_STATE_BYTES) == SUPERFRIENDO_SYS_STATE_BYTES);
  CHECK(memcmp(bare_state, snes_state, SUPERFRIENDO_SYS_STATE_BYTES) == 0);
  printf("S0-MODES bare=%u flat=%u snes=%u snes_bytes=%u legacy_bytes=%u rom_tail=%u flat_tail=%u\n",
         (unsigned)SUPERFRIENDO_SYS_STATE_BYTES, (unsigned)SUPERFRIENDO_SYS_STATE_BYTES, (unsigned)SUPERFRIENDO_SNES_STATE_BYTES,
         (unsigned)sizeof(*snes) - (unsigned)sizeof(snes->state), (unsigned)SUPERFRIENDO_SYS_STATE_BYTES,
         (unsigned)sizeof(snes->rom), (unsigned)SUPERFRIENDO_FLAT_BYTES);
  free(snes_state);
  free(flat_after);
  free(flat_before);
  free(bare_state);
  free(snes);
  free(fresh);
  free(flat);
  free(bare);
  free(image);
}

static void s0_run_request(superfriendo_core_sys *s, uint64_t target) {
  uint32_t calls = 0u;
  while (s->clock < target) {
    uint64_t before = s->clock;
    CHECK(superfriendo_core_sys_run(s, target) == SUPERFRIENDO_RUN_TARGET);
    /* A completed frame is a normal early return. Continue to the requested observation boundary. */
    if (s->clock == before) case_failf("run made no progress before target=%llu", (unsigned long long)target);
    if (++calls > 4u) case_failf("too many frame yields before target=%llu", (unsigned long long)target);
  }
}

static void s0_run_partition(superfriendo_core_sys *s, uint64_t target, uint32_t chunk) {
  uint64_t requested = 0u;
  if (chunk == 0u) {
    s0_run_request(s, target);
    return;
  }
  while (requested < target) {
    uint64_t left = target - requested;
    requested += left < (uint64_t)chunk ? left : (uint64_t)chunk;
    if (requested > s->clock) s0_run_request(s, requested);
  }
}

static void case_s0_state_partitions(void) {
  static const uint32_t policies[2] = {0u, 1u};
  static const uint32_t chunks[4] = {0u, 1364u, 4093u, 8192u};
  static const char *chunk_names[4] = {"whole", "1364", "4093", "8192"};
  const uint64_t seed = 0x0123456789ABCDEFULL;
  uint8_t *reference_state = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *state = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES + 1u);
  uint8_t reference_frame[SUPERFRIENDO_SNES_FRAME_BYTES];
  uint8_t reference_frame_digest[32];
  uint64_t reference_clock = 0u;
  uint64_t reference_accesses = 0u;
  uint64_t reference_trace_count = 0u;
  uint64_t reference_trace_fold = 0u;
  uint64_t reference_audio_samples = 0u;
  uint64_t reference_audio_frame_samples = 0u;
  uint64_t reference_audio_remainder = 0u;
  uint64_t reference_frame_clock = 0u;
  uint64_t target;
  uint32_t policy_index;
  uint32_t chunk_index;
  uint32_t have_reference = 0u;
  CHECK(reference_state != NULL && state != NULL);

  for (policy_index = 0u; policy_index < 2u; policy_index++) {
    for (chunk_index = 0u; chunk_index < 4u; chunk_index++) {
      uint32_t image_bytes = 0u;
      uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
      superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(*snes));
      superfriendo_core_sys *s;
      uint64_t frame_target;
      uint32_t version;
      uint32_t verdict;
      uint32_t failure_bits;
      uint8_t frame_digest[32];
      char frame_hex[65];
      const char *refusal;
      CHECK(snes != NULL && image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES);
      refusal = superfriendo_core_snes_power_on(snes, seed, image, image_bytes);
      if (refusal != (const char *)0) case_failf("partition S0 envelope refused: %s", refusal);
      s = &snes->state;
      CHECK(superfriendo_core_debug_set_sync_policy(s, policies[policy_index]) == 0u);
      CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0A52u, 0u) == SUPERFRIENDO_SNES_INPUT_OK);
      frame_target = (uint64_t)1364u * 262u - s->phase0 + 100u;
      CHECK(frame_target > 90000u && frame_target < SUPERFRIENDO_RUN_TARGET_MAX);
      target = frame_target;
      s0_run_partition(s, target, chunks[chunk_index]);
      CHECK(s->fault == SUPERFRIENDO_FAULT_NONE && s->clock >= target && s->snes_frame_id == 1u);
      version = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F00u));
      verdict = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F01u)) |
                (SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F02u)) << 8);
      failure_bits = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F03u)) |
                     (SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F04u)) << 8);
      CHECK(version == 1u && verdict == 0x600Du && failure_bits == 0u);
      CHECK(s->snes_audio_samples_total > 0u);
      CHECK(s0_bytes_are_zero((const uint8_t *)s->snes_framebuffer, sizeof(s->snes_framebuffer)) == 0u);
      sha256_oneshot(s->snes_framebuffer, SUPERFRIENDO_SNES_FRAME_BYTES, frame_digest);
      sha256_hex(frame_digest, frame_hex);
      memset(state, 0x5Cu, (size_t)SUPERFRIENDO_SNES_STATE_BYTES + 1u);
      CHECK(superfriendo_core_sys_write_state(s, state, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
      CHECK(state[SUPERFRIENDO_SNES_STATE_BYTES] == 0x5Cu);
      if (have_reference == 0u) {
        memcpy(reference_state, state, SUPERFRIENDO_SNES_STATE_BYTES);
        memcpy(reference_frame, s->snes_framebuffer, SUPERFRIENDO_SNES_FRAME_BYTES);
        memcpy(reference_frame_digest, frame_digest, sizeof(reference_frame_digest));
        reference_clock = s->clock;
        reference_accesses = s->accesses;
        reference_trace_count = s->trace_count;
        reference_trace_fold = s->trace_fold;
        reference_audio_samples = s->snes_audio_samples_total;
        reference_audio_frame_samples = s->snes_audio_frame_samples;
        reference_audio_remainder = s->snes_audio_remainder;
        reference_frame_clock = s->snes_frame_clock;
        have_reference = 1u;
      } else {
        CHECK(memcmp(reference_state, state, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
        CHECK(memcmp(reference_frame, s->snes_framebuffer, SUPERFRIENDO_SNES_FRAME_BYTES) == 0);
        CHECK(memcmp(reference_frame_digest, frame_digest, sizeof(reference_frame_digest)) == 0);
        CHECK(reference_clock == s->clock && reference_accesses == s->accesses);
        CHECK(reference_trace_count == s->trace_count && reference_trace_fold == s->trace_fold);
        CHECK(reference_audio_samples == s->snes_audio_samples_total &&
              reference_audio_frame_samples == s->snes_audio_frame_samples &&
              reference_audio_remainder == s->snes_audio_remainder);
        CHECK(reference_frame_clock == s->snes_frame_clock);
      }
      printf("S0-STATE policy=%s chunk=%s state_bytes=%u clock=%llu accesses=%llu frame=%llu audio_samples=%llu frame_sha256=%s verdict=%04x\n",
             policies[policy_index] == 0u ? "lazy" : "eager_access", chunk_names[chunk_index],
             (unsigned)SUPERFRIENDO_SNES_STATE_BYTES, (unsigned long long)s->clock,
             (unsigned long long)s->accesses, (unsigned long long)s->snes_frame_id,
             (unsigned long long)s->snes_audio_samples_total, frame_hex, (unsigned)verdict);
      free(snes);
      free(image);
    }
  }
  free(state);
  free(reference_state);
}

static superfriendo_core_snes *s0_new_program(uint64_t seed, uint8_t opcode, uint8_t operand, uint8_t third,
                                    uint8_t **image_out) {
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  CHECK(image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES && snes != NULL);
  image[0] = opcode;
  image[1] = operand;
  image[2] = third;
  refusal = superfriendo_core_snes_power_on(snes, seed, image, image_bytes);
  if (refusal != (const char *)0) case_failf("generated image refused: %s", refusal);
  *image_out = image;
  return snes;
}

/* A source-authored LoROM program configures mode-1 DMA from WRAM into two VRAM words. */
static superfriendo_core_snes *s0_new_dma_guest(uint64_t seed, uint8_t **image_out) {
  static const uint8_t program[] = {
      0x78u,                         /* SEI */
      0xD8u,                         /* CLD */
      0xA2u, 0xFFu, 0x9Au,           /* LDX #$FF; TXS */
      0xA9u, 0x80u, 0x8Du, 0x15u, 0x21u, /* VMAIN: increment after $2119 */
      0xA9u, 0x00u, 0x8Du, 0x16u, 0x21u, /* VMADDL */
      0xA9u, 0x00u, 0x8Du, 0x17u, 0x21u, /* VMADDH */
      0xA9u, 0x01u, 0x8Du, 0x00u, 0x43u, /* channel 0: mode 1, A to B */
      0xA9u, 0x18u, 0x8Du, 0x01u, 0x43u, /* BBAD: $2118/$2119 */
      0xA9u, 0x00u, 0x8Du, 0x02u, 0x43u, /* A1T low */
      0xA9u, 0x02u, 0x8Du, 0x03u, 0x43u, /* A1T high: $0200 */
      0xA9u, 0x7Eu, 0x8Du, 0x04u, 0x43u, /* A1B: WRAM bank */
      0xA9u, 0x04u, 0x8Du, 0x05u, 0x43u, /* four bytes */
      0xA9u, 0x00u, 0x8Du, 0x06u, 0x43u,
      0xA9u, 0x01u, 0x8Du, 0x0Bu, 0x42u, /* start channel 0 */
      0xA9u, 0xD7u, 0x8Du, 0x20u, 0x1Fu, /* CPU resumes and writes completion marker */
      0xDBu                          /* STP */
  };
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  CHECK(image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES && snes != NULL);
  memcpy(image, program, sizeof(program));
  /* Preserve the loader's complement contract after replacing the reset program. */
  image[0x7FDCu] = 0x34u;
  image[0x7FDDu] = 0x12u;
  image[0x7FDEu] = 0xCBu;
  image[0x7FDFu] = 0xEDu;
  refusal = superfriendo_core_snes_power_on(snes, seed, image, image_bytes);
  if (refusal != (const char *)0) case_failf("DMA guest image refused: %s", refusal);
  *image_out = image;
  return snes;
}

/* Candidate beam event clock derived independently from the stored power-on phase. */
static uint64_t s0_line_event_clock(const superfriendo_core_sys *s, uint32_t line) {
  uint32_t start_line = (uint32_t)(s->phase0 / SUPERFRIENDO_SNES_LINE_CLOCKS);
  uint32_t lines = (line + SUPERFRIENDO_SNES_LINES_PER_FIELD - start_line) % SUPERFRIENDO_SNES_LINES_PER_FIELD;
  if (lines == 0u) lines = SUPERFRIENDO_SNES_LINES_PER_FIELD;
  return (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS - (s->phase0 % SUPERFRIENDO_SNES_LINE_CLOCKS) +
         (uint64_t)(lines - 1u) * SUPERFRIENDO_SNES_LINE_CLOCKS;
}

/* In-memory original guest for core integration cases; the source-built fixture is still the prerequisite. */
static superfriendo_core_snes *s0_new_interrupt_program(uint64_t seed, uint8_t **image_out) {
  static const uint8_t main_code[] = {
      0x78u,                   /* SEI */
      0xA9u, 0x00u,             /* LDA #0 */
      0x8Du, 0x10u, 0x1Fu,      /* STA $1F10 (NMI count) */
      0x8Du, 0x11u, 0x1Fu,      /* STA $1F11 (IRQ count) */
      0x8Du, 0x30u, 0x1Fu,      /* STA $1F30 (event sequence length) */
      0x8Du, 0x31u, 0x1Fu,      /* STA $1F31 (event sequence[0]) */
      0x8Du, 0x32u, 0x1Fu,      /* STA $1F32 (event sequence[1]) */
      0x8Du, 0x07u, 0x42u,      /* STA $4207 (HTIME low) */
      0x8Du, 0x08u, 0x42u,      /* STA $4208 (HTIME high) */
      0xA9u, 0xE0u,             /* LDA #224 */
      0x8Du, 0x09u, 0x42u,      /* STA $4209 (VTIME low) */
      0xA9u, 0x00u,             /* LDA #0 */
      0x8Du, 0x0Au, 0x42u,      /* STA $420A (VTIME high) */
      0xA9u, 0xA0u,             /* LDA #NMI enable | V timer enable */
      0x8Du, 0x00u, 0x42u,      /* STA $4200 */
      0x8Du, 0x00u, 0x42u,      /* repeated enable before vblank remains one NMI event */
      0x58u,                    /* CLI */
      0xCBu,                    /* WAI until the candidate interrupt event */
      0x80u, 0xFEu              /* BRA -2 after RTI */
  };
  static const uint8_t nmi_code[] = {
      0xADu, 0x10u, 0x42u,      /* LDA $4210: acknowledge NMI status */
      0xEEu, 0x10u, 0x1Fu,      /* INC $1F10 */
      0xAEu, 0x30u, 0x1Fu,      /* LDX $1F30 */
      0xA9u, 0x01u,             /* LDA #1 */
      0x9Du, 0x31u, 0x1Fu,      /* STA $1F31,X */
      0xEEu, 0x30u, 0x1Fu,      /* INC $1F30 */
      0x40u                     /* RTI */
  };
  static const uint8_t irq_code[] = {
      0xADu, 0x11u, 0x42u,      /* LDA $4211: acknowledge IRQ status */
      0xEEu, 0x11u, 0x1Fu,      /* INC $1F11 */
      0xAEu, 0x30u, 0x1Fu,      /* LDX $1F30 */
      0xA9u, 0x02u,             /* LDA #2 */
      0x9Du, 0x31u, 0x1Fu,      /* STA $1F31,X */
      0xEEu, 0x30u, 0x1Fu,      /* INC $1F30 */
      0x40u                     /* RTI */
  };
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  CHECK(image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES && snes != NULL);
  memset(image, 0xEA, 0x200u);
  memcpy(image, main_code, sizeof(main_code));
  memcpy(image + 0x100u, nmi_code, sizeof(nmi_code));
  memcpy(image + 0x120u, irq_code, sizeof(irq_code));
  image[0x7FFAu] = 0x00u;
  image[0x7FFBu] = 0x81u;
  image[0x7FFEu] = 0x20u;
  image[0x7FFFu] = 0x81u;
  refusal = superfriendo_core_snes_power_on(snes, seed, image, image_bytes);
  if (refusal != (const char *)0) case_failf("generated image refused: %s", refusal);
  *image_out = image;
  return snes;
}

static void s0_run_interrupt_program(superfriendo_core_snes *snes) {
  superfriendo_core_sys *s = &snes->state;
  uint64_t vblank = s0_line_event_clock(s, 224u);
  uint64_t target = vblank + 1000u;
  CHECK(target < SUPERFRIENDO_RUN_TARGET_MAX);
  if (superfriendo_core_sys_run(s, target) != SUPERFRIENDO_RUN_TARGET || s->fault != SUPERFRIENDO_FAULT_NONE)
    case_failf("interrupt guest run failed fault=%u clock=%llu pc=%04x", (unsigned)s->fault,
               (unsigned long long)s->clock, (unsigned)s->pc);
  CHECK(s->snes_line == 224u && s->snes_vblank == 1u);
}

static void case_s0_interrupt_events(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_interrupt_program(0x0123456789ABCDEFULL, &image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t nmi_status;
  uint32_t irq_status;
  s0_run_interrupt_program(snes);
  if (s->wram[0x1F10u] != 1u || s->wram[0x1F11u] != 1u)
    case_failf("guest counters expected nmi=1 irq=1, got nmi=%u irq=%u seq=%u/%u/%u status=%u line=%llu pend=%u irq_at=%llu cursor=%llu",
               (unsigned)s->wram[0x1F10u], (unsigned)s->wram[0x1F11u], (unsigned)s->wram[0x1F30u],
               (unsigned)s->wram[0x1F31u], (unsigned)s->wram[0x1F32u], (unsigned)s->snes_irq_status,
               (unsigned long long)s->snes_frame_clock, (unsigned)s->pend,
               (unsigned long long)s->irq_assert_at, (unsigned long long)s->snes_event_cursor);
  CHECK(s->wram[0x1F30u] == 2u);
  CHECK(s->nmi_edge_at == ~(uint64_t)0u && s->irq_assert_at == ~(uint64_t)0u);
  CHECK((s->pend & (SUPERFRIENDO_PEND_NMI | SUPERFRIENDO_PEND_IRQ)) == 0u);
  nmi_status = superfriendo_core_bus_peek(s, 0x004210u);
  irq_status = superfriendo_core_bus_peek(s, 0x004211u);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(nmi_status) == 0x8Fu && (SUPERFRIENDO_BUS_BYTE(nmi_status) & 0x80u) == 0u);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(irq_status) == 0x80u && (SUPERFRIENDO_BUS_BYTE(irq_status) & 0x80u) == 0u);
  free(snes);
  free(image);
}

static void case_s0_interrupt_ties(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_interrupt_program(0x0123456789ABCDEFULL, &image);
  superfriendo_core_sys *s = &snes->state;
  s0_run_interrupt_program(snes);
  if (s->wram[0x1F10u] != 1u || s->wram[0x1F11u] != 1u)
    case_failf("guest counters expected nmi=1 irq=1, got nmi=%u irq=%u", (unsigned)s->wram[0x1F10u],
               (unsigned)s->wram[0x1F11u]);
  CHECK(s->wram[0x1F30u] == 2u);
  CHECK(s->wram[0x1F31u] == 1u && s->wram[0x1F32u] == 2u);
  printf("S0-IRQ seed=0123456789abcdef vblank=224 timer-v=224 nmi-first=%u irq-second=%u\n",
         (unsigned)s->wram[0x1F31u], (unsigned)s->wram[0x1F32u]);
  free(snes);
  free(image);
}

static void case_s0_pad_manual(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(0x0123456789ABCDEFULL, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t read;
  static const uint8_t expected[18] = {1u, 0u, 1u, 0u, 1u, 0u, 1u, 0u,
                                        0u, 1u, 0u, 1u, 0u, 0u, 0u, 0u, 1u, 1u};
  uint32_t i;
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0A55u, 0u) == SUPERFRIENDO_SNES_INPUT_OK);
  superfriendo_core_bus_write(s, 0x004016u, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  read = rd(s, 0x004016u, SUPERFRIENDO_PIN_VDA);
  if ((SUPERFRIENDO_BUS_DRIVEN(read) & 1u) == 0u || (SUPERFRIENDO_BUS_BYTE(read) & 1u) != 1u)
    case_failf("$4016 strobe-high B read expected driven bit0=1, got byte=%02x driven=%02x",
               (unsigned)SUPERFRIENDO_BUS_BYTE(read), (unsigned)SUPERFRIENDO_BUS_DRIVEN(read));
  CHECK(s->snes_manual_index == 0u && s->snes_input_applied == 1u);
  superfriendo_core_bus_write(s, 0x004016u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->snes_manual_latched == 0x0A55u && s->snes_manual_index == 0u && s->snes_manual_strobe == 0u);
  for (i = 0u; i < 18u; i++) {
    read = rd(s, 0x004016u, SUPERFRIENDO_PIN_VDA);
    if ((SUPERFRIENDO_BUS_DRIVEN(read) & 1u) == 0u || (SUPERFRIENDO_BUS_BYTE(read) & 1u) != expected[i])
      case_failf("$4016 serial bit %u expected %u, got byte=%02x driven=%02x", (unsigned)i,
                 (unsigned)expected[i], (unsigned)SUPERFRIENDO_BUS_BYTE(read), (unsigned)SUPERFRIENDO_BUS_DRIVEN(read));
  }
  CHECK(s->snes_manual_index == 17u);
  read = rd(s, 0x004016u, SUPERFRIENDO_PIN_VDA);
  CHECK((SUPERFRIENDO_BUS_DRIVEN(read) & 1u) != 0u && (SUPERFRIENDO_BUS_BYTE(read) & 1u) == 1u && s->snes_manual_index == 17u);
  read = rd(s, 0x004017u, SUPERFRIENDO_PIN_VDA);
  /* $4017: bits 4-2 read 1, and the second port has no attached device, so bits 1-0 read 0; bits 7-5 are undriven. */
  CHECK(SUPERFRIENDO_BUS_DRIVEN(read) == 0x1Fu && (SUPERFRIENDO_BUS_BYTE(read) & 0x1Fu) == 0x1Cu);
  free(snes);
  free(image);
}

static void case_s0_pad_auto(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(0x0123456789ABCDEFULL, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint64_t end;
  uint64_t start;
  uint32_t read;
  s->halt = SUPERFRIENDO_HALT_STP;
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0555u, 0u) == SUPERFRIENDO_SNES_INPUT_OK);
  superfriendo_core_bus_write(s, 0x004016u, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x004016u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->snes_manual_latched == 0x0555u);
  superfriendo_core_bus_write(s, 0x004200u, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  start = s0_line_event_clock(s, 224u) + 384u;
  end = s0_line_event_clock(s, 224u) + 4608u;
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0111u, start - 1u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x002Au, start) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0222u, start) == SUPERFRIENDO_SNES_INPUT_OK); /* equal time: insertion order */
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0333u, start + 1u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0444u, end - 1u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0555u, end) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0666u, end + 1u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_sys_run(s, start) == SUPERFRIENDO_RUN_TARGET && s->fault == SUPERFRIENDO_FAULT_NONE);
  CHECK(s->snes_auto_captured == 0x4440u && s->snes_auto_published == 0u && s->snes_auto_busy == 1u);
  if (s->snes_input_applied != 4u || s->snes_pad_buttons != 0x0222u)
    case_failf("C4 start tie expected applied=4 buttons=0222, got applied=%llu buttons=%04x queued=%u head=%u auto=%04x",
               (unsigned long long)s->snes_input_applied, (unsigned)s->snes_pad_buttons,
               (unsigned)s->snes_input_count, (unsigned)s->snes_input_head, (unsigned)s->snes_auto_captured);
  CHECK(s->snes_manual_latched == 0x0555u && s->snes_manual_index == 0u);
  read = rd(s, 0x004212u, SUPERFRIENDO_PIN_VDA);
  if ((SUPERFRIENDO_BUS_DRIVEN(read) & 0x81u) != 0x81u || (SUPERFRIENDO_BUS_BYTE(read) & 0x81u) != 0x81u)
    case_failf("$4212 at candidate auto-read start expected driven busy/vblank bits=81, got byte=%02x driven=%02x",
               (unsigned)SUPERFRIENDO_BUS_BYTE(read), (unsigned)SUPERFRIENDO_BUS_DRIVEN(read));
  read = rd(s, 0x004218u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0u && SUPERFRIENDO_BUS_DRIVEN(read) == 0xFFu);
  CHECK(superfriendo_core_sys_run(s, end - 1u) == SUPERFRIENDO_RUN_TARGET && s->snes_auto_busy == 1u);
  CHECK(s->snes_auto_published == 0u && s->snes_input_applied == 6u && s->snes_pad_buttons == 0x0444u);
  CHECK(superfriendo_core_sys_run(s, end) == SUPERFRIENDO_RUN_TARGET && s->snes_auto_busy == 0u);
  CHECK(s->snes_auto_published == 0x4440u && s->snes_input_applied == 7u && s->snes_pad_buttons == 0x0555u);
  CHECK(superfriendo_core_sys_run(s, end + 1u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_auto_published == 0x4440u && s->snes_input_applied == 8u && s->snes_pad_buttons == 0x0666u);
  read = rd(s, 0x004212u, SUPERFRIENDO_PIN_VDA);
  CHECK((SUPERFRIENDO_BUS_DRIVEN(read) & 0x81u) == 0x81u && (SUPERFRIENDO_BUS_BYTE(read) & 0x81u) == 0x80u);
  read = rd(s, 0x004218u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x40u && SUPERFRIENDO_BUS_DRIVEN(read) == 0xFFu);
  read = rd(s, 0x004219u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(read) == 0x44u && SUPERFRIENDO_BUS_DRIVEN(read) == 0xFFu);
  free(snes);
  free(image);
}

/* A source-authored core-test guest uploads one mode-0 BG1 tile through CPU instructions. */
static void case_s0_ppu_glyph(void) {
  static const uint8_t program[] = {
      0xA9u, 0x80u, 0x8Du, 0x00u, 0x21u, /* forced blank */
      0xA9u, 0x00u, 0x8Du, 0x05u, 0x21u, /* mode 0 */
      0xA9u, 0x04u, 0x8Du, 0x07u, 0x21u, /* BG1 map at byte $0800 (word $0400) */
      0xA9u, 0x00u, 0x8Du, 0x0Bu, 0x21u, /* BG1 tile base at byte $0000 */
      0xA9u, 0x81u, 0x8Du, 0x15u, 0x21u, /* increment VRAM after the high byte */
      0xA9u, 0x00u, 0x8Du, 0x16u, 0x21u, /* VRAM word address low */
      0xA9u, 0x00u, 0x8Du, 0x17u, 0x21u, /* VRAM word address high */
      0xA9u, 0x80u, 0x8Du, 0x18u, 0x21u, /* tile row 0, plane 0 */
      0xA9u, 0x00u, 0x8Du, 0x19u, 0x21u, /* tile row 0, plane 1 */
      0xA9u, 0x00u, 0x8Du, 0x16u, 0x21u,
      0xA9u, 0x04u, 0x8Du, 0x17u, 0x21u, /* map starts at word $0400 */
      0xA9u, 0x00u, 0x8Du, 0x18u, 0x21u,
      0xA9u, 0x00u, 0x8Du, 0x19u, 0x21u, /* tile 0, palette 0 */
      0xA9u, 0x01u, 0x8Du, 0x21u, 0x21u, /* CGRAM color 1 */
      0xA9u, 0x1Fu, 0x8Du, 0x22u, 0x21u, /* full red in 15-bit color */
      0xA9u, 0x00u, 0x8Du, 0x22u, 0x21u,
      0xA9u, 0x01u, 0x8Du, 0x2Cu, 0x21u, /* enable BG1 on the main screen */
      0xA9u, 0x0Fu, 0x8Du, 0x00u, 0x21u, /* display, full brightness */
      0xDBu};                              /* STP */
  uint32_t image_bytes = 0u;
  uint32_t i;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  superfriendo_core_sys *s;
  const char *refusal;
  uint64_t boundary;
  CHECK(image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES && snes != NULL);
  for (i = 0u; i < (uint32_t)sizeof program; i++) image[i] = program[i];
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, image, image_bytes);
  if (refusal != (const char *)0) case_failf("generated image refused: %s", refusal);
  s = &snes->state;
  boundary = (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD - s->phase0;
  CHECK(boundary > 1000u && boundary < SUPERFRIENDO_RUN_TARGET_MAX - 100u);
  CHECK(superfriendo_core_sys_run(s, boundary + 100u) == SUPERFRIENDO_RUN_TARGET && s->fault == SUPERFRIENDO_FAULT_NONE);
  CHECK(s->snes_frame_id == 1u && s->snes_frame_clock == boundary);
  if (s->snes_framebuffer[0] != 0x1Fu || s->snes_framebuffer[1] != 0u)
    case_failf("guest pixel (0,0) expected 15-bit red 001f, got %02x%02x", (unsigned)s->snes_framebuffer[1],
               (unsigned)s->snes_framebuffer[0]);
  CHECK(s->snes_framebuffer[2] == 0u && s->snes_framebuffer[3] == 0u);
  free(snes);
  free(image);
}

static void s0_ppu_set_vram_addr(superfriendo_core_sys *s, uint32_t word);

static void case_s0_ppu_bounds(void) {
  const uint64_t seed = 0x0123456789ABCDEFULL;
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint8_t *before = (uint8_t *)malloc(sizeof(*s));
  uint8_t *serialized;
  uint64_t boundary;
  uint64_t field = (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD;
  uint32_t ppu_at = SUPERFRIENDO_SYS_STATE_BYTES + 4u + 12u * 4u + 6u * 8u + SUPERFRIENDO_SNES_INPUT_STATE_BYTES + SUPERFRIENDO_SNES_FRAME_BYTES;
  uint32_t vram_at = ppu_at + SUPERFRIENDO_SNES_PPU_REG_BYTES;
  uint32_t cgram_at = vram_at + SUPERFRIENDO_SNES_PPU_VRAM_BYTES;
  uint32_t peek;
  uint32_t read;
  CHECK(before != NULL);
  s->halt = SUPERFRIENDO_HALT_STP;
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPU, 0xFFu);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU1, 0xA5u);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU2, 0x5Au);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPUINT, 0xC3u);

  /* Last word's high byte wraps to word zero, while the port remains bounded. */
  superfriendo_core_bus_write(s, 0x002115u, 0x81u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002116u, 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002117u, 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002119u, 0x5Au, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002119u, 0xA5u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002116u, 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002117u, 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  memcpy(before, s, sizeof(*s));
  peek = superfriendo_core_bus_peek(s, 0x00213Au);
  CHECK(memcmp(before, s, sizeof(*s)) == 0);
  if (SUPERFRIENDO_BUS_DRIVEN(peek) != 0xFFu || SUPERFRIENDO_BUS_BYTE(peek) != 0x5Au)
    case_failf("pure VRAM peek at word 7fff expected driven=ff byte=5a, got driven=%02x byte=%02x",
               (unsigned)SUPERFRIENDO_BUS_DRIVEN(peek), (unsigned)SUPERFRIENDO_BUS_BYTE(peek));
  read = rd(s, 0x00213Au, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(read) == 0xFFu && SUPERFRIENDO_BUS_BYTE(read) == 0x5Au);
  /* The read buffer: the first word after setting the address comes back twice. */
  read = rd(s, 0x00213Au, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(read) == 0xFFu && SUPERFRIENDO_BUS_BYTE(read) == 0x5Au);
  read = rd(s, 0x00213Au, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(read) == 0xFFu && SUPERFRIENDO_BUS_BYTE(read) == 0xA5u);
  CHECK(s->latch_ppu1 == 0xA5u && s->latch_ppu2 == 0x5Au && s->latch_cpuint == 0xC3u);

  /* CGRAM high bytes expose seven bits; reading high wraps the eight-bit color index. */
  superfriendo_core_bus_write(s, 0x002121u, 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002122u, 0xABu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002122u, 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002121u, 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  memcpy(before, s, sizeof(*s));
  peek = superfriendo_core_bus_peek(s, 0x00213Bu);
  CHECK(memcmp(before, s, sizeof(*s)) == 0);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(peek) == 0xFFu && SUPERFRIENDO_BUS_BYTE(peek) == 0xABu);
  read = rd(s, 0x00213Bu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(read) == 0xFFu && SUPERFRIENDO_BUS_BYTE(read) == 0xABu);
  peek = superfriendo_core_bus_peek(s, 0x00213Bu);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(peek) == 0x7Fu && SUPERFRIENDO_BUS_BYTE(peek) == 0xFFu);
  read = rd(s, 0x00213Bu, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(read) == 0x7Fu && SUPERFRIENDO_BUS_BYTE(read) == 0xFFu);
  CHECK(s->latch_ppu1 == 0xA5u && s->latch_ppu2 == 0x5Au && s->latch_cpuint == 0xC3u);

  /* Place original map/tile data at both frame edges and render one exact 256x224 snapshot. */
  superfriendo_core_bus_write(s, 0x002105u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002107u, 0x04u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x00210Bu, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002115u, 0x81u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  s0_ppu_set_vram_addr(s, 0u);
  superfriendo_core_bus_write(s, 0x002118u, 0x80u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002119u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  s0_ppu_set_vram_addr(s, 15u); /* 2bpp tile 1, row 7, plane 0: bottom-right pixel */
  superfriendo_core_bus_write(s, 0x002118u, 0x01u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002119u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  s0_ppu_set_vram_addr(s, 16u); /* tile 2, row 0, plane 1: pixel value 2 at x=8 */
  superfriendo_core_bus_write(s, 0x002118u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002119u, 0x80u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  s0_ppu_set_vram_addr(s, 0x0400u);
  superfriendo_core_bus_write(s, 0x002118u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002119u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  s0_ppu_set_vram_addr(s, 0x0401u);
  superfriendo_core_bus_write(s, 0x002118u, 0x02u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002119u, 0x04u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR); /* palette group 1 */
  s0_ppu_set_vram_addr(s, 0x077Fu); /* 32x32 map cell (31,27) */
  superfriendo_core_bus_write(s, 0x002118u, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002119u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002121u, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002122u, 0x1Fu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002122u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002121u, 6u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002122u, 0xE0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002122u, 0x03u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x00212Cu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002100u, 0x0Fu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  boundary = field - s->phase0;
  CHECK(SUPERFRIENDO_SNES_FRAME_BYTES == SUPERFRIENDO_SNES_VISIBLE_WIDTH * SUPERFRIENDO_SNES_VISIBLE_HEIGHT * 2u);
  CHECK(boundary > s->clock + 6u && boundary < SUPERFRIENDO_RUN_TARGET_MAX);
  s->clock = boundary - 6u;
  superfriendo_core_bus_write(s, 0x002105u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->fault == SUPERFRIENDO_FAULT_NONE && s->snes_frame_id == 1u && s->snes_frame_clock == boundary);
  CHECK(sizeof(s->snes_framebuffer) == SUPERFRIENDO_SNES_FRAME_BYTES);
  CHECK(s->snes_framebuffer[0] == 0x1Fu && s->snes_framebuffer[1] == 0u);
  CHECK(s->snes_framebuffer[2] == 0u && s->snes_framebuffer[3] == 0u);
  CHECK(s->snes_framebuffer[8u * 2u] == 0xE0u && s->snes_framebuffer[8u * 2u + 1u] == 0x03u);
  CHECK(s->snes_framebuffer[2u * SUPERFRIENDO_SNES_VISIBLE_WIDTH] == 0u);
  if (s->snes_framebuffer[SUPERFRIENDO_SNES_FRAME_BYTES - 2u] != 0x1Fu ||
      s->snes_framebuffer[SUPERFRIENDO_SNES_FRAME_BYTES - 1u] != 0u)
    case_failf("bottom-right expected red got %02x%02x map=%02x%02x tile=%02x/%02x cgram=%02x%02x regs=%02x/%02x/%02x",
               (unsigned)s->snes_framebuffer[SUPERFRIENDO_SNES_FRAME_BYTES - 1u],
               (unsigned)s->snes_framebuffer[SUPERFRIENDO_SNES_FRAME_BYTES - 2u], (unsigned)s->snes_vram[0x0EFFu],
               (unsigned)s->snes_vram[0x0EFEu], (unsigned)s->snes_vram[30u], (unsigned)s->snes_vram[31u],
               (unsigned)s->snes_cgram[3u], (unsigned)s->snes_cgram[2u], (unsigned)s->snes_ppu_bg1sc,
               (unsigned)s->snes_ppu_bg12nba, (unsigned)s->snes_ppu_tm);

  /* Forced blank before the next field makes the full second snapshot black. */
  superfriendo_core_bus_write(s, 0x002100u, 0x80u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(superfriendo_core_sys_run(s, boundary + field) == SUPERFRIENDO_RUN_TARGET);
  if (s->fault != SUPERFRIENDO_FAULT_NONE || s->snes_frame_id != 2u || s->snes_frame_time != field)
    case_failf("forced-blank frame expected id=2 time=%llu fault=0, got id=%llu time=%llu fault=%u",
               (unsigned long long)field, (unsigned long long)s->snes_frame_id,
               (unsigned long long)s->snes_frame_time, (unsigned)s->fault);
  /* D6-01 (plan 06-03): line 0 was rendered at its boundary, before the forced-blank write (effect at line 0,
   * h=6) could apply; the write takes effect from line 1, so every other line is black. */
  CHECK(s->snes_framebuffer[0] == 0x1Fu && s->snes_framebuffer[1] == 0u);
  CHECK(s->snes_framebuffer[2u * SUPERFRIENDO_SNES_VISIBLE_WIDTH] == 0u && s->snes_framebuffer[2u * SUPERFRIENDO_SNES_VISIBLE_WIDTH + 1u] == 0u);
  CHECK(s->snes_framebuffer[SUPERFRIENDO_SNES_FRAME_BYTES - 2u] == 0u);
  CHECK(s->snes_framebuffer[SUPERFRIENDO_SNES_FRAME_BYTES - 1u] == 0u);
  serialized = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(serialized != NULL);
  CHECK(superfriendo_core_sys_write_state(s, serialized, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(serialized[ppu_at] == 0x80u && serialized[ppu_at + 8u] == 0x04u && serialized[ppu_at + 16u] == 0x81u);
  CHECK(serialized[vram_at + 30u] == 0x01u && serialized[vram_at + 33u] == 0x80u);
  CHECK(serialized[vram_at + 0x0EFEu] == 0x01u && serialized[vram_at + 0x0EFFu] == 0u);
  CHECK(serialized[cgram_at + 2u] == 0x1Fu && serialized[cgram_at + 12u] == 0xE0u &&
        serialized[cgram_at + 13u] == 0x03u);
  free(serialized);
  free(before);
  free(snes);
  free(image);
}

static void s0_ppu_set_vram_addr(superfriendo_core_sys *s, uint32_t word) {
  superfriendo_core_bus_write(s, 0x002116u, word & 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002117u, (word >> 8) & 0x7Fu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
}

static void case_s0_ppu_increments(void) {
  static const uint8_t selectors[4] = {0u, 1u, 2u, 3u};
  static const uint32_t starts[4] = {0x0100u, 0x0200u, 0x0300u, 0x0400u};
  static const uint32_t steps[4] = {1u, 32u, 128u, 128u};
  const uint64_t seed = 0x0123456789ABCDEFULL;
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t i;
  uint32_t pack;
  s->halt = SUPERFRIENDO_HALT_STP;

  /* Seed each independently derived target word with unit increments, then test VMAIN's selector. */
  superfriendo_core_bus_write(s, 0x002115u, 0x00u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  for (i = 0u; i < 4u; i++) {
    uint32_t next = (starts[i] + steps[i]) & 0x7FFFu;
    superfriendo_core_bus_write(s, 0x002115u, 0x00u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
    s0_ppu_set_vram_addr(s, starts[i]);
    superfriendo_core_bus_write(s, 0x002118u, 0x40u + i, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
    s0_ppu_set_vram_addr(s, next);
    superfriendo_core_bus_write(s, 0x002118u, 0x80u + i, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);

    superfriendo_core_bus_write(s, 0x002115u, selectors[i], SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
    s0_ppu_set_vram_addr(s, starts[i]);
    pack = rd(s, 0x002139u, SUPERFRIENDO_PIN_VDA);
    if (SUPERFRIENDO_BUS_DRIVEN(pack) != 0xFFu || SUPERFRIENDO_BUS_BYTE(pack) != 0x40u + i)
      case_failf("VMAIN selector %u first low-port read expected %02x, got driven=%02x byte=%02x",
                 (unsigned)selectors[i], (unsigned)(0x40u + i), (unsigned)SUPERFRIENDO_BUS_DRIVEN(pack),
                 (unsigned)SUPERFRIENDO_BUS_BYTE(pack));
    pack = rd(s, 0x002139u, SUPERFRIENDO_PIN_VDA);
    if (SUPERFRIENDO_BUS_DRIVEN(pack) != 0xFFu || SUPERFRIENDO_BUS_BYTE(pack) != 0x40u + i)
      case_failf("VMAIN selector %u second read expected the buffered first word %02x, got driven=%02x byte=%02x",
                 (unsigned)selectors[i], (unsigned)(0x40u + i), (unsigned)SUPERFRIENDO_BUS_DRIVEN(pack),
                 (unsigned)SUPERFRIENDO_BUS_BYTE(pack));
    pack = rd(s, 0x002139u, SUPERFRIENDO_PIN_VDA);
    if (SUPERFRIENDO_BUS_DRIVEN(pack) != 0xFFu || SUPERFRIENDO_BUS_BYTE(pack) != 0x80u + i)
      case_failf("VMAIN selector %u expected next word %04x after %u, got driven=%02x byte=%02x",
                 (unsigned)selectors[i], (unsigned)next, (unsigned)steps[i], (unsigned)SUPERFRIENDO_BUS_DRIVEN(pack),
                 (unsigned)SUPERFRIENDO_BUS_BYTE(pack));
  }

  /* A remap-mode write now applies the documented address translation instead of being dropped: at word
   * 0x0500 the RR=1 (VMAIN=$04) remap is identity because the low eight address bits are zero, so the $2118
   * write lands at snes_vram[0x0A00]. The $2139 read path stays open-bus under a remap mode (unchanged). */
  superfriendo_core_bus_write(s, 0x002115u, 0x00u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  s0_ppu_set_vram_addr(s, 0x0500u);
  superfriendo_core_bus_write(s, 0x002118u, 0x5Au, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002115u, 0x04u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  s0_ppu_set_vram_addr(s, 0x0500u);
  superfriendo_core_bus_write(s, 0x002118u, 0xEEu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->snes_vram[0x0A00u] == 0xEEu); /* RR=1 at word 0x0500 is identity */
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPU, 0xA6u);
  pack = superfriendo_core_bus_peek(s, 0x002139u);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(pack) == 0u && SUPERFRIENDO_BUS_BYTE(pack) == 0xA6u);
  pack = rd(s, 0x002139u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(pack) == 0u && SUPERFRIENDO_BUS_BYTE(pack) == 0xA6u);
  superfriendo_core_bus_write(s, 0x002115u, 0x00u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  s0_ppu_set_vram_addr(s, 0x0500u);
  pack = rd(s, 0x002139u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(pack) == 0xFFu && SUPERFRIENDO_BUS_BYTE(pack) == 0xEEu);
  free(snes);
  free(image);
}

static void s0_ppu_seed_red_backdrop(superfriendo_core_sys *s) {
  superfriendo_core_bus_write(s, 0x002121u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002122u, 0x1Fu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002122u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002100u, 0x0Fu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
}

static void s0_ppu_write_at_effect(superfriendo_core_sys *s, uint64_t effect, uint32_t reg, uint8_t value) {
  CHECK(effect >= 6u);
  s->clock = effect - 6u; /* $2100-$21FF is the candidate six-master-clock bus row. */
  superfriendo_core_bus_write(s, reg, value, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  if (s->clock != effect || s->fault != SUPERFRIENDO_FAULT_NONE)
    case_failf("PPU write %04x expected effect %llu, got clock=%llu fault=%u", (unsigned)reg,
               (unsigned long long)effect, (unsigned long long)s->clock, (unsigned)s->fault);
}

static void case_s0_ppu_timing(void) {
  const uint64_t seed = 0x0123456789ABCDEFULL;
  const uint64_t field = (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD;
  uint8_t *image_before;
  uint8_t *image_equal;
  uint8_t *image_after;
  superfriendo_core_snes *before = s0_new_program(seed, 0xDBu, 0u, 0u, &image_before);
  superfriendo_core_snes *equal = s0_new_program(seed, 0xDBu, 0u, 0u, &image_equal);
  superfriendo_core_snes *after = s0_new_program(seed, 0xDBu, 0u, 0u, &image_after);
  superfriendo_core_sys *b = &before->state;
  superfriendo_core_sys *e = &equal->state;
  superfriendo_core_sys *a = &after->state;
  uint64_t boundary = field - b->phase0;
  s0_ppu_seed_red_backdrop(b);
  s0_ppu_seed_red_backdrop(e);
  s0_ppu_seed_red_backdrop(a);
  b->halt = SUPERFRIENDO_HALT_STP;
  e->halt = SUPERFRIENDO_HALT_STP;
  a->halt = SUPERFRIENDO_HALT_STP;

  /* A brightness write one tick before C3 affects this frame; level 7 floors red 31 to 14. */
  s0_ppu_write_at_effect(b, boundary - 1u, 0x002100u, 0x07u);
  s0_ppu_write_at_effect(b, boundary + 5u, 0x002105u, 0u);
  if (b->snes_framebuffer[0] != 14u || b->snes_framebuffer[1] != 0u)
    case_failf("write at C3-1 expected brightness-scaled red 000e, got %02x%02x",
               (unsigned)b->snes_framebuffer[1], (unsigned)b->snes_framebuffer[0]);

  /* A forced-blank write tied to C3 observes the just-rendered red frame, then blanks the next one. */
  s0_ppu_write_at_effect(e, boundary, 0x002100u, 0x80u);
  if (e->snes_framebuffer[0] != 0x1Fu || e->snes_framebuffer[1] != 0u)
    case_failf("write tied to C3 expected prior red frame 001f, got %02x%02x",
               (unsigned)e->snes_framebuffer[1], (unsigned)e->snes_framebuffer[0]);
  CHECK(superfriendo_core_sys_run(e, boundary + field) == SUPERFRIENDO_RUN_TARGET);
  /* D6-01: line 0 of that field was rendered at the boundary tie, before the write applied; from line 1 on the
   * field is blanked. */
  CHECK(e->snes_framebuffer[0] == 0x1Fu && e->snes_framebuffer[1] == 0u);
  CHECK(e->snes_framebuffer[2u * SUPERFRIENDO_SNES_VISIBLE_WIDTH] == 0u && e->snes_framebuffer[2u * SUPERFRIENDO_SNES_VISIBLE_WIDTH + 1u] == 0u);

  /* A write one tick after C3 also leaves that completed frame intact. */
  s0_ppu_write_at_effect(a, boundary + 1u, 0x002100u, 0x80u);
  if (a->snes_framebuffer[0] != 0x1Fu || a->snes_framebuffer[1] != 0u)
    case_failf("write at C3+1 expected prior red frame 001f, got %02x%02x",
               (unsigned)a->snes_framebuffer[1], (unsigned)a->snes_framebuffer[0]);
  free(before);
  free(equal);
  free(after);
  free(image_before);
  free(image_equal);
  free(image_after);
}

static void case_s0_status_peek(void) {
  const uint64_t seed = 0x0123456789ABCDEFULL;
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint8_t *before = (uint8_t *)malloc(sizeof(*s));
  uint64_t event = s0_line_event_clock(s, 224u);
  uint64_t late;
  uint32_t peek;
  uint32_t vblank_peek;
  uint32_t read;
  uint32_t after;
  CHECK(before != NULL && event > 6u);
  s->halt = SUPERFRIENDO_HALT_STP;
  superfriendo_core_bus_write(s, 0x004200u, 0x80u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(superfriendo_core_sys_run(s, event - 6u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == event - 6u && s->snes_vblank == 0u);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPU, 0x35u);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU1, 0xA5u);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_PPU2, 0x5Au);
  superfriendo_core_debug_set_latch(s, SUPERFRIENDO_LATCH_CPUINT, 0xC3u);
  memcpy(before, s, sizeof(*s));
  peek = superfriendo_core_bus_peek(s, 0x004210u);
  vblank_peek = superfriendo_core_bus_peek(s, 0x004212u);
  CHECK(memcmp(before, s, sizeof(*s)) == 0);
  if (SUPERFRIENDO_BUS_DRIVEN(peek) != 0x8Fu || (SUPERFRIENDO_BUS_BYTE(peek) & 0x80u) != 0u)
    case_failf("pre-event NMI peek expected driven=8f flag=0, got pack=%08x", (unsigned)peek);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(vblank_peek) == 0xC1u && (SUPERFRIENDO_BUS_BYTE(vblank_peek) & 0x81u) == 0u);
  read = rd(s, 0x004210u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->clock == event && s->snes_vblank == 1u);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(read) == 0x8Fu && SUPERFRIENDO_BUS_BYTE(read) == 0xB2u);
  after = superfriendo_core_bus_peek(s, 0x004210u);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(after) == 0x8Fu && (SUPERFRIENDO_BUS_BYTE(after) & 0x80u) == 0u);
  vblank_peek = superfriendo_core_bus_peek(s, 0x004212u);
  CHECK(SUPERFRIENDO_BUS_DRIVEN(vblank_peek) == 0xC1u && (SUPERFRIENDO_BUS_BYTE(vblank_peek) & 0x81u) == 0x80u);
  CHECK(s->latch_cpu == 0xB2u && s->latch_ppu1 == 0xA5u && s->latch_ppu2 == 0x5Au && s->latch_cpuint == 0xC3u);
  CHECK(s->nmi_edge_at == event); /* reading status clears the flag, not an already latched NMI edge */
  superfriendo_core_bus_write(s, 0x004200u, 0x80u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->nmi_edge_at == event);
  superfriendo_core_bus_write(s, 0x004200u, 0x80u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->nmi_edge_at == event); /* repeated writes do not replace/duplicate the pending edge */
  free(before);
  free(snes);
  free(image);

  /* Late enable with V-Blank status still unread: bit 7 going 0 to 1 is one NMI edge at the write's completion. */
  snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  s = &snes->state;
  event = s0_line_event_clock(s, 224u);
  s->halt = SUPERFRIENDO_HALT_STP;
  CHECK(superfriendo_core_sys_run(s, event) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_nmi_status == 1u && s->nmi_edge_at == ~(uint64_t)0u);
  superfriendo_core_bus_write(s, 0x004200u, 0x80u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  late = s->clock;
  CHECK(s->snes_nmi_status == 1u && s->nmi_edge_at == late);
  superfriendo_core_bus_write(s, 0x004200u, 0x80u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->snes_nmi_status == 1u && s->nmi_edge_at == late); /* one edge: bit 7 did not transition again */
  read = rd(s, 0x004210u, SUPERFRIENDO_PIN_VDA);
  CHECK((SUPERFRIENDO_BUS_BYTE(read) & 0x80u) != 0u && s->snes_nmi_status == 0u);
  CHECK(s->nmi_edge_at == late);
  free(snes);
  free(image);

  /* A read whose effect is one tick before V-Blank stays clear; the next read sees and acknowledges the edge. */
  snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  s = &snes->state;
  event = s0_line_event_clock(s, 224u);
  s->halt = SUPERFRIENDO_HALT_STP;
  CHECK(superfriendo_core_sys_run(s, event - 7u) == SUPERFRIENDO_RUN_TARGET);
  read = rd(s, 0x004210u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->clock == event - 1u && SUPERFRIENDO_BUS_DRIVEN(read) == 0x8Fu && (SUPERFRIENDO_BUS_BYTE(read) & 0x80u) == 0u);
  read = rd(s, 0x004210u, SUPERFRIENDO_PIN_VDA);
  CHECK(s->clock == event + 5u && SUPERFRIENDO_BUS_DRIVEN(read) == 0x8Fu && (SUPERFRIENDO_BUS_BYTE(read) & 0x80u) != 0u);
  after = superfriendo_core_bus_peek(s, 0x004210u);
  CHECK((SUPERFRIENDO_BUS_BYTE(after) & 0x80u) == 0u);
  superfriendo_core_bus_write(s, 0x004200u, 0x80u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->nmi_edge_at == ~(uint64_t)0u); /* acknowledged before late enable: no retroactive edge */
  superfriendo_core_bus_write(s, 0x004200u, 0x80u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->nmi_edge_at == ~(uint64_t)0u);
  free(snes);
  free(image);

  /* H-only compare uses the candidate four-master-clock step and is acknowledged after read sampling. */
  snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  s = &snes->state;
  s->halt = SUPERFRIENDO_HALT_STP;
  superfriendo_core_bus_write(s, 0x004207u, 2u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x004208u, 0u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x004200u, 0x10u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  {
    uint64_t h_phase = ((s->phase0 % SUPERFRIENDO_SNES_LINE_CLOCKS) + (s->clock % SUPERFRIENDO_SNES_LINE_CLOCKS)) % SUPERFRIENDO_SNES_LINE_CLOCKS;
    uint64_t h_delta = 8u > h_phase ? 8u - h_phase : SUPERFRIENDO_SNES_LINE_CLOCKS - h_phase + 8u;
    uint64_t h_event = s->clock + h_delta;
    CHECK(superfriendo_core_sys_run(s, h_event - 7u) == SUPERFRIENDO_RUN_TARGET);
    read = rd(s, 0x004211u, SUPERFRIENDO_PIN_VDA);
    CHECK(s->clock == h_event - 1u && (SUPERFRIENDO_BUS_BYTE(read) & 0x80u) == 0u);
    read = rd(s, 0x004211u, SUPERFRIENDO_PIN_VDA);
    CHECK(s->clock == h_event + 5u && (SUPERFRIENDO_BUS_BYTE(read) & 0x80u) != 0u);
    CHECK(s->snes_irq_status == 0u && s->irq_assert_at == ~(uint64_t)0u);
    CHECK(superfriendo_core_sys_run(s, h_event + SUPERFRIENDO_SNES_LINE_CLOCKS) == SUPERFRIENDO_RUN_TARGET);
    CHECK(s->snes_irq_status == 1u && s->irq_assert_at == h_event + SUPERFRIENDO_SNES_LINE_CLOCKS);
  }
  free(snes);
  free(image);
}

/* The output frame closes at the first beam wrap, independently of a guest-written verdict. */
static superfriendo_core_snes *s0_new_stopped_dma(uint8_t **image_out) {
  superfriendo_core_snes *snes = s0_new_program(0x0123456789ABCDEFULL, 0xDBu, 0u, 0u, image_out);
  snes->state.halt = SUPERFRIENDO_HALT_STP;
  return snes;
}

static void s0_dma_write_channel(superfriendo_core_sys *s, uint32_t channel, uint32_t control, uint32_t bbad,
                                uint32_t a_addr, uint32_t a_bank, uint32_t count) {
  uint32_t base = 0x004300u + (channel << 4);
  superfriendo_core_bus_write(s, base, control, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, base + 1u, bbad, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, base + 2u, a_addr & 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, base + 3u, (a_addr >> 8) & 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, base + 4u, a_bank, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, base + 5u, count & 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, base + 6u, (count >> 8) & 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
}

static uint32_t s0_dma_trace_window(superfriendo_core_sys *s, uint64_t start, uint64_t end,
                                    superfriendo_core_trace *out, uint32_t cap) {
  uint64_t first = s->trace_count > SUPERFRIENDO_TRACE_RECORDS ? s->trace_count - SUPERFRIENDO_TRACE_RECORDS : 0u;
  uint64_t i;
  uint32_t n = 0u;
  for (i = first; i < s->trace_count; i++) {
    superfriendo_core_trace *record = &s->trace[(uint32_t)(i & (SUPERFRIENDO_TRACE_RECORDS - 1u))];
    if (record->t_start >= start && record->t_start < end) {
      if (n < cap) out[n] = *record;
      n += 1u;
    }
  }
  return n;
}

static void case_s0_dma_extended_contract(void) {
  static const uint8_t patterns[8][4] = {
      {0u, 0u, 0u, 0u}, {0u, 1u, 0u, 1u}, {0u, 0u, 0u, 0u}, {0u, 0u, 1u, 1u},
      {0u, 1u, 2u, 3u}, {0u, 1u, 0u, 1u}, {0u, 0u, 0u, 0u}, {0u, 0u, 1u, 1u}};
  static const uint8_t values[4] = {0xA5u, 0x5Au, 0x3Cu, 0xC3u};
  uint32_t mode;
  for (mode = 0u; mode < 8u; mode++) {
    uint8_t *image;
    superfriendo_core_snes *snes = s0_new_stopped_dma(&image);
    superfriendo_core_sys *s = &snes->state;
    superfriendo_core_trace trace[8];
    uint32_t i;
    for (i = 0u; i < 4u; i++) s->wram[0x0200u + i] = values[i];
    s0_dma_write_channel(s, 0u, mode, 0x18u, 0x0200u, 0x7Eu, 4u);
    superfriendo_core_bus_write(s, 0x00420Bu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
    CHECK(superfriendo_core_sys_run(s, s->clock + 100u) == SUPERFRIENDO_RUN_TARGET);
    CHECK(s->fault == SUPERFRIENDO_FAULT_NONE && s->snes_dma_bytes_total == 4u && s->snes_dma_active == 0u);
    CHECK(s0_dma_trace_window(s, s->snes_dma_last_start, s->snes_dma_last_end, trace, 8u) == 8u);
    for (i = 0u; i < 4u; i++) {
      uint32_t read_addr = trace[i * 2u].w0 & 0xFFFFFFu;
      uint32_t write_addr = trace[i * 2u + 1u].w0 & 0xFFFFFFu;
      CHECK(read_addr == 0x7E0200u + i && trace[i * 2u].cost == 4u);
      CHECK((trace[i * 2u].w0 & (8u << 24)) == 0u && (trace[i * 2u].w1 & 0xFFu) == values[i]);
      if (write_addr != (0x002118u + patterns[mode][i]) || trace[i * 2u + 1u].cost != 4u)
        case_failf("DMA pattern mode=%u byte=%u expected B=%06x cost=4 got B=%06x cost=%u",
                   mode, i, (unsigned)(0x002118u + patterns[mode][i]), (unsigned)write_addr,
                   (unsigned)trace[i * 2u + 1u].cost);
      CHECK((trace[i * 2u + 1u].w0 & (8u << 24)) != 0u &&
            (trace[i * 2u + 1u].w1 & 0xFFu) == values[i]);
    }
    free(snes);
    free(image);
  }
  {
    uint8_t *image;
    superfriendo_core_snes *snes = s0_new_stopped_dma(&image);
    superfriendo_core_sys *s = &snes->state;
    superfriendo_core_trace trace[8];
    uint32_t i;
    s->wram[0x0200u] = 0x6Du;
    s0_dma_write_channel(s, 0u, 0x09u, 0x18u, 0x0200u, 0x7Eu, 4u); /* mode 1, adjust 01 => fixed A address */
    superfriendo_core_bus_write(s, 0x00420Bu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
    CHECK(superfriendo_core_sys_run(s, s->clock + 100u) == SUPERFRIENDO_RUN_TARGET);
    CHECK(s0_dma_trace_window(s, s->snes_dma_last_start, s->snes_dma_last_end, trace, 8u) == 8u);
    for (i = 0u; i < 4u; i++) {
      CHECK((trace[i * 2u].w0 & 0xFFFFFFu) == 0x7E0200u);
      CHECK((trace[i * 2u].w1 & 0xFFu) == 0x6Du);
    }
    free(snes);
    free(image);
  }
  {
    uint8_t *image;
    superfriendo_core_snes *snes = s0_new_stopped_dma(&image);
    superfriendo_core_sys *s = &snes->state;
    superfriendo_core_trace trace[8];
    uint32_t i;
    static const uint8_t descending[4] = {0xC3u, 0x3Cu, 0x5Au, 0xA5u};
    for (i = 0u; i < 4u; i++) s->wram[0x0202u - i] = descending[i];
    s0_dma_write_channel(s, 0u, 0x11u, 0x18u, 0x0202u, 0x7Eu, 4u); /* mode 1, adjust 10 => decrement A address */
    superfriendo_core_bus_write(s, 0x00420Bu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
    CHECK(superfriendo_core_sys_run(s, s->clock + 100u) == SUPERFRIENDO_RUN_TARGET);
    CHECK(s0_dma_trace_window(s, s->snes_dma_last_start, s->snes_dma_last_end, trace, 8u) == 8u);
    for (i = 0u; i < 4u; i++) {
      CHECK((trace[i * 2u].w0 & 0xFFFFFFu) == 0x7E0202u - i);
      CHECK((trace[i * 2u].w1 & 0xFFu) == descending[i]);
    }
    free(snes);
    free(image);
  }
  {
    uint8_t *image;
    superfriendo_core_snes *snes = s0_new_stopped_dma(&image);
    superfriendo_core_sys *s = &snes->state;
    static const uint8_t vram[4] = {0xA5u, 0x5Au, 0x3Cu, 0xC3u};
    /* The first word after setting the address is transferred twice (the VRAM read buffer). */
    static const uint8_t expected[6] = {0xA5u, 0x5Au, 0xA5u, 0x5Au, 0x3Cu, 0xC3u};
    uint32_t i;
    s->snes_ppu_vmain = 0x80u;
    for (i = 0u; i < 4u; i++) s->snes_vram[i] = vram[i];
    s0_ppu_set_vram_addr(s, 0u);
    s0_dma_write_channel(s, 0u, 0x81u, 0x39u, 0x0300u, 0x7Eu, 6u); /* B bus to A bus */
    superfriendo_core_bus_write(s, 0x00420Bu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
    CHECK(superfriendo_core_sys_run(s, s->clock + 100u) == SUPERFRIENDO_RUN_TARGET);
    for (i = 0u; i < 6u; i++) CHECK(s->wram[0x0300u + i] == expected[i]);
    free(snes);
    free(image);
  }
}

static void case_s0_dma_transfer(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_dma_guest(0x0123456789ABCDEFULL, &image);
  superfriendo_core_sys *s = &snes->state;
  const uint8_t expected[4] = {0xA5u, 0x5Au, 0x3Cu, 0xC3u};
  s->wram[0x0200u] = expected[0];
  s->wram[0x0201u] = expected[1];
  s->wram[0x0202u] = expected[2];
  s->wram[0x0203u] = expected[3];
  if (superfriendo_core_sys_run(s, 48000u) != SUPERFRIENDO_RUN_TARGET || s->fault != SUPERFRIENDO_FAULT_NONE)
    case_failf("DMA guest run failed fault=%u clock=%llu pc=%04x", (unsigned)s->fault,
               (unsigned long long)s->clock, (unsigned)s->pc);
  if (memcmp(s->snes_vram, expected, sizeof(expected)) != 0)
    case_failf("guest mode-1 DMA expected VRAM A5 5A 3C C3, got %02x %02x %02x %02x",
               (unsigned)s->snes_vram[0], (unsigned)s->snes_vram[1],
               (unsigned)s->snes_vram[2], (unsigned)s->snes_vram[3]);
  CHECK(s->wram[0x1F20u] == 0xD7u);
  printf("S0-DMA guest=mode1 channel=0 bytes=4 vram=4 expected=independent cpu-resumed=1\n");
  free(snes);
  free(image);
  case_s0_dma_extended_contract();
}

static void case_s0_dma_stall(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_dma_guest(0x0123456789ABCDEFULL, &image);
  superfriendo_core_sys *s = &snes->state;
  superfriendo_core_trace trace[8];
  uint8_t *serialized = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint64_t gap;
  CHECK(serialized != NULL);
  s->wram[0x0200u] = 0xA5u;
  s->wram[0x0201u] = 0x5Au;
  s->wram[0x0202u] = 0x3Cu;
  s->wram[0x0203u] = 0xC3u;
  CHECK(superfriendo_core_sys_run(s, 48000u) == SUPERFRIENDO_RUN_TARGET && s->fault == SUPERFRIENDO_FAULT_NONE);
  CHECK(s->snes_dma_bytes_total == 4u && s->snes_dma_active == 0u && s->snes_dma_pending_mask == 0u);
  CHECK(s->snes_dma_last_end == s->snes_dma_last_start + 32u);
  CHECK(s->hold_owner == SUPERFRIENDO_HOLD_DMA && s->hold_until == s->snes_dma_last_end);
  CHECK(s->stall_total >= 32u && s->stall_total <= 39u); /* 32 byte clocks plus <=7 alignment clocks */
  gap = s->stall_total - 32u;
  CHECK(s0_dma_trace_window(s, s->snes_dma_last_start, s->snes_dma_last_end, trace, 8u) == 8u);
  CHECK(trace[0].stall == gap);
  for (uint32_t i = 1u; i < 8u; i++) CHECK(trace[i].stall == 0u);
  CHECK(s->wram[0x1F20u] == 0xD7u); /* the CPU reached the marker after DMA released the seam */
  CHECK(superfriendo_core_sys_write_state(s, serialized, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(serialized[SUPERFRIENDO_SNES_STATE_BYTES - SUPERFRIENDO_SNES_APPENDED_BYTES - SUPERFRIENDO_SNES_AUDIO_STATE_BYTES - 8u] == 4u);
  for (uint32_t i = 1u; i < 8u; i++)
    CHECK(serialized[SUPERFRIENDO_SNES_STATE_BYTES - SUPERFRIENDO_SNES_APPENDED_BYTES - SUPERFRIENDO_SNES_AUDIO_STATE_BYTES - 8u + i] == 0u);
  free(serialized);
  free(snes);
  free(image);

  /* Both interrupt sources remain timestamped while WAI is held behind a long DMA request. */
  {
    uint8_t *interrupt_image;
    superfriendo_core_snes *interrupt_snes = s0_new_interrupt_program(0x0123456789ABCDEFULL, &interrupt_image);
    superfriendo_core_sys *interrupts = &interrupt_snes->state;
    uint64_t vblank = s0_line_event_clock(interrupts, 224u);
    uint64_t held_pc;
    uint64_t input_at;
    uint32_t attempts = 0u;
    uint32_t held_outside_vblank = 0u;
    CHECK(superfriendo_core_sys_run(interrupts, vblank - 10000u) == SUPERFRIENDO_RUN_TARGET);
    CHECK(interrupts->halt == SUPERFRIENDO_HALT_WAI && interrupts->snes_nmitimen == 0xA0u);
    held_pc = interrupts->pc;
    interrupts->wram[0x0400u] = 0x5Cu;
    /* control 0x40 = mode 0, adjust 00: increment; bit 6 is HDMA-indirect only and general DMA ignores it; the
     * zero count (65,536 bytes) is the subject, not the source step. */
    s0_dma_write_channel(interrupts, 0u, 0x40u, 0x18u, 0x0400u, 0x7Eu, 0u);
    superfriendo_core_bus_write(interrupts, 0x00420Bu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
    input_at = interrupts->clock + 100u; /* This timestamp lands inside the 65,536-byte DMA hold. */
    CHECK(superfriendo_core_snes_queue_input(interrupts, 0u, 0x0321u, input_at) == SUPERFRIENDO_SNES_INPUT_OK);
    while (interrupts->snes_dma_active != 0u || interrupts->snes_dma_pending_mask != 0u) {
      if (attempts++ >= 10u) case_failf("interrupt DMA did not resume within bounded calls");
      CHECK(superfriendo_core_sys_run(interrupts, interrupts->clock + 100000u) == SUPERFRIENDO_RUN_TARGET);
      CHECK(interrupts->fault == SUPERFRIENDO_FAULT_NONE);
      if (interrupts->snes_frame_id != 0u && interrupts->snes_dma_active != 0u) {
        CHECK(interrupts->clock >= input_at && interrupts->snes_input_applied == 1u &&
              interrupts->snes_pad_buttons == 0x0321u);
        CHECK(interrupts->halt == SUPERFRIENDO_HALT_WAI && interrupts->pc == held_pc);
        /* Nothing reads $4210 while DMA holds the CPU: the RDNMI flag follows V-Blank, TIMEUP stays set. */
        CHECK(interrupts->snes_nmi_status == interrupts->snes_vblank && interrupts->snes_irq_status == 1u);
        CHECK(interrupts->nmi_edge_at == vblank && interrupts->irq_assert_at == vblank);
        CHECK((interrupts->pend & (SUPERFRIENDO_PEND_NMI | SUPERFRIENDO_PEND_IRQ)) == 0u);
        held_outside_vblank += 1u - interrupts->snes_vblank;
      }
    }
    CHECK(held_outside_vblank != 0u); /* at least one held sample is past V-Blank, where the flag must be clear */
    CHECK(interrupts->snes_dma_bytes_total == 65536u && interrupts->snes_dma_last_end > vblank);
    CHECK(interrupts->snes_input_applied == 1u && interrupts->snes_pad_buttons == 0x0321u);
    CHECK(superfriendo_core_sys_run(interrupts, interrupts->clock + 2000u) == SUPERFRIENDO_RUN_TARGET);
    CHECK(interrupts->wram[0x1F10u] == 1u && interrupts->wram[0x1F11u] == 1u);
    CHECK(interrupts->wram[0x1F30u] == 2u && interrupts->wram[0x1F31u] == 1u &&
          interrupts->wram[0x1F32u] == 2u);
    CHECK(interrupts->halt == SUPERFRIENDO_HALT_RUN && interrupts->nmi_edge_at == ~(uint64_t)0u &&
          interrupts->irq_assert_at == ~(uint64_t)0u);
    free(interrupt_snes);
    free(interrupt_image);
  }
}

static void s0_dma_set_coherent_timeline(superfriendo_core_sys *s, uint64_t clock, uint32_t line, uint32_t horizontal) {
  uint64_t field = (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD;
  uint64_t beam = (uint64_t)line * SUPERFRIENDO_SNES_LINE_CLOCKS + horizontal;
  uint64_t first_frame;
  uint64_t frames = 0u;
  uint64_t last_frame = 0u;
  s->phase0 = (beam + field - (clock % field)) % field;
  s->clock = clock;
  s->snes_line = line;
  s->snes_horizontal = horizontal;
  s->snes_vblank = line >= 224u ? 1u : 0u;
  s->snes_next_line_clock = clock + (uint64_t)(SUPERFRIENDO_SNES_LINE_CLOCKS - horizontal);
  s->snes_event_cursor = clock;
  /* 07-07: moving the audio clock with the forged timeline keeps the sample count (and so the SMP position) where it was;
   * otherwise the SMP would have to replay the forged gap, about 2^64 clocks of it. */
  s->snes_audio_clock = clock;
  first_frame = field - s->phase0;
  if (clock >= first_frame) {
    frames = 1u + (clock - first_frame) / field;
    last_frame = first_frame + (frames - 1u) * field;
  }
  s->snes_frame_id = frames;
  s->snes_last_frame_clock = last_frame;
  s->snes_frame_clock = last_frame;
  s->snes_frame_time = frames == 0u ? 0u : field;
  s->snes_pending_frame = 0u;
}

static void case_s0_dma_boundary(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_stopped_dma(&image);
  superfriendo_core_sys *s = &snes->state;
  uint64_t target = 600000u;
  uint64_t boundary = (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD - s->phase0;
  uint64_t grid = boundary & ~(uint64_t)7u;
  uint64_t before_bytes = s->snes_dma_bytes_total;
  uint32_t first_frame;
  if (grid == boundary) grid -= 8u;
  s->wram[0xFFFEu] = 0x11u;
  s->wram[0xFFFFu] = 0x22u;
  s->wram[0x0000u] = 0x33u;
  s->wram[0x0001u] = 0x44u;
  s0_dma_write_channel(s, 0u, 0u, 0x18u, 0xFFFEu, 0x7Eu, 10u);
  s->clock = grid - 6u; /* The $420B effect lands on the preceding absolute 8-clock edge. */
  superfriendo_core_bus_write(s, 0x00420Bu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->fault == SUPERFRIENDO_FAULT_NONE && s->clock == grid);
  CHECK(superfriendo_core_sys_run(s, target) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_frame_id == 1u && s->snes_pending_frame == 1u);
  CHECK(s->snes_dma_active == 1u && s->snes_dma_bytes_total == before_bytes + 1u);
  first_frame = (uint32_t)s->snes_frame_id;
  CHECK(superfriendo_core_sys_run(s, s->clock + 100u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_frame_id == first_frame && s->snes_dma_active == 0u);
  CHECK(s->snes_dma_bytes_total == before_bytes + 10u && s->snes_dma_last_end == s->snes_dma_last_start + 80u);
  CHECK(s->snes_vram[0] == 0x11u); /* the first complete byte survives the frame yield */

  /* control 0x40 = mode 0, adjust 00: increment. A1T returns to $FFFE because 65,536 increments wrap the 16-bit
   * offset; a fixed source would also read $FFFE, which is why the data byte below exists. */
  s->wram[0xFFFDu] = 0x5Au;
  s->snes_ppu_vmain = 0x80u;
  s->snes_ppu_vram_addr = 0u;
  s0_dma_write_channel(s, 0u, 0x40u, 0x18u, 0xFFFEu, 0x7Eu, 0u);
  superfriendo_core_bus_write(s, 0x00420Bu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  target = s->clock + 1000000u;
  CHECK(superfriendo_core_sys_run(s, target) == SUPERFRIENDO_RUN_TARGET);
  while (s->snes_dma_active != 0u) CHECK(superfriendo_core_sys_run(s, target) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_dma_bytes_total == before_bytes + 10u + 65536u);
  CHECK(s->snes_dma_regs[0][2] == 0xFEu && s->snes_dma_regs[0][3] == 0xFFu);
  CHECK(s->snes_dma_regs[0][5] == 0u && s->snes_dma_regs[0][6] == 0u);
  CHECK(s->snes_vram[0] == 0x5Au); /* the 65,536th read at $7E:FFFD survives */

  /* Two selected channels run in ascending priority and preserve each channel's B address. */
  s->wram[0x0300u] = 0xA1u;
  s->wram[0x0310u] = 0xB2u;
  s->snes_ppu_vmain = 0x80u;
  s->snes_ppu_vram_addr = 0u;
  s0_dma_write_channel(s, 0u, 0u, 0x18u, 0x0300u, 0x7Eu, 1u);
  s0_dma_write_channel(s, 1u, 0u, 0x19u, 0x0310u, 0x7Eu, 1u);
  superfriendo_core_bus_write(s, 0x00420Bu, 3u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(superfriendo_core_sys_run(s, s->clock + 100u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_dma_bytes_total == before_bytes + 10u + 65538u);
  CHECK(s->snes_vram[0] == 0xA1u && s->snes_vram[1] == 0xB2u);

  /* The documented 2^62 run-target ceiling is distinct from the u64 clock guard. */
  {
    uint8_t *ceiling_image;
    superfriendo_core_snes *ceiling_snes = s0_new_stopped_dma(&ceiling_image);
    superfriendo_core_sys *ceiling = &ceiling_snes->state;
    uint64_t old_clock;
    uint64_t old_accesses;
    uint64_t old_trace;
    uint64_t old_stall;
    s0_dma_write_channel(ceiling, 0u, 0u, 0x18u, 0x0200u, 0x7Eu, 1u);
    ceiling->wram[0x0200u] = 0x73u;
    superfriendo_core_bus_write(ceiling, 0x00420Bu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
    old_clock = ceiling->clock;
    old_accesses = ceiling->accesses;
    old_trace = ceiling->trace_count;
    old_stall = ceiling->stall_total;
    CHECK(superfriendo_core_sys_run(ceiling, SUPERFRIENDO_RUN_TARGET_MAX + 1u) == SUPERFRIENDO_RUN_REFUSED);
    CHECK(ceiling->clock == old_clock && ceiling->accesses == old_accesses &&
          ceiling->trace_count == old_trace && ceiling->stall_total == old_stall);
    CHECK(ceiling->snes_dma_pending_mask == 1u && ceiling->snes_dma_bytes_total == 0u &&
          ceiling->snes_dma_regs[0][5] == 1u);
    CHECK(superfriendo_core_sys_run(ceiling, SUPERFRIENDO_RUN_TARGET_MAX) == SUPERFRIENDO_RUN_TARGET);
    CHECK(ceiling->fault == SUPERFRIENDO_FAULT_NONE && ceiling->snes_dma_active == 0u &&
          ceiling->snes_dma_bytes_total == 1u && ceiling->snes_vram[0] == 0x73u);
    free(ceiling_snes);
    free(ceiling_image);
  }

  /* A coherent line-100 timeline near u64 max refuses the next whole byte before either half-access. */
  s0_dma_write_channel(s, 0u, 0u, 0x18u, 0x0400u, 0x7Eu, 2u);
  s->wram[0x0400u] = 0x6Cu;
  s0_dma_set_coherent_timeline(s, UINT64_MAX - 1016u, 100u, 1348u);
  CHECK(s->snes_next_line_clock == s->clock + 16u);
  superfriendo_core_bus_write(s, 0x00420Bu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  {
    uint64_t before_clock = s->clock;
    uint64_t before_accesses = s->accesses;
    uint64_t before_trace = s->trace_count;
    uint64_t before_stall = s->stall_total;
    uint32_t before_addr = s->snes_dma_regs[0][2] | (s->snes_dma_regs[0][3] << 8);
    uint32_t before_count = s->snes_dma_regs[0][5] | (s->snes_dma_regs[0][6] << 8);
    uint8_t before_vram = s->snes_vram[0];
    uint8_t before_source = s->wram[0x0400u];
    CHECK(superfriendo_core_sys_run(s, 0u) == SUPERFRIENDO_RUN_FAULT);
    CHECK(s->fault == SUPERFRIENDO_FAULT_TIME_RANGE && s->clock == before_clock);
    CHECK(s->accesses == before_accesses && s->trace_count == before_trace && s->stall_total == before_stall);
    CHECK((s->snes_dma_regs[0][2] | (s->snes_dma_regs[0][3] << 8)) == before_addr);
    CHECK((s->snes_dma_regs[0][5] | (s->snes_dma_regs[0][6] << 8)) == before_count);
    CHECK(s->snes_vram[0] == before_vram && s->wram[0x0400u] == before_source);
    CHECK(s->snes_dma_bytes_total == before_bytes + 10u + 65538u &&
          s->snes_dma_pending_mask == 1u && s->snes_dma_active == 0u);
  }
  free(snes);
  free(image);
}

static void case_s0_frame_boundary(void) {
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  superfriendo_core_sys *s;
  const char *refusal;
  uint64_t boundary;
  uint64_t target;
  CHECK(image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES && snes != NULL);
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, image, image_bytes);
  if (refusal != (const char *)0) case_failf("generated image refused: %s", refusal);
  s = &snes->state;
  boundary = 357368u - s->phase0; /* independently derived candidate field length minus power-on phase */
  target = boundary + 1u;
  CHECK(boundary > 0u && target < SUPERFRIENDO_RUN_TARGET_MAX);
  s->halt = SUPERFRIENDO_HALT_STP; /* isolate the timeline from CPU verdict writes and instruction timing */
  CHECK(superfriendo_core_sys_run(s, target) == SUPERFRIENDO_RUN_TARGET);
  if (s->clock != boundary)
    case_failf("first frame wrap expected clock=%llu, got clock=%llu", (unsigned long long)boundary,
               (unsigned long long)s->clock);
  CHECK(s->snes_frame_id == 1u && s->snes_frame_clock == boundary && s->snes_frame_time == boundary);
  CHECK(s->snes_pending_frame == 1u && s->snes_vblank == 0u && s->snes_line == 0u);
  free(snes);
  free(image);
}

static void case_s0_event_threshold(void) {
  const uint64_t seed = 0x0123456789ABCDEFULL;
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t line_before = s->snes_line;
  uint32_t line_after = line_before + 1u;
  uint64_t line_event = (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS - (s->phase0 % SUPERFRIENDO_SNES_LINE_CLOCKS);
  uint64_t first_frame = (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD - s->phase0;
  uint64_t want_next_line;
  if (line_after == SUPERFRIENDO_SNES_LINES_PER_FIELD) line_after = 0u;
  CHECK(line_event > 0u && first_frame > line_event);
  CHECK(first_frame == (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD - s->phase0);
  s->halt = SUPERFRIENDO_HALT_STP;
  CHECK(superfriendo_core_sys_run(s, line_event - 1u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == line_event - 1u && s->snes_line == line_before && s->snes_frame_id == 0u);
  CHECK(superfriendo_core_sys_run(s, line_event) == SUPERFRIENDO_RUN_TARGET);
  want_next_line = line_event + SUPERFRIENDO_SNES_LINE_CLOCKS;
  CHECK(s->clock == line_event && s->snes_line == line_after && s->snes_next_line_clock == want_next_line);
  if (line_after == 0u) CHECK(s->snes_frame_id == 1u && s->snes_pending_frame == 1u);
  else CHECK(s->snes_frame_id == 0u && s->snes_pending_frame == 0u);
  CHECK(superfriendo_core_sys_run(s, line_event + 1u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == line_event + 1u && s->snes_line == line_after && s->snes_next_line_clock == want_next_line);
  free(snes);
  free(image);

  snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  s = &snes->state;
  first_frame = (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD - s->phase0;
  s->halt = SUPERFRIENDO_HALT_STP;
  CHECK(superfriendo_core_sys_run(s, first_frame - 1u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_frame_id == 0u && s->snes_pending_frame == 0u);
  CHECK(superfriendo_core_sys_run(s, first_frame) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == first_frame && s->snes_line == 0u && s->snes_vblank == 0u);
  CHECK(s->snes_frame_id == 1u && s->snes_frame_clock == first_frame && s->snes_frame_time == first_frame);
  CHECK(s->snes_field == 0u && s->snes_pending_frame == 1u);
  CHECK(superfriendo_core_sys_run(s, first_frame + 1u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_frame_id == 1u && s->snes_pending_frame == 0u);
  printf("S0-BEAM event=wrap line=0 clock=%llu frame_id=%llu frame_time=%llu tie_order=line-vblank-frame\n",
         (unsigned long long)s->snes_frame_clock, (unsigned long long)s->snes_frame_id,
         (unsigned long long)s->snes_frame_time);
  free(snes);
  free(image);

  snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  s = &snes->state;
  {
    uint32_t start_line = s->snes_line;
    uint32_t lines = (224u + SUPERFRIENDO_SNES_LINES_PER_FIELD - start_line) % SUPERFRIENDO_SNES_LINES_PER_FIELD;
    uint64_t vblank_event;
    if (lines == 0u) lines = SUPERFRIENDO_SNES_LINES_PER_FIELD;
    vblank_event = (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS - (s->phase0 % SUPERFRIENDO_SNES_LINE_CLOCKS) +
                   (uint64_t)(lines - 1u) * SUPERFRIENDO_SNES_LINE_CLOCKS;
    s->halt = SUPERFRIENDO_HALT_STP;
    if (vblank_event > first_frame) CHECK(superfriendo_core_sys_run(s, first_frame) == SUPERFRIENDO_RUN_TARGET);
    CHECK(superfriendo_core_sys_run(s, vblank_event - 1u) == SUPERFRIENDO_RUN_TARGET);
    CHECK(s->snes_vblank == 0u && s->snes_frame_id == (vblank_event > first_frame ? 1u : 0u));
    CHECK(superfriendo_core_sys_run(s, vblank_event) == SUPERFRIENDO_RUN_TARGET);
    CHECK(s->snes_line == 224u && s->snes_vblank == 1u);
    CHECK(s->snes_frame_id == (vblank_event > first_frame ? 1u : 0u));
    CHECK(superfriendo_core_sys_run(s, vblank_event + 1u) == SUPERFRIENDO_RUN_TARGET);
    CHECK(s->snes_line == 224u && s->snes_vblank == 1u);
    CHECK(s->snes_frame_id == (vblank_event > first_frame ? 1u : 0u));
    printf("S0-BEAM event=vblank-start line=224 clock=%llu frame_id=%llu\n",
           (unsigned long long)vblank_event, (unsigned long long)s->snes_frame_id);
  }
  free(snes);
  free(image);
}

static uint32_t s0_state_u32(const uint8_t *state, uint32_t offset) {
  return (uint32_t)state[offset] | ((uint32_t)state[offset + 1u] << 8) |
         ((uint32_t)state[offset + 2u] << 16) | ((uint32_t)state[offset + 3u] << 24);
}

static uint64_t s0_state_u64(const uint8_t *state, uint32_t offset) {
  uint32_t i;
  uint64_t value = 0u;
  for (i = 0u; i < 8u; i++) value |= (uint64_t)state[offset + i] << (8u * i);
  return value;
}

static void case_s0_pad_boundary(void) {
  uint8_t *image_a;
  uint8_t *image_b;
  superfriendo_core_snes *a = s0_new_stopped_dma(&image_a);
  superfriendo_core_snes *b = s0_new_stopped_dma(&image_b);
  superfriendo_core_sys *sa = &a->state;
  superfriendo_core_sys *sb = &b->state;
  uint8_t *before = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *after = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *other = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint64_t event_at;
  uint32_t input_start = SUPERFRIENDO_SYS_STATE_BYTES + 4u + (12u * 4u) + (8u * 1u);
  superfriendo_core_sys *unloaded = new_sys();
  CHECK(before != NULL && after != NULL && other != NULL && unloaded != NULL);
  CHECK(superfriendo_core_sys_run(sa, 20u) == SUPERFRIENDO_RUN_TARGET && superfriendo_core_sys_run(sb, 20u) == SUPERFRIENDO_RUN_TARGET);

  CHECK(superfriendo_core_sys_write_state(sa, before, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_snes_queue_input(sa, 1u, 1u, sa->clock) == SUPERFRIENDO_SNES_INPUT_BAD_ARG);
  CHECK(superfriendo_core_sys_write_state(sa, after, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  CHECK(superfriendo_core_snes_queue_input(sa, 0u, 0x1000u, sa->clock) == SUPERFRIENDO_SNES_INPUT_BAD_ARG);
  CHECK(superfriendo_core_sys_write_state(sa, after, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  CHECK(superfriendo_core_snes_queue_input(sa, 0u, 1u, sa->clock - 1u) == SUPERFRIENDO_SNES_INPUT_BAD_ARG);
  CHECK(superfriendo_core_sys_write_state(sa, after, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  CHECK(superfriendo_core_snes_queue_input(unloaded, 0u, 1u, 0u) == SUPERFRIENDO_SNES_INPUT_BAD_ARG);
  CHECK(unloaded->clock == 0u && unloaded->snes_input_count == 0u && unloaded->snes_input_has_last == 0u);

  event_at = sa->clock + 8u;
  CHECK(superfriendo_core_snes_queue_input(sa, 0u, 1u, event_at) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_sys_write_state(sa, before, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_sys_write_state(sb, other, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(before, other, SUPERFRIENDO_SNES_STATE_BYTES) != 0 && sb->snes_input_count == 0u);
  CHECK(s0_state_u32(before, input_start + 8u) == 1u);
  CHECK(s0_state_u64(before, input_start + 44u) == event_at);
  CHECK(s0_state_u64(before, input_start + 76u) == event_at);
  CHECK(s0_state_u32(before, input_start + 204u) == 1u);

  CHECK(SUPERFRIENDO_BUS_DRIVEN(superfriendo_core_bus_peek(sa, 0x004016u)) == 1u);
  CHECK(SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(sa, 0x004218u)) == 0u);
  CHECK(superfriendo_core_sys_write_state(sa, after, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0 && sa->accesses == sb->accesses);
  CHECK(superfriendo_core_snes_queue_input(sa, 0u, 2u, event_at - 1u) == SUPERFRIENDO_SNES_INPUT_BAD_ARG);
  CHECK(superfriendo_core_sys_write_state(sa, after, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);

  for (uint32_t i = 1u; i < SUPERFRIENDO_SNES_INPUT_QUEUE_CAP; i++)
    CHECK(superfriendo_core_snes_queue_input(sa, 0u, i, event_at) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(sa->snes_input_count == SUPERFRIENDO_SNES_INPUT_QUEUE_CAP);
  CHECK(superfriendo_core_sys_write_state(sa, before, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_snes_queue_input(sa, 0u, 0x0FFFu, event_at) == SUPERFRIENDO_SNES_INPUT_QUEUE_FULL);
  CHECK(superfriendo_core_sys_write_state(sa, after, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  CHECK(superfriendo_core_sys_run(sa, event_at) == SUPERFRIENDO_RUN_TARGET && sa->fault == SUPERFRIENDO_FAULT_NONE);
  CHECK(sa->snes_input_applied == SUPERFRIENDO_SNES_INPUT_QUEUE_CAP && sa->snes_input_count == 0u);
  CHECK(sa->snes_pad_buttons == SUPERFRIENDO_SNES_INPUT_QUEUE_CAP - 1u);

  CHECK(superfriendo_core_sys_write_state(sb, before, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_snes_queue_input(sb, 0u, 0x0ABCu, SUPERFRIENDO_RUN_TARGET_MAX) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_sys_write_state(sb, before, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_snes_queue_input(sb, 0u, 1u, SUPERFRIENDO_RUN_TARGET_MAX + 1u) == SUPERFRIENDO_SNES_INPUT_BAD_ARG);
  CHECK(superfriendo_core_sys_write_state(sb, after, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  CHECK(s0_state_u64(after, input_start + 76u) == SUPERFRIENDO_RUN_TARGET_MAX);
  CHECK(sb->snes_input_count == 1u && sb->snes_input_state[sb->snes_input_head] == 0x0ABCu);

  free(unloaded);
  free(before);
  free(after);
  free(other);
  free(a);
  free(b);
  free(image_a);
  free(image_b);
}

static uint64_t s0_audio_reference_total(uint64_t master_clock);
static uint32_t s0_audio_reference_remainder(uint64_t master_clock);

static void case_s0_frame_duration(void) {
  const uint64_t seed = 0x0123456789ABCDEFULL;
  const uint64_t field_clocks = (uint64_t)1364u * 262u; /* hand-derived candidate, independent of core fields */
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint64_t first = field_clocks - s->phase0;
  uint64_t second = first + field_clocks;
  uint8_t *state = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint32_t i;
  uint32_t audio_at;
  CHECK(state != NULL && first > 1000u);
  s->halt = SUPERFRIENDO_HALT_STP;
  /* Still inside V-Blank: the unread RDNMI flag is serialized set. */
  CHECK(superfriendo_core_sys_run(s, first - 1000u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(superfriendo_core_sys_write_state(s, state, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 12u) == 1u); /* V-Blank */
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 40u) == 1u); /* unacknowledged RDNMI flag */
  CHECK(superfriendo_core_sys_run(s, first + 100u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == first && s->snes_frame_id == 1u && s->snes_frame_time == first);
  CHECK(s->snes_frame_clock == first && s->snes_pending_frame == 1u);
  CHECK(superfriendo_core_sys_write_state(s, state, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(state[SUPERFRIENDO_SYS_STATE_BYTES] == 1u);
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 4u) == 0u);
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 12u) == 0u);
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 16u) == 0u);
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 20u) == SUPERFRIENDO_SNES_REGION_NTSC);
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 24u) == 1u);
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 28u) == 0u); /* NMITIMEN */
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 32u) == 0u); /* HTIME */
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 36u) == 0u); /* VTIME */
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 40u) == 0u); /* RDNMI flag cleared at the end of V-Blank */
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 44u) == 0u); /* IRQ status */
  CHECK(s0_state_u32(state, SUPERFRIENDO_SYS_STATE_BYTES + 48u) == 0u); /* no pending ack */
  CHECK(s0_state_u64(state, SUPERFRIENDO_SYS_STATE_BYTES + 52u) == first); /* event cursor */
  CHECK(s0_state_u64(state, SUPERFRIENDO_SYS_STATE_BYTES + 60u + SUPERFRIENDO_SNES_INPUT_STATE_BYTES) == first + SUPERFRIENDO_SNES_LINE_CLOCKS);
  CHECK(s0_state_u64(state, SUPERFRIENDO_SYS_STATE_BYTES + 68u + SUPERFRIENDO_SNES_INPUT_STATE_BYTES) == first);
  CHECK(s0_state_u64(state, SUPERFRIENDO_SYS_STATE_BYTES + 76u + SUPERFRIENDO_SNES_INPUT_STATE_BYTES) == first);
  CHECK(s0_state_u64(state, SUPERFRIENDO_SYS_STATE_BYTES + 84u + SUPERFRIENDO_SNES_INPUT_STATE_BYTES) == first);
  CHECK(s0_state_u64(state, SUPERFRIENDO_SYS_STATE_BYTES + 92u + SUPERFRIENDO_SNES_INPUT_STATE_BYTES) == 1u);
  for (i = SUPERFRIENDO_SYS_STATE_BYTES + 60u; i < SUPERFRIENDO_SYS_STATE_BYTES + 60u + SUPERFRIENDO_SNES_INPUT_STATE_BYTES; i++) CHECK(state[i] == 0u);
  audio_at = SUPERFRIENDO_SNES_STATE_BYTES - SUPERFRIENDO_SNES_APPENDED_BYTES - SUPERFRIENDO_SNES_AUDIO_STATE_BYTES;
  for (i = SUPERFRIENDO_SYS_STATE_BYTES + 100u + SUPERFRIENDO_SNES_INPUT_STATE_BYTES; i < audio_at; i++) CHECK(state[i] == 0u);
  CHECK(s0_state_u64(state, audio_at) == 0u);
  CHECK(s0_state_u64(state, audio_at + 8u) == first);
  CHECK(s0_state_u64(state, audio_at + 16u) == s0_audio_reference_total(first));
  CHECK(s0_state_u64(state, audio_at + 24u) == s0_audio_reference_total(first));
  CHECK(s0_state_u64(state, audio_at + 32u) == s0_audio_reference_total(first));
  CHECK(s0_state_u32(state, audio_at + 40u) == s0_audio_reference_remainder(first));
  CHECK(s0_state_u32(state, audio_at + 44u) == 0u);
  CHECK(superfriendo_core_sys_run(s, second + 100u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == second && s->snes_frame_id == 2u && s->snes_frame_time == field_clocks);
  CHECK(s->snes_frame_clock == second && s->snes_pending_frame == 1u);
  CHECK(superfriendo_core_sys_run(s, second + 100u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_frame_id == 2u && s->snes_pending_frame == 0u);
  free(state);
  free(snes);
  free(image);
}

/* Independent integer model for the candidate master-clock/sample ratio in D-01. */
static uint64_t s0_audio_reference_total(uint64_t master_clock) {
  const uint64_t test_denominator = 2684659u;
  const uint64_t test_numerator = 4000u;
  uint64_t quotient = master_clock / test_denominator;
  uint64_t remainder = master_clock % test_denominator;
  return quotient * test_numerator + (remainder * test_numerator) / test_denominator;
}

static uint32_t s0_audio_reference_remainder(uint64_t master_clock) {
  const uint64_t test_denominator = 2684659u;
  const uint64_t test_numerator = 4000u;
  return (uint32_t)(((master_clock % test_denominator) * test_numerator) % test_denominator);
}

static void case_s0_audio_count(void) {
  const uint64_t seed = 0x0123456789ABCDEFULL;
  const uint64_t endpoint = 50000u;
  static const uint64_t chunks[] = {1u, 7u, 137u, 997u, 5000u, 23117u, 50000u};
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint8_t *chunk_image;
  superfriendo_core_snes *chunked = s0_new_program(seed, 0xDBu, 0u, 0u, &chunk_image);
  superfriendo_core_sys *c = &chunked->state;
  uint32_t i;
  s->halt = SUPERFRIENDO_HALT_STP;
  CHECK(superfriendo_core_sys_run(s, endpoint) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == endpoint);
  CHECK(s->snes_audio_samples_total == s0_audio_reference_total(endpoint));
  CHECK(s->snes_audio_remainder == s0_audio_reference_remainder(endpoint));
  c->halt = SUPERFRIENDO_HALT_STP;
  for (i = 0u; i < (uint32_t)(sizeof chunks / sizeof chunks[0]); i++) {
    CHECK(superfriendo_core_sys_run(c, chunks[i]) == SUPERFRIENDO_RUN_TARGET);
    CHECK(c->clock == chunks[i]);
    CHECK(c->snes_audio_samples_total == s0_audio_reference_total(chunks[i]));
    CHECK(c->snes_audio_remainder == s0_audio_reference_remainder(chunks[i]));
  }
  CHECK(c->snes_audio_samples_total == s->snes_audio_samples_total);
  CHECK(c->snes_audio_remainder == s->snes_audio_remainder);
  free(snes);
  free(image);
  free(chunked);
  free(chunk_image);
}

static void case_s0_audio_phase(void) {
  const uint64_t seed = 0x0123456789ABCDEFULL;
  const uint64_t field_clocks = (uint64_t)1364u * 262u;
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint64_t first = field_clocks - s->phase0;
  uint64_t second = first + field_clocks;
  s->halt = SUPERFRIENDO_HALT_STP;
  CHECK(s->phase0 != 0u && s->snes_audio_epoch == 0u);
  CHECK(superfriendo_core_sys_run(s, first + 100u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == first && s->snes_frame_id == 1u);
  CHECK(s->snes_audio_clock == first);
  CHECK(s->snes_audio_samples_total == s0_audio_reference_total(first));
  CHECK(s->snes_audio_remainder == s0_audio_reference_remainder(first));
  CHECK(s->snes_audio_frame_samples == s0_audio_reference_total(first));
  CHECK(s->snes_audio_frame_origin_total == s0_audio_reference_total(first));
  CHECK(superfriendo_core_sys_run(s, second + 100u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == second && s->snes_frame_id == 2u);
  CHECK(s->snes_audio_frame_samples == s0_audio_reference_total(second) - s0_audio_reference_total(first));
  CHECK(s->snes_audio_samples_total == s0_audio_reference_total(second));
  CHECK(s->snes_audio_remainder == s0_audio_reference_remainder(second));
  free(snes);
  free(image);
}

static void case_s0_audio_range(void) {
  const uint64_t seed = 0x0123456789ABCDEFULL;
  const uint64_t start = SUPERFRIENDO_RUN_TARGET_MAX - 10000u;
  const uint64_t endpoint = SUPERFRIENDO_RUN_TARGET_MAX - 5000u;
  const uint64_t overflow_endpoint = SUPERFRIENDO_RUN_TARGET_MAX - 1000u;
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(seed, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  s->halt = SUPERFRIENDO_HALT_STP;
  s->clock = start;
  s->snes_event_cursor = start;
  s->snes_audio_clock = start;
  s->snes_audio_samples_total = s0_audio_reference_total(start);
  s->snes_audio_remainder = s0_audio_reference_remainder(start);
  /* 07-07: the forged audio phase must carry the APU's own position (DSP sample count and SMP cycle count) or the
   * invariant dsp_n == samples_total fails and the SMP would be asked to replay 2^62 clocks of time. */
  s->snes_apu_dsp_n = s->snes_audio_samples_total;
  s->snes_apu_cycles = s->snes_audio_samples_total * (uint64_t)SUPERFRIENDO_SNES_APU_SMP_PER_SAMPLE +
                       ((uint64_t)s->snes_audio_remainder * (uint64_t)SUPERFRIENDO_SNES_APU_SMP_PER_SAMPLE) / 2684659ull;
  s->snes_next_line_clock = SUPERFRIENDO_RUN_TARGET_MAX;
  s->snes_horizontal = (uint32_t)(start % SUPERFRIENDO_SNES_LINE_CLOCKS);
  CHECK(superfriendo_core_sys_run(s, endpoint) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == endpoint);
  CHECK(s->snes_audio_samples_total == s0_audio_reference_total(endpoint));
  CHECK(s->snes_audio_remainder == s0_audio_reference_remainder(endpoint));
  s->snes_audio_samples_total = UINT64_MAX - 1u;
  s->snes_audio_remainder = 0u;
  CHECK(superfriendo_core_sys_run(s, overflow_endpoint) == SUPERFRIENDO_RUN_FAULT);
  CHECK(s->fault == SUPERFRIENDO_FAULT_TIME_RANGE);
  CHECK(s->snes_audio_samples_total == UINT64_MAX - 1u);
  free(snes);
  free(image);
}

/* ---- Plan 07-07: the integrated APU. A real 65816 guest drives the clean-room IPL through $2140-$2143. ---- */

/* The SPC700 upload (ARAM $0200..): DIR table (SRCN 0 -> $0204, loop $0204), one BRR block (header $B3: range 11, filter 0,
 * loop and end set; sixteen nibbles of 4, so every decoded sample is (4 << 11) >> 1 = 4096), three pad bytes, then the
 * program at $0210: DSP writes through $F2/$F3 (FLG $20, DIR 2, voice 0 volumes $40/$20, pitch $1000, SRCN 0, GAIN mode
 * with direct gain $7F so the envelope is $7F * 16 = 2032, master volumes $40/$40, KON voice 0), then ports $F4 = $5A and
 * $F5 = $A5, then a branch-to-self. Hand-assembled; SPC700 opcodes: E8 MOV A,#; C4 MOV dp,A; 8F MOV dp,#imm (imm first); 2F BRA. */
#define APU_DSP(reg, val) 0x8Fu, (reg), 0xF2u, 0x8Fu, (val), 0xF3u
static const uint8_t k_apu_blob[] = {
    0x04u, 0x02u, 0x04u, 0x02u,                                           /* $0200 directory entry 0 */
    0xB3u, 0x44u, 0x44u, 0x44u, 0x44u, 0x44u, 0x44u, 0x44u, 0x44u,       /* $0204 BRR block */
    0x00u, 0x00u, 0x00u,                                                  /* $020D pad */
    APU_DSP(0x6Cu, 0x20u),                                                /* $0210 FLG: unmute, echo writes off */
    APU_DSP(0x5Du, 0x02u),                                                /* DIR page 2 */
    APU_DSP(0x00u, 0x40u),                                                /* V0 VOLL */
    APU_DSP(0x01u, 0x20u),                                                /* V0 VOLR */
    APU_DSP(0x03u, 0x10u),                                                /* V0 PH: pitch $1000 */
    APU_DSP(0x04u, 0x00u),                                                /* V0 SRCN */
    APU_DSP(0x05u, 0x00u),                                                /* V0 ADSR1 bit 7 clear: GAIN mode */
    APU_DSP(0x07u, 0x7Fu),                                                /* V0 GAIN direct $7F */
    APU_DSP(0x0Cu, 0x40u),                                                /* MVOLL */
    APU_DSP(0x1Cu, 0x40u),                                                /* MVOLR */
    APU_DSP(0x4Cu, 0x01u),                                                /* KON voice 0 */
    0xE8u, 0x5Au, 0xC4u, 0xF4u,                                           /* port 0 = $5A */
    0xE8u, 0xA5u, 0xC4u, 0xF5u,                                           /* port 1 = $A5 */
    0x2Fu, 0xFEu                                                          /* BRA self */
};
#define APU_BLOB_LEN ((uint32_t)sizeof(k_apu_blob))

/* The 65816 guest (emulation mode, 8-bit registers) at $8000; the blob is at $9000. WRAM $0010-$0016 receive what the
 * guest observed on the ports: $AA, $BB, the $CC echo, the execute echo, $5A, $A5, and a done marker. */
static const uint8_t k_apu_guest[] = {
    0x78u,                                                  /* 8000 SEI */
    0xADu, 0x40u, 0x21u, 0xC9u, 0xAAu, 0xD0u, 0xF9u,        /* 8001 wait port0 == $AA */
    0x8Du, 0x10u, 0x00u,                                    /* 8008 STA $0010 */
    0xADu, 0x41u, 0x21u, 0xC9u, 0xBBu, 0xD0u, 0xF9u,        /* 800B wait port1 == $BB */
    0x8Du, 0x11u, 0x00u,                                    /* 8012 STA $0011 */
    0xA9u, 0x00u, 0x8Du, 0x42u, 0x21u,                      /* 8015 destination low  = $00 */
    0xA9u, 0x02u, 0x8Du, 0x43u, 0x21u,                      /* 801A destination high = $02 */
    0xA9u, 0x01u, 0x8Du, 0x41u, 0x21u,                      /* 801F port1 = 1 (transfer) */
    0xA9u, 0xCCu, 0x8Du, 0x40u, 0x21u,                      /* 8024 port0 = $CC */
    0xADu, 0x40u, 0x21u, 0xC9u, 0xCCu, 0xD0u, 0xF9u,        /* 8029 wait echo $CC */
    0x8Du, 0x12u, 0x00u,                                    /* 8030 STA $0012 */
    0xA2u, 0x00u,                                           /* 8033 LDX #0 */
    0xBDu, 0x00u, 0x90u,                                    /* 8035 LDA $9000,X */
    0x8Du, 0x41u, 0x21u,                                    /* 8038 STA $2141 (data) */
    0x8Au,                                                  /* 803B TXA */
    0x8Du, 0x40u, 0x21u,                                    /* 803C STA $2140 (index) */
    0xCDu, 0x40u, 0x21u, 0xD0u, 0xFBu,                      /* 803F wait echo of the index */
    0xE8u,                                                  /* 8044 INX */
    0xE0u, 0x00u, 0xD0u, 0xECu,                             /* 8045 CPX #len (patched); BNE 8035 */
    0xA9u, 0x10u, 0x8Du, 0x42u, 0x21u,                      /* 8049 entry low  = $10 */
    0xA9u, 0x02u, 0x8Du, 0x43u, 0x21u,                      /* 804E entry high = $02 */
    0xA9u, 0x00u, 0x8Du, 0x41u, 0x21u,                      /* 8053 port1 = 0 (execute) */
    0xA9u, 0x00u, 0x8Du, 0x40u, 0x21u,                      /* 8058 port0 = len + 1 (patched at 8059) */
    0xADu, 0x40u, 0x21u, 0xC9u, 0x00u, 0xD0u, 0xF9u,        /* 805D wait echo len + 1 (patched at 8061) */
    0x8Du, 0x13u, 0x00u,                                    /* 8064 STA $0013 */
    0xADu, 0x40u, 0x21u, 0xC9u, 0x5Au, 0xD0u, 0xF9u,        /* 8067 wait the program's $5A */
    0x8Du, 0x14u, 0x00u,                                    /* 806E STA $0014 */
    0xADu, 0x41u, 0x21u, 0x8Du, 0x15u, 0x00u,               /* 8071 port1 ($A5) -> $0015 */
    0xA9u, 0x01u, 0x8Du, 0x16u, 0x00u,                      /* 8077 done marker */
    0x80u, 0xFEu                                            /* 807C BRA self */
};

#define APU_RUN_FRAMES 3u

/* variant: 0 the real guest; 1 the BRR header tampered (filter 1); 2 the guest sends $CD instead of the IPL's $CC command,
 * so the clean-room IPL never leaves its wait loop. */
static superfriendo_core_snes *apu_new_guest(uint32_t variant, uint8_t **image_out) {
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  CHECK(image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES && snes != NULL);
  memcpy(image, k_apu_guest, sizeof(k_apu_guest));
  memcpy(image + 0x1000u, k_apu_blob, sizeof(k_apu_blob));
  image[0x46u] = (uint8_t)sizeof(k_apu_blob);
  image[0x59u] = (uint8_t)(sizeof(k_apu_blob) + 1u);
  image[0x61u] = (uint8_t)(sizeof(k_apu_blob) + 1u);
  if (variant == 1u) image[0x1000u + 4u] = 0xB7u;
  if (variant == 2u) image[0x25u] = 0xCDu;
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, image, image_bytes);
  if (refusal != (const char *)0) case_failf("APU guest image refused: %s", refusal);
  *image_out = image;
  return snes;
}

static void apu_run_frames(superfriendo_core_sys *s, uint32_t frames) {
  uint32_t guard = 0u;
  while (s->snes_frame_id < (uint64_t)frames && guard < 10000u) {
    CHECK(superfriendo_core_sys_run(s, s->clock + 400000u) == SUPERFRIENDO_RUN_TARGET);
    guard += 1u;
  }
  CHECK(s->snes_frame_id >= (uint64_t)frames && s->fault == SUPERFRIENDO_FAULT_NONE);
}

static int32_t apu_sample(const superfriendo_core_sys *s, uint64_t n, uint32_t channel) {
  uint8_t pair[4];
  CHECK(superfriendo_core_snes_audio_copy(s, n, 1u, pair) == 1u);
  return (int32_t)(int16_t)(uint16_t)((uint32_t)pair[channel * 2u] | ((uint32_t)pair[channel * 2u + 1u] << 8));
}

/* Returns 1 when the stream matches the hand-derived note, 0 otherwise (the negative controls need a result, not an abort).
 * Derivation (docs/apu/dsp-model.md): decoded samples are 4096; after the five key-on silent samples voice 0 outputs, at
 * pitch $1000 and phase 0 (kernel weights 341, 1365, 342, 0), the interpolated values for k = 0, 1, 2, 3.. of
 * 0, ((4096 * 342) >> 11) * 2 = 1368, ((4096 * 1707) >> 11) * 2 = 6828, then 8192. Envelope 2032: out = (smp * 2032) >> 11 =
 * 1357, 6774, 8128. Left volume $40: (out * 64) >> 7 = 678, 3387, 4064 and master $40: 339, 1693, 2032. Right volume $20:
 * 339, 1693, 2032 then master $40: 169, 846, 1016. */
static int apu_note_matches(const superfriendo_core_sys *s, uint64_t *first_out) {
  static const uint8_t expected_s16le[] = {
      0x53u, 0x01u, 0xA9u, 0x00u, 0x9Du, 0x06u, 0x4Eu, 0x03u, 0xF0u, 0x07u, 0xF8u, 0x03u,
  };
  uint8_t copied_s16le[sizeof(expected_s16le)];
  const uint32_t frame_bytes = 4u;
  const uint32_t expected_frames = (uint32_t)(sizeof(expected_s16le) / frame_bytes);
  uint64_t n = s->snes_apu_dsp_n;
  uint64_t m;
  uint64_t i;
  int ok = 1;
  if (n > (uint64_t)SUPERFRIENDO_SNES_APU_RING_SAMPLES) return 0; /* the test windows stay inside the retained ring */
  for (m = 0u; m < n && apu_sample(s, m, 0u) == 0 && apu_sample(s, m, 1u) == 0; m++) {}
  if (m < 6u || m + 40u >= n) return 0;
  *first_out = m;
  if (superfriendo_core_snes_audio_copy(s, m, expected_frames, copied_s16le) == 0u) return 0;
  if (memcmp(copied_s16le, expected_s16le, sizeof(expected_s16le)) != 0) ok = 0;
  if (apu_sample(s, m, 0u) != 339 || apu_sample(s, m, 1u) != 169) ok = 0;
  if (apu_sample(s, m + 1u, 0u) != 1693 || apu_sample(s, m + 1u, 1u) != 846) ok = 0;
  for (i = 2u; i < 40u; i++) {
    if (apu_sample(s, m + i, 0u) != 2032 || apu_sample(s, m + i, 1u) != 1016) ok = 0;
  }
  return ok;
}

static void case_apu_ipl_upload_note(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = apu_new_guest(0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint64_t first = 0u;
  uint32_t i;
  apu_run_frames(s, APU_RUN_FRAMES);
  /* port handshake values the guest recorded: $AA and $BB from the IPL, the $CC echo, the execute echo, the program's replies */
  CHECK(s->wram[0x10] == 0xAAu && s->wram[0x11] == 0xBBu && s->wram[0x12] == 0xCCu);
  CHECK(s->wram[0x13] == (uint8_t)(sizeof(k_apu_blob) + 1u) && s->wram[0x14] == 0x5Au && s->wram[0x15] == 0xA5u);
  CHECK(s->wram[0x16] == 1u);
  /* the upload landed in ARAM through the IPL protocol, byte for byte */
  for (i = 0u; i < (uint32_t)sizeof(k_apu_blob); i++) CHECK(s->snes_spc.ram[0x200u + i] == k_apu_blob[i]);
  /* the SPC700 program drove the DSP: registers hold what it wrote, readable through the DSP and the SMP mirror */
  CHECK(s->snes_dsp.reg[0x6Cu] == 0x20u && s->snes_dsp.reg[0x5Du] == 0x02u && s->snes_dsp.reg[0x00u] == 0x40u &&
        s->snes_dsp.reg[0x01u] == 0x20u && s->snes_dsp.reg[0x03u] == 0x10u && s->snes_dsp.reg[0x07u] == 0x7Fu);
  CHECK(s->snes_spc.dsp_reg[0x6Cu] == 0x20u && s->snes_spc.dsp_reg[0x5Du] == 0x02u);
  CHECK(superfriendo_core_bus_peek(s, 0x002140u) == (0x5Au | 0xFF00u) && superfriendo_core_bus_peek(s, 0x002141u) == (0xA5u | 0xFF00u));
  CHECK(superfriendo_core_bus_peek(s, 0x002144u) == (0x5Au | 0xFF00u)); /* $2144 mirrors port 0 */
  /* the stream: native 32 kHz count equals the Phase 4 count model, and the hand-derived note is in it */
  CHECK(s->snes_apu_dsp_n == s->snes_audio_samples_total);
  CHECK(s->snes_audio_samples_total == s0_audio_reference_total(s->snes_audio_clock));
  CHECK(apu_note_matches(s, &first) == 1);
  CHECK(first >= 6u);
  /* the envelope and output registers of voice 0 and ENDX (the one-block loop ended at least once) */
  CHECK(s->snes_dsp.reg[0x08u] == 127u && s->snes_dsp.reg[0x09u] == 31u && (s->snes_dsp.reg[0x7Cu] & 1u) == 1u);
  /* the whole APU is in the serialized state: two identical runs serialize identically */
  {
    uint8_t *a = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
    uint8_t *b = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
    uint8_t *image2;
    superfriendo_core_snes *again = apu_new_guest(0u, &image2);
    CHECK(a != NULL && b != NULL);
    apu_run_frames(&again->state, APU_RUN_FRAMES);
    CHECK(superfriendo_core_sys_write_state(s, a, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
    CHECK(superfriendo_core_sys_write_state(&again->state, b, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
    CHECK(memcmp(a, b, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
    free(a);
    free(b);
    free(again);
    free(image2);
  }
  free(snes);
  free(image);
}

/* Negative controls: the same assertion function must reject a tampered upload and a guest that never completes the IPL
 * handshake, and the guest-visible handshake values must differ in the second. */
static void case_apu_negative_controls(void) {
  uint8_t *image1;
  uint8_t *image2;
  superfriendo_core_snes *tampered = apu_new_guest(1u, &image1);
  superfriendo_core_snes *stalled = apu_new_guest(2u, &image2);
  superfriendo_core_sys *t = &tampered->state;
  superfriendo_core_sys *s = &stalled->state;
  uint64_t first = 0u;
  uint64_t n;
  apu_run_frames(t, APU_RUN_FRAMES);
  apu_run_frames(s, APU_RUN_FRAMES);
  /* tampered BRR header (filter 1): the upload and handshake still complete, but the note is not the derived one */
  CHECK(t->wram[0x16] == 1u && t->wram[0x14] == 0x5Au);
  CHECK(apu_note_matches(t, &first) == 0);
  /* stalled: the IPL never sees $CC, so the guest never gets the echo, nothing is uploaded, ports still read $AA/$BB, silence */
  /* WRAM holds the seeded power-on pattern ($75 at $12, $B5 at $16 for this seed), so "never written" is not-the-guest-value */
  CHECK(s->wram[0x10] == 0xAAu && s->wram[0x11] == 0xBBu && s->wram[0x12] != 0xCCu && s->wram[0x16] != 1u);
  CHECK(superfriendo_core_bus_peek(s, 0x002140u) == (0xAAu | 0xFF00u) && superfriendo_core_bus_peek(s, 0x002141u) == (0xBBu | 0xFF00u));
  CHECK(s->snes_spc.ram[0x210u] == 0u);
  for (n = 0u; n < s->snes_apu_dsp_n && n < (uint64_t)SUPERFRIENDO_SNES_APU_RING_SAMPLES; n++) {
    CHECK(apu_sample(s, n, 0u) == 0 && apu_sample(s, n, 1u) == 0);
  }
  CHECK(apu_note_matches(s, &first) == 0);
  free(tampered);
  free(stalled);
  free(image1);
  free(image2);
}

/* Without any APU traffic the output is silent and the counts equal the Phase 4 count model. */
static void case_apu_silent_without_traffic(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(0x0123456789ABCDEFULL, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint64_t n;
  uint8_t pair[4];
  s->halt = SUPERFRIENDO_HALT_STP;
  while (s->clock < 900000u) CHECK(superfriendo_core_sys_run(s, 900000u) == SUPERFRIENDO_RUN_TARGET); /* a halted CPU yields at each frame */
  CHECK(s->clock == 900000u);
  CHECK(s->snes_audio_samples_total == s0_audio_reference_total(900000u));
  CHECK(s->snes_audio_remainder == s0_audio_reference_remainder(900000u));
  CHECK(s->snes_apu_dsp_n == s->snes_audio_samples_total && s->snes_audio_samples_total > 1000u);
  for (n = 0u; n < s->snes_apu_dsp_n; n++) {
    CHECK(superfriendo_core_snes_audio_copy(s, n, 1u, pair) == 1u);
    CHECK(pair[0] == 0u && pair[1] == 0u && pair[2] == 0u && pair[3] == 0u);
  }
  /* the IPL booted and waits for a command: $AA and $BB are on the ports, driven (not open bus) */
  CHECK(superfriendo_core_bus_peek(s, 0x002140u) == (0xAAu | 0xFF00u) && superfriendo_core_bus_peek(s, 0x002141u) == (0xBBu | 0xFF00u));
  CHECK(superfriendo_core_snes_audio_copy(s, 0u, SUPERFRIENDO_SNES_APU_RING_SAMPLES + 1u, pair) == 0u); /* over the ring */
  CHECK(superfriendo_core_snes_audio_copy(s, s->snes_apu_dsp_n, 1u, pair) == 0u);               /* not produced yet */
  free(snes);
  free(image);
}

/* The SMP catch-up stops exactly at the target (W1 gap closure). The SMP runs a NOP slide (2 cycles each, from RAM $0200) from
 * a zero cycle count. The audio count is 4000 samples for 2684659 master clocks with remainder 0 (docs: 4000 samples per
 * 2684659 clocks), and an SMP sample is 32 cycles, so the target is exactly 4000 * 32 = 128000 cycles. NOPs of 2 cycles reach
 * 128000 exactly (64000 instructions), and an instruction must not be started at the target: the cycle count must stay
 * 128000, the PC must be $0200 + 64000, and every sample was emitted. */
static void case_apu_catch_up_boundary(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(0x0123456789ABCDEFULL, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t i;
  s->halt = SUPERFRIENDO_HALT_STP;
  CHECK(s->snes_apu_cycles == 0u && s->snes_apu_dsp_n == 0u && s->snes_audio_samples_total == 0u);
  for (i = 0x0200u; i < 0xFA00u; i++) s->snes_spc.ram[i] = 0x00u; /* NOP */
  s->snes_spc.pc = 0x0200u;
  while (s->clock < 2684659u) CHECK(superfriendo_core_sys_run(s, 2684659u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock == 2684659u);
  CHECK(s->snes_audio_samples_total == 4000u && s->snes_audio_remainder == 0u && s->snes_apu_dsp_n == 4000u);
  CHECK(s->snes_apu_cycles == 128000u);
  CHECK(s->snes_spc.pc == (uint16_t)(0x0200u + 64000u));
  free(snes);
  free(image);
}

/* The four ports mirror every four bytes through $217F, and a write reaches the SMP side, not the PPU log. */
static void case_apu_port_mirror(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = s0_new_program(0x0123456789ABCDEFULL, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t log_before = s->snes_ppu_log_count;
  s->halt = SUPERFRIENDO_HALT_STP;
  superfriendo_core_bus_write(s, 0x002143u, 0x5Eu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  superfriendo_core_bus_write(s, 0x002177u, 0x6Fu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR); /* $2177 mirrors $2143 */
  superfriendo_core_bus_write(s, 0x002141u, 0x77u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  CHECK(s->snes_spc.in[3] == 0x6Fu && s->snes_spc.in[1] == 0x77u && s->snes_spc.in[0] == 0u);
  CHECK(s->snes_ppu_log_count == log_before);
  free(snes);
  free(image);
}

static void case_s0_frame_guest_modes(void) {
  static const uint8_t opcodes[3] = {0x80u, 0xCBu, 0xDBu}; /* BRA -2, WAI, STP */
  static const uint8_t operands[3] = {0xFEu, 0u, 0u};
  static const uint32_t halts[3] = {SUPERFRIENDO_HALT_RUN, SUPERFRIENDO_HALT_WAI, SUPERFRIENDO_HALT_STP};
  const uint64_t seed = 0x0123456789ABCDEFULL;
  uint32_t i;
  for (i = 0u; i < 3u; i++) {
    uint8_t *image;
    superfriendo_core_snes *snes = s0_new_program(seed, opcodes[i], operands[i], 0u, &image);
    superfriendo_core_sys *s = &snes->state;
    uint64_t boundary = (uint64_t)1364u * 262u - s->phase0;
    CHECK(boundary > 1000u);
    CHECK(superfriendo_core_sys_run(s, boundary + 100u) == SUPERFRIENDO_RUN_TARGET);
    CHECK(s->snes_frame_id == 1u && s->snes_pending_frame == 1u && s->clock >= boundary);
    CHECK(s->halt == halts[i]);
    if (i == 2u) CHECK(s->clock == boundary);
    else CHECK(s->clock - boundary <= (i == 1u ? 5u : 24u));
    if (i == 0u) {
      superfriendo_core_snes *reference = (superfriendo_core_snes *)malloc(sizeof(*reference));
      uint8_t *actual_state = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
      uint8_t *reference_state = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
      uint64_t continuation_target = boundary + 1000u;
      uint32_t steps = 0u;
      CHECK(reference != NULL && actual_state != NULL && reference_state != NULL);
      memcpy(reference, snes, sizeof(*reference));
      /* The published frame clock is exact even when this atomic BRA ends a few clocks later. */
      CHECK(s->snes_frame_clock == boundary && s->snes_frame_time == boundary);
      CHECK(s->fault == SUPERFRIENDO_FAULT_NONE);
      CHECK(superfriendo_core_sys_run(s, continuation_target) == SUPERFRIENDO_RUN_TARGET);
      while (reference->state.clock < continuation_target && steps < 10000u) {
        CHECK(superfriendo_core_cpu_step(&reference->state) != SUPERFRIENDO_STEP_FAULT);
        steps += 1u;
      }
      CHECK(reference->state.clock >= continuation_target && steps < 10000u);
      CHECK(reference->state.fault == SUPERFRIENDO_FAULT_NONE && s->fault == SUPERFRIENDO_FAULT_NONE);
      CHECK(reference->state.clock == s->clock);
      /* pending_frame is consumed per public run call, so compare at the same observation point. */
      reference->state.snes_pending_frame = s->snes_pending_frame;
      CHECK(superfriendo_core_sys_write_state(s, actual_state, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
      CHECK(superfriendo_core_sys_write_state(&reference->state, reference_state, SUPERFRIENDO_SNES_STATE_BYTES) ==
            SUPERFRIENDO_SNES_STATE_BYTES);
      CHECK(memcmp(actual_state, reference_state, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
      free(reference_state);
      free(actual_state);
      free(reference);
    }
    free(snes);
    free(image);
  }
}

static void case_s0_timeline_overflow(void) {
  uint8_t *image;
  uint32_t r;
  superfriendo_core_snes *snes = s0_new_program(0x0123456789ABCDEFULL, 0xDBu, 0u, 0u, &image);
  superfriendo_core_sys *s = &snes->state;
  uint8_t *before = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *after = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(before != NULL && after != NULL);
  CHECK(superfriendo_core_sys_write_state(s, before, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_sys_run(s, SUPERFRIENDO_RUN_TARGET_MAX + 1u) == SUPERFRIENDO_RUN_REFUSED);
  CHECK(superfriendo_core_sys_write_state(s, after, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0 && s->fault == SUPERFRIENDO_FAULT_NONE);
  s->halt = SUPERFRIENDO_HALT_STP;
  s->snes_next_line_clock = UINT64_MAX - 8u;
  CHECK(superfriendo_core_sys_run(s, 100u) == SUPERFRIENDO_RUN_FAULT);
  CHECK(s->fault == SUPERFRIENDO_FAULT_TIME_RANGE && s->clock == 0u && s->snes_frame_id == 0u);
  free(after);
  free(before);
  free(snes);
  free(image);

  snes = s0_new_program(0x0123456789ABCDEFULL, 0xDBu, 0u, 0u, &image);
  s = &snes->state;
  s->clock = UINT64_MAX - 8u;
  s->snes_line = 223u;
  s->snes_next_line_clock = UINT64_MAX - 1u;
  r = rd(s, 0x008000u, SUPERFRIENDO_PIN_VDA);
  CHECK((r & SUPERFRIENDO_BUS_NOMEM) != 0u && s->fault == SUPERFRIENDO_FAULT_TIME_RANGE);
  CHECK(s->clock == UINT64_MAX - 8u && s->accesses == 0u && s->snes_line == 223u);
  CHECK(s->snes_next_line_clock == UINT64_MAX - 1u);
  free(snes);
  free(image);

  snes = s0_new_program(0x0123456789ABCDEFULL, 0xDBu, 0u, 0u, &image);
  s = &snes->state;
  s->clock = (uint64_t)1364u * 262u * 2u;
  s->snes_line = 0u;
  s->snes_next_line_clock = 1u;
  r = rd(s, 0x008000u, SUPERFRIENDO_PIN_VDA);
  CHECK((r & SUPERFRIENDO_BUS_NOMEM) != 0u && s->fault == SUPERFRIENDO_FAULT_TIME_RANGE);
  CHECK(s->clock == (uint64_t)1364u * 262u * 2u && s->accesses == 0u && s->snes_frame_id == 0u);
  free(snes);
  free(image);
}

#include "ppu_cases.h"
#include "ppu_fixture.h"
#include "ppu_cases_obj.h"
#include "ppu_cases_vmain.h"
#include "ppu_cases_hdma.h"
#include "ppu_cases_window.h"
#include "ppu_cases_math.h"
#include "ppu_cases_m7.h"
#include "ppu_cases_status.h"
#include "ppu_cases_classb.h"
#include "ppu_cases_modes23.h"
#include "ppu_cases_modes45.h"
#include "ppu_cases_mode6_m7obj.h"
#include "ppu_cases_modes56.h"
#include "ppu_cases_modes57.h"
#include "ppu_cases_mosaic.h"
#include "ppu_cases_modes234.h"
#include "ppu_cases_modes0.h"
#include "wram_cases.h"
#include "snap_cases.h"
#include "cart_cases.h"
#include "region_cases.h"
#include "size_cases.h"
#include "header_cases.h"
#include "dma_cases.h"
#include "firstframe_cases.h"
#include "apu_mix_cases.h"
#ifdef SUPERFRIENDO_BOOT_CASES
#include "boot_cases.h"
#include "boot_live_cases.h"
#endif

typedef struct case_entry {
  const char *name;
  void (*fn)(void);
} case_entry;

static const case_entry g_cases[] = {
    {"bus.unmapped-read", case_unmapped_read},
    {"bus.pack-invariant", case_pack_invariant},
    {"bus.checked-read-fires", case_checked_read_fires},
    {"bus.unmapped-table", case_unmapped_table},
    {"bus.latch-owners", case_latch_owners},
    {"bus.merge", case_merge},
    {"bus.speed-oracle", case_speed_oracle},
    {"bus.memsel", case_memsel},
    {"bus.idle-nomem", case_idle_nomem},
    {"bus.peek-no-effect", case_peek_no_effect},
    {"bus.hold-basic", case_hold_basic},
    {"bus.hold-monotone", case_hold_monotone},
    {"bus.hold-no-latch-effect", case_hold_no_latch_effect},
    {"bus.trace-record", case_trace_record},
    {"bus.trace-overflow-sticky", case_trace_overflow_sticky},
    {"bus.flat-refuse-small-tail", case_flat_refuse_small_tail},
    {"bus.flat-costs", case_flat_costs},
    {"bus.flat-rmw-dummy-write", case_flat_rmw_dummy_write},
    {"bus.flat-nomem-read", case_flat_nomem_read},
    {"sys.init-writes-every-byte", case_init_writes_every_byte},
    {"sys.size-align", case_size_align},
    {"debug.hooks-off", case_hooks_off},
    {"power.splitmix-published", case_power_splitmix_published},
    {"power.ref-crosscheck", case_power_ref_crosscheck},
    {"power.region-coupling", case_power_region_coupling},
    {"power.wram-not-zero-seed0", case_power_wram_not_zero_seed0},
    {"power.same-seed-equal", case_power_same_seed_equal},
    {"power.diff-seed-differ", case_power_diff_seed_differ},
    {"power.poison-fill", case_power_poison_fill},
    {"power.known-values", case_power_known_values},
    {"power.clock-zero", case_power_clock_zero},
    {"cpu.opinfo-matches-tsv", case_cpu_opinfo_matches_tsv},
    {"cpu.fault-sticky", case_cpu_fault_sticky},
    {"fault.first-only", case_fault_first_only},
    {"fault.unimplemented-stage", case_fault_unimplemented_stage},
    {"cpu.pins-snapshot", case_cpu_pins_snapshot},
    {"cpu.wram-port", case_cpu_wram_port},
    {"cpu.recipe-shape", case_cpu_recipe_shape},
    {"cpu.emulation-sh-forced", case_cpu_emulation_sh_forced},
    {"cpu.set-regs-range", case_cpu_set_regs_range},
    {"cpu.invariants", case_cpu_invariants},
    {"cpu.state-roundtrip", case_cpu_state_roundtrip},
    {"cpu.hand-reset-reads-not-writes", case_cpu_hand_reset_reads_not_writes},
    {"cpu.hand-reset-vector", case_cpu_hand_reset_vector},
    {"cpu.hand-reset-registers", case_cpu_hand_reset_registers},
    {"cpu.hand-flag-ops", case_cpu_hand_flag_ops},
    {"cpu.hand-xce-to-emulation", case_cpu_hand_xce_to_emulation},
    {"cpu.hand-xce-to-native", case_cpu_hand_xce_to_native},
    {"cpu.hand-sep-x-clears-high", case_cpu_hand_sep_x_clears_high},
    {"cpu.hand-dp-wrap-ind", case_cpu_hand_dp_wrap_ind},
    {"cpu.hand-dp-wrap-ind-y", case_cpu_hand_dp_wrap_ind_y},
    {"cpu.hand-dp-wrap-x-ind", case_cpu_hand_dp_wrap_x_ind},
    {"cpu.hand-dp-nowrap-long", case_cpu_hand_dp_nowrap_long},
    {"cpu.hand-dp-nowrap-long-y", case_cpu_hand_dp_nowrap_long_y},
    {"cpu.hand-dp-x-page-wrap", case_cpu_hand_dp_x_page_wrap},
    {"cpu.hand-abs-x-bank-carry", case_cpu_hand_abs_x_bank_carry},
    {"cpu.hand-index-io-cycle", case_cpu_hand_index_io_cycle},
    {"cpu.hand-dl-extra-cycle", case_cpu_hand_dl_extra_cycle},
    {"cpu.hand-txs-emulation", case_cpu_hand_txs_emulation},
    {"cpu.hand-tcd-16bit", case_cpu_hand_tcd_16bit},
    {"cpu.hand-x1-transfer-zero-high", case_cpu_hand_x1_transfer_zero_high},
    {"cpu.hand-adc-decimal-valid", case_cpu_hand_adc_decimal_valid},
    {"cpu.hand-adc-decimal-invalid", case_cpu_hand_adc_decimal_invalid},
    {"cpu.hand-sbc-decimal", case_cpu_hand_sbc_decimal},
    {"cpu.hand-adc-16bit-zero", case_cpu_hand_adc_16bit_zero},
    {"cpu.hand-bit-imm-z-only", case_cpu_hand_bit_imm_z_only},
    {"cpu.hand-tsb-trb-z", case_cpu_hand_tsb_trb_z},
    {"cpu.hand-rmw-e1-dummy-write", case_cpu_hand_rmw_e1_dummy_write},
    {"cpu.hand-rmw-16bit-high-first", case_cpu_hand_rmw_16bit_high_first},
    {"bus.cpu-open-bus-lda", case_bus_cpu_open_bus_lda},
    {"cpu.hand-rep-emulation-mx-stay", case_cpu_hand_rep_emulation_mx_stay},
    {"cpu.hand-pins-pre-instruction", case_cpu_hand_pins_pre_instruction},
    {"cpu.hand-branch-taken-px-e1", case_cpu_hand_branch_taken_px_e1},
    {"cpu.hand-jmp-ind-bank0", case_cpu_hand_jmp_ind_bank0},
    {"cpu.hand-jmp-ind-x-pbr", case_cpu_hand_jmp_ind_x_pbr},
    {"cpu.hand-jsl-e1", case_cpu_hand_jsl_e1},
    {"cpu.hand-pc-wraps-in-bank", case_cpu_hand_pc_wraps_in_bank},
    {"cpu.hand-plp-x1-clears-high", case_cpu_hand_plp_x1_clears_high},
    {"cpu.hand-regress-ab-plb-page", case_cpu_hand_regress_ab_plb_page},
    {"cpu.hand-stack-new-style-below-page", case_cpu_hand_stack_new_style_below_page},
    {"cpu.hand-stack-old-style-wrap", case_cpu_hand_stack_old_style_wrap},
    {"cpu.hand-xba-nz-low", case_cpu_hand_xba_nz_low},
    {"cpu.hand-cop-vectors", case_cpu_hand_cop_vectors},
    {"cpu.hand-irq-entry-emulation", case_cpu_hand_irq_entry_emulation},
    {"cpu.hand-irq-entry-native", case_cpu_hand_irq_entry_native},
    {"cpu.hand-irq-masked", case_cpu_hand_irq_masked},
    {"cpu.hand-mvn-interrupt-between", case_cpu_hand_mvn_interrupt_between},
    {"cpu.hand-mvn-x1-wrap", case_cpu_hand_mvn_x1_wrap},
    {"cpu.hand-nmi-beats-irq", case_cpu_hand_nmi_beats_irq},
    {"cpu.hand-nmi-entry-emulation", case_cpu_hand_nmi_entry_emulation},
    {"cpu.hand-nmi-entry-native", case_cpu_hand_nmi_entry_native},
    {"cpu.hand-rti-new-i", case_cpu_hand_rti_new_i},
    {"cpu.hand-stp-until-reset", case_cpu_hand_stp_until_reset},
    {"cpu.hand-wai-wake-i0", case_cpu_hand_wai_wake_i0},
    {"sched.stall-baseline", case_sched_stall_baseline},
    {"sched.stall-a", case_sched_stall_a},
    {"sched.stall-b", case_sched_stall_b},
    {"sched.stall-c", case_sched_stall_c},
    {"bus.stall-width", case_bus_stall_width},
    {"bus.clock-refusal", case_bus_clock_refusal},
    {"sched.inject-mid-instruction", case_sched_inject_mid_instruction},
    {"sched.inject-time-refusal", case_sched_inject_time_refusal},
    {"sched.wai-idle", case_sched_wai_idle},
    {"sched.hold-during-wai", case_sched_hold_during_wai},
    {"sched.wai-wake-i1", case_sched_wai_wake_i1},
    {"sched.stp-halt", case_sched_stp_halt},
    {"sched.time-guard", case_sched_time_guard},
    {"sched.equiv-p1", case_sched_equiv_p1},
    {"sched.equiv-p2", case_sched_equiv_p2},
    {"sched.equiv-p3", case_sched_equiv_p3},
    {"sched.settle-end-of-run", case_sched_settle_end_of_run},
    {"sched.policy-refused-after-run", case_sched_policy_refused_after_run},
    {"sched.poll-sample", case_sched_poll_sample},
    {"s0.guest-fail", case_s0_guest_fail},
    {"s0.guest-pass", case_s0_guest_pass},
    {"s0.guest-region-inferred", case_s0_guest_region_inferred},
    {"s0.guest-region-ntsc", case_s0_guest_region_ntsc},
    {"s0.region-zero-header", case_s0_region_zero_header},
    {"s0.audio-count", case_s0_audio_count},
    {"s0.audio-phase", case_s0_audio_phase},
    {"s0.audio-range", case_s0_audio_range},
    {"apu.ipl-upload-note", case_apu_ipl_upload_note},
    {"apu.mix-dense", case_apu_mix_dense},
    {"apu.mix-sparse", case_apu_mix_sparse},
    {"apu.mvol-dense", case_apu_mvol_dense},
    {"apu.mvol-sparse", case_apu_mvol_sparse},
    {"apu.negative-controls", case_apu_negative_controls},
    {"apu.silent-without-traffic", case_apu_silent_without_traffic},
    {"apu.port-mirror", case_apu_port_mirror},
    {"apu.catch-up-boundary", case_apu_catch_up_boundary},
    {"s0.interrupt-events", case_s0_interrupt_events},
    {"s0.interrupt-ties", case_s0_interrupt_ties},
    {"s0.pad-auto", case_s0_pad_auto},
    {"s0.pad-boundary", case_s0_pad_boundary},
    {"s0.pad-manual", case_s0_pad_manual},
    {"s0.loader-refusals", case_s0_loader_refusals},
    {"s0.mode-isolation", case_s0_mode_isolation},
    {"s0.rom-boundaries", case_s0_rom_boundaries},
    {"s0.seed-regions", case_s0_seed_regions},
    {"s0.state-partitions", case_s0_state_partitions},
    {"s0.view-state", case_s0_view_state},
    {"s0.frame-boundary", case_s0_frame_boundary},
    {"s0.event-threshold", case_s0_event_threshold},
    {"s0.frame-duration", case_s0_frame_duration},
    {"s0.frame-guest-modes", case_s0_frame_guest_modes},
    {"s0.timeline-overflow", case_s0_timeline_overflow},
    {"s0.status-peek", case_s0_status_peek},
    {"s0.dma-transfer", case_s0_dma_transfer},
    {"s0.dma-stall", case_s0_dma_stall},
    {"s0.dma-boundary", case_s0_dma_boundary},
    {"dma.fixed-vram", case_dma_fixed_vram},
    {"dma.fixed-oam", case_dma_fixed_oam},
    {"dma.decrement", case_dma_decrement},
    {"dma.adjust-unused-bits", case_dma_adjust_unused_bits},
    {"firstframe.nmi", case_firstframe_nmi},
    {"firstframe.wai", case_firstframe_wai},
    {"firstframe.brightness-zero", case_firstframe_brightness_zero},
    {"firstframe.never-clear", case_firstframe_never_clear},
    {"firstframe.stp", case_firstframe_stp},
    {"firstframe.wai-control", case_firstframe_wai_control},
    {"s0.ppu-glyph", case_s0_ppu_glyph},
    {"s0.ppu-bounds", case_s0_ppu_bounds},
    {"s0.ppu-increments", case_s0_ppu_increments},
    {"s0.ppu-timing", case_s0_ppu_timing},
    {"ppu.muldiv-guest", case_ppu_muldiv_guest},
    {"ppu.muldiv-bus", case_ppu_muldiv_bus},
    {"ppu.mul2134", case_ppu_mul2134},
    {"ppu.mode1-bg", case_ppu_mode1_bg},
    {"ppu.mode1-bg16-quadrants", case_ppu_mode1_bg16_quadrants},
    {"ppu.mode1-bg16-wrap", case_ppu_mode1_bg16_wrap},
    {"ppu.mode1-bg16-flip", case_ppu_mode1_bg16_flip},
    {"ppu.mode1-bg16-scroll-mapsize", case_ppu_mode1_bg16_scroll_mapsize},
    {"ppu.mode1-bg16-palette-priority", case_ppu_mode1_bg16_palette_priority},
    {"ppu.mode1-bg16-mixed", case_ppu_mode1_bg16_mixed},
    {"ppu.mode1-bg16-flip-wrap", case_ppu_mode1_bg16_flip_wrap},
    {"ppu.mode1-direct-color-scope", case_ppu_mode1_direct_color_scope},
    {"ppu.vmain-remap", case_ppu_vmain_remap},
    {"ppu.class-a-remap", case_ppu_class_a_remap},
    {"ppu.mosaic-origin", case_ppu_mosaic_origin},
    {"ppu.mosaic-size", case_ppu_mosaic_size},
    {"ppu.mosaic-enable", case_ppu_mosaic_enable},
    {"ppu.mosaic-priority", case_ppu_mosaic_priority},
    {"ppu.mosaic-window", case_ppu_mosaic_window},
    {"ppu.mosaic-obj", case_ppu_mosaic_obj},
    {"ppu.mosaic-flip", case_ppu_mosaic_flip},
    {"ppu.mosaic-disabled-identity", case_ppu_mosaic_disabled_identity},
    {"ppu.wram-port-dma", case_ppu_wram_port_dma},
    {"ppu.scroll", case_ppu_scroll},
    {"ppu.window-single", case_ppu_window_single},
    {"ppu.window-invert", case_ppu_window_invert},
    {"ppu.window-empty", case_ppu_window_empty},
    {"ppu.window-noenable", case_ppu_window_noenable},
    {"ppu.window-logic", case_ppu_window_logic},
    {"ppu.window-layers", case_ppu_window_layers},
    {"ppu.window-edges", case_ppu_window_edges},
    {"ppu.window-tm-tsw", case_ppu_window_tm_tsw},
    {"ppu.math-add", case_ppu_math_add},
    {"ppu.math-sub", case_ppu_math_sub},
    {"ppu.math-half", case_ppu_math_half},
    {"ppu.math-clamp", case_ppu_math_clamp},
    {"ppu.math-half-fixed", case_ppu_math_half_fixed},
    {"ppu.math-brightness", case_ppu_math_brightness},
    {"ppu.math-layers", case_ppu_math_layers},
    {"ppu.math-bg3-enable", case_ppu_math_bg3_enable},
    {"ppu.math-obj-palette", case_ppu_math_obj_palette},
    {"ppu.math-subscreen", case_ppu_math_subscreen},
    {"ppu.math-subscreen-backdrop", case_ppu_math_subscreen_backdrop},
    {"ppu.math-color-window", case_ppu_math_color_window},
    {"ppu.math-clip-black", case_ppu_math_clip_black},
    {"ppu.math-coldata", case_ppu_math_coldata},
    {"ppu.math-window-subscreen", case_ppu_math_window_subscreen},
    {"ppu.math-obj-subscreen", case_ppu_math_obj_subscreen},
    {"ppu.math-hdma-bands", case_ppu_math_hdma_bands},
    {"ppu.m7-latch", case_ppu_m7_latch},
    {"ppu.m7-identity", case_ppu_m7_identity},
    {"ppu.m7-scale2x", case_ppu_m7_scale2x},
    {"ppu.m7-scale-half", case_ppu_m7_scale_half},
    {"ppu.m7-rotate90", case_ppu_m7_rotate90},
    {"ppu.m7-shear", case_ppu_m7_shear},
    {"ppu.m7-flip", case_ppu_m7_flip},
    {"ppu.m7-offset-clip", case_ppu_m7_offset_clip},
    {"ppu.m7-wrap", case_ppu_m7_wrap},
    {"ppu.m7-transparent", case_ppu_m7_transparent},
    {"ppu.m7-tile0", case_ppu_m7_tile0},
    {"ppu.m7-signext", case_ppu_m7_signext},
    {"ppu.m7-hdma-lines", case_ppu_m7_hdma_lines},
    {"ppu.m7-layer-gates", case_ppu_m7_layer_gates},
    {"ppu.m7-tm-bit1", case_ppu_m7_tm_bit1},
    {"ppu.m7-tsw-gate", case_ppu_m7_tsw_gate},
    {"ppu.m7-floor-neg", case_ppu_m7_floor_neg},
    {"ppu.m7-floor-quarter", case_ppu_m7_floor_quarter},
    {"ppu.m7-center-y-sign", case_ppu_m7_center_y_sign},
    {"ppu.m7-row-1024", case_ppu_m7_row_1024},
    {"ppu.m7-direct-color", case_ppu_m7_direct_color},
    {"ppu.mode2-opt", case_ppu_mode2_opt},
    {"ppu.mode2-bg16", case_ppu_mode2_bg16},
    {"ppu.mode2-map64", case_ppu_mode2_map64},
    {"ppu.mode2-mosaic", case_ppu_mode2_mosaic},
    {"ppu.mode2-opt-left", case_ppu_mode2_opt_left},
    {"ppu.mode3-bg16", case_ppu_mode3_bg16},
    {"ppu.mode3-map64", case_ppu_mode3_map64},
    {"ppu.mode3-mosaic", case_ppu_mode3_mosaic},
    {"ppu.mode4-bg16", case_ppu_mode4_bg16},
    {"ppu.mode4-map64", case_ppu_mode4_map64},
    {"ppu.mode4-mosaic", case_ppu_mode4_mosaic},
    {"ppu.mode4-opt-left", case_ppu_mode4_opt_left},
    {"ppu.mode0-bg2-4", case_ppu_mode0_bg2_4},
    {"ppu.mode0-scroll", case_ppu_mode0_scroll},
    {"ppu.mode0-bg16", case_ppu_mode0_bg16},
    {"ppu.mode0-bg4sc", case_ppu_mode0_bg4sc},
    {"ppu.mode0-mapsize", case_ppu_mode0_mapsize},
    {"ppu.mode0-math", case_ppu_mode0_math},
    {"ppu.mode0-mosaic", case_ppu_mode0_mosaic},
    {"ppu.mode0-priority", case_ppu_mode0_priority},
    {"ppu.mode0-window", case_ppu_mode0_window},
    {"ppu.mode3-bg", case_ppu_mode3_bg},
    {"ppu.mode3-direct-color", case_ppu_mode3_direct_color},
    {"ppu.mode4-bg", case_ppu_mode4_bg},
    {"ppu.mode4-direct-color", case_ppu_mode4_direct_color},
    {"ppu.mode5-hires", case_ppu_mode5_hires},
    {"ppu.mode5-bg16-quadrants", case_ppu_mode5_bg16_quadrants},
    {"ppu.mode5-bg16-flip-wrap", case_ppu_mode5_bg16_flip_wrap},
    {"ppu.mode5-bg16-scroll-mapsize", case_ppu_mode5_bg16_scroll_mapsize},
    {"ppu.mode5-color-math", case_ppu_mode5_color_math},
    {"ppu.mode5-mosaic", case_ppu_mode5_mosaic},
    {"ppu.mode6-hires-opt", case_ppu_mode6_hires_opt},
    {"ppu.mode6-bg16-opt", case_ppu_mode6_bg16_opt},
    {"ppu.mode6-bg16-flip-wrap", case_ppu_mode6_bg16_flip_wrap},
    {"ppu.mode6-bg16-scroll-mapsize", case_ppu_mode6_bg16_scroll_mapsize},
    {"ppu.mode6-color-math", case_ppu_mode6_color_math},
    {"ppu.mode6-mosaic", case_ppu_mode6_mosaic},
    {"ppu.mode7-extbg", case_ppu_mode7_extbg},
    {"ppu.mode7-extbg-math", case_ppu_mode7_extbg_math},
    {"ppu.mode7-mosaic", case_ppu_mode7_mosaic},
    {"ppu.mode7-obj", case_ppu_mode7_obj},
    {"ppu.mode7-obj-math", case_ppu_mode7_obj_math},
    {"ppu.setini", case_ppu_setini},
    {"ppu.forceblank-bright", case_ppu_forceblank_bright},
    {"ppu.obj", case_ppu_obj},
    {"ppu.obj-select", case_ppu_obj_select},
    {"ppu.obj-priority", case_ppu_obj_priority},
    {"ppu.obj-limit", case_ppu_obj_limit},
    {"ppu.obj-mode0", case_ppu_obj_mode0},
    {"ppu.obj-mode2", case_ppu_obj_mode2},
    {"ppu.obj-mode3", case_ppu_obj_mode3},
    {"ppu.obj-mode4", case_ppu_obj_mode4},
    {"ppu.obj-mode5-hires", case_ppu_obj_mode5_hires},
    {"ppu.obj-mode6-hires", case_ppu_obj_mode6_hires},
    {"ppu.obj-direct", case_ppu_obj_direct},
    {"ppu.obj-name-carry", case_ppu_obj_name_carry},
    {"ppu.obj-rangeover", case_ppu_obj_rangeover},
    {"ppu.obj-rotation", case_ppu_obj_rotation},
    {"ppu.obj-timeover", case_ppu_obj_timeover},
    {"ppu.oam-port", case_ppu_oam_port},
    {"ppu.slhv-latch", case_ppu_slhv_latch},
    {"ppu.ophct-opvct", case_ppu_ophct_opvct},
    {"ppu.hvboj-hblank", case_ppu_hvboj_hblank},
    {"ppu.stat77", case_ppu_stat77},
    {"ppu.stat78", case_ppu_stat78},
    {"ppu.write-log", case_ppu_write_log},
    {"ppu.irq-raster", case_ppu_irq_raster},
    {"ppu.hdma-btoa", case_ppu_hdma_btoa},
    {"ppu.hdma-patterns", case_ppu_hdma_patterns},
    {"ppu.hdma-counter", case_ppu_hdma_counter},
    {"ppu.hdma-channels", case_ppu_hdma_channels},
    {"ppu.hdma-indirect", case_ppu_hdma_indirect},
    {"ppu.hdma-indirect-latch", case_ppu_hdma_indirect_latch},
    {"ppu.hdma-linecount", case_ppu_hdma_linecount},
    {"ppu.hdma-midframe-dmap", case_ppu_hdma_midframe_dmap},
    {"ppu.hdma-guest", case_ppu_hdma_guest},
    {"cart.lorom-validate-pin", case_cart_lorom_validate_pin},
    {"cart.hirom-tracer", case_cart_hirom_tracer},
    {"cart.hirom-peek-table", case_cart_hirom_peek_table},
    {"cart.hirom-peek-128k", case_cart_hirom_peek_128k},
    {"cart.lorom-map-unchanged", case_cart_lorom_map_unchanged},
    {"cart.hirom-validate-accept", case_cart_hirom_validate_accept},
    {"cart.power-on-cart-fields", case_cart_power_on_cart_fields},
    {"cart.region-class", case_cart_region_class},
    {"cart.admit-descriptor", case_cart_admit_descriptor},
    {"cart.checksum-metadata", case_cart_checksum_metadata},
    {"cart.structural-predicate", case_cart_structural_predicate},
    {"cart.header-inference", case_cart_header_inference},
    {"cart.battery-no-infer", case_cart_battery_no_infer},
    {"cart.unmodelled-mapping", case_cart_unmodelled_mapping},
    {"cart.chip-header", case_cart_chip_header},
    {"cart.snapshot-gate", case_cart_snapshot_gate},
    {"cart.size-map", case_cart_size_map},
    {"cart.size-shape", case_cart_size_shape},
    {"cart.size-mirror", case_cart_size_mirror},
    {"cart.size-copier", case_cart_size_copier},
    {"cart.size-shape-fixture", case_cart_size_shape_fixture},
    {"cart.size-snapshot", case_cart_size_snapshot},
    {"cart.hirom-guest-pass", case_cart_hirom_guest_pass},
    {"cart.hirom-guest-fail", case_cart_hirom_guest_fail},
    {"cart.hirom-twin-diff", case_cart_hirom_twin_diff},
    {"sram.window-tracer", case_sram_window_tracer},
    {"sram.crc-vector", case_sram_crc_vector},
    {"sram.validate-pairs", case_sram_validate_pairs},
    {"sram.window-map", case_sram_window_map},
    {"sram.no-sram-regression", case_sram_no_sram_regression},
    {"sram.zero-fill-reload", case_sram_zero_fill_reload},
    {"sram.export-import-identity", case_sram_export_import_identity},
    {"sram.import-refusals", case_sram_import_refusals},
    {"sram.import-gate", case_sram_import_gate},
    {"sram.snapshot-predicate", case_sram_snapshot_predicate},
    {"sram.guest-power-cycle", case_sram_guest_power_cycle},
    {"sram.guest-fail", case_sram_guest_fail},
    {"sram.guest-controls", case_sram_guest_controls},
    {"snap.crc32c-vector", case_snap_crc32c_vector},
    {"snap.roundtrip-tracer", case_snap_roundtrip_tracer},
    {"snap.write-read-write", case_snap_write_read_write},
    {"snap.restore-used-machine", case_snap_restore_used_machine},
    {"snap.header-canonical", case_snap_header_canonical},
    {"snap.size-pin", case_snap_size_pin},
    {"snap.layout-sum", case_snap_layout_sum},
    {"snap.admit-not-serialized", case_snap_admit_not_serialized},
    {"snap.read-write-identity", case_snap_read_write_identity},
    {"snap.capture-midframe", case_snap_capture_midframe},
    {"snap.capture-dma", case_snap_capture_dma},
    {"snap.capture-queued-audible", case_snap_capture_queued_audible},
    {"snap.field-ranges", case_snap_field_ranges},
    {"snap.reserved-words", case_snap_reserved_words},
    {"snap.fault-refused", case_snap_fault_refused},
    {"snap.facade-fields", case_snap_facade_fields},
    {"snap.refusal-leaves-state", case_snap_refusal_leaves_state},
    {"snap.differential-preflight", case_snap_differential_preflight},
    {"snap.restore-then-advance", case_snap_restore_then_advance},
    {"snap.mosaic-restore-advance", case_snap_mosaic_restore_advance},
    {"snap.used-machine-poison", case_snap_used_machine_poison},
    {"snap.reload-clears-audio-ring", case_snap_reload_clears_audio_ring},
    {"trace.read-first-instruction", case_trace_read_first_instruction},
    {"trace.read-window", case_trace_read_window},
    {"trace.overflow-burst", case_trace_overflow_burst},
    {"trace.step-equivalence", case_trace_step_equivalence},
    {"trace.kind-relation", case_trace_kind_relation},
#ifdef SUPERFRIENDO_BOOT_CASES
    {"boot.handshake", case_boot_handshake},
    {"boot.handshake-control", case_boot_handshake_control},
    {"boot.live-audio", case_boot_live_audio},
    {"boot.live-frame", case_boot_live_frame},
    {"boot.live-frame-control", case_boot_live_frame_control},
    {"boot.live-report", case_boot_live_report},
    {"boot.upload-control", case_boot_upload_control},
    {"boot.frame", case_boot_frame},
    {"boot.frame-control", case_boot_frame_control},
    {"boot.wrong-register", case_boot_wrong_register},
    {"boot.frame-tile16", case_boot_frame_tile16},
    {"boot.frame-tile16-control", case_boot_frame_tile16_control},
    {"boot.frame-mosaic", case_boot_frame_mosaic},
    {"boot.frame-mosaic-control", case_boot_frame_mosaic_control},
#endif
};

static int run_case(const char *name) {
  size_t i;
  for (i = 0u; i < sizeof g_cases / sizeof g_cases[0]; i++) {
    if (strcmp(g_cases[i].name, name) == 0) {
      g_case = g_cases[i].name;
      g_cases[i].fn();
      if (g_tap_mode != 0) printf("TAP version 13\n1..1\nok 1 - %s\n", name);
      else printf("CASE %s ok\n", name);
      return 0;
    }
  }
  fprintf(stderr, "unknown case: %s\n", name);
  return 2;
}

static int usage(void) {
  fprintf(stderr,
          "usage: superfriendo-core-tests list\n"
          "       superfriendo-core-tests case NAME [--root DIR | --tap]\n"
          "       superfriendo-core-tests power-dump --seed HEX16\n"
          "       superfriendo-core-tests record [--seed HEX16] [--fill HH]\n"
          "       superfriendo-core-tests sweep --seed HEX16 [--fill HH] [--plant uninit-read]\n"
          "       superfriendo-core-tests sweep --generate N\n");
  return 2;
}

/* ---- power-dump ---- */

/* Exactly 16 hex digits (either case) -> value; 0 on a bad string. */
static int parse_hex16(const char *str, uint64_t *out) {
  uint64_t v = 0u;
  size_t i;
  if (strlen(str) != 16u) return 0;
  for (i = 0u; i < 16u; i++) {
    char c = str[i];
    uint32_t d;
    if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
    else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a') + 10u;
    else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A') + 10u;
    else return 0;
    v = (v << 4) | d;
  }
  *out = v;
  return 1;
}

static int power_dump(uint64_t seed) {
  superfriendo_core_sys *s = new_sys();
  uint64_t fold_xor = 0u;
  uint64_t fold_sum = 0u;
  uint32_t i;
  uint32_t k;
  superfriendo_core_sys_power_on(s, seed);
  for (k = 0u; k < SUPERFRIENDO_WRAM_BYTES / 8u; k++) {
    uint64_t w = 0u;
    uint32_t b;
    for (b = 0u; b < 8u; b++) w |= (uint64_t)s->wram[8u * k + b] << (8u * b);
    fold_xor ^= w;
  }
  for (i = 0u; i < SUPERFRIENDO_WRAM_BYTES; i++) fold_sum += (uint64_t)(i + 1u) * (uint64_t)s->wram[i];
  printf("power_on_policy=poweron-v1\n");
  printf("seed=%016llx\n", (unsigned long long)seed);
  printf("wram.first32=");
  for (i = 0u; i < 32u; i++) printf("%02x", (unsigned)s->wram[i]);
  printf("\n");
  printf("wram.last8=");
  for (i = SUPERFRIENDO_WRAM_BYTES - 8u; i < SUPERFRIENDO_WRAM_BYTES; i++) printf("%02x", (unsigned)s->wram[i]);
  printf("\n");
  printf("wram.fold_xor=%016llx\n", (unsigned long long)fold_xor);
  printf("wram.fold_sum=%016llx\n", (unsigned long long)fold_sum);
  printf("cpu.a=%04x\n", (unsigned)s->c);
  printf("cpu.x=%02x\n", (unsigned)s->x);
  printf("cpu.y=%02x\n", (unsigned)s->y);
  printf("cpu.s=%04x\n", (unsigned)s->s);
  printf("cpu.p=%02x\n", (unsigned)s->p);
  printf("phase.phase0=%llu\n", (unsigned long long)s->phase0);
  printf("latch.cpu=%02x\n", (unsigned)s->latch_cpu);
  printf("latch.ppu1=%02x\n", (unsigned)s->latch_ppu1);
  printf("latch.ppu2=%02x\n", (unsigned)s->latch_ppu2);
  free(s);
  return 0;
}

/* ---- record (plan 02-14, D-28): the white-box run record ---- */

/* Exactly 2 hex digits (either case) -> value; 0 on a bad string. */
static int parse_hex2(const char *str, uint32_t *out) {
  uint64_t v = 0u;
  char pad[17];
  if (strlen(str) != 2u) return 0;
  /* reuse the 16-digit parser through a zero-padded copy */
  memset(pad, '0', 14u);
  pad[14] = str[0];
  pad[15] = str[1];
  pad[16] = '\0';
  if (!parse_hex16(pad, &v)) return 0;
  *out = (uint32_t)v;
  return 1;
}

/* The fill override is applied here, by the harness, after power-on: the core has no such input (D-27). */
static int record_run(uint64_t seed, const char *seed_source, int has_fill, uint32_t fill) {
  superfriendo_core_sys *s = new_sys();
  uint64_t fold_xor = 0u;
  uint64_t fold_sum = 0u;
  superfriendo_core_sys_power_on(s, seed);
  if (has_fill) memset(s->wram, (int)fill, SUPERFRIENDO_WRAM_BYTES);
  wram_folds(s, &fold_xor, &fold_sum);
  printf("seed=%016llx\n", (unsigned long long)seed);
  printf("seed_source=%s\n", seed_source);
  printf("power_on_policy=poweron-v1\n");
  printf("sync_policy=%s\n", s->sync_policy == 0u ? "lazy" : "eager_access");
  if (has_fill) printf("power_on_override=fill:%02x\n", (unsigned)fill);
  else printf("power_on_override=none\n");
  /* the sync_policy= record line (D-15) joins this list in plan 02-05 Task 2, when the policy field exists */
  printf("power_on.phase_v=%llu\n", (unsigned long long)(s->phase0 / 1364u));
  printf("power_on.phase_h=%llu\n", (unsigned long long)(s->phase0 % 1364u));
  printf("power_on.cpu_a=%04x\n", (unsigned)s->c);
  printf("power_on.cpu_x=%04x\n", (unsigned)s->x);
  printf("power_on.cpu_y=%04x\n", (unsigned)s->y);
  printf("power_on.cpu_s=%04x\n", (unsigned)s->s);
  printf("power_on.cpu_p=%02x\n", (unsigned)s->p);
  printf("wram_fold_xor=%016llx\n", (unsigned long long)fold_xor);
  printf("wram_fold_sum=%016llx\n", (unsigned long long)fold_sum);
  free(s);
  return 0;
}

static int parse_count(const char *str, uint32_t *out) {
  uint32_t value = 0u;
  size_t i;
  if (str == NULL || str[0] == '\0') return 0;
  for (i = 0u; str[i] != '\0'; i++) {
    uint32_t digit;
    if (str[i] < '0' || str[i] > '9') return 0;
    digit = (uint32_t)(str[i] - '0');
    if (value > 100000u || value * 10u + digit > 1000000u) return 0;
    value = value * 10u + digit;
  }
  if (value == 0u) return 0;
  *out = value;
  return 1;
}

static void sweep_put64le(uint8_t *dst, size_t *at, uint64_t value) {
  uint32_t i;
  for (i = 0u; i < 8u; i++) dst[(*at)++] = (uint8_t)(value >> (8u * i));
}

static int sweep_run(uint64_t seed, int has_fill, uint32_t fill, int plant) {
  /* 65816 assembly at $00:0200. It enters native mode, fixes the widths and flags it uses,
   * writes a deterministic byte pattern at $00:0300-$00:030F, and halts. */
  static const uint8_t program[] = {
      0x18u,                         /* CLC */
      0xFBu,                         /* XCE: enter native mode from power-on emulation mode */
      0xC2u, 0x30u,                   /* REP #$30: 16-bit accumulator and index registers */
      0x18u,                         /* CLC */
      0xD8u,                         /* CLD */
      0xB8u,                         /* CLV */
      0xA9u, 0x34u, 0x12u,           /* LDA #$1234 */
      0x8Du, 0x00u, 0x03u,           /* STA $0300 */
      0x69u, 0x01u, 0x01u,           /* ADC #$0101 */
      0x8Du, 0x02u, 0x03u,           /* STA $0302 */
      0x49u, 0xFFu, 0x00u,           /* EOR #$00FF */
      0x8Du, 0x04u, 0x03u,           /* STA $0304 */
      0x0Au,                         /* ASL A */
      0x8Du, 0x06u, 0x03u,           /* STA $0306 */
      0xA0u, 0x5Au, 0x5Au,           /* LDY #$5A5A */
      0xE2u, 0x20u,                  /* SEP #$20: 8-bit accumulator, 16-bit index registers */
      0xA2u, 0x08u, 0x00u,           /* LDX #$0008 */
      0xA9u, 0x01u,                  /* LDA #$01 */
      0x69u, 0x03u,                  /* loop: ADC #$03 */
      0x9Du, 0x07u, 0x03u,           /* STA $0307,X */
      0xCAu,                         /* DEX */
      0xD0u, 0xF8u,                  /* BNE loop */
      0xDBu};                        /* STP */
  static const uint8_t plant_tail[] = {0xADu, 0x00u, 0x04u,  /* LDA $0400 (uninitialised WRAM) */
                                        0x8Du, 0x00u, 0x03u}; /* STA $0300 */
  superfriendo_core_sys *s = new_flat_block();
  uint8_t *mem;
  uint8_t invariant_data[39];
  uint8_t digest[32];
  char invariant_hex[65];
  char fill_text[8];
  uint64_t fold_xor = 0u;
  uint64_t fold_sum = 0u;
  uint64_t cpu_word;
  uint64_t access_before;
  uint64_t clock_before;
  uint64_t access_delta;
  uint64_t clock_delta;
  size_t at = 0u;
  uint32_t i;
  uint32_t run_status;

  superfriendo_core_sys_power_on(s, seed);
  if (superfriendo_core_debug_set_flat(s, SUPERFRIENDO_FLAT_BYTES) != 0u) {
    fprintf(stderr, "FAIL-REASON: sweep.flat-mode\n");
    free(s);
    return 1;
  }
  if (has_fill) memset(s->wram, (int)fill, SUPERFRIENDO_WRAM_BYTES);
  wram_folds(s, &fold_xor, &fold_sum);
  cpu_word = (uint64_t)(s->c & 0xFFFFu) | ((uint64_t)(s->x & 0xFFFFu) << 16) |
             ((uint64_t)(s->y & 0xFFFFu) << 32) | ((uint64_t)(s->s & 0xFFFFu) << 48);

  /* The flat bank-zero test window models WRAM here: copy its seeded bytes, then overlay the program. */
  mem = flat_mem(s);
  memcpy(mem, s->wram, SUPERFRIENDO_WRAM_BYTES);
  if (plant) {
    size_t tail_at = sizeof program - 1u;
    memcpy(mem + 0x0200u, program, tail_at);
    memcpy(mem + 0x0200u + tail_at, plant_tail, sizeof plant_tail);
    mem[0x0200u + tail_at + sizeof plant_tail] = 0xDBu;
  } else {
    memcpy(mem + 0x0200u, program, sizeof program);
  }
  /* Only PC and PBR change; every seeded register value is passed back unchanged. */
  if (superfriendo_core_debug_set_regs(s, 0x0200u, s->s, s->p, s->c, s->x, s->y, s->dbr, s->d, 0u, s->e) != 0u) {
    fprintf(stderr, "FAIL-REASON: sweep.register-setup\n");
    free(s);
    return 1;
  }
  access_before = s->accesses;
  clock_before = s->clock;
  run_status = superfriendo_core_sys_run(s, 200000u);
  if (run_status != SUPERFRIENDO_RUN_TARGET || s->halt != SUPERFRIENDO_HALT_STP || s->fault != 0u || s->clock != 200000u) {
    fprintf(stderr, "FAIL-REASON: sweep.program status=%u halt=%u fault=%u clock=%llu\n", (unsigned)run_status,
            (unsigned)s->halt, (unsigned)s->fault, (unsigned long long)s->clock);
    free(s);
    return 1;
  }

  memcpy(invariant_data + at, mem + 0x0300u, 16u);
  at += 16u;
  invariant_data[at++] = (uint8_t)s->c;
  invariant_data[at++] = (uint8_t)(s->c >> 8);
  invariant_data[at++] = (uint8_t)s->x;
  invariant_data[at++] = (uint8_t)(s->x >> 8);
  invariant_data[at++] = (uint8_t)s->y;
  invariant_data[at++] = (uint8_t)(s->y >> 8);
  invariant_data[at++] = (uint8_t)s->p;
  access_delta = s->accesses - access_before;
  clock_delta = s->clock - clock_before;
  sweep_put64le(invariant_data, &at, access_delta);
  sweep_put64le(invariant_data, &at, clock_delta);
  if (at != sizeof invariant_data) {
    fprintf(stderr, "FAIL-REASON: sweep.invariant-size\n");
    free(s);
    return 1;
  }
  sha256_oneshot(invariant_data, sizeof invariant_data, digest);
  sha256_hex(digest, invariant_hex);
  if (has_fill) snprintf(fill_text, sizeof fill_text, "%02x", (unsigned)fill);
  else snprintf(fill_text, sizeof fill_text, "none");
  printf("SWEEP seed=%016llx fill=%s sync_policy=%s invariant=%s fold_xor=%016llx fold_sum=%016llx phase0=%llu cpu_word=%016llx\n",
         (unsigned long long)seed, fill_text, s->sync_policy == 0u ? "lazy" : "eager_access", invariant_hex,
         (unsigned long long)fold_xor, (unsigned long long)fold_sum, (unsigned long long)s->phase0,
         (unsigned long long)cpu_word);
  for (i = 0u; i < sizeof invariant_data; i++) invariant_data[i] = 0u;
  free(s);
  return 0;
}

static int sweep_generate(uint32_t count) {
  uint32_t i;
  for (i = 0u; i < count; i++) printf("%016llx\n", (unsigned long long)ref_splitmix(0u, i));
  return 0;
}

static int sweep_cli(int argc, char **argv) {
  uint64_t seed = 0u;
  uint32_t fill = 0u;
  uint32_t count = 0u;
  int has_seed = 0;
  int has_fill = 0;
  int plant = 0;
  int i;
  if (argc == 4 && strcmp(argv[2], "--generate") == 0) {
    if (!parse_count(argv[3], &count)) return usage();
    return sweep_generate(count);
  }
  for (i = 2; i < argc;) {
    if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc && !has_seed && parse_hex16(argv[i + 1], &seed)) {
      has_seed = 1;
      i += 2;
    } else if (strcmp(argv[i], "--fill") == 0 && i + 1 < argc && !has_fill && parse_hex2(argv[i + 1], &fill)) {
      has_fill = 1;
      i += 2;
    } else if (strcmp(argv[i], "--plant") == 0 && i + 1 < argc && plant == 0 && strcmp(argv[i + 1], "uninit-read") == 0) {
      plant = 1;
      i += 2;
    } else {
      return usage();
    }
  }
  if (!has_seed) return usage();
  return sweep_run(seed, has_fill, fill, plant);
}

int main(int argc, char **argv) {
  size_t i;
  if (argc < 2) return usage();
  if (strcmp(argv[1], "sweep") == 0) return sweep_cli(argc, argv);
  if (strcmp(argv[1], "record") == 0) {
    uint64_t seed = 0x0123456789abcdefull;
    const char *source = "fixed";
    uint32_t fill = 0u;
    int has_fill = 0;
    int a = 2;
    while (a < argc) {
      if (strcmp(argv[a], "--seed") == 0 && a + 1 < argc && parse_hex16(argv[a + 1], &seed)) {
        source = "cli";
        a += 2;
      } else if (strcmp(argv[a], "--fill") == 0 && a + 1 < argc && parse_hex2(argv[a + 1], &fill)) {
        has_fill = 1;
        a += 2;
      } else {
        return usage();
      }
    }
    return record_run(seed, source, has_fill, fill);
  }
  if (strcmp(argv[1], "list") == 0) {
    if (argc != 2) return usage();
    for (i = 0u; i < sizeof g_cases / sizeof g_cases[0]; i++) printf("%s\n", g_cases[i].name);
    return 0;
  }
  if (strcmp(argv[1], "case") == 0) {
    if (argc == 4 && strcmp(argv[3], "--tap") == 0) {
      g_tap_mode = 1;
    } else if (argc == 5 && strcmp(argv[3], "--root") == 0) {
      g_root = argv[4];
    } else if (argc != 3) {
      return usage();
    }
    return run_case(argv[2]);
  }
  if (strcmp(argv[1], "power-dump") == 0) {
    uint64_t seed = 0u;
    if (argc != 4 || strcmp(argv[2], "--seed") != 0 || !parse_hex16(argv[3], &seed)) return usage();
    return power_dump(seed);
  }
  return usage();
}
