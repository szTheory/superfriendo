/* consumer/trace_diff.c - superfriendo-trace-diff, the first-divergence tool for superfriendo-trace-v0 files (plan 11-07, DBG-01).
 *
 *   superfriendo-trace-diff A.trace B.trace        first differing step and column of two traces (docs/runner.md "Trace mode")
 *   superfriendo-trace-diff --bytes A.xkqs B.xkqs  first differing byte of two snapshot files, named through state_layout.h
 *
 * Results on stdout, one per run: SAME, DIVERGE (exit 1) or REFUSED: ID (exit 2). It compares text; it does not explain a
 * difference. A step is one superfriendo_advance(1) call, so a step number names a call, not an instruction.
 *
 * Bounds: no allocation. A trace line is read byte by byte into a fixed buffer of TD_LINE_LIMIT bytes; a longer line, a NUL
 * byte or a last line without LF is REFUSED trace.syntax. A record list holds at most TD_RECORDS_MAX records. Snapshot mode
 * reads each file whole into a fixed TD_BYTES_CAP buffer (the S0 snapshot is 528476 bytes); a larger file is bytes.size.
 * Only libc and the section table of state_layout.h are used. Hostile input is meant to produce a REFUSED id, never a crash:
 * every split is bounded, every field is checked by charset and length before it is compared or decoded, and no number is
 * parsed from a text field except the fixed-width hex words of a record.
 *
 * Refusal ids: trace.open, trace.version, trace.columns, trace.syntax, bytes.open, bytes.size, bytes.layout. */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "state_layout.h"

#define TD_LINE_LIMIT 8192u
#define TD_COLUMNS 11u
#define TD_RECORDS_MAX 32u
#define TD_IDENTITY_FIELDS 7u
#define TD_BYTES_CAP 1048576u
#define TD_HEADER_BYTES 64u
#define TD_PAYLOAD_BYTES 528408u
#define TD_TRAILER_BYTES 4u

_Static_assert(TD_HEADER_BYTES + TD_PAYLOAD_BYTES + TD_TRAILER_BYTES == 528476u,
               "snapshot size: 64 header + 528408 payload + 4 trailer");

static const char k_version[] = "superfriendo-trace-v0";
static const char k_column_line[] = "step\tclock\tkind\tticks\tevents\tframes\trecords\tovf\tchunk\tstate_sha256\trec";
static const char *const k_columns[TD_COLUMNS] = {"step", "clock", "kind", "ticks", "events", "frames",
                                                  "records", "ovf", "chunk", "state_sha256", "rec"};
static const char *const k_identity[TD_IDENTITY_FIELDS] = {"content_sha256", "recording_sha256", "profile", "chunk",
                                                           "lookahead", "cap", "hash_every"};
static const char *const k_footer[4] = {"steps", "chunks", "ovf_steps", "ticks"};

typedef struct td_file {
  FILE *fp;
  const char *name;
  uint64_t line;
} td_file;

/* One parsed bus record: text pieces for the variable-width hex fields, decoded words for the packed ones. */
typedef struct td_rec {
  const char *t_start;
  size_t t_start_len;
  uint32_t w0;
  uint32_t w1;
  const char *cost;
  size_t cost_len;
  const char *stall;
  size_t stall_len;
} td_rec;

static int td_refuse(const char *id, const char *file, uint64_t line, const char *why) {
  printf("REFUSED: %s\n", id);
  fprintf(stderr, "superfriendo-trace-diff: %s line %" PRIu64 ": %s\n", file, line, why);
  return 2;
}

static int td_same(uint64_t n) {
  printf("SAME lines=%" PRIu64 "\n", n);
  return 0;
}

static int td_report(uint64_t step, const char *clock, const char *field, const char *a, const char *b) {
  printf("DIVERGE step=%" PRIu64 " clock=%s field=%s a=%s b=%s\n", step, clock, field, a, b);
  return 1;
}

static int td_is_digit(char c) { return c >= '0' && c <= '9'; }
static int td_is_hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }
static uint32_t td_hexval(char c) {
  if (c >= '0' && c <= '9') return (uint32_t)(c - '0');
  if (c >= 'a' && c <= 'f') return (uint32_t)(c - 'a') + 10u;
  if (c >= 'A' && c <= 'F') return (uint32_t)(c - 'A') + 10u;
  return 0u;
}

/* A non-empty run of characters from a class, at most max long: the whole string. */
static int td_all(const char *s, size_t min, size_t max, int (*cls)(char)) {
  size_t n = strlen(s);
  size_t i;
  if (n < min || n > max) return 0;
  for (i = 0u; i < n; i++) {
    if (!cls(s[i])) return 0;
  }
  return 1;
}

/* Read one LF-terminated line into buf (TD_LINE_LIMIT + 1 bytes), without the LF. 1 = line, 0 = end of file,
 * -1 = too long, a NUL byte, or a last line without LF. */
static int td_read_line(td_file *f, char *buf) {
  size_t n = 0u;
  int c;
  while ((c = getc(f->fp)) != EOF) {
    if (c == '\n') {
      buf[n] = '\0';
      f->line += 1u;
      return 1;
    }
    if (c == '\0' || n >= TD_LINE_LIMIT) return -1;
    buf[n++] = (char)c;
  }
  return n == 0u ? 0 : -1;
}

/* Split at TAB into at most max fields (in place). The return value is the field count, or max + 1 when there are more. */
static size_t td_split(char *line, char **f, size_t max) {
  size_t n = 0u;
  f[n++] = line;
  for (; *line != '\0'; line++) {
    if (*line == '\t') {
      *line = '\0';
      if (n >= max) return max + 1u;
      f[n++] = line + 1;
    }
  }
  return n;
}

/* Parse one record at p: t_start:w0:w1:cost:stall in lowercase hex (t_start 1-16 digits, w0 and w1 exactly 8, cost and stall
 * 1-8). On success *next is the byte after the record (a comma or the NUL) and 1 is returned. */
static int td_parse_rec(const char *p, td_rec *r, const char **next) {
  size_t n;
  size_t i;
  for (n = 0u; td_is_hex(p[n]); n++) {
  }
  if (n < 1u || n > 16u || p[n] != ':') return 0;
  r->t_start = p;
  r->t_start_len = n;
  p += n + 1u;
  for (i = 0u; i < 2u; i++) {
    uint32_t v = 0u;
    for (n = 0u; td_is_hex(p[n]); n++) {
      if (n < 8u) v = (v << 4) | td_hexval(p[n]);
    }
    if (n != 8u || p[n] != ':') return 0;
    if (i == 0u) r->w0 = v;
    else r->w1 = v;
    p += n + 1u;
  }
  for (n = 0u; td_is_hex(p[n]); n++) {
  }
  if (n < 1u || n > 8u || p[n] != ':') return 0;
  r->cost = p;
  r->cost_len = n;
  p += n + 1u;
  for (n = 0u; td_is_hex(p[n]); n++) {
  }
  if (n < 1u || n > 8u || (p[n] != ',' && p[n] != '\0')) return 0;
  r->stall = p;
  r->stall_len = n;
  *next = p + n;
  return 1;
}

/* Count the records of a rec column: "-" is none. Returns -1 when the list is malformed or longer than TD_RECORDS_MAX. */
static int td_rec_count(const char *s) {
  int n = 0;
  td_rec r;
  const char *next;
  if (strcmp(s, "-") == 0) return 0;
  for (;;) {
    if (n >= (int)TD_RECORDS_MAX || !td_parse_rec(s, &r, &next)) return -1;
    n += 1;
    if (*next == '\0') return n;
    s = next + 1;
  }
}

/* Why a step line is malformed (NULL when it is well formed). f holds n fields. */
static const char *td_check_step(char **f, size_t n) {
  size_t i;
  if (n != TD_COLUMNS) return "column count";
  for (i = 0u; i < 7u; i++) {
    if (i == 2u) continue;
    if (!td_all(f[i], 1u, 20u, td_is_digit)) return "decimal column";
  }
  if (strcmp(f[2], "idle") != 0 && strcmp(f[2], "cpu") != 0 && strcmp(f[2], "dma") != 0 && strcmp(f[2], "mixed") != 0)
    return "kind";
  if (strcmp(f[7], "0") != 0 && strcmp(f[7], "1") != 0) return "ovf column";
  if (strcmp(f[8], "-") != 0 && !td_all(f[8], 1u, 20u, td_is_digit)) return "chunk column";
  if (strcmp(f[9], "-") != 0 && !(strlen(f[9]) == 64u && td_all(f[9], 64u, 64u, td_is_hex))) return "state_sha256 column";
  if (td_rec_count(f[10]) < 0) return "rec column";
  return NULL;
}

/* Why a footer line is malformed: end, steps=, chunks=, ovf_steps=, ticks= with decimal values. */
static const char *td_check_footer(char **f, size_t n) {
  size_t i;
  if (n != 5u) return "footer column count";
  for (i = 0u; i < 4u; i++) {
    size_t kn = strlen(k_footer[i]);
    if (strncmp(f[i + 1u], k_footer[i], kn) != 0 || f[i + 1u][kn] != '=' ||
        !td_all(f[i + 1u] + kn + 1u, 1u, 20u, td_is_digit))
      return "footer field";
  }
  return NULL;
}

/* Compare the records of two well formed rec columns. 1 = a divergence was printed. */
static int td_diff_rec(const char *pa, const char *pb, uint64_t step, const char *clock) {
  int na = td_rec_count(pa);
  int nb = td_rec_count(pb);
  int i;
  char fld[40];
  char va[40];
  char vb[40];
  if (na != nb) {
    snprintf(va, sizeof va, "%d", na);
    snprintf(vb, sizeof vb, "%d", nb);
    return td_report(step, clock, "rec.count", va, vb);
  }
  for (i = 0; i < na; i++) {
    td_rec ra;
    td_rec rb;
    const char *sub = NULL;
    const char *next;
    if (!td_parse_rec(pa, &ra, &next)) return 0;
    pa = next + (*next == ',' ? 1 : 0);
    if (!td_parse_rec(pb, &rb, &next)) return 0;
    pb = next + (*next == ',' ? 1 : 0);
    va[0] = '\0';
    vb[0] = '\0';
    if (ra.t_start_len != rb.t_start_len || memcmp(ra.t_start, rb.t_start, ra.t_start_len) != 0) {
      sub = "t_start";
      snprintf(va, sizeof va, "%.*s", (int)ra.t_start_len, ra.t_start);
      snprintf(vb, sizeof vb, "%.*s", (int)rb.t_start_len, rb.t_start);
    } else if ((ra.w0 & 0xFFFFFFu) != (rb.w0 & 0xFFFFFFu)) {
      sub = "addr";
      snprintf(va, sizeof va, "%06" PRIx32, ra.w0 & 0xFFFFFFu);
      snprintf(vb, sizeof vb, "%06" PRIx32, rb.w0 & 0xFFFFFFu);
    } else if ((ra.w0 >> 24) != (rb.w0 >> 24)) {
      sub = "pin";
      snprintf(va, sizeof va, "%02" PRIx32, ra.w0 >> 24);
      snprintf(vb, sizeof vb, "%02" PRIx32, rb.w0 >> 24);
    } else if ((ra.w1 & 0xFFu) != (rb.w1 & 0xFFu)) {
      sub = "value";
      snprintf(va, sizeof va, "%02" PRIx32, ra.w1 & 0xFFu);
      snprintf(vb, sizeof vb, "%02" PRIx32, rb.w1 & 0xFFu);
    } else if (((ra.w1 >> 8) & 1u) != ((rb.w1 >> 8) & 1u)) {
      sub = "has_value";
      snprintf(va, sizeof va, "%" PRIu32, (ra.w1 >> 8) & 1u);
      snprintf(vb, sizeof vb, "%" PRIu32, (rb.w1 >> 8) & 1u);
    } else if (((ra.w1 >> 9) & 0x7Fu) != ((rb.w1 >> 9) & 0x7Fu)) {
      sub = "w1_other";
      snprintf(va, sizeof va, "%02" PRIx32, (ra.w1 >> 9) & 0x7Fu);
      snprintf(vb, sizeof vb, "%02" PRIx32, (rb.w1 >> 9) & 0x7Fu);
    } else if (((ra.w1 >> 16) & 0xFFu) != ((rb.w1 >> 16) & 0xFFu)) {
      sub = "driven";
      snprintf(va, sizeof va, "%02" PRIx32, (ra.w1 >> 16) & 0xFFu);
      snprintf(vb, sizeof vb, "%02" PRIx32, (rb.w1 >> 16) & 0xFFu);
    } else if ((ra.w1 >> 24) != (rb.w1 >> 24)) {
      sub = "latch";
      snprintf(va, sizeof va, "%02" PRIx32, ra.w1 >> 24);
      snprintf(vb, sizeof vb, "%02" PRIx32, rb.w1 >> 24);
    } else if (ra.cost_len != rb.cost_len || memcmp(ra.cost, rb.cost, ra.cost_len) != 0) {
      sub = "cost";
      snprintf(va, sizeof va, "%.*s", (int)ra.cost_len, ra.cost);
      snprintf(vb, sizeof vb, "%.*s", (int)rb.cost_len, rb.cost);
    } else if (ra.stall_len != rb.stall_len || memcmp(ra.stall, rb.stall, ra.stall_len) != 0) {
      sub = "stall";
      snprintf(va, sizeof va, "%.*s", (int)ra.stall_len, ra.stall);
      snprintf(vb, sizeof vb, "%.*s", (int)rb.stall_len, rb.stall);
    }
    if (sub != NULL) {
      snprintf(fld, sizeof fld, "rec[%u].%s", (unsigned)i, sub);
      return td_report(step, clock, fld, va, vb);
    }
  }
  return 0;
}

/* Compare two well formed step lines: columns in order, the first differing one is reported, then the records. */
static int td_cmp_step(char **fa, char **fb, uint64_t step) {
  unsigned col;
  for (col = 0u; col < 10u; col++) {
    if (strcmp(fa[col], fb[col]) != 0) return td_report(step, fa[1], k_columns[col], fa[col], fb[col]);
  }
  return td_diff_rec(fa[10], fb[10], step, fa[1]);
}

/* Compare two well formed footers key by key. 1 = a divergence was printed. */
static int td_cmp_footer(char **fa, char **fb, uint64_t step) {
  unsigned i;
  for (i = 1u; i < 5u; i++) {
    if (strcmp(fa[i], fb[i]) != 0) {
      char fld[40];
      size_t kn = strlen(k_footer[i - 1u]) + 1u;
      snprintf(fld, sizeof fld, "footer.%s", k_footer[i - 1u]);
      return td_report(step, "-", fld, fa[i] + kn, fb[i] + kn);
    }
  }
  return 0;
}

/* One side has no step here. A side is "present" (a step line), "footer" or "eof" (nothing more). */
static int td_report_eof(uint64_t step, int ka, int kb, char **fa, char **fb) {
  static const char *const what[3] = {"eof", "present", "footer"};
  const char *clock = ka == 1 ? fa[1] : (kb == 1 ? fb[1] : "-");
  return td_report(step, clock, "eof", what[ka], what[kb]);
}

static int td_version_ok(int r, const char *line) { return r == 1 && strcmp(line, k_version) == 0; }

/* Identity line: seven key=value fields in the documented order, values of safe characters. */
static int td_identity_ok(char **f, size_t n) {
  size_t i;
  if (n != TD_IDENTITY_FIELDS) return 0;
  for (i = 0u; i < TD_IDENTITY_FIELDS; i++) {
    size_t kn = strlen(k_identity[i]);
    size_t j;
    size_t vn;
    if (strncmp(f[i], k_identity[i], kn) != 0 || f[i][kn] != '=') return 0;
    vn = strlen(f[i] + kn + 1u);
    if (vn < 1u || vn > 128u) return 0;
    for (j = 0u; j < vn; j++) {
      char c = f[i][kn + 1u + j];
      if (!(td_is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '.' || c == '-'))
        return 0;
    }
  }
  return 1;
}

/* Read the next line of a trace: kind 0 = end of file, 1 = step line, 2 = footer. Returns 0, or 2 after a refusal. */
static int td_next(td_file *f, char *buf, char **fld, int *kind, int *footer_seen) {
  int r = td_read_line(f, buf);
  size_t n;
  const char *why;
  if (*footer_seen != 0) {
    if (r != 0) return td_refuse("trace.syntax", f->name, f->line, "a line after the footer");
    *kind = 0;
    return 0;
  }
  if (r < 0) return td_refuse("trace.syntax", f->name, f->line + 1u, "line too long, NUL byte or no line feed");
  if (r == 0) {
    *kind = 0;
    return 0;
  }
  n = td_split(buf, fld, TD_COLUMNS);
  if (strcmp(fld[0], "end") == 0) {
    why = td_check_footer(fld, n);
    *kind = 2;
    *footer_seen = 1;
  } else {
    why = td_check_step(fld, n);
    *kind = 1;
  }
  if (why != NULL) return td_refuse("trace.syntax", f->name, f->line, why);
  return 0;
}

static int td_traces(const char *pa, const char *pb) {
  static char la[TD_LINE_LIMIT + 1u];
  static char lb[TD_LINE_LIMIT + 1u];
  char *fa[TD_COLUMNS + 1u];
  char *fb[TD_COLUMNS + 1u];
  td_file a = {NULL, pa, 0u};
  td_file b = {NULL, pb, 0u};
  uint64_t idx = 0u;
  size_t i;
  size_t na;
  size_t nb;
  int sa = 0;
  int sb = 0;
  int rc;
  a.fp = fopen(pa, "rb");
  if (a.fp == NULL) return td_refuse("trace.open", pa, 0u, "cannot open");
  b.fp = fopen(pb, "rb");
  if (b.fp == NULL) return td_refuse("trace.open", pb, 0u, "cannot open");
  if (!td_version_ok(td_read_line(&a, la), la)) return td_refuse("trace.version", pa, 1u, "not superfriendo-trace-v0");
  if (!td_version_ok(td_read_line(&b, lb), lb)) return td_refuse("trace.version", pb, 1u, "not superfriendo-trace-v0");
  if (td_read_line(&a, la) != 1) return td_refuse("trace.syntax", pa, 2u, "identity line");
  na = td_split(la, fa, TD_IDENTITY_FIELDS);
  if (!td_identity_ok(fa, na)) return td_refuse("trace.syntax", pa, 2u, "identity line");
  if (td_read_line(&b, lb) != 1) return td_refuse("trace.syntax", pb, 2u, "identity line");
  nb = td_split(lb, fb, TD_IDENTITY_FIELDS);
  if (!td_identity_ok(fb, nb)) return td_refuse("trace.syntax", pb, 2u, "identity line");
  for (i = 0u; i < TD_IDENTITY_FIELDS; i++) {
    if (strcmp(fa[i], fb[i]) != 0) printf("NOTE identity %s differs\n", k_identity[i]);
  }
  if (td_read_line(&a, la) != 1 || strcmp(la, k_column_line) != 0) return td_refuse("trace.columns", pa, 3u, "column header");
  if (td_read_line(&b, lb) != 1 || strcmp(lb, k_column_line) != 0) return td_refuse("trace.columns", pb, 3u, "column header");
  for (;;) {
    int ka = 0;
    int kb = 0;
    rc = td_next(&a, la, fa, &ka, &sa);
    if (rc != 0) return rc;
    rc = td_next(&b, lb, fb, &kb, &sb);
    if (rc != 0) return rc;
    if (ka == 1 && kb == 1) {
      if (td_cmp_step(fa, fb, idx) != 0) return 1;
      idx += 1u;
      continue;
    }
    if (ka == 0 && kb == 0) return td_same(idx);
    if (ka == 2 && kb == 2) {
      int diff = td_cmp_footer(fa, fb, idx);
      int k2 = 0;
      rc = td_next(&a, la, fa, &k2, &sa); /* nothing may follow the footer: a refusal outranks a footer difference */
      if (rc != 0) return rc;
      rc = td_next(&b, lb, fb, &k2, &sb);
      if (rc != 0) return rc;
      return diff != 0 ? 1 : td_same(idx);
    }
    return td_report_eof(idx, ka, kb, fa, fb);
  }
}

/* ---- snapshot bytes ---- */

static uint8_t g_bytes_a[TD_BYTES_CAP + 1u];
static uint8_t g_bytes_b[TD_BYTES_CAP + 1u];

/* The section table must be contiguous from 0 and sum to the payload length; a wrong table is a refusal, not a guess. */
static int td_layout_ok(void) {
  uint32_t at = 0u;
  uint32_t i;
  for (i = 0u; i < SUPERFRIENDO_STATE_SECTION_COUNT; i++) {
    if (k_superfriendo_state_sections[i].offset != at) return 0;
    at += k_superfriendo_state_sections[i].length;
  }
  return at == TD_PAYLOAD_BYTES;
}

static int td_load(const char *path, uint8_t *buf, size_t *len) {
  FILE *fp = fopen(path, "rb");
  size_t n;
  if (fp == NULL) return td_refuse("bytes.open", path, 0u, "cannot open");
  n = fread(buf, 1u, TD_BYTES_CAP + 1u, fp);
  if (ferror(fp) != 0) {
    fclose(fp);
    return td_refuse("bytes.open", path, 0u, "read error");
  }
  fclose(fp);
  if (n > TD_BYTES_CAP) return td_refuse("bytes.size", path, 0u, "larger than the documented cap");
  *len = n;
  return 0;
}

/* The section of a file offset: header (64 bytes), the payload sections of the table, trailer (4 bytes). */
static void td_map(size_t o, const char **name, uint32_t *within) {
  uint32_t i;
  if (o < TD_HEADER_BYTES) {
    *name = "header";
    *within = (uint32_t)o;
    return;
  }
  if (o - TD_HEADER_BYTES < TD_PAYLOAD_BYTES) {
    uint32_t p = (uint32_t)(o - TD_HEADER_BYTES);
    for (i = 0u; i < SUPERFRIENDO_STATE_SECTION_COUNT; i++) {
      if (p >= k_superfriendo_state_sections[i].offset && p < k_superfriendo_state_sections[i].offset + k_superfriendo_state_sections[i].length) {
        *name = k_superfriendo_state_sections[i].name;
        *within = p - k_superfriendo_state_sections[i].offset;
        return;
      }
    }
  } else if (o - TD_HEADER_BYTES - TD_PAYLOAD_BYTES < TD_TRAILER_BYTES) {
    *name = "trailer";
    *within = (uint32_t)(o - TD_HEADER_BYTES - TD_PAYLOAD_BYTES);
    return;
  }
  *name = "unmapped";
  *within = (uint32_t)(o - (TD_HEADER_BYTES + TD_PAYLOAD_BYTES + TD_TRAILER_BYTES));
}

static int td_bytes(const char *pa, const char *pb) {
  size_t la = 0u;
  size_t lb = 0u;
  size_t n;
  size_t o;
  int rc;
  if (!td_layout_ok()) return td_refuse("bytes.layout", "consumer/state_layout.h", 0u, "section table is not contiguous or does not sum to 528408");
  rc = td_load(pa, g_bytes_a, &la);
  if (rc != 0) return rc;
  rc = td_load(pb, g_bytes_b, &lb);
  if (rc != 0) return rc;
  if (la != lb) {
    printf("DIVERGE field=length a=%zu b=%zu\n", la, lb);
    return 1;
  }
  n = la;
  for (o = 0u; o < n; o++) {
    if (g_bytes_a[o] != g_bytes_b[o]) {
      const char *name = "unmapped";
      uint32_t within = 0u;
      td_map(o, &name, &within);
      printf("DIVERGE offset=%zu section=%s field=byte+%" PRIu32 " a=%02x b=%02x\n", o, name, within,
             (unsigned)g_bytes_a[o], (unsigned)g_bytes_b[o]);
      return 1;
    }
  }
  printf("SAME bytes=%zu\n", n);
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 3) return td_traces(argv[1], argv[2]);
  if (argc == 4 && strcmp(argv[1], "--bytes") == 0) return td_bytes(argv[2], argv[3]);
  fprintf(stderr, "usage: superfriendo-trace-diff A.trace B.trace | superfriendo-trace-diff --bytes A.xkqs B.xkqs\n");
  return 2;
}
