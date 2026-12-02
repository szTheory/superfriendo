/*
 * xkq_fuzz.c - seeded, structure-aware parser fuzz driver (plan 10-02, HRD-02).
 *
 * Plain hosted C17 built by checks/fuzz-parsers.sh with Apple clang AddressSanitizer plus UBSan
 * (-fno-sanitize-recover=all); no libFuzzer, no new dependency. It is NOT coverage guided: every input
 * derives from (seed, index) through a splitmix64 stream, mutating original seed inputs. A clean run proves
 * only that N seeded inputs survived. The checker control plants defects in a temp copy of shipped source
 * and requires this unmodified driver to abort under a sanitizer.
 *
 * usage: xkq-fuzz TARGET [--seed N] [--iters N] [--corpus DIR] [--only-index I]
 *                [--selftest-allowlist-drop ID] [--check-corpus]      TARGET: rec | header | facade
 *
 * Output (one fact per line): REACH TARGET ID COUNT, UNREACHED TARGET ID reason, ACCEPTED TARGET[/SUB] COUNT,
 * FUZZ-OK TARGET seed=S iters=N accepted=A refused=R outcome_digest=HEX, and on a failure
 * `FUZZ-FAIL REASON TARGET SEED INDEX`; the same triple re-runs alone with `--seed S --only-index I`.
 * A sanitizer abort prints `FUZZ-REPRO TARGET SEED INDEX` from __asan_on_error.
 *
 * Invariants per input: bounded time (alarm); every refusal id is in the closed per-target allowlist; the same
 * bytes give the same id (pointer-equal static string) and byte-identical output; a refused parse writes nothing
 * but `out`; a refused facade load changes no observable state (a persistent twin pair is compared), allocates
 * nothing, and an accepted load plus destroy returns the counting allocator to its baseline; an accepted
 * recording re-serialises canonically and re-parses to the same fields.
 */
#include <dirent.h>
#include <inttypes.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../c/core/l0_core.h"
#include "../../c/core/sys.h"
#include "../../consumer/recording.h"
#include "../../include/xkq/xkq.h"

/* ---- splitmix64 (the published algorithm; seed 0 first output 0xE220A8397B1DCDAF, checked at start) ---- */

typedef struct rng {
  uint64_t s;
} rng_t;

static uint64_t sm_next(rng_t *r) {
  uint64_t z;
  r->s += 0x9E3779B97F4A7C15ull;
  z = r->s;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static uint32_t rnd(rng_t *r, uint32_t n) { return n == 0u ? 0u : (uint32_t)(sm_next(r) % n); }

/* ---- run state for failure reports ---- */

enum { T_REC = 0, T_HEADER = 1, T_FACADE = 2 };
static const char *const T_NAME[3] = {"rec", "header", "facade"};
static volatile uint64_t g_seed;
static volatile uint64_t g_index;
static volatile int g_tgt;

static void fail(const char *reason) {
  printf("FUZZ-FAIL %s %s %" PRIu64 " %" PRIu64 "\n", reason, T_NAME[g_tgt], (uint64_t)g_seed, (uint64_t)g_index);
  fflush(stdout);
  exit(1);
}
static void on_alarm(int sig) {
  (void)sig;
  fail("fuzz.hang");
}
void __asan_on_error(void) {
  fprintf(stderr, "FUZZ-REPRO %s %" PRIu64 " %" PRIu64 "\n", T_NAME[g_tgt], (uint64_t)g_seed, (uint64_t)g_index);
  fflush(stderr);
}

/* ---- digest (FNV-1a 64) ---- */

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
  const uint8_t *b = (const uint8_t *)p;
  size_t i;
  for (i = 0u; i < n; i++) h = (h ^ b[i]) * 0x100000001B3ull;
  return h;
}
#define FNV0 0xCBF29CE484222325ull

/* ---- allowlists: written from the grammar comment of consumer/recording.h and the return literals of
 * sys.c (validator) and l0_core.c; the wrapper compares them with the sources by grep (consistency only) ---- */

typedef struct idrow {
  const char *id;
  const char *unreached; /* NULL when the id must be reached at the default seed, else the reason it cannot be */
} idrow;

static const idrow REC_IDS[] = {
    {"recording.magic", NULL},     {"recording.version", NULL},      {"recording.crlf", NULL},
    {"recording.key-unknown", NULL}, {"recording.key-duplicate", NULL}, {"recording.key-order", NULL},
    {"recording.key-missing", NULL}, {"recording.hex-case", NULL},     {"recording.seed", NULL},
    {"recording.time-order", NULL},  {"recording.after-end", NULL},    {"recording.content-hash", NULL},
    {"recording.content-size", NULL}, {"recording.limit", NULL},       {"recording.trailing", NULL},
    {"recording.syntax", NULL},      {"recording.port", NULL},         {NULL, NULL}};

#define HDR_COMMON_UNREACHED_TRUNC \
  "dominated: after the size-too-small and size-not-power-of-two gates every size holds the 0x40 header bytes"
static const idrow HDR_IDS[] = {
    {"snes.null-content", NULL},
    {"snes.size-too-small", NULL},
    {"snes.size-over-cap", NULL},
    {"snes.copier-prefix", NULL},
    {"snes.size-not-power-of-two", NULL},
    {"snes.header-truncated", HDR_COMMON_UNREACHED_TRUNC},
    {"snes.header-ambiguous", NULL},
    {"snes.mapping-unsupported", NULL},
    {"snes.header-missing", NULL},
    {"snes.cartridge-unsupported", NULL},
    {"snes.sram-unsupported", NULL},
    {"snes.region-ambiguous", NULL},
    {"snes.region-not-ntsc", NULL},
    {"snes.reset-vector-invalid", NULL},
    {"snes.checksum-invalid", NULL},
    {"snes.declared-size-invalid", NULL},
    {"snes.declared-size-mismatch", NULL},
    {NULL, NULL}};

static const idrow FAC_IDS[] = {
    {"snes.null-content", "the facade rejects a NULL buffer as INVALID_ARGUMENT before validation"},
    {"snes.null-envelope", "xkq_load always passes a non-NULL machine envelope to power_on"},
    {"snes.size-too-small", NULL},
    {"snes.size-over-cap", NULL},
    {"snes.copier-prefix", NULL},
    {"snes.size-not-power-of-two", NULL},
    {"snes.header-truncated", HDR_COMMON_UNREACHED_TRUNC},
    {"snes.header-ambiguous", NULL},
    {"snes.mapping-unsupported", NULL},
    {"snes.header-missing", NULL},
    {"snes.cartridge-unsupported", NULL},
    {"snes.sram-unsupported", NULL},
    {"snes.region-ambiguous", NULL},
    {"snes.region-not-ntsc", NULL},
    {"snes.reset-vector-invalid", NULL},
    {"snes.checksum-invalid", NULL},
    {"snes.declared-size-invalid", NULL},
    {"snes.declared-size-mismatch", NULL},
    {"content.size", NULL},
    {"content.magic", NULL},
    {"content.version", NULL},
    {"content.kind", NULL},
    {"content.reserved", NULL},
    {"content.param", NULL},
    {NULL, NULL}};

static const idrow *ids_of(int t) { return t == T_REC ? REC_IDS : (t == T_HEADER ? HDR_IDS : FAC_IDS); }
static const char *g_drop; /* --selftest-allowlist-drop ID */
static uint64_t g_reach[3][32];

static int id_index(int t, const char *id) {
  const idrow *rows = ids_of(t);
  int i;
  for (i = 0; rows[i].id != NULL; i++) {
    if (strcmp(rows[i].id, id) == 0) return (g_drop != NULL && strcmp(g_drop, id) == 0) ? -1 : i;
  }
  return -1;
}

/* ---- growable byte buffer ---- */

typedef struct wb {
  uint8_t *d;
  size_t n;
  size_t cap;
} wb;

static void wb_init(wb *w) {
  w->cap = 64u;
  w->d = (uint8_t *)calloc(w->cap, 1u);
  w->n = 0u;
  if (w->d == NULL) exit(2);
}
static void wb_set(wb *w, const uint8_t *p, size_t n) {
  if (n + 1u > w->cap) {
    w->cap = n + 1u;
    w->d = (uint8_t *)realloc(w->d, w->cap);
    if (w->d == NULL) exit(2);
  }
  if (n > 0u) memcpy(w->d, p, n);
  w->n = n;
}
static void wb_resize(wb *w, size_t n) { /* truncate or zero-extend */
  if (n + 1u > w->cap) {
    w->d = (uint8_t *)realloc(w->d, n + 1u);
    if (w->d == NULL) exit(2);
    w->cap = n + 1u;
  }
  if (n > w->n) memset(w->d + w->n, 0, n - w->n);
  w->n = n;
}
static void wb_insert(wb *w, size_t at, const uint8_t *p, size_t n) {
  size_t old = w->n;
  if (at > old) at = old;
  wb_resize(w, old + n);
  memmove(w->d + at + n, w->d + at, old - at);
  memcpy(w->d + at, p, n);
}
static void wb_erase(wb *w, size_t at, size_t n) {
  if (at >= w->n) return;
  if (n > w->n - at) n = w->n - at;
  memmove(w->d + at, w->d + at + n, w->n - at - n);
  w->n -= n;
}

/* ---- corpus ---- */

typedef struct corpus {
  int count;
  uint8_t **data;
  size_t *size;
  char **name;
} corpus_t;
static corpus_t g_corpus;
static uint8_t g_content[64]; /* diag-l0 content for rec_check_content (zeros unless --content FILE) */
static size_t g_content_n = 32u;

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static void corpus_load(const char *dir) {
  DIR *d = opendir(dir);
  struct dirent *e;
  char *names[256];
  int n = 0;
  int i;
  if (d == NULL) {
    fprintf(stderr, "ENV: cannot open corpus directory %s\n", dir);
    exit(2);
  }
  while ((e = readdir(d)) != NULL && n < 256) {
    if (e->d_name[0] == '.') continue;
    names[n] = strdup(e->d_name);
    n++;
  }
  closedir(d);
  qsort(names, (size_t)n, sizeof names[0], cmp_str);
  g_corpus.count = n;
  g_corpus.data = (uint8_t **)calloc((size_t)n + 1u, sizeof(uint8_t *));
  g_corpus.size = (size_t *)calloc((size_t)n + 1u, sizeof(size_t));
  g_corpus.name = (char **)calloc((size_t)n + 1u, sizeof(char *));
  for (i = 0; i < n; i++) {
    char path[1024];
    FILE *f;
    size_t cap = 1u << 16, len = 0u, got;
    uint8_t *buf = (uint8_t *)malloc(cap);
    snprintf(path, sizeof path, "%s/%s", dir, names[i]);
    f = fopen(path, "rb");
    if (f == NULL || buf == NULL) {
      fprintf(stderr, "ENV: cannot read %s\n", path);
      exit(2);
    }
    while ((got = fread(buf + len, 1u, cap - len, f)) > 0u) {
      len += got;
      if (len == cap) {
        cap *= 2u;
        buf = (uint8_t *)realloc(buf, cap);
        if (buf == NULL) exit(2);
      }
    }
    fclose(f);
    g_corpus.data[i] = buf;
    g_corpus.size[i] = len;
    g_corpus.name[i] = names[i];
  }
  if (n == 0) {
    fprintf(stderr, "ENV: empty corpus %s\n", dir);
    exit(2);
  }
}

/* ---- mutators: recording text ---- */

static const uint8_t SPECIAL[7] = {0x00, 0xFF, 0x7F, 0x80, '\n', '\r', '='};
static const char *const BOUNDARY_DIGITS[] = {"18446744073709551616", "18446744073709551615", "4294967296",
                                              "4294967295",           "100000001",            "100000000",
                                              "0",                    "00",                   "01",
                                              "99999999999999999999999", "-1",                ""};

static size_t line_starts(const wb *w, size_t *starts, size_t max) {
  size_t i, n = 0u;
  if (w->n == 0u) return 0u;
  starts[n++] = 0u;
  for (i = 0u; i + 1u < w->n && n < max; i++) {
    if (w->d[i] == '\n') starts[n++] = i + 1u;
  }
  return n;
}
static size_t line_end(const wb *w, size_t s) {
  size_t i = s;
  while (i < w->n && w->d[i] != '\n') i++;
  return i;
}

static void mut_text(wb *w, rng_t *r) {
  static size_t ls[8192];
  size_t nl, k, i, j;
  switch (rnd(r, 10u)) {
    case 0:
      if (w->n > 0u) w->d[rnd(r, (uint32_t)w->n)] ^= (uint8_t)(1u << rnd(r, 8u));
      break;
    case 1:
      if (w->n > 0u) w->d[rnd(r, (uint32_t)w->n)] = SPECIAL[rnd(r, 7u)];
      break;
    case 2:
      if (w->n > 0u) {
        nl = line_starts(w, ls, 8192u);
        if (nl > 0u && rnd(r, 2u) == 0u)
          w->n = ls[rnd(r, (uint32_t)nl)];
        else
          w->n = rnd(r, (uint32_t)w->n);
      }
      break;
    case 3: { /* extend */
      uint8_t pad[40];
      if (rnd(r, 256u) == 0u) {
        size_t at = w->n;
        wb_resize(w, REC_MAX_FILE + 1u);
        memset(w->d + at, 'a', w->n - at);
      } else {
        k = 1u + rnd(r, 32u);
        for (i = 0u; i < k; i++) pad[i] = rnd(r, 4u) == 0u ? SPECIAL[rnd(r, 7u)] : (uint8_t)(0x20u + rnd(r, 0x5Fu));
        wb_insert(w, w->n, pad, k);
      }
      break;
    }
    case 4: { /* splice two corpus entries at line boundaries */
      int bi = (int)rnd(r, (uint32_t)g_corpus.count);
      const uint8_t *b = g_corpus.data[bi];
      size_t bn = g_corpus.size[bi];
      wb tmp;
      size_t cut_a, cut_b;
      nl = line_starts(w, ls, 8192u);
      cut_a = nl > 0u ? ls[rnd(r, (uint32_t)nl)] : 0u;
      wb_init(&tmp);
      wb_set(&tmp, b, bn);
      nl = line_starts(&tmp, ls, 8192u);
      cut_b = nl > 0u ? ls[rnd(r, (uint32_t)nl)] : 0u;
      w->n = cut_a;
      wb_insert(w, w->n, tmp.d + cut_b, tmp.n - cut_b);
      free(tmp.d);
      break;
    }
    case 5: /* repeat a line */
      nl = line_starts(w, ls, 8192u);
      if (nl > 0u) {
        size_t s = ls[rnd(r, (uint32_t)nl)];
        size_t e = line_end(w, s);
        size_t len = (e < w->n ? e + 1u : e) - s;
        wb piece;
        wb_init(&piece);
        wb_set(&piece, w->d + s, len);
        wb_insert(w, s, piece.d, piece.n);
        free(piece.d);
      }
      break;
    case 6: /* delete a line */
      nl = line_starts(w, ls, 8192u);
      if (nl > 0u) {
        size_t s = ls[rnd(r, (uint32_t)nl)];
        size_t e = line_end(w, s);
        wb_erase(w, s, (e < w->n ? e + 1u : e) - s);
      }
      break;
    case 7: /* grow a header value in place: repeat its last byte k times */
      nl = line_starts(w, ls, 8192u);
      if (nl > 1u) {
        size_t s = ls[1u + rnd(r, (uint32_t)(nl < 9u ? nl - 1u : 8u))];
        size_t e = line_end(w, s);
        if (e > s) {
          uint8_t last = w->d[e - 1u];
          uint8_t rep[64];
          k = 1u + rnd(r, 64u);
          memset(rep, last, k);
          wb_insert(w, e, rep, k);
        }
      }
      break;
    case 8: /* integer-boundary digits after an '=' */
      nl = 0u;
      for (i = 0u; i < w->n; i++) {
        if (w->d[i] == '=') ls[nl++ % 8192u] = i;
      }
      if (nl > 0u) {
        const char *rep = BOUNDARY_DIGITS[rnd(r, (uint32_t)(sizeof BOUNDARY_DIGITS / sizeof BOUNDARY_DIGITS[0]))];
        i = ls[rnd(r, (uint32_t)(nl < 8192u ? nl : 8192u))] + 1u;
        for (j = i; j < w->n && w->d[j] != ' ' && w->d[j] != '\n'; j++) {
        }
        wb_erase(w, i, j - i);
        wb_insert(w, i, (const uint8_t *)rep, strlen(rep));
      }
      break;
    default: /* delete a byte */
      if (w->n > 0u) wb_erase(w, rnd(r, (uint32_t)w->n), 1u);
      break;
  }
}

/* ---- mutators: ROM images ---- */

static uint32_t pick_pow2_exp(rng_t *r) {
  uint32_t roll = rnd(r, 100u);
  if (roll < 40u) return 15u;
  if (roll < 60u) return 16u;
  if (roll < 75u) return rnd(r, 15u);
  if (roll < 95u) return 17u + rnd(r, 2u);
  if (roll < 99u) return 19u + rnd(r, 2u);
  return 21u + rnd(r, 2u);
}

static void put16(wb *w, size_t at, uint32_t v) {
  if (at + 1u < w->n) {
    w->d[at] = (uint8_t)v;
    w->d[at + 1u] = (uint8_t)(v >> 8);
  }
}
static void put8(wb *w, size_t at, uint32_t v) {
  if (at < w->n) w->d[at] = (uint8_t)v;
}

/* Make the header at `off` pass every validator stage for this image size. */
static void repair_header(wb *w, rng_t *r, size_t off) {
  uint32_t k = 0u, size_log = 0u;
  uint32_t comp = 1u + rnd(r, 0xFFFEu);
  while ((((size_t)1u << (k + 10u)) < w->n) && k < 40u) k++;
  size_log = (((size_t)1u << (k + 10u)) == w->n && k <= 12u) ? k : rnd(r, 13u);
  put8(w, off + 0x15u, rnd(r, 2u) ? 0x20u : 0x30u);
  put8(w, off + 0x16u, 0u);
  put8(w, off + 0x17u, size_log);
  put8(w, off + 0x18u, 0u);
  put8(w, off + 0x19u, rnd(r, 2u));
  put16(w, off + 0x1Cu, comp);
  put16(w, off + 0x1Eu, comp ^ 0xFFFFu);
  put16(w, off + 0x3Cu, 0x8000u + rnd(r, 0x8000u));
}

static void break_stage(wb *w, rng_t *r, uint32_t stage) {
  static const uint8_t unsupported_map[4] = {0x21, 0x25, 0x31, 0x35};
  switch (stage) {
    case 0: put8(w, 0x7FD5u, unsupported_map[rnd(r, 4u)]); break;
    case 1: put8(w, 0x7FD5u, rnd(r, 256u)); break;
    case 2: put8(w, 0x7FD6u, 1u + rnd(r, 255u)); break;
    case 3: put8(w, 0x7FD8u, 1u + rnd(r, 255u)); break;
    case 4: put8(w, 0x7FD9u, 0xFFu); break;
    case 5: put8(w, 0x7FD9u, 2u + rnd(r, 253u)); break;
    case 6: put16(w, 0x7FFCu, rnd(r, 0x8000u)); break;
    case 7: put16(w, 0x7FDEu, rnd(r, 0x10000u)); break;
    case 8: put16(w, 0x7FDCu, 0xFFFFu); put16(w, 0x7FDEu, 0u); break;
    case 9: put16(w, 0x7FDCu, 0u); put16(w, 0x7FDEu, 0xFFFFu); break;
    case 10: put8(w, 0x7FD7u, 13u + rnd(r, 243u)); break;
    case 11: put8(w, 0x7FD7u, rnd(r, 13u)); break;
    case 12:
      if (w->n >= 0x10000u) repair_header(w, r, 0xFFC0u);
      break;
    default: break;
  }
}

static void mut_bin(wb *w, rng_t *r) {
  size_t i;
  switch (rnd(r, 10u)) {
    case 0: /* bit flip, biased to the two header windows */
    case 1:
      if (w->n > 0u) {
        size_t at = rnd(r, 2u) ? 0x7FC0u + rnd(r, 0x40u) : (rnd(r, 2u) ? 0xFFC0u + rnd(r, 0x40u) : rnd(r, (uint32_t)(w->n < 0xFFFFFFFFu ? w->n : 0xFFFFFFFFu)));
        if (at < w->n) w->d[at] ^= (uint8_t)(1u << rnd(r, 8u));
      }
      break;
    case 2:
      if (w->n > 0u) w->d[rnd(r, (uint32_t)w->n)] = SPECIAL[rnd(r, 7u)];
      break;
    case 3:
      if (w->n > 0u) wb_resize(w, rnd(r, (uint32_t)(w->n < 70000u ? w->n : 70000u) + 1u));
      break;
    case 4: {
      uint8_t pad[16];
      for (i = 0u; i < sizeof pad; i++) pad[i] = (uint8_t)rnd(r, 256u);
      wb_insert(w, w->n, pad, 1u + rnd(r, 16u));
      break;
    }
    case 5: wb_resize(w, (size_t)1u << pick_pow2_exp(r)); break;
    case 6: wb_resize(w, ((size_t)1u << pick_pow2_exp(r)) + 512u); break;
    case 7: repair_header(w, r, 0x7FC0u); break;
    case 8:
      repair_header(w, r, 0x7FC0u);
      break_stage(w, r, rnd(r, 14u));
      break;
    default: { /* splice two corpus entries */
      int bi = (int)rnd(r, (uint32_t)g_corpus.count);
      size_t cut = w->n > 0u ? rnd(r, (uint32_t)(w->n < 0xFFFFFFFFu ? w->n : 0xFFFFFFFFu)) : 0u;
      size_t bn = g_corpus.size[bi];
      w->n = cut;
      if (bn > 0u) wb_insert(w, w->n, g_corpus.data[bi] + (size_t)rnd(r, (uint32_t)bn), 1u);
      break;
    }
  }
}

/* ---- target: recording parser ---- */

static int rec_equal(const rec_recording *a, const rec_recording *b) { return memcmp(a, b, sizeof *a) == 0; }

static size_t rec_serialise(const rec_recording *r, char **out) {
  size_t cap = 600u + (size_t)r->event_count * 64u, n = 0u;
  char *s = (char *)malloc(cap);
  uint32_t i;
  if (s == NULL) exit(2);
  n += (size_t)snprintf(s + n, cap - n, "XKQR 1\nprofile=%s\ntime_unit=%s\ncontent_sha256=", r->profile, r->time_unit);
  for (i = 0u; i < 32u; i++) n += (size_t)snprintf(s + n, cap - n, "%02x", r->content_sha256[i]);
  n += (size_t)snprintf(s + n, cap - n, "\ncontent_size=%u\nseed=%016" PRIx64 "\nend=%" PRIu64 "\n---\n", r->content_size,
                        r->seed, r->end);
  for (i = 0u; i < r->event_count; i++)
    n += (size_t)snprintf(s + n, cap - n, "at=%" PRIu64 " port=0 state=%04x\n", r->events[i].at, r->events[i].state);
  *out = s;
  return n;
}

static const char *run_rec(rng_t *r, uint64_t idx) {
  static uint8_t *blk;
  static uint8_t *blk2;
  static wb w;
  static int init;
  volatile size_t vlen;
  uint8_t *exact;
  rec_recording *out, *out2;
  const char *id, *id2, *cid;
  uint32_t nmut, i;
  const size_t sz = sizeof(rec_recording);
  (void)idx;
  if (!init) {
    blk = (uint8_t *)malloc(sz + 128u);
    blk2 = (uint8_t *)malloc(sz + 128u);
    wb_init(&w);
    init = 1;
  }
  {
    int bi = (int)rnd(r, (uint32_t)g_corpus.count);
    wb_set(&w, g_corpus.data[bi], g_corpus.size[bi]);
  }
  nmut = rnd(r, 8u) == 0u ? 0u : 1u + rnd(r, 3u);
  for (i = 0u; i < nmut; i++) mut_text(&w, r);

  exact = (uint8_t *)malloc(w.n > 0u ? w.n : 1u); /* exactly sized heap buffer, volatile length */
  if (w.n > 0u) memcpy(exact, w.d, w.n);
  vlen = w.n;
  out = (rec_recording *)(blk + 64);
  out2 = (rec_recording *)(blk2 + 64);
  memset(blk, 0xA5, sz + 128u);
  memset(blk2, 0xA5, sz + 128u);
  id = rec_parse(exact, vlen, out);
  id2 = rec_parse(exact, vlen, out2);
  for (i = 0u; i < 64u; i++) {
    if (blk[i] != 0xA5 || blk[64u + sz + i] != 0xA5 || blk2[i] != 0xA5 || blk2[64u + sz + i] != 0xA5) fail("fuzz.guard");
  }
  if (id != id2 || !rec_equal(out, out2)) fail("fuzz.nondeterministic");
  if (id == NULL) {
    char *ser;
    size_t sn = rec_serialise(out, &ser);
    rec_recording back;
    const char *bid = rec_parse((const uint8_t *)ser, sn, &back);
    if (bid != NULL || !rec_equal(out, &back)) fail("fuzz.roundtrip");
    free(ser);
    cid = rec_check_content(out, g_content, g_content_n);
    if (cid != NULL && id_index(T_REC, cid) < 0) fail("fuzz.unknown-refusal");
  }
  free(exact);
  return id;
}

/* ---- target: ROM header validator ---- */

static const char *run_header(rng_t *r, uint64_t idx) {
  static wb w;
  static int init;
  uint8_t *exact;
  volatile uint32_t vlen;
  const char *id, *id2;
  uint64_t before, after;
  uint32_t nmut, i, claimed;
  int lie, nullbuf;
  (void)idx;
  if (!init) {
    wb_init(&w);
    init = 1;
  }
  {
    int bi = (int)rnd(r, (uint32_t)g_corpus.count);
    wb_set(&w, g_corpus.data[bi], g_corpus.size[bi]);
  }
  nmut = rnd(r, 16u) == 0u ? 0u : 1u + rnd(r, 4u);
  for (i = 0u; i < nmut; i++) mut_bin(&w, r);
  lie = rnd(r, 128u) == 0u;
  nullbuf = rnd(r, 256u) == 0u;
  if (lie) { /* a count above the cap: the validator refuses before any read */
    exact = (uint8_t *)malloc(64u);
    memset(exact, 0, 64u);
    claimed = XKQ_SNES_ROM_MAX_BYTES + 1u + rnd(r, 0x7FFFFFFFu);
  } else {
    exact = (uint8_t *)malloc(w.n > 0u ? w.n : 1u);
    if (w.n > 0u) memcpy(exact, w.d, w.n);
    claimed = (uint32_t)w.n;
  }
  vlen = claimed;
  before = lie ? 0u : fnv(FNV0, exact, w.n);
  id = xkq_core_snes_validate(nullbuf ? (const uint8_t *)0 : exact, vlen);
  id2 = xkq_core_snes_validate(nullbuf ? (const uint8_t *)0 : exact, vlen);
  after = lie ? 0u : fnv(FNV0, exact, w.n);
  if (id != id2) fail("fuzz.nondeterministic");
  if (before != after) fail("fuzz.state-changed");
  if (id == NULL) { /* independent oracle for the accepting path */
    uint32_t n = vlen;
    if (n < 0x8000u || n > XKQ_SNES_ROM_MAX_BYTES || (n & (n - 1u)) != 0u) fail("fuzz.accept-oracle");
    if ((exact[0x7FD5u] != 0x20u && exact[0x7FD5u] != 0x30u) || exact[0x7FD7u] > 12u ||
        ((uint32_t)1u << (exact[0x7FD7u] + 10u)) != n)
      fail("fuzz.accept-oracle");
  }
  free(exact);
  return id;
}

/* ---- target: facade load through a counting allocator ---- */

typedef struct ledger_t {
  uint64_t allocs;
  uint64_t frees;
  int64_t live;
} ledger_t;

static void *a_alloc(void *ctx, uint32_t bytes) {
  ledger_t *a = (ledger_t *)ctx;
  void *p = malloc(bytes > 0u ? bytes : 1u);
  if (p != NULL) {
    a->allocs++;
    a->live += (int64_t)bytes;
  }
  return p;
}
static void a_free(void *ctx, void *ptr, uint32_t bytes) {
  ledger_t *a = (ledger_t *)ctx;
  a->frees++;
  a->live -= (int64_t)bytes;
  free(ptr);
}

static ledger_t g_acct;
static xkq_allocator g_alloc = {&g_acct, a_alloc, a_free};
static const char *const PROFILE[2] = {"diag-l0", "s0-ntsc-lorom"};
static xkq_machine *g_m[2]; /* persistent twin pair per profile: M sees refused loads, T never does */
static xkq_machine *g_t[2];
static uint8_t g_vbuf[1u << 20];
static uint8_t g_abuf[1u << 20];
static uint8_t g_wram[XKQ_S0_WRAM_BYTES];
static int g_sub; /* 0 = l0, 1 = s0 for an accepted facade input */

static uint64_t obs(const xkq_machine *m) {
  uint64_t h = FNV0;
  xkq_video_desc vd;
  xkq_audio_desc ad;
  uint32_t need = 0u;
  uint8_t report[XKQ_S0_REPORT_BYTES];
  xkq_status st;
  memset(&vd, 0, sizeof vd);
  memset(&ad, 0, sizeof ad);
  st = xkq_read_video(m, &vd, NULL, 0u, &need);
  h = fnv(h, &st, sizeof st);
  if (st == XKQ_OK && need <= sizeof g_vbuf) {
    st = xkq_read_video(m, &vd, g_vbuf, (uint32_t)sizeof g_vbuf, &need);
    h = fnv(h, &st, sizeof st);
    h = fnv(h, g_vbuf, need);
    h = fnv(h, &vd, sizeof vd);
  }
  need = 0u;
  st = xkq_read_audio(m, &ad, NULL, 0u, &need);
  h = fnv(h, &st, sizeof st);
  if (st == XKQ_OK && need <= sizeof g_abuf) {
    st = xkq_read_audio(m, &ad, g_abuf, (uint32_t)sizeof g_abuf, &need);
    h = fnv(h, &st, sizeof st);
    h = fnv(h, g_abuf, need);
    h = fnv(h, &ad, sizeof ad);
  }
  need = 0u;
  st = xkq_read_report(m, report, (uint32_t)sizeof report, &need);
  h = fnv(h, &st, sizeof st);
  if (st == XKQ_OK) h = fnv(h, report, sizeof report);
  st = xkq_read_wram(m, 0u, g_wram, XKQ_S0_WRAM_BYTES);
  h = fnv(h, &st, sizeof st);
  if (st == XKQ_OK) h = fnv(h, g_wram, sizeof g_wram);
  return h;
}

static uint64_t advance_both(int kind, uint64_t units, int *same) {
  xkq_progress pm, pt;
  xkq_status sm, st;
  memset(&pm, 0, sizeof pm);
  memset(&pt, 0, sizeof pt);
  sm = xkq_advance(g_m[kind], units, &pm);
  st = xkq_advance(g_t[kind], units, &pt);
  *same = (sm == st && memcmp(&pm, &pt, sizeof pm) == 0);
  return fnv(fnv(FNV0, &pm, sizeof pm), &sm, sizeof sm);
}

static void facade_setup(void) {
  int kind, i;
  for (kind = 0; kind < 2; kind++) {
    int found = 0;
    if (xkq_create(PROFILE[kind], &g_alloc, &g_m[kind], NULL) != XKQ_OK || xkq_create(PROFILE[kind], &g_alloc, &g_t[kind], NULL) != XKQ_OK)
      fail("fuzz.corpus");
    for (i = 0; i < g_corpus.count && !found; i++) {
      xkq_machine *probe = NULL;
      const char *why = NULL;
      xkq_create(PROFILE[kind], &g_alloc, &probe, NULL);
      if (g_corpus.size[i] > 0u && xkq_load(probe, g_corpus.data[i], (uint32_t)g_corpus.size[i], 1u, &why) == XKQ_OK) {
        found = 1;
        if (xkq_load(g_m[kind], g_corpus.data[i], (uint32_t)g_corpus.size[i], 1u, &why) != XKQ_OK ||
            xkq_load(g_t[kind], g_corpus.data[i], (uint32_t)g_corpus.size[i], 1u, &why) != XKQ_OK)
          fail("fuzz.corpus");
      }
      xkq_destroy(&probe);
    }
    if (!found) fail("fuzz.corpus");
    {
      int same = 1;
      advance_both(kind, kind == 1 ? 30000u : 40u, &same);
      if (!same) fail("fuzz.nondeterministic");
    }
  }
}

static const char *run_facade(rng_t *r, uint64_t idx) {
  static wb w;
  static int init;
  uint8_t *exact;
  volatile uint32_t vlen;
  const char *id = NULL, *idm = NULL, *id2 = NULL;
  int bi, kind, lie;
  uint32_t nmut, i, claimed;
  xkq_machine *s = NULL;
  xkq_status st, st2, stm;
  uint64_t allocs_before;
  if (!init) {
    wb_init(&w);
    facade_setup();
    init = 1;
  }
  bi = (int)rnd(r, (uint32_t)g_corpus.count);
  wb_set(&w, g_corpus.data[bi], g_corpus.size[bi]);
  kind = (g_corpus.size[bi] == XKQ_L0_CONTENT_SIZE) ? 0 : 1;
  if (rnd(r, 8u) == 0u) kind ^= 1;
  nmut = rnd(r, 8u) == 0u ? 0u : 1u + rnd(r, 3u);
  for (i = 0u; i < nmut; i++) mut_bin(&w, r);
  lie = rnd(r, 128u) == 0u;
  if (lie) {
    exact = (uint8_t *)malloc(64u);
    memset(exact, 0, 64u);
    claimed = XKQ_SNES_ROM_MAX_BYTES + 1u + rnd(r, 0x7FFFFFFFu);
  } else {
    exact = (uint8_t *)malloc(w.n > 0u ? w.n : 1u);
    if (w.n > 0u) memcpy(exact, w.d, w.n);
    claimed = (uint32_t)w.n;
  }
  vlen = claimed;
  if (xkq_create(PROFILE[kind], &g_alloc, &s, NULL) != XKQ_OK) fail("fuzz.unexpected-status");
  allocs_before = g_acct.allocs;
  st = xkq_load(s, exact, vlen, 7u, &id);
  if (st == XKQ_UNSUPPORTED) {
    uint64_t hm, ht;
    int same = 1;
    if (id == NULL) fail("fuzz.unexpected-status");
    if (g_acct.allocs != allocs_before) fail("fuzz.alloc-on-refusal");
    st2 = xkq_load(s, exact, vlen, 7u, &id2);
    if (st2 != st || id2 != id) fail("fuzz.nondeterministic");
    /* the persistent loaded machine refuses the same bytes the same way and its state does not move */
    allocs_before = g_acct.allocs;
    stm = xkq_load(g_m[kind], exact, vlen, 7u, &idm);
    if (stm != XKQ_UNSUPPORTED || idm != id) fail("fuzz.nondeterministic");
    if (g_acct.allocs != allocs_before) fail("fuzz.alloc-on-refusal");
    hm = obs(g_m[kind]);
    ht = obs(g_t[kind]);
    if (hm != ht) fail("fuzz.state-changed");
    if (idx % 2048u == 0u) {
      advance_both(kind, kind == 1 ? 400000u : 40u, &same);
      if (!same || obs(g_m[kind]) != obs(g_t[kind])) fail("fuzz.state-changed");
    }
  } else if (st == XKQ_OK) {
    xkq_progress p;
    if (id != NULL) fail("fuzz.unexpected-status");
    st2 = xkq_load(s, exact, vlen, 7u, &id2);
    if (st2 != XKQ_OK) fail("fuzz.nondeterministic");
    memset(&p, 0, sizeof p);
    (void)xkq_advance(s, kind == 1 ? 3000u : 20u, &p);
    (void)obs(s);
    g_sub = kind;
  } else {
    fail("fuzz.unexpected-status");
  }
  xkq_destroy(&s);
  free(exact);
  /* baseline: the persistent machines stay allocated, so compare live bytes with the twins' fixed cost */
  {
    static int64_t base = -1;
    if (base < 0) base = g_acct.live;
    if (g_acct.live != base) fail("fuzz.leak");
  }
  return id;
}

/* ---- corpus self-check (hand expectations) ---- */

static int check_corpus(void) {
  int i, bad = 0, goodseen = 0;
  for (i = 0; i < g_corpus.count; i++) {
    rec_recording out;
    const char *id = rec_parse(g_corpus.data[i], g_corpus.size[i], &out);
    char stem[96];
    char want[128];
    const char *dot;
    size_t n;
    snprintf(stem, sizeof stem, "%s", g_corpus.name[i]);
    dot = strchr(stem, '.');
    n = dot ? (size_t)(dot - stem) : strlen(stem);
    stem[n] = '\0';
    {
      const char *cid = id == NULL ? rec_check_content(&out, g_content, g_content_n) : NULL;
      if (strstr(g_corpus.name[i], ".hex65") != NULL) {
        /* a 65-digit content_sha256 value is refused by the parser itself, not by the content check */
        if (id == NULL || strcmp(id, "recording.content-hash") != 0) bad++;
      } else if (strcmp(stem, "content-hash") == 0 || strcmp(stem, "content-size") == 0) {
        /* the parser accepts these; the content check against the real diag-l0 bytes refuses them */
        snprintf(want, sizeof want, "recording.%s", stem);
        if (id != NULL || cid == NULL || strcmp(cid, want) != 0) bad++;
      } else if (strcmp(stem, "good") == 0 || strcmp(stem, "profile") == 0) {
        /* a profile mutation is accepted by the parser: xkq-replay checks the profile afterwards */
        if (id != NULL || cid != NULL) bad++;
        if (strcmp(stem, "good") == 0) goodseen++;
      } else {
        snprintf(want, sizeof want, "recording.%s", stem);
        if (id == NULL || strcmp(id, want) != 0) bad++;
      }
      if (id == NULL && cid != NULL) id = cid;
    }
    printf("CORPUS %s %s\n", g_corpus.name[i], id == NULL ? "accepted" : id);
  }
  if (goodseen != 1 || bad != 0) {
    printf("FUZZ-FAIL fuzz.corpus rec 0 0\n");
    return 1;
  }
  printf("CORPUS-OK files=%d\n", g_corpus.count);
  return 0;
}

/* ---- main ---- */

static uint64_t outcome_hash(int t, uint64_t idx, const char *id, int sub) {
  uint64_t h = fnv(FNV0, &idx, sizeof idx);
  h = fnv(h, id ? id : "ACCEPT", id ? strlen(id) : 6u);
  if (id == NULL && t == T_FACADE) h = fnv(h, &sub, sizeof sub);
  return h;
}

static const char *run_input(int t, uint64_t seed, uint64_t idx) {
  rng_t r;
  g_index = idx;
  r.s = seed ^ (idx * 0xD6E8FEB86659FD93ull);
  (void)sm_next(&r);
  g_sub = -1;
  alarm(5u);
  {
    const char *id = t == T_REC ? run_rec(&r, idx) : (t == T_HEADER ? run_header(&r, idx) : run_facade(&r, idx));
    alarm(0u);
    return id;
  }
}

int main(int argc, char **argv) {
  int t = -1, i, check_only = 0;
  uint64_t seed = 20261202u, iters = 1000u, only = UINT64_MAX, a = 0u, refused = 0u, idx, digest = FNV0;
  uint64_t sub_acc[2] = {0u, 0u};
  uint64_t *first = NULL;
  uint64_t replay_n;
  const char *corpus = NULL;
  rng_t rv;
  const idrow *rows;
  if (argc < 2) {
    fprintf(stderr, "usage: xkq-fuzz rec|header|facade [--seed N] [--iters N] [--corpus DIR] [--only-index I] [--selftest-allowlist-drop ID] [--content FILE] [--check-corpus]\n");
    return 2;
  }
  for (i = 0; i < 3; i++) {
    if (strcmp(argv[1], T_NAME[i]) == 0) t = i;
  }
  if (t < 0) return 2;
  for (i = 2; i < argc; i++) {
    if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) seed = strtoull(argv[++i], NULL, 0);
    else if (strcmp(argv[i], "--iters") == 0 && i + 1 < argc) iters = strtoull(argv[++i], NULL, 0);
    else if (strcmp(argv[i], "--corpus") == 0 && i + 1 < argc) corpus = argv[++i];
    else if (strcmp(argv[i], "--only-index") == 0 && i + 1 < argc) only = strtoull(argv[++i], NULL, 0);
    else if (strcmp(argv[i], "--selftest-allowlist-drop") == 0 && i + 1 < argc) g_drop = argv[++i];
    else if (strcmp(argv[i], "--content") == 0 && i + 1 < argc) {
      FILE *cf = fopen(argv[++i], "rb");
      if (cf == NULL) return 2;
      g_content_n = fread(g_content, 1u, sizeof g_content, cf);
      fclose(cf);
    } else if (strcmp(argv[i], "--check-corpus") == 0) check_only = 1;
    else return 2;
  }
  g_tgt = t;
  g_seed = seed;
  g_index = 0u;
  rv.s = 0u;
  if (sm_next(&rv) != 0xE220A8397B1DCDAFull) fail("fuzz.rng-vector");
  if (corpus == NULL) return 2;
  corpus_load(corpus);
  if (check_only) return check_corpus();
  signal(SIGALRM, on_alarm);

  if (only != UINT64_MAX) {
    const char *id = run_input(t, seed, only);
    printf("ONLY %s seed=%" PRIu64 " index=%" PRIu64 " result=%s\n", T_NAME[t], seed, only, id ? id : "ACCEPT");
    return 0;
  }
  replay_n = iters < 2000u ? iters : 2000u;
  first = (uint64_t *)calloc((size_t)replay_n + 1u, sizeof(uint64_t));
  for (idx = 0u; idx < iters; idx++) {
    const char *id = run_input(t, seed, idx);
    uint64_t oh;
    if (id != NULL) {
      int k = id_index(t, id);
      if (k < 0) fail("fuzz.unknown-refusal");
      g_reach[t][k]++;
      refused++;
    } else {
      a++;
      if (t == T_FACADE && g_sub >= 0) sub_acc[g_sub]++;
    }
    oh = outcome_hash(t, idx, id, g_sub);
    digest = fnv(digest, &oh, sizeof oh);
    if (idx < replay_n) first[idx] = oh;
  }
  for (idx = 0u; idx < replay_n; idx++) { /* the same (seed, index) must give the same outcome again */
    const char *id = run_input(t, seed, idx);
    if (outcome_hash(t, idx, id, g_sub) != first[idx]) fail("fuzz.replay-digest");
  }
  rows = ids_of(t);
  for (i = 0; rows[i].id != NULL; i++) {
    printf("REACH %s %s %" PRIu64 "\n", T_NAME[t], rows[i].id, g_reach[t][i]);
    if (rows[i].unreached != NULL) printf("UNREACHED %s %s %s\n", T_NAME[t], rows[i].id, rows[i].unreached);
  }
  printf("ACCEPTED %s %" PRIu64 "\n", T_NAME[t], a);
  if (t == T_FACADE) {
    printf("ACCEPTED facade/l0 %" PRIu64 "\n", sub_acc[0]);
    printf("ACCEPTED facade/s0 %" PRIu64 "\n", sub_acc[1]);
  }
  printf("FUZZ-OK %s seed=%" PRIu64 " iters=%" PRIu64 " accepted=%" PRIu64 " refused=%" PRIu64 " outcome_digest=%016" PRIx64 "\n",
         T_NAME[t], seed, iters, a, refused, digest);
  return 0;
}
