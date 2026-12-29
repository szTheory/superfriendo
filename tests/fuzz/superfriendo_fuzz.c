/*
 * superfriendo_fuzz.c - seeded, structure-aware parser fuzz driver (plan 10-02, HRD-02).
 *
 * Plain hosted C17 built by checks/fuzz-parsers.sh with Apple clang AddressSanitizer plus UBSan
 * (-fno-sanitize-recover=all); no libFuzzer, no new dependency. It is NOT coverage guided: every input
 * derives from (seed, index) through a splitmix64 stream, mutating original seed inputs. A clean run proves
 * only that N seeded inputs survived. The checker control plants defects in a temp copy of shipped source
 * and requires this unmodified driver to abort under a sanitizer.
 *
 * usage: superfriendo-fuzz TARGET [--seed N] [--iters N] [--corpus DIR] [--only-index I]
 *                [--selftest-allowlist-drop ID] [--check-corpus] [--content FILE]   TARGET: rec | header | facade | snap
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
#include "../../consumer/state_layout.h"
#include "../../include/superfriendo/superfriendo.h"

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

enum { T_REC = 0, T_HEADER = 1, T_FACADE = 2, T_SNAP = 3 };
static const char *const T_NAME[4] = {"rec", "header", "facade", "snap"};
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
/* UBSAN_OPTIONS=abort_on_error=1 (set by the snapshot control) turns a UBSan report into SIGABRT, which reports the index too */
static void on_abort(int sig) {
  (void)sig;
  fprintf(stderr, "FUZZ-REPRO %s %" PRIu64 " %" PRIu64 "\n", T_NAME[g_tgt], (uint64_t)g_seed, (uint64_t)g_index);
  fflush(stderr);
  _exit(134);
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
  "dominated: after the size-too-small, size-over-cap, copier-strip and shape gates every size holds the 0x40 header bytes"
/* The ExHiROM guard (Phase 56, HEADER-04) reuses snes.mapping-unsupported, which the unmodelled modes reach, so it cannot
 * be a UNREACHED row. The note records the probe's status: the 0x40FFC0 header needs content above the 4 MiB cap, so
 * every file large enough is refused snes.size-over-cap first and no input identifies an ExHiROM image. */
#define HDR_PROFILE_BOUND_UNREACHED \
  "profile-bound id: the driver creates only s0-ntsc-lorom; covered by core case cart.hirom-validate-accept"
#define HDR_SRAM_BOUND_UNREACHED \
  "profile-bound id: the driver creates only s0-ntsc-lorom; covered by core case sram.validate-pairs"
#define SNAP_SRAM_BOUND_UNREACHED \
  "the snapshot target loads the S0 image under s0-ntsc-lorom only; covered by core case sram.snapshot-predicate and the s0-replay case sram-snapshot-refused"
static const idrow HDR_IDS[] = {
    {"snes.null-content", NULL},
    {"snes.size-too-small", NULL},
    {"snes.size-over-cap", NULL},
    {"snes.size-unsupported-shape", NULL},
    {"snes.header-truncated", HDR_COMMON_UNREACHED_TRUNC},
    {"snes.header-ambiguous", NULL},
    {"snes.mapping-unsupported", NULL},
    {"snes.mapping-profile-mismatch", NULL},
    {"snes.sram-type-mismatch", HDR_SRAM_BOUND_UNREACHED},
    {"snes.header-missing", NULL},
    {"snes.cartridge-unsupported", NULL},
    {"snes.sram-unsupported", NULL},
    {"snes.region-ambiguous", NULL},
    {"snes.region-not-ntsc", NULL},
    {"snes.reset-vector-invalid", NULL},
    {"snes.declared-size-invalid", NULL},
    {"snes.declared-size-mismatch", NULL},
    {NULL, NULL}};
/* The ExHiROM probe reuses snes.mapping-unsupported, so its status is a note, not a row: the 0x40FFC0 header
 * needs content above the 4 MiB cap, so snes.size-over-cap refuses every file large enough first. */

static const idrow FAC_IDS[] = {
    {"snes.null-content", "the facade rejects a NULL buffer as INVALID_ARGUMENT before validation"},
    {"snes.null-envelope", "superfriendo_load always passes a non-NULL machine envelope to power_on"},
    {"snes.size-too-small", NULL},
    {"snes.size-over-cap", NULL},
    {"snes.size-unsupported-shape", NULL},
    {"snes.header-truncated", HDR_COMMON_UNREACHED_TRUNC},
    {"snes.header-ambiguous", NULL},
    {"snes.mapping-unsupported", NULL},
    {"snes.mapping-profile-mismatch", NULL},
    {"snes.sram-type-mismatch", HDR_SRAM_BOUND_UNREACHED},
    {"snes.header-missing", NULL},
    {"snes.cartridge-unsupported", NULL},
    {"snes.sram-unsupported", NULL},
    {"snes.region-ambiguous", NULL},
    {"snes.region-not-ntsc", NULL},
    {"snes.reset-vector-invalid", NULL},
    {"snes.declared-size-invalid", NULL},
    {"snes.declared-size-mismatch", NULL},
    {"content.size", NULL},
    {"content.magic", NULL},
    {"content.version", NULL},
    {"content.kind", NULL},
    {"content.reserved", NULL},
    {"content.param", NULL},
    {NULL, NULL}};

/* snap target (plan 11-05): every `snapshot.*` literal of c/core/snap.inc and c/facade/facade.c; the wrapper compares the
 * list with the sources by grep. L0 is never exercised by this target, but snapshot.profile is reached through the
 * header profile bytes of an S0 snapshot. */
static const idrow SNAP_IDS[] = {
    {"snapshot.magic", NULL},   {"snapshot.version", NULL}, {"snapshot.length", NULL}, {"snapshot.trailing", NULL},
    {"snapshot.crc", NULL},     {"snapshot.profile", NULL}, {"snapshot.content", NULL}, {"snapshot.reserved", NULL},
    {"snapshot.field", NULL},   {"snapshot.fault", NULL},   {"snapshot.facade", NULL},
    {"snapshot.sram-unsupported", SNAP_SRAM_BOUND_UNREACHED}, {NULL, NULL}};

static const idrow *ids_of(int t) {
  return t == T_REC ? REC_IDS : (t == T_HEADER ? HDR_IDS : (t == T_FACADE ? FAC_IDS : SNAP_IDS));
}
static const char *g_drop; /* --selftest-allowlist-drop ID */
static uint64_t g_reach[4][32];
static int g_hdr_inferred; /* the last header input was admitted through the inferred path (HEADER-03) */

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
static uint8_t *g_img; /* the whole --content file (the S0 PASS image for the snap target) */
static size_t g_imgn;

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
                                              "600000001",            "600000000",            "0",
                                              "00",                   "01",                   "99999999999999999999999",
                                              "-1",                   ""};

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

/* The copier prefix (SIZE-04): a 512-byte strip is present exactly when the file length is 512 bytes past a 32 KiB
 * boundary. This mirrors the core's rule independently, so the oracle is not the implementation under test. */
static size_t hdr_base(const wb *w) { return ((w->n & 0x7FFFu) == 0x200u) ? 512u : 0u; }
static uint32_t fz_next_pow2(uint32_t n) {
  uint32_t p = 1u;
  while (p < n) p <<= 1u;
  return p;
}
/* A content size is admissible when it is a power of two or the sum of exactly two distinct powers of two. */
static uint32_t fz_shape_ok(uint32_t n) {
  uint32_t rest;
  if (n == 0u) return 0u;
  if ((n & (n - 1u)) == 0u) return 1u;
  rest = n & (n - 1u);
  return (rest & (rest - 1u)) == 0u ? 1u : 0u;
}

/* Make the header at `off` (an absolute file offset) pass every validator stage for this image's stripped content. */
static void repair_header(wb *w, rng_t *r, size_t off) {
  uint32_t k = 0u, size_log = 0u;
  uint32_t comp = 1u + rnd(r, 0xFFFEu);
  uint32_t mapped = fz_next_pow2((uint32_t)(w->n - hdr_base(w)));
  while ((((size_t)1u << (k + 10u)) < mapped) && k < 40u) k++;
  size_log = (((size_t)1u << (k + 10u)) == mapped && k <= 12u) ? k : rnd(r, 13u);
  put8(w, off + 0x15u, rnd(r, 2u) ? 0x20u : 0x30u);
  put8(w, off + 0x16u, 0u);
  put8(w, off + 0x17u, size_log);
  put8(w, off + 0x18u, 0u);
  put8(w, off + 0x19u, rnd(r, 2u));
  put16(w, off + 0x1Cu, comp);
  put16(w, off + 0x1Eu, comp ^ 0xFFFFu);
  put16(w, off + 0x3Cu, 0x8000u + rnd(r, 0x8000u));
}

/* Make a headerless image admit through the inferred path (HEADER-03): exactly one mapping candidate at 2. The driver's
 * profile is LoROM, so the LoROM candidate is the one made to qualify: a reset vector at or above 0x8000 and a plausible
 * entry opcode at its mapped target. When the image is large enough for the HiROM vector at 0xFFFC it is zeroed, so the
 * HiROM candidate scores 0 (the vector is below 0x8000) and the admission is unambiguous. */
static uint32_t fz_map_offset(uint32_t index, uint32_t byte_count); /* the independent oracle's copy, defined below */
static void repair_inferred_header(wb *w, rng_t *r) {
  size_t base = hdr_base(w);
  uint32_t content = (uint32_t)(w->n - base);
  uint32_t reset = 0x8000u + rnd(r, 0x8000u);
  uint32_t target;
  put8(w, base + 0x7FD5u, 0x00u);
  put8(w, base + 0x7FD6u, 0u);
  put8(w, base + 0x7FD8u, 0u);
  put8(w, base + 0x7FD9u, 0x01u);
  put16(w, base + 0x7FFCu, reset);
  target = fz_map_offset(reset & 0x7FFFu, content);
  if (target < content) put8(w, base + target, 0x78u); /* SEI: a plausible 65816 entry opcode */
  if (content >= 0x10000u) put16(w, base + 0xFFFCu, 0x0000u); /* the HiROM candidate scores 0 */
}

static void break_stage(wb *w, rng_t *r, uint32_t stage) {
  static const uint8_t unsupported_map[4] = {0x21, 0x25, 0x31, 0x35};
  /* The 12 PAL/SECAM region bytes (0x02..0x0C, 0x11): the only values that still reach snes.region-not-ntsc. */
  static const uint8_t pal_region[12] = {0x02u, 0x03u, 0x04u, 0x05u, 0x06u, 0x07u,
                                         0x08u, 0x09u, 0x0Au, 0x0Bu, 0x0Cu, 0x11u};
  size_t base = hdr_base(w); /* every stage writes the header the strip-aware validator reads */
  switch (stage) {
    case 0: put8(w, base + 0x7FD5u, unsupported_map[rnd(r, 4u)]); break;
    case 1: put8(w, base + 0x7FD5u, rnd(r, 256u)); break;
    case 2: put8(w, base + 0x7FD6u, 1u + rnd(r, 255u)); break;
    case 3: put8(w, base + 0x7FD8u, 1u + rnd(r, 255u)); break;
    case 4: put8(w, base + 0x7FD9u, 0x12u + rnd(r, 3u)); break;
    case 5: put8(w, base + 0x7FD9u, pal_region[rnd(r, 12u)]); break;
    case 6: put16(w, base + 0x7FFCu, rnd(r, 0x8000u)); break;
    case 7: put16(w, base + 0x7FDEu, rnd(r, 0x10000u)); break;
    case 8: put16(w, base + 0x7FDCu, 0xFFFFu); put16(w, base + 0x7FDEu, 0u); break;
    case 9: put16(w, base + 0x7FDCu, 0u); put16(w, base + 0x7FDEu, 0xFFFFu); break;
    case 10: put8(w, base + 0x7FD7u, 13u + rnd(r, 243u)); break;
    case 11: put8(w, base + 0x7FD7u, rnd(r, 13u)); break;
    case 12:
      if (w->n >= 0x10000u) repair_header(w, r, base + 0xFFC0u);
      break;
    case 13: wb_resize(w, 0xE000u); break; /* 0x8000 + 0x4000 + 0x2000: the shape gate refuses before any header read */
    case 14: /* HEADER-02: no LoROM map mode at 0x7FD5 and a HiROM header at 0xFFC0 (64 KiB, so no prefix) */
      wb_resize(w, 0x10000u);
      put8(w, 0x7FD5u, 0x00u);
      repair_header(w, r, 0xFFC0u);
      put8(w, 0xFFD5u, rnd(r, 2u) ? 0x21u : 0x31u);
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
    case 7: /* repair to an accepting header: declared, or the exactly-one-candidate inferred path (HEADER-03) */
      if (rnd(r, 2u) != 0u) repair_header(w, r, hdr_base(w) + 0x7FC0u);
      else repair_inferred_header(w, r);
      break;
    case 8:
      repair_header(w, r, hdr_base(w) + 0x7FC0u);
      break_stage(w, r, rnd(r, 15u));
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

/* ---- independent admission derivation for the LoROM validator (Phase 56, HEADER-03; T-56-11) ----
 * The accept oracle re-derives the admission from the exact bytes: it never calls snes_infer_score, snes_checksum_fold,
 * snes_checksum_state, snes_header_fields_sane, snes_header_struct_* or snes_plausible_entry, so a core rule that changes
 * without this file changing makes the two answers disagree. The bus index rule and the 24-opcode entry set are test-side
 * literal copies. The driver calls superfriendo_core_snes_validate, whose allow_sram is 0, so the battery guard is not
 * reachable here and is not modelled. A disagreement in either direction fails fuzz.accept-oracle: an accepted image the
 * derivation refuses, or a refused image the derivation admits. */

static uint32_t fz_word(const uint8_t *c, uint32_t off) { return (uint32_t)c[off] | ((uint32_t)c[off + 1u] << 8); }

/* The locked documented entry set (Phase 56): SEI, CLD, CLC, SEC, XCE, REP, SEP, LDA/LDX/LDY immediate,
 * STA/STX/STY absolute, JML, JMP absolute, PHK, PLB, TAX, TAY, INX, INY, DEX, DEY and BRA. */
static uint32_t fz_plausible(uint32_t opcode) {
  switch (opcode) {
    case 0x78u: case 0xD8u: case 0x18u: case 0x38u: case 0xFBu:
    case 0xC2u: case 0xE2u: case 0xA9u: case 0xA2u: case 0xA0u:
    case 0x8Du: case 0x8Eu: case 0x8Cu: case 0x5Cu: case 0x4Cu:
    case 0x4Bu: case 0xABu: case 0xAAu: case 0xA8u: case 0xE8u:
    case 0xC8u: case 0xCAu: case 0x88u: case 0x80u:
      return 1u;
    default:
      return 0u;
  }
}

/* The two-part map (Phase 55): a power of two masks by size - 1; a two-power sum splits at the highest power not above
 * the size and repeats the smaller block to the next power of two. */
static uint32_t fz_map_offset(uint32_t index, uint32_t byte_count) {
  uint32_t mapped = fz_next_pow2(byte_count);
  uint32_t low = 1u;
  uint32_t high;
  uint32_t i;
  if ((byte_count & (byte_count - 1u)) == 0u) return index & (byte_count - 1u);
  while ((low << 1u) <= byte_count) low <<= 1u;
  high = byte_count - low;
  i = index & (mapped - 1u);
  if (i < low) return i;
  return low + ((i - low) & (high - 1u));
}

/* The structural header presence rule (HEADER-02): type, SRAM size, ROM size code and reset, without the checksum pair. */
static uint32_t fz_fields_sane(const uint8_t *c, uint32_t n, uint32_t off) {
  if (off > n || n - off < 0x40u) return 0u;
  if (c[off + 0x16u] != 0u || c[off + 0x18u] != 0u || c[off + 0x17u] > 12u) return 0u;
  return fz_word(c, off + 0x3Cu) >= 0x8000u ? 1u : 0u;
}
static uint32_t fz_struct_hirom(const uint8_t *c, uint32_t n, uint32_t off) {
  if (fz_fields_sane(c, n, off) == 0u) return 0u;
  return (c[off + 0x15u] == 0x21u || c[off + 0x15u] == 0x31u) ? 1u : 0u;
}

/* The frozen LoROM probe, copied here only for the ambiguity gate: it still requires a consistent non-degenerate pair. */
static uint32_t fz_looks_lorom(const uint8_t *c, uint32_t n, uint32_t off) {
  uint32_t mode;
  uint32_t complement;
  uint32_t checksum;
  if (off > n || n - off < 0x40u) return 0u;
  mode = c[off + 0x15u];
  if (mode != 0x20u && mode != 0x30u) return 0u;
  if (c[off + 0x16u] != 0u || c[off + 0x18u] != 0u || c[off + 0x17u] > 12u || c[off + 0x19u] > 1u) return 0u;
  if (fz_word(c, off + 0x3Cu) < 0x8000u) return 0u;
  complement = fz_word(c, off + 0x1Cu);
  checksum = fz_word(c, off + 0x1Eu);
  if ((checksum ^ complement) != 0xFFFFu || checksum == 0u || checksum == 0xFFFFu) return 0u;
  return 1u;
}

static uint32_t fz_unmodelled(uint32_t mode) {
  return (mode == 0x22u || mode == 0x23u || mode == 0x2Au || mode == 0x32u || mode == 0x33u || mode == 0x3Au) ? 1u : 0u;
}

/* A chip cartridge header (D-81-01), written from the documented rule and not from the core: a chip map mode, a chipset
 * byte of that mode's family with a low nibble of 3 or more, a ROM size code of at most 12, a reset vector at or above
 * 0x8000 and a consistent pair whose checksum is neither 0x0000 nor 0xFFFF. */
static uint32_t fz_chip_header(const uint8_t *c, uint32_t n, uint32_t off) {
  static const uint8_t k_chip[6][2] = {{0x22u, 0x4u}, {0x32u, 0x4u}, {0x23u, 0x3u}, {0x33u, 0x3u}, {0x2Au, 0xFu}, {0x3Au, 0xFu}};
  uint32_t i;
  uint32_t checksum;
  if (n < 0x40u || off > n - 0x40u) return 0u;
  for (i = 0u; i < 6u; i++) {
    if (c[off + 0x15u] != k_chip[i][0]) continue;
    if ((uint32_t)(c[off + 0x16u] >> 4) != k_chip[i][1] || (c[off + 0x16u] & 0x0Fu) < 3u) return 0u;
    if (c[off + 0x17u] > 12u || fz_word(c, off + 0x3Cu) < 0x8000u) return 0u;
    checksum = fz_word(c, off + 0x1Eu);
    if (checksum == 0u || checksum == 0xFFFFu) return 0u;
    return fz_word(c, off + 0x1Cu) == (checksum ^ 0xFFFFu) ? 1u : 0u;
  }
  return 0u;
}

/* +1 for a readable reset vector at or above 0x8000, +1 for a plausible opcode at the mapped target; 0..2. */
static uint32_t fz_infer_score(const uint8_t *c, uint32_t n, uint32_t mapping) {
  uint32_t vector_off = (mapping == 1u) ? 0xFFFCu : 0x7FFCu;
  uint32_t reset;
  uint32_t target_index;
  uint32_t target;
  if (vector_off + 2u > n) return 0u;
  reset = fz_word(c, vector_off);
  if (reset < 0x8000u) return 0u;
  target_index = (mapping == 1u) ? reset : (reset & 0x7FFFu);
  target = fz_map_offset(target_index, n);
  if (target < n && fz_plausible((uint32_t)c[target]) != 0u) return 2u;
  return 1u;
}

/* fz_admits: 0 when the LoROM validator (allow_sram 0) refuses these exact bytes, 1 on a declared admission, 2 on a
 * headerless inferred admission. The order follows the documented validate order, independently of the core. */
static int fz_admits(const uint8_t *rom, uint32_t n) {
  const uint8_t *c;
  uint32_t content = n;
  uint32_t base = 0u;
  uint32_t mode;
  uint32_t region;
  uint32_t code;
  if (n < 0x8000u || n > SUPERFRIENDO_SNES_ROM_MAX_BYTES) return 0;
  if ((n & 0x7FFFu) == 0x200u) {
    content = n - 512u; /* the copier strip precedes every size and header gate */
    base = 512u;
  }
  if (fz_shape_ok(content) == 0u) return 0;
  if (content < 0x8000u) return 0; /* the LoROM truncated gate: 0x7FC0 + 0x40 > content */
  c = rom + base;
  /* The ExHiROM probe is unreached at the cap: content > 0x40FFC0 + 0x40 is impossible here. */
  if (content >= 0x10000u && fz_looks_lorom(c, content, 0x7FC0u) != 0u && fz_looks_lorom(c, content, 0xFFC0u) != 0u) return 0;
  mode = c[0x7FD5u];
  if (mode != 0x20u && mode != 0x30u) {
    uint32_t lo;
    uint32_t hi;
    if (mode == 0x21u || mode == 0x25u || mode == 0x31u || mode == 0x35u) return 0;
    if (fz_unmodelled(mode) != 0u && fz_fields_sane(c, content, 0x7FC0u) != 0u) return 0;
    if (fz_chip_header(c, content, 0x7FC0u) != 0u || fz_chip_header(c, content, 0xFFC0u) != 0u) return 0;
    if (fz_struct_hirom(c, content, 0xFFC0u) != 0u) return 0;
    lo = fz_infer_score(c, content, 0u);
    hi = fz_infer_score(c, content, 1u);
    if (lo >= 2u && hi >= 2u) return 0; /* snes.header-ambiguous */
    if (hi >= 2u) return 0;             /* snes.mapping-profile-mismatch */
    return lo >= 2u ? 2 : 0;            /* exactly one candidate, LoROM: a headerless inferred admission */
  }
  /* declared arm: the checksum pair is metadata, never a gate (HEADER-01) */
  if (c[0x7FD6u] != 0u || c[0x7FD8u] != 0u) return 0;
  region = c[0x7FD9u];
  if (!(region == 0x00u || region == 0x01u || region == 0x0Du || region == 0x0Fu || region == 0x0Eu || region == 0x10u ||
        region == 0xFFu))
    return 0;
  if (fz_word(c, 0x7FFCu) < 0x8000u) return 0;
  code = c[0x7FD7u];
  if (code > 12u) return 0;
  if ((uint32_t)(1u << (code + 10u)) != fz_next_pow2(content)) return 0;
  return 1;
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
  g_hdr_inferred = 0;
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
    claimed = SUPERFRIENDO_SNES_ROM_MAX_BYTES + 1u + rnd(r, 0x7FFFFFFFu);
  } else {
    exact = (uint8_t *)malloc(w.n > 0u ? w.n : 1u);
    if (w.n > 0u) memcpy(exact, w.d, w.n);
    claimed = (uint32_t)w.n;
  }
  vlen = claimed;
  before = lie ? 0u : fnv(FNV0, exact, w.n);
  id = superfriendo_core_snes_validate(nullbuf ? (const uint8_t *)0 : exact, vlen);
  id2 = superfriendo_core_snes_validate(nullbuf ? (const uint8_t *)0 : exact, vlen);
  after = lie ? 0u : fnv(FNV0, exact, w.n);
  if (id != id2) fail("fuzz.nondeterministic");
  if (before != after) fail("fuzz.state-changed");
  /* The two-arm oracle, in both directions: the independent derivation must agree with the core on every input. */
  if (nullbuf == 0) {
    int admits = fz_admits(exact, vlen);
    if ((id == NULL) != (admits != 0)) fail("fuzz.accept-oracle");
    g_hdr_inferred = (admits == 2);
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
static superfriendo_allocator g_alloc = {&g_acct, a_alloc, a_free};
static const char *const PROFILE[2] = {"diag-l0", "s0-ntsc-lorom"};
static superfriendo_machine *g_m[2]; /* persistent twin pair per profile: M sees refused loads, T never does */
static superfriendo_machine *g_t[2];
static uint8_t g_vbuf[1u << 20];
static uint8_t g_abuf[1u << 20];
static uint8_t g_wram[SUPERFRIENDO_S0_WRAM_BYTES];
static int g_sub; /* 0 = l0, 1 = s0 for an accepted facade input */

static uint64_t obs(const superfriendo_machine *m) {
  uint64_t h = FNV0;
  superfriendo_video_desc vd;
  superfriendo_audio_desc ad;
  uint32_t need = 0u;
  uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
  superfriendo_status st;
  memset(&vd, 0, sizeof vd);
  memset(&ad, 0, sizeof ad);
  st = superfriendo_read_video(m, &vd, NULL, 0u, &need);
  h = fnv(h, &st, sizeof st);
  if (st == SUPERFRIENDO_OK && need <= sizeof g_vbuf) {
    st = superfriendo_read_video(m, &vd, g_vbuf, (uint32_t)sizeof g_vbuf, &need);
    h = fnv(h, &st, sizeof st);
    h = fnv(h, g_vbuf, need);
    h = fnv(h, &vd, sizeof vd);
  }
  need = 0u;
  st = superfriendo_read_audio(m, &ad, NULL, 0u, &need);
  h = fnv(h, &st, sizeof st);
  if (st == SUPERFRIENDO_OK && need <= sizeof g_abuf) {
    st = superfriendo_read_audio(m, &ad, g_abuf, (uint32_t)sizeof g_abuf, &need);
    h = fnv(h, &st, sizeof st);
    h = fnv(h, g_abuf, need);
    h = fnv(h, &ad, sizeof ad);
  }
  need = 0u;
  st = superfriendo_read_report(m, report, (uint32_t)sizeof report, &need);
  h = fnv(h, &st, sizeof st);
  if (st == SUPERFRIENDO_OK) h = fnv(h, report, sizeof report);
  st = superfriendo_read_wram(m, 0u, g_wram, SUPERFRIENDO_S0_WRAM_BYTES);
  h = fnv(h, &st, sizeof st);
  if (st == SUPERFRIENDO_OK) h = fnv(h, g_wram, sizeof g_wram);
  return h;
}

static uint64_t advance_both(int kind, uint64_t units, int *same) {
  superfriendo_progress pm, pt;
  superfriendo_status sm, st;
  memset(&pm, 0, sizeof pm);
  memset(&pt, 0, sizeof pt);
  sm = superfriendo_advance(g_m[kind], units, &pm);
  st = superfriendo_advance(g_t[kind], units, &pt);
  *same = (sm == st && memcmp(&pm, &pt, sizeof pm) == 0);
  return fnv(fnv(FNV0, &pm, sizeof pm), &sm, sizeof sm);
}

static void facade_setup(void) {
  int kind, i;
  for (kind = 0; kind < 2; kind++) {
    int found = 0;
    if (superfriendo_create(PROFILE[kind], &g_alloc, &g_m[kind], NULL) != SUPERFRIENDO_OK || superfriendo_create(PROFILE[kind], &g_alloc, &g_t[kind], NULL) != SUPERFRIENDO_OK)
      fail("fuzz.corpus");
    for (i = 0; i < g_corpus.count && !found; i++) {
      superfriendo_machine *probe = NULL;
      const char *why = NULL;
      superfriendo_create(PROFILE[kind], &g_alloc, &probe, NULL);
      if (g_corpus.size[i] > 0u && superfriendo_load(probe, g_corpus.data[i], (uint32_t)g_corpus.size[i], 1u, &why) == SUPERFRIENDO_OK) {
        found = 1;
        if (superfriendo_load(g_m[kind], g_corpus.data[i], (uint32_t)g_corpus.size[i], 1u, &why) != SUPERFRIENDO_OK ||
            superfriendo_load(g_t[kind], g_corpus.data[i], (uint32_t)g_corpus.size[i], 1u, &why) != SUPERFRIENDO_OK)
          fail("fuzz.corpus");
      }
      superfriendo_destroy(&probe);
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
  superfriendo_machine *s = NULL;
  superfriendo_status st, st2, stm;
  uint64_t allocs_before;
  if (!init) {
    wb_init(&w);
    facade_setup();
    init = 1;
  }
  bi = (int)rnd(r, (uint32_t)g_corpus.count);
  wb_set(&w, g_corpus.data[bi], g_corpus.size[bi]);
  kind = (g_corpus.size[bi] == SUPERFRIENDO_L0_CONTENT_SIZE) ? 0 : 1;
  if (rnd(r, 8u) == 0u) kind ^= 1;
  nmut = rnd(r, 8u) == 0u ? 0u : 1u + rnd(r, 3u);
  for (i = 0u; i < nmut; i++) mut_bin(&w, r);
  lie = rnd(r, 128u) == 0u;
  if (lie) {
    exact = (uint8_t *)malloc(64u);
    memset(exact, 0, 64u);
    claimed = SUPERFRIENDO_SNES_ROM_MAX_BYTES + 1u + rnd(r, 0x7FFFFFFFu);
  } else {
    exact = (uint8_t *)malloc(w.n > 0u ? w.n : 1u);
    if (w.n > 0u) memcpy(exact, w.d, w.n);
    claimed = (uint32_t)w.n;
  }
  vlen = claimed;
  if (superfriendo_create(PROFILE[kind], &g_alloc, &s, NULL) != SUPERFRIENDO_OK) fail("fuzz.unexpected-status");
  allocs_before = g_acct.allocs;
  st = superfriendo_load(s, exact, vlen, 7u, &id);
  if (st == SUPERFRIENDO_UNSUPPORTED) {
    uint64_t hm, ht;
    int same = 1;
    if (id == NULL) fail("fuzz.unexpected-status");
    if (g_acct.allocs != allocs_before) fail("fuzz.alloc-on-refusal");
    st2 = superfriendo_load(s, exact, vlen, 7u, &id2);
    if (st2 != st || id2 != id) fail("fuzz.nondeterministic");
    /* the persistent loaded machine refuses the same bytes the same way and its state does not move */
    allocs_before = g_acct.allocs;
    stm = superfriendo_load(g_m[kind], exact, vlen, 7u, &idm);
    if (stm != SUPERFRIENDO_UNSUPPORTED || idm != id) fail("fuzz.nondeterministic");
    if (g_acct.allocs != allocs_before) fail("fuzz.alloc-on-refusal");
    hm = obs(g_m[kind]);
    ht = obs(g_t[kind]);
    if (hm != ht) fail("fuzz.state-changed");
    if (idx % 2048u == 0u) {
      advance_both(kind, kind == 1 ? 400000u : 40u, &same);
      if (!same || obs(g_m[kind]) != obs(g_t[kind])) fail("fuzz.state-changed");
    }
  } else if (st == SUPERFRIENDO_OK) {
    superfriendo_progress p;
    if (id != NULL) fail("fuzz.unexpected-status");
    st2 = superfriendo_load(s, exact, vlen, 7u, &id2);
    if (st2 != SUPERFRIENDO_OK) fail("fuzz.nondeterministic");
    memset(&p, 0, sizeof p);
    (void)superfriendo_advance(s, kind == 1 ? 3000u : 20u, &p);
    (void)obs(s);
    g_sub = kind;
  } else {
    fail("fuzz.unexpected-status");
  }
  superfriendo_destroy(&s);
  free(exact);
  /* baseline: the persistent machines stay allocated, so compare live bytes with the twins' fixed cost */
  {
    static int64_t base = -1;
    if (base < 0) base = g_acct.live;
    if (g_acct.live != base) fail("fuzz.leak");
  }
  return id;
}

/* ---- target: S0 snapshot restore (plan 11-05, STA-01) ----
 * Seeds are generated at run time from original S0 guest runs (no committed snapshot binary): the PASS image is loaded
 * through the facade, snapshotted right after load and after three advances. Mutators know the snapshot layout (header
 * fields, payload offsets copied by hand from SNAP_O_* in c/core/snap.inc; the wrapper cross-checks every ZO_ macro name
 * and value against the source, ZX_ offsets are derived and proven live by --check-corpus) and a fix-up pass recomputes
 * the trailer CRC-32C with probability 0.9, because without it nearly every input dies at the integrity gate.
 * Two persistent machines D and T hold the same baseline state (the seed taken after the first advance). One input per
 * iteration: restore into D; a refusal must carry an allowlisted id, repeat on T, and leave D byte-identical to the
 * baseline (re-snapshot compare); an accepted input must re-serialise byte-identical, restore into T, advance both by one
 * short chunk to equal progress and equal snapshot bytes, and both are then restored back to the baseline. */

#define SNAP_BYTES SUPERFRIENDO_S0_SNAPSHOT_BYTES
#define SNAP_HDR 64u
#define SNAP_BASE_SEED 1
#define ZO_snes_line 131300u
#define ZO_snes_horizontal 131304u
#define ZO_snes_input_head 131360u
#define ZO_snes_input_count 131364u
#define ZO_snes_dma_remaining 312820u
#define ZO_snes_dma_pending_mask 312852u
#define ZO_snes_dma_active 312856u
#define ZO_snes_dma_channel 312860u
#define ZO_snes_dma_pattern_index 312864u
#define ZO_snes_dsp_counter 494784u
#define ZO_snes_dsp_echo_pos 494788u
#define ZO_snes_dsp_v_counter 494884u
#define ZO_snes_dsp_v_mode 495588u
#define ZO_snes_dsp_v_on 495596u
#define ZO_snes_dsp_v_kon_delay 495604u
#define ZO_snes_dsp_v_env 494916u
#define ZO_snes_spc_pad0 428981u
#define ZO_snes_dma_regs 312468u
#define ZO_snes_input_state 131560u
#define ZO_snes_input_has_last 131368u
#define ZO_snes_input_at 131432u
#define ZO_snes_input_last_at 131400u
#define ZO_clock 0u
#define ZO_snes_audio_samples_total 312916u
#define ZO_snes_apu_cycles 495624u
#define ZX_cpu_pins_emx 104u   /* SNAP_CPU_AT 56 + 48 */
#define ZX_cpu_fault 108u      /* SNAP_CPU_AT 56 + 52 */
#define ZX_pad0 168u
#define ZX_pad1 172u
#define ZX_ext_enable 131296u  /* SUPERFRIENDO_SYS_STATE_BYTES */
#define ZX_dsp_reg 494656u     /* state_layout.h dsp_registers */

typedef struct zfield {
  const char *name;
  uint32_t off;    /* payload offset of element 0 */
  uint32_t width;  /* bytes per element: 1, 2, 4 or 8 */
  uint32_t count;
} zfield;

static const zfield ZF[] = {
    {"clock", ZO_clock, 8u, 1u},
    {"cpu", 56u, 4u, 13u},
    {"cpu_pins_emx", ZX_cpu_pins_emx, 4u, 1u},
    {"cpu_fault", ZX_cpu_fault, 4u, 1u},
    {"pad0", ZX_pad0, 4u, 1u},
    {"pad1_7", ZX_pad1, 4u, 7u},
    {"sys_words", 140u, 4u, 9u},
    {"probe_enabled", 208u, 4u, 1u},
    {"ext_enable", ZX_ext_enable, 4u, 1u},
    {"beam_irq", ZO_snes_line, 4u, 12u},
    {"event_cursor", 131348u, 8u, 1u},
    {"pad_input", 131356u, 4u, 11u},
    {"input_times", 131400u, 8u, 4u},
    {"input_queue_at", 131432u, 8u, 16u},
    {"input_queue_state", ZO_snes_input_state, 4u, 16u},
    {"input_reserved", 131624u, 4u, 5u},
    {"frame_clocks", 131644u, 8u, 5u},
    {"ppu_registers", 246372u, 4u, 12u},
    {"dma_regs", ZO_snes_dma_regs, 4u, 88u},
    {"dma_remaining", ZO_snes_dma_remaining, 4u, 8u},
    {"dma_control", ZO_snes_dma_pending_mask, 4u, 6u},
    {"dma_totals", 312876u, 8u, 3u},
    {"audio_model", 312900u, 8u, 5u},
    {"audio_scalars", 312940u, 4u, 2u},
    {"muldiv_ppu2", 312948u, 4u, 21u},
    {"window_math_m7", 313544u, 4u, 27u},
    {"hdma", 313664u, 4u, 12u},
    {"spc_core", 428944u, 2u, 1u},
    {"spc_timer_out", 428969u, 1u, 3u},
    {"spc_timer_div", 428972u, 2u, 3u},
    {"spc_flags", ZO_snes_spc_pad0, 1u, 3u},
    {"dsp_scalars", ZO_snes_dsp_counter, 4u, 5u},
    {"dsp_fir", 494804u, 4u, 16u},
    {"dsp_v_addr", 494868u, 2u, 8u},
    {"dsp_v_counter", ZO_snes_dsp_v_counter, 4u, 8u},
    {"dsp_v_env", ZO_snes_dsp_v_env, 4u, 8u},
    {"dsp_v_prev_out", 494948u, 4u, 8u},
    {"dsp_v_buf", 494980u, 4u, 128u},
    {"dsp_v_hist", 495492u, 4u, 24u},
    {"dsp_v_mode", ZO_snes_dsp_v_mode, 1u, 8u},
    {"dsp_v_on", ZO_snes_dsp_v_on, 1u, 8u},
    {"dsp_v_kon_delay", ZO_snes_dsp_v_kon_delay, 1u, 8u},
    {"dsp_pad0", 495612u, 1u, 8u},
    {"dsp_noise", 495620u, 4u, 1u},
    {"apu_counters", ZO_snes_apu_cycles, 8u, 2u},
    {"dsp_reg", ZX_dsp_reg, 1u, 128u},
};
#define ZF_COUNT ((uint32_t)(sizeof ZF / sizeof ZF[0]))

/* header fields: offset and width */
typedef struct hfield {
  uint32_t off;
  uint32_t width;
  uint32_t count;
} hfield;
static const hfield HF[] = {{0u, 1u, 4u},  {4u, 1u, 1u},  {5u, 1u, 3u},  {8u, 4u, 1u},  {12u, 1u, 24u}, {36u, 4u, 1u},
                            {40u, 4u, 1u}, {44u, 4u, 1u}, {48u, 4u, 1u}, {52u, 8u, 1u}, {60u, 4u, 1u}};
#define HF_COUNT ((uint32_t)(sizeof HF / sizeof HF[0]))

static uint32_t g_crc_table[256];
static void crc_init(void) {
  uint32_t i, k;
  for (i = 0u; i < 256u; i++) {
    uint32_t c = i;
    for (k = 0u; k < 8u; k++) c = (c >> 1) ^ (0x82F63B78u & (0u - (c & 1u)));
    g_crc_table[i] = c;
  }
}
/* independent table-driven CRC-32C of the driver (the core's is bitwise); --check-corpus compares the two */
static uint32_t fz_crc32c(const uint8_t *p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  size_t i;
  for (i = 0u; i < n; i++) c = g_crc_table[(c ^ p[i]) & 0xFFu] ^ (c >> 8);
  return ~c;
}
static void fix_crc(uint8_t *d, size_t n) {
  uint32_t c = fz_crc32c(d, n - 4u);
  d[n - 4u] = (uint8_t)c;
  d[n - 3u] = (uint8_t)(c >> 8);
  d[n - 2u] = (uint8_t)(c >> 16);
  d[n - 1u] = (uint8_t)(c >> 24);
}

static uint64_t get_le(const uint8_t *d, size_t n, size_t at, uint32_t width) {
  uint64_t v = 0u;
  uint32_t i;
  for (i = 0u; i < width; i++) {
    if (at + i < n) v |= (uint64_t)d[at + i] << (8u * i);
  }
  return v;
}
static void put_le(uint8_t *d, size_t n, size_t at, uint32_t width, uint64_t v) {
  uint32_t i;
  for (i = 0u; i < width; i++) {
    if (at + i < n) d[at + i] = (uint8_t)(v >> (8u * i));
  }
}

static uint64_t hostile_value(rng_t *r, uint64_t cur, uint32_t width) {
  uint64_t maxv = width >= 8u ? UINT64_MAX : ((1ull << (8u * width)) - 1ull);
  uint64_t hi = maxv ^ (maxv >> 1);
  switch (rnd(r, 13u)) {
    case 0: return 0u;
    case 1: return 1u;
    case 2: return 2u;
    case 3: return maxv;
    case 4: return hi;
    case 5: return maxv >> 1;
    case 6: return cur + 1u;
    case 7: return cur - 1u;
    case 8: return 1ull << rnd(r, 8u * width);
    case 9: return rnd(r, 300u);
    case 10: return 0xFFFFull + rnd(r, 3u);
    case 11: return cur ^ (1ull << rnd(r, 8u * width));
    default: return sm_next(r);
  }
}

static uint8_t *g_seed_buf[4];
static superfriendo_machine *g_sd; /* destination D */
static superfriendo_machine *g_st; /* twin T */
static uint8_t *g_chk;
static uint8_t *g_chk2;
static int64_t g_snap_live0;

static void snap_seed_run(uint8_t *out[4]) {
  static const uint64_t STEP[3] = {30000u, 370000u, 1100000u}; /* mid-frame, after the first frame, a later point */
  superfriendo_machine *a = NULL;
  const char *why = NULL;
  superfriendo_progress p;
  uint32_t need = 0u, i;
  if (g_img == NULL || g_imgn == 0u) {
    fprintf(stderr, "ENV: the snap target needs --content FILE (the S0 PASS image)\n");
    exit(2);
  }
  if (superfriendo_create("s0-ntsc-lorom", &g_alloc, &a, NULL) != SUPERFRIENDO_OK) fail("fuzz.corpus");
  if (superfriendo_load(a, g_img, (uint32_t)g_imgn, 1u, &why) != SUPERFRIENDO_OK) fail("fuzz.corpus");
  for (i = 0u; i < 4u; i++) {
    if (i > 0u && superfriendo_advance(a, STEP[i - 1u], &p) != SUPERFRIENDO_OK) fail("fuzz.corpus");
    if (superfriendo_snapshot(a, out[i], SNAP_BYTES, &need) != SUPERFRIENDO_OK || need != SNAP_BYTES) fail("fuzz.corpus");
  }
  superfriendo_destroy(&a);
}

static void snap_reset_both(void) {
  superfriendo_progress p;
  const char *id = NULL;
  memset(&p, 0, sizeof p);
  if (superfriendo_restore(g_sd, g_seed_buf[SNAP_BASE_SEED], SNAP_BYTES, &id, &p) != SUPERFRIENDO_OK) fail("fuzz.reset-failed");
  if (superfriendo_restore(g_st, g_seed_buf[SNAP_BASE_SEED], SNAP_BYTES, &id, &p) != SUPERFRIENDO_OK) fail("fuzz.reset-failed");
}

static void snap_setup(void) {
  int i;
  uint8_t *again[4];
  crc_init();
  for (i = 0; i < 4; i++) {
    g_seed_buf[i] = (uint8_t *)malloc(SNAP_BYTES);
    again[i] = (uint8_t *)malloc(SNAP_BYTES);
    if (g_seed_buf[i] == NULL || again[i] == NULL) exit(2);
  }
  g_chk = (uint8_t *)malloc(SNAP_BYTES);
  g_chk2 = (uint8_t *)malloc(SNAP_BYTES);
  if (g_chk == NULL || g_chk2 == NULL) exit(2);
  snap_seed_run(g_seed_buf);
  snap_seed_run(again); /* the generator is deterministic: two runs give identical bytes */
  for (i = 0; i < 4; i++) {
    if (memcmp(g_seed_buf[i], again[i], SNAP_BYTES) != 0) fail("fuzz.corpus");
    free(again[i]);
  }
  {
    const char *why = NULL;
    if (superfriendo_create("s0-ntsc-lorom", &g_alloc, &g_sd, NULL) != SUPERFRIENDO_OK || superfriendo_create("s0-ntsc-lorom", &g_alloc, &g_st, NULL) != SUPERFRIENDO_OK)
      fail("fuzz.corpus");
    if (superfriendo_load(g_sd, g_img, (uint32_t)g_imgn, 1u, &why) != SUPERFRIENDO_OK || superfriendo_load(g_st, g_img, (uint32_t)g_imgn, 1u, &why) != SUPERFRIENDO_OK)
      fail("fuzz.corpus");
  }
  snap_reset_both();
  g_snap_live0 = g_acct.live;
}

static void snap_finish(void) {
  superfriendo_destroy(&g_sd);
  superfriendo_destroy(&g_st);
  if (g_acct.live != 0) fail("fuzz.leak");
}

static void mut_snap(wb *w, rng_t *r) {
  size_t n = w->n;
  uint32_t i, v, k;
  switch (rnd(r, 18u)) {
    case 0:
    case 1: { /* bit flip, biased to the header and to the scalar regions */
      size_t at;
      uint32_t roll = rnd(r, 3u);
      if (roll == 0u) at = rnd(r, SNAP_HDR);
      else if (roll == 1u) {
        uint32_t reg = rnd(r, 3u);
        at = SNAP_HDR + (reg == 0u ? 131296u + rnd(r, 2000u) : (reg == 1u ? 312000u + rnd(r, 1800u) : 494600u + rnd(r, 1400u)));
      } else at = rnd(r, (uint32_t)n);
      if (at < n) w->d[at] ^= (uint8_t)(1u << rnd(r, 8u));
      break;
    }
    case 2:
      if (n > 0u) w->d[rnd(r, (uint32_t)n)] = SPECIAL[rnd(r, 4u)];
      break;
    case 3:
    case 4: { /* header field */
      const hfield *h = &HF[rnd(r, HF_COUNT)];
      size_t at = h->off + (size_t)h->width * rnd(r, h->count);
      put_le(w->d, n, at, h->width, hostile_value(r, get_le(w->d, n, at, h->width), h->width));
      break;
    }
    case 5:
    case 6:
    case 7:
    case 8: { /* payload scalar field */
      const zfield *f = &ZF[rnd(r, ZF_COUNT)];
      size_t at = SNAP_HDR + (size_t)f->off + (size_t)f->width * rnd(r, f->count);
      put_le(w->d, n, at, f->width, hostile_value(r, get_le(w->d, n, at, f->width), f->width));
      break;
    }
    case 9:
    case 10: { /* one voice made audible with a hostile phase counter: only a sanitizer can see a dropped bound */
      static const uint64_t VC[9] = {0u, 0x0FFFu, 0x1000u, 0xFFFFu, 0x10000u, 0x10001u, 0x7FFFFFFFu, 0xFFFFFFFFu, 0x20000u};
      v = rnd(r, 8u);
      put_le(w->d, n, SNAP_HDR + ZX_dsp_reg + 0x6Cu, 1u, 0x20u);          /* FLG: no soft reset */
      put_le(w->d, n, SNAP_HDR + ZX_dsp_reg + 0x3Du, 1u, 0u);             /* NON: no noise voice */
      put_le(w->d, n, SNAP_HDR + ZO_snes_dsp_v_on + v, 1u, 1u);
      put_le(w->d, n, SNAP_HDR + ZO_snes_dsp_v_kon_delay + v, 1u, 0u);
      put_le(w->d, n, SNAP_HDR + ZO_snes_dsp_v_mode + v, 1u, rnd(r, 4u));
      k = rnd(r, 9u);
      put_le(w->d, n, SNAP_HDR + ZO_snes_dsp_v_counter + 4u * v, 4u, k < 9u && rnd(r, 4u) != 0u ? VC[k] : rnd(r, 0x14000u));
      break;
    }
    case 11: { /* a DMA transfer in flight with a hostile channel, pattern index or mask */
      uint32_t ch = rnd(r, 10u);
      put_le(w->d, n, SNAP_HDR + ZO_snes_dma_active, 4u, rnd(r, 8u) == 0u ? 2u : 1u);
      put_le(w->d, n, SNAP_HDR + ZO_snes_dma_channel, 4u, ch);
      put_le(w->d, n, SNAP_HDR + ZO_snes_dma_pending_mask, 4u, (1u << (ch & 7u)) | rnd(r, 256u));
      put_le(w->d, n, SNAP_HDR + ZO_snes_dma_pattern_index, 4u, rnd(r, 6u));
      put_le(w->d, n, SNAP_HDR + ZO_snes_dma_remaining + 4u * (ch & 7u), 4u, rnd(r, 3u) == 0u ? rnd(r, 70000u) : 1u + rnd(r, 8u));
      break;
    }
    case 12:
      if (n > 0u) wb_resize(w, rnd(r, 4u) == 0u ? rnd(r, (uint32_t)n) : n - 1u - rnd(r, 8u));
      break;
    case 13: { /* extend */
      uint8_t pad[16];
      k = 1u + rnd(r, 16u);
      for (i = 0u; i < k; i++) pad[i] = (uint8_t)rnd(r, 256u);
      wb_insert(w, w->n, pad, k);
      break;
    }
    case 14: { /* splice a span of another seed over the same offsets */
      uint8_t *o = g_seed_buf[rnd(r, 4u)];
      size_t a = rnd(r, (uint32_t)n), len = 1u + rnd(r, 200000u);
      if (a + len > n) len = n - a;
      if (len > 0u && n == SNAP_BYTES) memcpy(w->d + a, o + a, len);
      break;
    }
    case 16: { /* the core fault word and the pin word: a sticky fault must never be accepted */
      put_le(w->d, n, SNAP_HDR + (rnd(r, 4u) == 0u ? ZX_cpu_pins_emx : ZX_cpu_fault), 4u, rnd(r, 4u));
      break;
    }
    case 17: { /* a coherent input queue: events at or after the clock, non-decreasing, last time = the newest */
      uint64_t t = get_le(w->d, n, SNAP_HDR + ZO_clock, 8u), at = t;
      uint32_t head = rnd(r, 16u), count = rnd(r, 6u);
      put_le(w->d, n, SNAP_HDR + ZO_snes_input_head, 4u, head);
      put_le(w->d, n, SNAP_HDR + ZO_snes_input_count, 4u, count);
      put_le(w->d, n, SNAP_HDR + ZO_snes_input_has_last, 4u, 1u);
      for (i = 0u; i < count; i++) {
        uint32_t index = (head + i) % 16u;
        at += rnd(r, 4u) == 0u ? 0u : rnd(r, 3000u);
        put_le(w->d, n, SNAP_HDR + ZO_snes_input_at + 8u * index, 8u, at);
        put_le(w->d, n, SNAP_HDR + ZO_snes_input_state + 4u * index, 4u, rnd(r, 0x1000u));
      }
      put_le(w->d, n, SNAP_HDR + ZO_snes_input_last_at, 8u, at);
      break;
    }
    default: { /* zero a whole section of the payload layout */
      const superfriendo_state_section *s = &k_superfriendo_state_sections[rnd(r, SUPERFRIENDO_STATE_SECTION_COUNT)];
      if (SNAP_HDR + (size_t)s->offset + s->length <= n) memset(w->d + SNAP_HDR + s->offset, 0, s->length);
      break;
    }
  }
}

static const char *run_snap(rng_t *r, uint64_t idx) {
  static wb w;
  static int init;
  uint8_t *exact;
  volatile uint32_t vlen;
  const char *id = NULL, *id2 = NULL;
  superfriendo_status st, st2, sa, sb, s1, s2;
  superfriendo_progress p, pa, pb;
  uint32_t nmut, i, need = 0u;
  uint64_t a0, f0;
  (void)idx;
  if (!init) {
    wb_init(&w);
    snap_setup();
    init = 1;
  }
  wb_set(&w, g_seed_buf[rnd(r, 4u)], SNAP_BYTES);
  nmut = rnd(r, 8u) == 0u ? 0u : 1u + rnd(r, 3u);
  for (i = 0u; i < nmut; i++) mut_snap(&w, r);
  if (w.n == SNAP_BYTES && rnd(r, 10u) != 0u) fix_crc(w.d, w.n);
  exact = (uint8_t *)malloc(w.n > 0u ? w.n : 1u); /* exactly sized heap buffer, volatile length */
  if (w.n > 0u) memcpy(exact, w.d, w.n);
  vlen = (uint32_t)w.n;
  memset(&p, 0, sizeof p);
  a0 = g_acct.allocs;
  f0 = g_acct.frees;
  st = superfriendo_restore(g_sd, exact, vlen, &id, &p);
  if (g_acct.allocs != a0 || g_acct.frees != f0) fail(st == SUPERFRIENDO_OK ? "fuzz.alloc-on-accept" : "fuzz.alloc-on-refusal");
  if (st == SUPERFRIENDO_UNSUPPORTED) {
    if (id == NULL) fail("fuzz.unexpected-status");
    if (id_index(T_SNAP, id) < 0) fail("fuzz.unknown-refusal");
    memset(&p, 0, sizeof p);
    st2 = superfriendo_restore(g_st, exact, vlen, &id2, &p); /* a second machine refuses the same bytes the same way */
    if (st2 != st || id2 != id) fail("fuzz.nondeterministic");
    s1 = superfriendo_snapshot(g_sd, g_chk, SNAP_BYTES, &need);
    if (s1 != SUPERFRIENDO_OK || memcmp(g_chk, g_seed_buf[SNAP_BASE_SEED], SNAP_BYTES) != 0) fail("fuzz.refusal-mutates-state");
  } else if (st == SUPERFRIENDO_OK) {
    if (id != NULL || vlen != SNAP_BYTES) fail("fuzz.unexpected-status");
    s1 = superfriendo_snapshot(g_sd, g_chk, SNAP_BYTES, &need); /* canonical encoding: an accepted input re-serialises identically */
    if (s1 != SUPERFRIENDO_OK || memcmp(g_chk, exact, SNAP_BYTES) != 0) fail("fuzz.noncanonical");
    st2 = superfriendo_restore(g_st, exact, vlen, &id2, &p);
    if (st2 != SUPERFRIENDO_OK) fail("fuzz.nondeterministic");
    memset(&pa, 0, sizeof pa);
    memset(&pb, 0, sizeof pb);
    {
      uint64_t chunk = 700u + rnd(r, 3000u);
      sa = superfriendo_advance(g_sd, chunk, &pa);
      sb = superfriendo_advance(g_st, chunk, &pb);
    }
    if (sa != sb || memcmp(&pa, &pb, sizeof pa) != 0) fail("fuzz.twin-differs");
    s1 = superfriendo_snapshot(g_sd, g_chk, SNAP_BYTES, &need);
    s2 = superfriendo_snapshot(g_st, g_chk2, SNAP_BYTES, &need);
    if (s1 != s2 || (s1 == SUPERFRIENDO_OK && memcmp(g_chk, g_chk2, SNAP_BYTES) != 0)) fail("fuzz.twin-differs");
    snap_reset_both();
    g_sub = 0;
    id = NULL;
  } else {
    fail("fuzz.unexpected-status");
  }
  free(exact);
  if (g_acct.live != g_snap_live0) fail("fuzz.leak");
  return id;
}

/* ---- snap hand expectations (the corpus checks of the snap target) ---- */

static int snap_expect(const char *what, uint8_t *buf, size_t n, const char *want) {
  superfriendo_progress p;
  const char *id = NULL;
  superfriendo_status st;
  uint8_t *exact = (uint8_t *)malloc(n > 0u ? n : 1u);
  volatile uint32_t vlen = (uint32_t)n;
  const char *got;
  int ok;
  memcpy(exact, buf, n);
  memset(&p, 0, sizeof p);
  st = superfriendo_restore(g_sd, exact, vlen, &id, &p);
  got = st == SUPERFRIENDO_OK ? "accepted" : (id ? id : "none");
  ok = strcmp(got, want) == 0;
  printf("CORPUS %s %s%s\n", what, got, ok ? "" : " MISMATCH");
  free(exact);
  snap_reset_both();
  return ok ? 0 : 1;
}

static int check_snap(void) {
  int bad = 0, i;
  uint8_t *w;
  uint8_t kv[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  struct { const char *name; size_t off; uint32_t width; uint64_t value; const char *want; } F[] = {
      {"line=max", SNAP_HDR + ZO_snes_line, 4u, 0xFFFFFFFFu, "snapshot.field"},
      {"horizontal=max", SNAP_HDR + ZO_snes_horizontal, 4u, 0xFFFFFFFFu, "snapshot.field"},
      {"input_head=max", SNAP_HDR + ZO_snes_input_head, 4u, 0xFFFFFFFFu, "snapshot.field"},
      {"input_count=max", SNAP_HDR + ZO_snes_input_count, 4u, 0xFFFFFFFFu, "snapshot.field"},
      {"dma_remaining0=max", SNAP_HDR + ZO_snes_dma_remaining, 4u, 0xFFFFFFFFu, "snapshot.field"},
      {"dma_mask=max", SNAP_HDR + ZO_snes_dma_pending_mask, 4u, 0xFFFFFFFFu, "snapshot.field"},
      {"dma_active=2", SNAP_HDR + ZO_snes_dma_active, 4u, 2u, "snapshot.field"},
      {"dma_channel=9", SNAP_HDR + ZO_snes_dma_channel, 4u, 9u, "snapshot.field"},
      {"dma_pattern=4", SNAP_HDR + ZO_snes_dma_pattern_index, 4u, 4u, "snapshot.field"},
      {"dsp_counter=max", SNAP_HDR + ZO_snes_dsp_counter, 4u, 0xFFFFFFFFu, "snapshot.field"},
      {"dsp_echo_pos=max", SNAP_HDR + ZO_snes_dsp_echo_pos, 4u, 0xFFFFFFFFu, "snapshot.field"},
      {"dsp_v_counter0=65536", SNAP_HDR + ZO_snes_dsp_v_counter, 4u, 65536u, "snapshot.field"},
      {"dsp_v_counter7=max", SNAP_HDR + ZO_snes_dsp_v_counter + 28u, 4u, 0xFFFFFFFFu, "snapshot.field"},
      {"dsp_v_mode0=4", SNAP_HDR + ZO_snes_dsp_v_mode, 1u, 4u, "snapshot.field"},
      {"dsp_v_on0=2", SNAP_HDR + ZO_snes_dsp_v_on, 1u, 2u, "snapshot.field"},
      {"dsp_v_kon_delay0=6", SNAP_HDR + ZO_snes_dsp_v_kon_delay, 1u, 6u, "snapshot.field"},
      {"cpu_fault=1", SNAP_HDR + ZX_cpu_fault, 4u, 1u, "snapshot.fault"},
      {"cpu_pins_emx=1", SNAP_HDR + ZX_cpu_pins_emx, 4u, 1u, "snapshot.fault"},
      {"pad1=1", SNAP_HDR + ZX_pad1, 4u, 1u, "snapshot.reserved"},
      {"pad0=1", SNAP_HDR + ZX_pad0, 4u, 1u, "snapshot.field"},
      {"pad0=4", SNAP_HDR + ZX_pad0, 4u, 4u, "accepted"},
      {"spc_pad0=1", SNAP_HDR + ZO_snes_spc_pad0, 1u, 1u, "snapshot.reserved"},
      {"ext_enable=2", SNAP_HDR + ZX_ext_enable, 4u, 2u, "snapshot.field"},
      {"hdr.magic0", 0u, 1u, 0x59u, "snapshot.magic"},
      {"hdr.version=1", 4u, 1u, 1u, "snapshot.version"},
      {"hdr.version=3", 4u, 1u, 3u, "snapshot.version"},
      {"hdr.zero=1", 5u, 1u, 1u, "snapshot.reserved"},
      {"hdr.header_len=65", 8u, 4u, 65u, "snapshot.length"},
      {"hdr.profile0", 12u, 1u, 0x53u, "snapshot.profile"},
      {"hdr.content_size", 36u, 4u, 1u, "snapshot.content"},
      {"hdr.content_crc", 40u, 4u, 0u, "snapshot.content"},
      {"hdr.advanced=2", 44u, 4u, 2u, "snapshot.facade"},
      {"hdr.advanced=0", 44u, 4u, 0u, "snapshot.facade"},
      {"hdr.last_audio=max", 48u, 4u, 0xFFFFFFFFu, "snapshot.facade"},
      {"hdr.last_delta=max", 52u, 8u, 0xFFFFFFFFFFFFFFFFull, "snapshot.facade"},
      {"hdr.payload_len=1", 60u, 4u, 1u, "snapshot.length"},
  };
  crc_init();
  snap_setup();
  /* the table CRC and the core's bitwise CRC agree, on the published vector and on a seed */
  if (fz_crc32c(kv, 9u) != 0xE3069283u || superfriendo_core_crc32c(kv, 9u) != 0xE3069283u ||
      fz_crc32c(g_seed_buf[1], SNAP_BYTES - 4u) != superfriendo_core_crc32c(g_seed_buf[1], SNAP_BYTES - 4u)) {
    printf("FUZZ-FAIL fuzz.corpus snap 0 0\n");
    return 1;
  }
  for (i = 0; i < 4; i++) {
    char nm[32];
    snprintf(nm, sizeof nm, "seed%d", i);
    bad += snap_expect(nm, g_seed_buf[i], SNAP_BYTES, "accepted");
  }
  w = (uint8_t *)malloc(SNAP_BYTES + 8u);
  memcpy(w, g_seed_buf[1], SNAP_BYTES);
  w[SNAP_HDR + 300u] ^= 1u; /* one WRAM byte, CRC stale */
  bad += snap_expect("wram-flip-stale-crc", w, SNAP_BYTES, "snapshot.crc");
  fix_crc(w, SNAP_BYTES);
  bad += snap_expect("wram-flip-fixed-crc", w, SNAP_BYTES, "accepted");
  memcpy(w, g_seed_buf[1], SNAP_BYTES);
  bad += snap_expect("truncated", w, SNAP_BYTES - 1u, "snapshot.length");
  w[SNAP_BYTES] = 0u;
  bad += snap_expect("extended", w, SNAP_BYTES + 1u, "snapshot.trailing");
  bad += snap_expect("empty", w, 0u, "snapshot.length");
  for (i = 0; i < (int)(sizeof F / sizeof F[0]); i++) {
    memcpy(w, g_seed_buf[1], SNAP_BYTES);
    put_le(w, SNAP_BYTES, F[i].off, F[i].width, F[i].value);
    fix_crc(w, SNAP_BYTES);
    bad += snap_expect(F[i].name, w, SNAP_BYTES, F[i].want);
  }
  free(w);
  for (i = 0; i < 4; i++) {
    printf("SEED snap%d clock=%" PRIu64 " frame_id=%" PRIu64 " dma_active=%" PRIu64 " v_on_mask=%u\n", i,
           get_le(g_seed_buf[i], SNAP_BYTES, SNAP_HDR + ZO_clock, 8u), get_le(g_seed_buf[i], SNAP_BYTES, SNAP_HDR + 131676u, 8u),
           get_le(g_seed_buf[i], SNAP_BYTES, SNAP_HDR + ZO_snes_dma_active, 4u),
           (unsigned)(g_seed_buf[i][SNAP_HDR + ZO_snes_dsp_v_on] | (g_seed_buf[i][SNAP_HDR + ZO_snes_dsp_v_on + 1u] << 1)));
  }
  if (bad != 0) {
    printf("FUZZ-FAIL fuzz.corpus snap 0 0\n");
    return 1;
  }
  printf("CORPUS-OK snap checks=%d\n", 4 + 5 + (int)(sizeof F / sizeof F[0]));
  return 0;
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
        /* a profile mutation is accepted by the parser: superfriendo-replay checks the profile afterwards */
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
    const char *id = t == T_REC ? run_rec(&r, idx)
                                : (t == T_HEADER ? run_header(&r, idx) : (t == T_FACADE ? run_facade(&r, idx) : run_snap(&r, idx)));
    alarm(0u);
    return id;
  }
}

int main(int argc, char **argv) {
  int t = -1, i, check_only = 0;
  uint64_t seed = 20261202u, iters = 1000u, only = UINT64_MAX, a = 0u, refused = 0u, idx, digest = FNV0;
  uint64_t sub_acc[2] = {0u, 0u};
  uint64_t inf_acc = 0u;
  uint64_t *first = NULL;
  uint64_t replay_n;
  const char *corpus = NULL;
  rng_t rv;
  const idrow *rows;
  if (argc < 2) {
    fprintf(stderr, "usage: superfriendo-fuzz rec|header|facade|snap [--seed N] [--iters N] [--corpus DIR] [--only-index I] [--selftest-allowlist-drop ID] [--content FILE] [--check-corpus]\n");
    return 2;
  }
  for (i = 0; i < 4; i++) {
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
      {
        size_t cap = 1u << 16, got;
        g_img = (uint8_t *)malloc(cap);
        while (g_img != NULL && (got = fread(g_img + g_imgn, 1u, cap - g_imgn, cf)) > 0u) {
          g_imgn += got;
          if (g_imgn == cap) {
            cap *= 2u;
            g_img = (uint8_t *)realloc(g_img, cap);
          }
        }
        if (g_img == NULL) return 2;
        g_content_n = g_imgn < sizeof g_content ? g_imgn : sizeof g_content;
        memcpy(g_content, g_img, g_content_n);
      }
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
  if (check_only) return t == T_SNAP ? check_snap() : check_corpus();
  signal(SIGALRM, on_alarm);
  signal(SIGABRT, on_abort);

  if (only != UINT64_MAX) {
    const char *id = run_input(t, seed, only);
    printf("ONLY %s seed=%" PRIu64 " index=%" PRIu64 " result=%s\n", T_NAME[t], seed, only, id ? id : "ACCEPT");
    return 0;
  }
  replay_n = iters < (t == T_SNAP ? 200u : 2000u) ? iters : (t == T_SNAP ? 200u : 2000u);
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
      if (t == T_HEADER && g_hdr_inferred) inf_acc++;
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
  if (t == T_SNAP) snap_finish();
  rows = ids_of(t);
  for (i = 0; rows[i].id != NULL; i++) {
    printf("REACH %s %s %" PRIu64 "\n", T_NAME[t], rows[i].id, g_reach[t][i]);
    if (rows[i].unreached != NULL) printf("UNREACHED %s %s %s\n", T_NAME[t], rows[i].id, rows[i].unreached);
  }
  printf("ACCEPTED %s %" PRIu64 "\n", T_NAME[t], a);
  if (t == T_HEADER) printf("ACCEPTED header/inferred %" PRIu64 "\n", inf_acc);
  if (t == T_FACADE) {
    printf("ACCEPTED facade/l0 %" PRIu64 "\n", sub_acc[0]);
    printf("ACCEPTED facade/s0 %" PRIu64 "\n", sub_acc[1]);
  }
  printf("FUZZ-OK %s seed=%" PRIu64 " iters=%" PRIu64 " accepted=%" PRIu64 " refused=%" PRIu64 " outcome_digest=%016" PRIx64 "\n",
         T_NAME[t], seed, iters, a, refused, digest);
  return 0;
}
