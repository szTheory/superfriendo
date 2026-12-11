/*
 * superfriendo-cpu-vectors - the CPU vector runner (plan 02-04; CPU-02, D-19, D-21).
 *
 *   superfriendo-cpu-vectors --vectors FILE --implemented FILE --pins FILE --set NAME [--max-fail N] [--report-failing]
 *                   [--waivers FILE] [--no-pins]
 *
 * Runs every test of a vector file (one JSON test per line, grammar in vecjson.h) through the shipped core step
 * in flat mode and compares the registers, the RAM, every bus cycle and the elapsed clock. The oracle is the
 * file: this runner never reads the core's opcode tables or address arithmetic (no self-referential
 * expectations), it only drives superfriendo_core_cpu_step and reads the trace the bus boundary produces.
 *
 * Per test: write initial.ram into the flat tail, set the registers exactly as given, run the instruction
 * (superfriendo_core_cpu_step in a loop while it returns CONTINUE, draining the trace ring into a host array after every
 * step), then compare, in this fixed order, and report the FIRST difference as
 *   FAIL name="<test name>" field=<field>
 * with field one of: fault (a listed test whose step returned FAULT), cycles.count, cycle[i].addr,
 * cycle[i].value, cycle[i].pins (i ascending), final.pc|s|p|a|x|y|dbr|d|pbr|e (in that order), final.ram@ADDR
 * (file order), clock.delta, invariants. An unlisted test that does not fault is field=ratchet. A cycle whose
 * expected value is null (a wildcard) must be a NOMEM cycle (no stored value) and is counted, never skipped; the
 * WAI/STP placeholder cycle [null, null, "--------"] is excluded from the compare and from the clock delta.
 * Elapsed clock must equal 6 x (cycles with a null value) + 8 x (cycles with a value), flat-mode costs.
 *
 * The implemented-opcode ratchet (--implemented): a listed opcode (line op=XX) must pass; every unlisted opcode
 * must fault with fault = 1 after its opcode fetch, so an opcode can never be silently skipped. The number of
 * unlisted tests that faulted correctly must equal pinned.SET.unimplemented. --pins pins the number of tests,
 * wildcards and placeholders of the set (SET.tests, SET.wildcards, SET.placeholders).
 *
 * --waivers FILE (plan 02-06, third-party sets only): a TSV `test field source date` (header and `#` lines are
 * skipped). A mismatch whose (test name, field) is listed is printed `WAIVED name="..." field=...`, counted in
 * waived=N and not in fail; a listed test that was run and did NOT mismatch on the listed field is a stale waiver
 * (`FAIL-REASON: ssts.waiver-stale`). A waiver needs a primary-source proof that the vector is wrong.
 * --no-pins (the full set, run file by file by checks/cpu-vectors.sh): neither --pins nor the pinned ratchet
 * count is read or compared; the caller sums the counters of every file and checks the totals itself.
 *
 * Output: at most --max-fail (default 20) FAIL lines, then
 *   ran=N pass=P fail=F ratchet=R waived=V wildcards=W placeholders=Z skipped=0
 *   trace_sha256=<64 hex>      a repeatability observation over the drained records of passing tests; it
 *                              is not evidence that the CPU is correct
 * and, on a finding, one `FAIL-REASON: TOKEN detail` line. First applicable token wins: cpu.vector-format
 * (parse error, with line:column), cpu.vector-runaway (a test exceeds 16384 cycles), cpu.vector-mismatch
 * (fail > 0), cpu.ratchet (an unlisted opcode did not fault with fault = 1, or the ratchet count differs from
 * the pinned count), cpu.vector-count (ran = 0, ran differs from the number of non-empty lines, or a pins value
 * differs). --report-failing also prints `FAILING <name>` for every failing test (used by core-mutants).
 * Exit 0 pass, 1 finding, 2 usage or an unreadable file.
 * Large buffers are static; flat memory is restored from a touched-address list, never cleared per test.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../consumer/sha256.h"
#include "sys.h"
#include "vecjson.h"

#define MAX_CYCLES_HOST (VEC_MAX_CYCLES + 64u)
#define MAX_TOUCH (2u * VEC_MAX_RAM + MAX_CYCLES_HOST + 16u)

static vec_test g_test;
static uint8_t g_line[VEC_MAX_LINE + 2u];
static superfriendo_core_trace g_host[MAX_CYCLES_HOST];
static uint32_t g_touch[MAX_TOUCH];
static uint8_t g_listed[256];
static uint32_t g_touch_n;

static int usage(void) {
  fprintf(stderr,
          "usage: superfriendo-cpu-vectors --vectors FILE --implemented FILE --pins FILE --set NAME [--max-fail N] "
          "[--report-failing] [--waivers FILE] [--no-pins]\n");
  return 2;
}

/* ---- the ratchet and pins files ---- */

static int hexv(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static int parse_u(const char *s, uint64_t *out) {
  uint64_t v = 0u;
  size_t i = 0u;
  if (s[0] == '\0') return 0;
  for (; s[i] != '\0'; i++) {
    if (s[i] < '0' || s[i] > '9' || i > 18u) return 0;
    v = v * 10u + (uint64_t)(s[i] - '0');
  }
  *out = v;
  return 1;
}

/* Reads the lines of a small text file; calls fn(line, ctx) for every non-comment, non-empty line. */
typedef int (*line_fn)(const char *line, void *ctx);

static int each_line(const char *path, line_fn fn, void *ctx) {
  FILE *fp = fopen(path, "rb");
  char buf[512];
  if (fp == NULL) return 2;
  while (fgets(buf, sizeof buf, fp) != NULL) {
    size_t n = strlen(buf);
    int rc;
    if (n > 0u && buf[n - 1u] == '\n') buf[--n] = '\0';
    else if (n == sizeof buf - 1u) {
      fclose(fp);
      return 1;
    }
    if (n == 0u || buf[0] == '#') continue;
    rc = fn(buf, ctx);
    if (rc != 0) {
      fclose(fp);
      return rc;
    }
  }
  fclose(fp);
  return 0;
}

typedef struct ratchet_ctx {
  const char *set;
  char key[64];
  int have_pinned;
  uint64_t pinned;
  int dup;
  int bad;
} ratchet_ctx;

static int ratchet_line(const char *line, void *p) {
  ratchet_ctx *rc = (ratchet_ctx *)p;
  if (strncmp(line, "op=", 3u) == 0) {
    int h = hexv(line[3]);
    int l = hexv(line[4]);
    if (h < 0 || l < 0 || line[5] != '\0') {
      rc->bad = 1;
      return 0;
    }
    if (g_listed[h * 16 + l] != 0u) rc->dup = 1;
    g_listed[h * 16 + l] = 1u;
    return 0;
  }
  if (strncmp(line, "pinned.", 7u) == 0) {
    const char *eq = strchr(line, '=');
    if (eq == NULL) {
      rc->bad = 1;
      return 0;
    }
    if ((size_t)(eq - line) == strlen(rc->key) && strncmp(line, rc->key, strlen(rc->key)) == 0) {
      if (!parse_u(eq + 1, &rc->pinned)) rc->bad = 1;
      rc->have_pinned = 1;
    }
    return 0;
  }
  rc->bad = 1;
  return 0;
}

typedef struct pins_ctx {
  char key[3][64];
  int have[3];
  uint64_t val[3];
  int bad;
} pins_ctx;

static int pins_line(const char *line, void *p) {
  pins_ctx *pc = (pins_ctx *)p;
  const char *eq = strchr(line, '=');
  int k;
  if (eq == NULL) {
    pc->bad = 1;
    return 0;
  }
  for (k = 0; k < 3; k++) {
    if ((size_t)(eq - line) == strlen(pc->key[k]) && strncmp(line, pc->key[k], strlen(pc->key[k])) == 0) {
      if (!parse_u(eq + 1, &pc->val[k])) pc->bad = 1;
      pc->have[k] = 1;
      return 0;
    }
  }
  return 0; /* keys of other sets */
}

/* ---- waivers (--waivers FILE) ---- */

#define MAX_WAIVERS 32u
#define WAIVER_NAME 64u
typedef struct waiver {
  char test[WAIVER_NAME];
  char field[WAIVER_NAME];
  int seen; /* the test was run */
  int hit;  /* a mismatch on the listed field was waived */
} waiver;
static waiver g_waivers[MAX_WAIVERS];
static uint32_t g_waiver_n;

static int waiver_line(const char *line, void *p) {
  int *bad = (int *)p;
  const char *t1 = strchr(line, '\t');
  const char *t2;
  size_t a;
  size_t b;
  if (t1 == NULL) {
    *bad = 1;
    return 0;
  }
  t2 = strchr(t1 + 1, '\t');
  if (t2 == NULL) {
    *bad = 1;
    return 0;
  }
  a = (size_t)(t1 - line);
  b = (size_t)(t2 - (t1 + 1));
  if (a == 4u && strncmp(line, "test", 4u) == 0 && b == 5u && strncmp(t1 + 1, "field", 5u) == 0) return 0; /* header */
  if (a == 0u || b == 0u || a >= WAIVER_NAME || b >= WAIVER_NAME || g_waiver_n >= MAX_WAIVERS) {
    *bad = 1;
    return 0;
  }
  memcpy(g_waivers[g_waiver_n].test, line, a);
  g_waivers[g_waiver_n].test[a] = '\0';
  memcpy(g_waivers[g_waiver_n].field, t1 + 1, b);
  g_waivers[g_waiver_n].field[b] = '\0';
  g_waiver_n++;
  return 0;
}

/* ---- flat memory ---- */

static void touch(uint32_t addr) {
  if (g_touch_n < MAX_TOUCH) g_touch[g_touch_n++] = addr & 0xFFFFFFu;
}

/* ---- one test ---- */

typedef struct counters {
  uint64_t ran, pass, fail, ratchet, ratchet_bad, wildcards, placeholders, lines, waived;
  uint32_t shown, max_fail;
  int report_failing;
  int last_waived; /* the first difference of the test just run matched a waiver */
} counters;

static void fail_line(counters *c, const char *name, const char *field, const char *fmt, unsigned long long exp,
                      unsigned long long got) {
  uint32_t w;
  for (w = 0u; w < g_waiver_n; w++) {
    if (strcmp(g_waivers[w].test, name) == 0 && strcmp(g_waivers[w].field, field) == 0) {
      g_waivers[w].hit = 1;
      c->last_waived = 1;
      printf("WAIVED name=\"%s\" field=%s\n", name, field);
      return;
    }
  }
  if (c->shown < c->max_fail) {
    printf("FAIL name=\"%s\" field=%s", name, field);
    if (fmt != NULL) printf(" expected=%llu got=%llu", exp, got);
    printf("\n");
    c->shown++;
  }
}

#define REG_CHECK(fld, expect, actual)                                              \
  do {                                                                              \
    if ((uint32_t)(actual) != (expect)) {                                           \
      fail_line(c, t->name, "final." fld, "", (unsigned long long)(expect),         \
                (unsigned long long)(uint32_t)(actual));                            \
      return 1;                                                                     \
    }                                                                               \
  } while (0)

/* Returns 0 pass, 1 fail (the first difference printed), 2 runaway. `sh` receives the drained records of a pass. */
static int run_test(superfriendo_core_sys *s, const vec_test *t, counters *c, uint32_t *host_n_out) {
  uint8_t *mem = (uint8_t *)(s + 1);
  uint32_t i;
  uint32_t op;
  uint32_t n = 0u;
  uint32_t st;
  uint32_t exp_n = 0u;
  uint32_t nulls = 0u;
  uint32_t valued = 0u;
  uint64_t clock_start;
  uint32_t steps = 0u;
  int listed;
  g_touch_n = 0u;
  c->last_waived = 0;
  for (i = 0u; i < g_waiver_n; i++)
    if (strcmp(g_waivers[i].test, t->name) == 0) g_waivers[i].seen = 1;
  for (i = 0u; i < t->initial.ram_count; i++) {
    mem[t->initial.ram_addr[i]] = t->initial.ram_val[i];
    touch(t->initial.ram_addr[i]);
  }
  if (superfriendo_core_debug_set_regs(s, t->initial.pc, t->initial.s, t->initial.p, t->initial.a, t->initial.x, t->initial.y,
                              t->initial.dbr, t->initial.d, t->initial.pbr, t->initial.e) != 0u) {
    fail_line(c, t->name, "initial", NULL, 0u, 0u);
    return 1;
  }
  op = (uint32_t)mem[((t->initial.pbr & 0xFFu) << 16) | (t->initial.pc & 0xFFFFu)];
  listed = g_listed[op] != 0u;
  clock_start = s->clock;
  superfriendo_core_debug_trace_mark(s);
  do {
    uint64_t cnt;
    uint64_t k;
    st = superfriendo_core_cpu_step(s);
    steps++;
    cnt = s->trace_count - s->trace_mark;
    if (s->trace_overflow != 0u) return 2;
    if ((uint64_t)n + cnt > (uint64_t)MAX_CYCLES_HOST) return 2;
    for (k = 0u; k < cnt; k++) g_host[n + (uint32_t)k] = s->trace[(s->trace_mark + k) & (SUPERFRIENDO_TRACE_RECORDS - 1u)];
    n += (uint32_t)cnt;
    superfriendo_core_debug_trace_mark(s);
    if (n > VEC_MAX_CYCLES) return 2;
    if (!listed) break;
  } while (st == SUPERFRIENDO_STEP_CONTINUE);
  *host_n_out = n;
  for (i = 0u; i < n; i++) touch(g_host[i].w0 & 0xFFFFFFu);
  for (i = 0u; i < t->final.ram_count; i++) touch(t->final.ram_addr[i]);
  (void)steps;

  if (!listed) {
    /* the ratchet: the opcode fetch happened, then the step faulted */
    if (st != SUPERFRIENDO_STEP_FAULT || s->fault != SUPERFRIENDO_FAULT_UNIMPLEMENTED) {
      fail_line(c, t->name, "ratchet", NULL, 0u, 0u);
      return 3;
    }
    return 4;
  }
  if (st == SUPERFRIENDO_STEP_FAULT) {
    fail_line(c, t->name, "fault", NULL, 0u, 0u);
    return 1;
  }
  /* expected cycles without the placeholder */
  for (i = 0u; i < t->cycle_count; i++) {
    if ((t->cycles[i].pins & VEC_PINS_NORW) != 0u) continue;
    exp_n++;
    if (t->cycles[i].value == (int16_t)VEC_NULL_VALUE) nulls++;
    else valued++;
  }
  if (n != exp_n) {
    fail_line(c, t->name, "cycles.count", "", exp_n, n);
    return 1;
  }
  {
    uint32_t j = 0u;
    for (i = 0u; i < t->cycle_count; i++) {
      const vec_cycle *y = &t->cycles[i];
      char field[48];
      uint32_t w0;
      uint32_t w1;
      if ((y->pins & VEC_PINS_NORW) != 0u) continue;
      w0 = g_host[j].w0;
      w1 = g_host[j].w1;
      if (y->addr != (w0 & 0xFFFFFFu)) {
        snprintf(field, sizeof field, "cycle[%u].addr", (unsigned)j);
        fail_line(c, t->name, field, "", y->addr, w0 & 0xFFFFFFu);
        return 1;
      }
      if (y->value == (int16_t)VEC_NULL_VALUE ? ((w1 >> 8) & 1u) != 0u
                                               : (((w1 >> 8) & 1u) == 0u || (w1 & 0xFFu) != (uint32_t)y->value)) {
        snprintf(field, sizeof field, "cycle[%u].value", (unsigned)j);
        fail_line(c, t->name, field, "", (unsigned long long)(int)y->value, (w1 >> 8) & 1u ? (w1 & 0xFFu) : 0xFFFFull);
        return 1;
      }
      if ((y->pins & 0xFFu) != (w0 >> 24)) {
        snprintf(field, sizeof field, "cycle[%u].pins", (unsigned)j);
        fail_line(c, t->name, field, "", y->pins & 0xFFu, w0 >> 24);
        return 1;
      }
      j++;
    }
  }
  REG_CHECK("pc", t->final.pc, s->pc);
  REG_CHECK("s", t->final.s, s->s);
  REG_CHECK("p", t->final.p, s->p);
  REG_CHECK("a", t->final.a, s->c);
  REG_CHECK("x", t->final.x, s->x);
  REG_CHECK("y", t->final.y, s->y);
  REG_CHECK("dbr", t->final.dbr, s->dbr);
  REG_CHECK("d", t->final.d, s->d);
  REG_CHECK("pbr", t->final.pbr, s->pbr);
  REG_CHECK("e", t->final.e, s->e);
  for (i = 0u; i < t->final.ram_count; i++) {
    if ((uint32_t)mem[t->final.ram_addr[i]] != (uint32_t)t->final.ram_val[i]) {
      char field[48];
      snprintf(field, sizeof field, "final.ram@%u", (unsigned)t->final.ram_addr[i]);
      fail_line(c, t->name, field, "", t->final.ram_val[i], mem[t->final.ram_addr[i]]);
      return 1;
    }
  }
  if (s->clock - clock_start != (uint64_t)(6u * nulls + 8u * valued)) {
    fail_line(c, t->name, "clock.delta", "", 6u * nulls + 8u * valued, s->clock - clock_start);
    return 1;
  }
  if (superfriendo_core_cpu_invariants(s) != 0u) {
    fail_line(c, t->name, "invariants", NULL, 0u, 0u);
    return 1;
  }
  return 0;
}

static void restore_touched(superfriendo_core_sys *s) {
  uint8_t *mem = (uint8_t *)(s + 1);
  uint32_t i;
  for (i = 0u; i < g_touch_n; i++) mem[g_touch[i]] = 0u;
  g_touch_n = 0u;
}

/* ---- main ---- */

/* Number of non-empty lines of a file, by a scan independent of the reader below. */
static int count_lines(const char *path, uint64_t *out) {
  FILE *fp = fopen(path, "rb");
  uint8_t buf[65536];
  size_t n;
  size_t i;
  uint64_t lines = 0u;
  int nonempty = 0;
  if (fp == NULL) return 0;
  while ((n = fread(buf, 1u, sizeof buf, fp)) > 0u) {
    for (i = 0u; i < n; i++) {
      if (buf[i] == '\n') {
        if (nonempty) lines++;
        nonempty = 0;
      } else {
        nonempty = 1;
      }
    }
  }
  if (nonempty) lines++;
  fclose(fp);
  *out = lines;
  return 1;
}

int main(int argc, char **argv) {
  const char *vectors = NULL;
  const char *implemented = NULL;
  const char *pinsfile = NULL;
  const char *set = NULL;
  const char *waivers = NULL;
  int no_pins = 0;
  counters c;
  ratchet_ctx rc;
  pins_ctx pc;
  superfriendo_core_sys *s;
  sha256_ctx sha;
  uint8_t digest[32];
  char hex[65];
  FILE *fp;
  uint64_t file_lines = 0u;
  uint64_t lineno = 0u;
  int a;
  int runaway = 0;
  int format_error = 0;
  const char *vec_err = NULL;
  size_t err_col = 0u;
  uint64_t err_line = 0u;
  int exit_rc;

  memset(&c, 0, sizeof c);
  c.max_fail = 20u;
  for (a = 1; a < argc; a++) {
    if (strcmp(argv[a], "--vectors") == 0 && a + 1 < argc) vectors = argv[++a];
    else if (strcmp(argv[a], "--implemented") == 0 && a + 1 < argc) implemented = argv[++a];
    else if (strcmp(argv[a], "--pins") == 0 && a + 1 < argc) pinsfile = argv[++a];
    else if (strcmp(argv[a], "--set") == 0 && a + 1 < argc) set = argv[++a];
    else if (strcmp(argv[a], "--max-fail") == 0 && a + 1 < argc) {
      uint64_t v = 0u;
      if (!parse_u(argv[++a], &v) || v > 1000000u) return usage();
      c.max_fail = (uint32_t)v;
    } else if (strcmp(argv[a], "--report-failing") == 0) c.report_failing = 1;
    else if (strcmp(argv[a], "--waivers") == 0 && a + 1 < argc) waivers = argv[++a];
    else if (strcmp(argv[a], "--no-pins") == 0) no_pins = 1;
    else return usage();
  }
  if (vectors == NULL || implemented == NULL || (pinsfile == NULL && !no_pins) || set == NULL || strlen(set) > 32u) {
    return usage();
  }
  if (waivers != NULL) {
    int wbad = 0;
    a = each_line(waivers, waiver_line, &wbad);
    if (a == 2) {
      fprintf(stderr, "ENV: cannot read %s\n", waivers);
      return 2;
    }
    if (a != 0 || wbad) {
      printf("FAIL-REASON: ssts.waiver-format %s is malformed (need test, field, source, date per line, at most %u rows)\n",
             waivers, (unsigned)MAX_WAIVERS);
      return 1;
    }
  }

  memset(&rc, 0, sizeof rc);
  snprintf(rc.key, sizeof rc.key, "pinned.%s.unimplemented", set);
  a = each_line(implemented, ratchet_line, &rc);
  if (a == 2) {
    fprintf(stderr, "ENV: cannot read %s\n", implemented);
    return 2;
  }
  if (a != 0 || rc.bad || rc.dup || (!rc.have_pinned && !no_pins)) {
    printf("FAIL-REASON: cpu.ratchet %s is malformed, repeats an opcode or lacks %s\n", implemented, rc.key);
    return 1;
  }
  memset(&pc, 0, sizeof pc);
  snprintf(pc.key[0], sizeof pc.key[0], "%s.tests", set);
  snprintf(pc.key[1], sizeof pc.key[1], "%s.wildcards", set);
  snprintf(pc.key[2], sizeof pc.key[2], "%s.placeholders", set);
  a = no_pins ? 0 : each_line(pinsfile, pins_line, &pc);
  if (a == 2) {
    fprintf(stderr, "ENV: cannot read %s\n", pinsfile);
    return 2;
  }
  if (a != 0 || pc.bad || (!no_pins && (!pc.have[0] || !pc.have[1] || !pc.have[2]))) {
    printf("FAIL-REASON: cpu.vector-count %s is malformed or lacks a key of set %s\n", pinsfile, set);
    return 1;
  }
  if (!count_lines(vectors, &file_lines)) {
    fprintf(stderr, "ENV: cannot read %s\n", vectors);
    return 2;
  }
  fp = fopen(vectors, "rb");
  if (fp == NULL) {
    fprintf(stderr, "ENV: cannot read %s\n", vectors);
    return 2;
  }
  s = (superfriendo_core_sys *)calloc(1u, sizeof(superfriendo_core_sys) + (size_t)SUPERFRIENDO_FLAT_BYTES);
  if (s == NULL) {
    fclose(fp);
    fprintf(stderr, "ENV: cannot allocate the flat block\n");
    return 2;
  }
  superfriendo_core_sys_init(s);
  if (superfriendo_core_debug_set_flat(s, SUPERFRIENDO_FLAT_BYTES) != 0u) {
    fprintf(stderr, "ENV: flat mode refused\n");
    return 2;
  }
  sha256_init(&sha);

  while (fgets((char *)g_line, (int)sizeof g_line, fp) != NULL) {
    size_t n = strlen((char *)g_line);
    size_t col = 0u;
    uint32_t host_n = 0u;
    int rc2;
    lineno++;
    if (n > 0u && g_line[n - 1u] == '\n') {
      g_line[--n] = '\0';
    } else if (n > VEC_MAX_LINE) {
      format_error = 1;
      vec_err = "vec.limit-line";
      err_line = lineno;
      err_col = VEC_MAX_LINE + 1u;
      break;
    }
    if (n == 0u) continue;
    vec_err = vec_parse_line(g_line, n, &g_test, &col);
    if (vec_err != NULL) {
      format_error = 1;
      err_line = lineno;
      err_col = col;
      break;
    }
    {
      uint32_t i;
      for (i = 0u; i < g_test.cycle_count; i++) {
        if ((g_test.cycles[i].pins & VEC_PINS_NORW) != 0u) c.placeholders++;
        else if (g_test.cycles[i].value == (int16_t)VEC_NULL_VALUE) c.wildcards++;
      }
    }
    c.ran++;
    rc2 = run_test(s, &g_test, &c, &host_n);
    if (rc2 == 2) {
      runaway = 1;
      restore_touched(s);
      break;
    }
    if (rc2 == 0 || rc2 == 4) {
      uint32_t i;
      if (rc2 == 0) c.pass++;
      else c.ratchet++;
      sha256_update_u32le(&sha, host_n);
      for (i = 0u; i < host_n; i++) {
        sha256_update_u32le(&sha, g_host[i].w0);
        sha256_update_u32le(&sha, g_host[i].w1);
        sha256_update_u32le(&sha, g_host[i].cost);
        sha256_update_u32le(&sha, g_host[i].stall);
      }
    } else if (rc2 == 3) {
      c.ratchet_bad++;
      if (c.report_failing) printf("FAILING %s\n", g_test.name);
    } else if (c.last_waived) {
      c.waived++;
    } else {
      c.fail++;
      if (c.report_failing) printf("FAILING %s\n", g_test.name);
    }
    restore_touched(s);
  }
  fclose(fp);
  free(s);
  sha256_final(&sha, digest);
  sha256_hex(digest, hex);

  if (format_error) {
    printf("FAIL-REASON: cpu.vector-format line=%llu col=%llu %s\n", (unsigned long long)err_line,
           (unsigned long long)err_col, vec_err);
    return 1;
  }
  if (runaway) {
    printf("FAIL-REASON: cpu.vector-runaway line=%llu a test exceeded %u cycles or overflowed the trace ring\n",
           (unsigned long long)lineno, (unsigned)VEC_MAX_CYCLES);
    return 1;
  }
  printf("ran=%llu pass=%llu fail=%llu ratchet=%llu waived=%llu wildcards=%llu placeholders=%llu skipped=0\n",
         (unsigned long long)c.ran, (unsigned long long)c.pass, (unsigned long long)c.fail,
         (unsigned long long)c.ratchet, (unsigned long long)c.waived, (unsigned long long)c.wildcards,
         (unsigned long long)c.placeholders);
  printf("trace_sha256=%s (a repeatability observation only, not evidence of correctness)\n", hex);
  exit_rc = 0;
  {
    uint32_t w;
    for (w = 0u; w < g_waiver_n && exit_rc == 0 && c.fail == 0u; w++) {
      if (g_waivers[w].seen && !g_waivers[w].hit) {
        printf("FAIL-REASON: ssts.waiver-stale the test \"%s\" no longer differs on field %s; remove its waiver\n",
               g_waivers[w].test, g_waivers[w].field);
        exit_rc = 1;
      }
    }
  }
  if (exit_rc != 0) {
    /* the stale waiver is the finding */
  } else if (c.fail > 0u) {
    printf("FAIL-REASON: cpu.vector-mismatch %llu of %llu tests differ from the vectors\n", (unsigned long long)c.fail,
           (unsigned long long)c.ran);
    exit_rc = 1;
  } else if (c.ratchet_bad > 0u || (!no_pins && c.ratchet != rc.pinned)) {
    printf("FAIL-REASON: cpu.ratchet %llu unlisted tests did not fault, %llu faulted and the pinned count is %llu\n",
           (unsigned long long)c.ratchet_bad, (unsigned long long)c.ratchet, (unsigned long long)rc.pinned);
    exit_rc = 1;
  } else if (c.ran == 0u || c.ran != file_lines ||
             (!no_pins && (c.ran != pc.val[0] || c.wildcards != pc.val[1] || c.placeholders != pc.val[2]))) {
    printf("FAIL-REASON: cpu.vector-count ran=%llu lines=%llu pinned tests=%llu wildcards=%llu/%llu placeholders=%llu/%llu\n",
           (unsigned long long)c.ran, (unsigned long long)file_lines, (unsigned long long)pc.val[0],
           (unsigned long long)c.wildcards, (unsigned long long)pc.val[1], (unsigned long long)c.placeholders,
           (unsigned long long)pc.val[2]);
    exit_rc = 1;
  }
  return exit_rc;
}
