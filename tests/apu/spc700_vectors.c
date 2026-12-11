/*
 * spc700_vectors.c - runner for the pinned SingleStepTests spc700 sample (plan 07-02; G3 spc700).
 *
 * Usage: superfriendo-spc700-vectors --expect-ran N --ratchet FILE [--waivers FILE] VECTORS.jsonl
 *   VECTORS.jsonl  one test object per line (fixtures/third-party/ssts-spc700/sample.jsonl):
 *                  {"name":"00 0000","initial":{...},"final":{...},"cycles":[[addr|null,val|null,"kind"],...]}
 *   --ratchet      lines `op=XX` (two upper-case hex digits): opcodes whose tests must all pass
 *   --waivers      TSV `test<TAB>field<TAB>reason<TAB>source`; a (test, field) pair named there is reported as
 *                  waived instead of failing; a row nothing used is `spc700.waiver-stale`
 * Method: the 64 KB RAM is filled with a deterministic background pattern, the initial `ram` pairs are applied,
 * one instruction runs on the standalone core in flat mode, and the registers AND the whole of RAM are compared
 * with the final state (the final pairs applied over the same background), so a stray write is a failure.
 * The vector's cycle list length is compared with the core's documented cycle count and reported on a separate
 * `cycles-info` line only; it never decides pass or fail and no timing claim rests on it.
 * Output: `FAILING test field expected=E actual=A` lines (waived ones say WAIVED), a `cycles-info` line and one
 * aggregate `ran=N pass=P fail=F ratchet=R waived=W skipped=0` line. Exit 0 pass; 1 `FAIL-REASON: spc700.*` on
 * stdout (vector-mismatch, ratchet, count, waiver-stale); 2 environment or malformed input (`spc700.parse`).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spc700.h"

#define MAX_LINE (1u << 20)
#define MAX_PAIRS 256u
#define MAX_WAIVERS 256u

typedef struct pair { uint32_t addr; uint32_t val; } pair;
typedef struct st {
  uint32_t pc, a, x, y, sp, psw;
  uint32_t npairs;
  pair p[MAX_PAIRS];
} st;
typedef struct test {
  char name[32];
  st init, fin;
  uint32_t ncycles;
} test;

static char line[MAX_LINE];
static superfriendo_core_spc700 core;
static test t;
static uint8_t expect_mem[65536];

static const char *cur;
static const char *err;

static void fail_parse(const char *m) { if (!err) err = m; }
static void ws(void) { while (*cur == ' ') cur++; }
static int lit(char c) { ws(); if (*cur == c) { cur++; return 1; } fail_parse("unexpected character"); return 0; }
static int peek(char c) { ws(); return *cur == c; }

static int64_t num(void) {
  uint64_t v = 0;
  int n = 0;
  ws();
  if (strncmp(cur, "null", 4) == 0) { cur += 4; return -1; }
  while (*cur >= '0' && *cur <= '9') { v = v * 10u + (uint64_t)(*cur - '0'); cur++; n++; if (v > 0xFFFFFFFFu) { fail_parse("number too large"); return 0; } }
  if (!n) fail_parse("number expected");
  return (int64_t)v;
}

static int str(char *out, size_t cap) {
  size_t n = 0;
  if (!lit('"')) return 0;
  while (*cur && *cur != '"') { if (n + 1 < cap) out[n++] = *cur; else fail_parse("string too long"); cur++; }
  out[n < cap ? n : cap - 1] = 0;
  if (*cur != '"') { fail_parse("unterminated string"); return 0; }
  cur++;
  return 1;
}

static void parse_state(st *s) {
  char key[16];
  s->npairs = 0;
  if (!lit('{')) return;
  for (;;) {
    if (!str(key, sizeof key) || !lit(':')) return;
    if (strcmp(key, "pc") == 0) s->pc = (uint32_t)num();
    else if (strcmp(key, "a") == 0) s->a = (uint32_t)num();
    else if (strcmp(key, "x") == 0) s->x = (uint32_t)num();
    else if (strcmp(key, "y") == 0) s->y = (uint32_t)num();
    else if (strcmp(key, "sp") == 0) s->sp = (uint32_t)num();
    else if (strcmp(key, "psw") == 0) s->psw = (uint32_t)num();
    else if (strcmp(key, "ram") == 0) {
      if (!lit('[')) return;
      if (!peek(']')) {
        for (;;) {
          if (s->npairs >= MAX_PAIRS) { fail_parse("too many ram pairs"); return; }
          if (!lit('[')) return;
          s->p[s->npairs].addr = (uint32_t)num();
          if (!lit(',')) return;
          s->p[s->npairs].val = (uint32_t)num();
          if (!lit(']')) return;
          s->npairs++;
          if (peek(',')) { cur++; continue; }
          break;
        }
      }
      if (!lit(']')) return;
    } else { fail_parse("unknown state key"); return; }
    if (err) return;
    if (peek(',')) { cur++; continue; }
    break;
  }
  lit('}');
  if (s->pc > 0xFFFFu || s->a > 255u || s->x > 255u || s->y > 255u || s->sp > 255u || s->psw > 255u) fail_parse("register out of range");
}

static void parse_cycles(void) {
  char kind[16];
  t.ncycles = 0;
  if (!lit('[')) return;
  if (!peek(']')) {
    for (;;) {
      if (!lit('[')) return;
      (void)num();
      if (!lit(',')) return;
      (void)num();
      if (!lit(',')) return;
      if (!str(kind, sizeof kind)) return;
      if (!lit(']')) return;
      t.ncycles++;
      if (peek(',')) { cur++; continue; }
      break;
    }
  }
  lit(']');
}

static int parse_test(void) {
  char key[16];
  err = 0;
  cur = line;
  memset(&t, 0, sizeof t);
  if (!lit('{')) return 0;
  for (;;) {
    if (!str(key, sizeof key) || !lit(':')) return 0;
    if (strcmp(key, "name") == 0) { if (!str(t.name, sizeof t.name)) return 0; }
    else if (strcmp(key, "initial") == 0) parse_state(&t.init);
    else if (strcmp(key, "final") == 0) parse_state(&t.fin);
    else if (strcmp(key, "cycles") == 0) parse_cycles();
    else { fail_parse("unknown test key"); return 0; }
    if (err) return 0;
    if (peek(',')) { cur++; continue; }
    break;
  }
  if (!lit('}')) return 0;
  ws();
  if (*cur) { fail_parse("trailing bytes"); return 0; }
  return err == 0;
}

typedef struct waiver { char test[32]; char field[16]; int used; } waiver;
static waiver waivers[MAX_WAIVERS];
static uint32_t nwaivers;

static int is_waived(const char *name, const char *field) {
  uint32_t i;
  for (i = 0; i < nwaivers; i++)
    if (strcmp(waivers[i].test, name) == 0 && strcmp(waivers[i].field, field) == 0) { waivers[i].used = 1; return 1; }
  return 0;
}

static uint32_t op_total[256], op_fail[256];
static uint32_t ran, npass, nfail, nwaived, nratchet, cyc_match, cyc_mismatch;
static int ratchet[256];
static int ratchet_broken;

/* report one field mismatch; returns 1 when it is a real failure, 0 when waived */
static int report(const char *field, uint32_t expected, uint32_t actual, uint32_t op) {
  if (is_waived(t.name, field)) {
    printf("WAIVED %s %s expected=%u actual=%u\n", t.name, field, expected, actual);
    nwaived++;
    return 0;
  }
  printf("FAILING %s %s expected=%u actual=%u\n", t.name, field, expected, actual);
  if (ratchet[op]) ratchet_broken = 1;
  return 1;
}

static uint32_t run_one(void) {
  uint32_t i, bad = 0, op, c;
  char f[16];
  op = (uint32_t)strtoul(t.name, 0, 16);
  if (op > 255u) op = 0;
  superfriendo_core_spc700_init(&core);
  core.flat = 1;
  for (i = 0; i < 65536u; i++) core.ram[i] = (uint8_t)((i * 31u + 7u) ^ (i >> 8));
  for (i = 0; i < 65536u; i++) expect_mem[i] = core.ram[i];
  for (i = 0; i < t.init.npairs; i++) { core.ram[t.init.p[i].addr & 0xFFFFu] = (uint8_t)t.init.p[i].val; expect_mem[t.init.p[i].addr & 0xFFFFu] = (uint8_t)t.init.p[i].val; }
  for (i = 0; i < t.fin.npairs; i++) expect_mem[t.fin.p[i].addr & 0xFFFFu] = (uint8_t)t.fin.p[i].val;
  core.pc = (uint16_t)t.init.pc; core.a = (uint8_t)t.init.a; core.x = (uint8_t)t.init.x;
  core.y = (uint8_t)t.init.y; core.sp = (uint8_t)t.init.sp; core.psw = (uint8_t)t.init.psw;
  c = superfriendo_core_spc700_step(&core);
  if (c == t.ncycles) cyc_match++; else cyc_mismatch++;
  if (core.pc != t.fin.pc) bad += report("pc", t.fin.pc, core.pc, op);
  if (core.a != t.fin.a) bad += report("a", t.fin.a, core.a, op);
  if (core.x != t.fin.x) bad += report("x", t.fin.x, core.x, op);
  if (core.y != t.fin.y) bad += report("y", t.fin.y, core.y, op);
  if (core.sp != t.fin.sp) bad += report("sp", t.fin.sp, core.sp, op);
  if (core.psw != t.fin.psw) bad += report("psw", t.fin.psw, core.psw, op);
  for (i = 0; i < 65536u; i++)
    if (core.ram[i] != expect_mem[i]) {
      snprintf(f, sizeof f, "ram:%u", i);
      bad += report(f, expect_mem[i], core.ram[i], op);
    }
  op_total[op]++;
  if (bad) op_fail[op]++;
  return bad;
}

int main(int argc, char **argv) {
  const char *vec = 0, *ratchet_path = 0, *waiver_path = 0;
  long expect_ran = -1;
  FILE *fp;
  int i;
  uint32_t k;

  for (i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--expect-ran") == 0 && i + 1 < argc) expect_ran = atol(argv[++i]);
    else if (strcmp(argv[i], "--ratchet") == 0 && i + 1 < argc) ratchet_path = argv[++i];
    else if (strcmp(argv[i], "--waivers") == 0 && i + 1 < argc) waiver_path = argv[++i];
    else if (argv[i][0] != '-' && !vec) vec = argv[i];
    else { fprintf(stderr, "usage: superfriendo-spc700-vectors --expect-ran N --ratchet FILE [--waivers FILE] VECTORS\n"); return 2; }
  }
  if (!vec || !ratchet_path || expect_ran < 0) { fprintf(stderr, "usage: superfriendo-spc700-vectors --expect-ran N --ratchet FILE [--waivers FILE] VECTORS\n"); return 2; }

  fp = fopen(ratchet_path, "r");
  if (!fp) { fprintf(stderr, "ENV: cannot read %s\n", ratchet_path); return 2; }
  while (fgets(line, (int)sizeof line, fp)) {
    unsigned v;
    if (strncmp(line, "op=", 3) == 0 && strlen(line) >= 5 && sscanf(line + 3, "%2x", &v) == 1 && v < 256u) ratchet[v] = 1;
  }
  fclose(fp);

  if (waiver_path) {
    fp = fopen(waiver_path, "r");
    if (!fp) { fprintf(stderr, "ENV: cannot read %s\n", waiver_path); return 2; }
    while (fgets(line, (int)sizeof line, fp)) {
      char *p1, *p2;
      if (line[0] == '#' || line[0] == '\n' || strncmp(line, "test\t", 5) == 0) continue;
      p1 = strchr(line, '\t');
      if (!p1) { printf("FAIL-REASON: spc700.parse malformed waiver row\n"); return 1; }
      *p1++ = 0;
      p2 = strchr(p1, '\t');
      if (!p2) { printf("FAIL-REASON: spc700.parse malformed waiver row\n"); return 1; }
      *p2 = 0;
      if (nwaivers >= MAX_WAIVERS || strlen(line) >= sizeof waivers[0].test || strlen(p1) >= sizeof waivers[0].field) { printf("FAIL-REASON: spc700.parse waiver row too long\n"); return 1; }
      strcpy(waivers[nwaivers].test, line);
      strcpy(waivers[nwaivers].field, p1);
      nwaivers++;
    }
    fclose(fp);
  }

  fp = fopen(vec, "r");
  if (!fp) { fprintf(stderr, "ENV: cannot read %s\n", vec); return 2; }
  while (fgets(line, (int)sizeof line, fp)) {
    size_t n = strlen(line);
    if (n && line[n - 1] == '\n') line[--n] = 0;
    if (n == 0) continue;
    if (!parse_test()) {
      printf("FAIL-REASON: spc700.parse %s (line %lu)\n", err ? err : "malformed test", (unsigned long)ran + 1ul);
      return 2;
    }
    ran++;
    {
      uint32_t op = (uint32_t)strtoul(t.name, 0, 16);
      if (op > 255u) op = 0;
      if (ratchet[op]) nratchet++;
      if (run_one()) nfail++; else npass++;
    }
  }
  fclose(fp);

  printf("cycles-info match=%u mismatch=%u (documented table vs vector cycle-list length; informational only)\n", cyc_match, cyc_mismatch);
  for (k = 0; k < 256u; k++)
    if (op_fail[k]) printf("opcode %02X failing=%u of %u%s\n", k, op_fail[k], op_total[k], ratchet[k] ? " RATCHETED" : "");
  printf("ran=%u pass=%u fail=%u ratchet=%u waived=%u skipped=0\n", ran, npass, nfail, nratchet, nwaived);

  if ((long)ran != expect_ran) { printf("FAIL-REASON: spc700.count ran %u expected %ld\n", ran, expect_ran); return 1; }
  for (k = 0; k < nwaivers; k++)
    if (!waivers[k].used) { printf("FAIL-REASON: spc700.waiver-stale %s %s\n", waivers[k].test, waivers[k].field); return 1; }
  if (ratchet_broken) { printf("FAIL-REASON: spc700.vector-mismatch ratcheted opcode fails\n"); return 1; }
  for (k = 0; k < 256u; k++)
    if (ratchet[k] && op_total[k] == 0) { printf("FAIL-REASON: spc700.ratchet opcode %02X listed but no test ran\n", k); return 1; }
  if (nfail) { printf("FAIL-REASON: spc700.vector-mismatch %u unratcheted tests fail\n", nfail); return 1; }
  return 0;
}
