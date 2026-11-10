/*
 * xkq-core-tests - white-box cases for the machine core (plan 02-01; later plans add cases).
 * The oracle is hand-derived data and independent predicates written in this file, never the
 * core's own output (tests/bus/unmapped.expect carries its arithmetic in comments).
 *
 *   xkq-core-tests list                     print every case name, one per line
 *   xkq-core-tests case NAME [--root DIR]   run one case, print "CASE NAME ok"; DIR is the repository
 *                                           root that holds tests/bus/unmapped.expect (default ".")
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

#include "sys.h"

/* ---- failure reporting ---- */

static const char *g_case = "?";
static const char *g_root = ".";

static _Noreturn void case_failf(const char *fmt, ...) {
  va_list ap;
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

static xkq_core_sys *new_sys(void) {
  xkq_core_sys *s = (xkq_core_sys *)calloc(1u, sizeof(xkq_core_sys));
  if (s == NULL) case_failf("allocation failed");
  xkq_core_sys_init(s);
  return s;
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

static uint32_t rd(xkq_core_sys *s, uint32_t addr24, uint32_t pins) { /* checked-read helper */
  uint32_t l_cpu = s->latch_cpu;
  uint32_t l_ppu1 = s->latch_ppu1;
  uint32_t l_ppu2 = s->latch_ppu2;
  uint32_t l_cpuint = s->latch_cpuint;
  uint32_t pack = xkq_core_bus_read(s, addr24, pins);
  uint32_t reason = pack_check(pack, l_cpu, l_ppu1, l_ppu2, l_cpuint);
  if (reason != 0u) case_failf("pack-invariant addr=%06x pack=%08x reason=%u", (unsigned)addr24, (unsigned)pack, (unsigned)reason);
  return pack;
}

/* ====================================================================== cases ==== */

static void case_unmapped_read(void) {
  xkq_core_sys *s = new_sys();
  uint32_t r = rd(s, 0x003000u, XKQ_PIN_VDA);
  CHECK(XKQ_BUS_BYTE(r) == s->latch_cpu);
  CHECK(XKQ_BUS_BYTE(r) == 0u);
  CHECK(XKQ_BUS_DRIVEN(r) == 0u);
  CHECK(XKQ_BUS_SRC(r) == XKQ_SRC_CPU);
  CHECK((r & XKQ_BUS_NOMEM) == 0u);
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

typedef struct case_entry {
  const char *name;
  void (*fn)(void);
} case_entry;

static const case_entry g_cases[] = {
    {"bus.unmapped-read", case_unmapped_read},
};

static int run_case(const char *name) {
  size_t i;
  for (i = 0u; i < sizeof g_cases / sizeof g_cases[0]; i++) {
    if (strcmp(g_cases[i].name, name) == 0) {
      g_case = g_cases[i].name;
      g_cases[i].fn();
      printf("CASE %s ok\n", name);
      return 0;
    }
  }
  fprintf(stderr, "unknown case: %s\n", name);
  return 2;
}

static int usage(void) {
  fprintf(stderr,
          "usage: xkq-core-tests list\n"
          "       xkq-core-tests case NAME [--root DIR]\n");
  return 2;
}

int main(int argc, char **argv) {
  size_t i;
  if (argc < 2) return usage();
  if (strcmp(argv[1], "list") == 0) {
    if (argc != 2) return usage();
    for (i = 0u; i < sizeof g_cases / sizeof g_cases[0]; i++) printf("%s\n", g_cases[i].name);
    return 0;
  }
  if (strcmp(argv[1], "case") == 0) {
    if (argc == 5 && strcmp(argv[3], "--root") == 0) {
      g_root = argv[4];
    } else if (argc != 3) {
      return usage();
    }
    return run_case(argv[2]);
  }
  return usage();
}
