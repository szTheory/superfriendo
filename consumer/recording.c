/*
 * recording.c - strict-refusal parser for XKQR 1 input recordings (plan 01-05, D-18, RUN-02).
 * Harness side only: nothing in c/core or c/facade includes or links this file.
 * See recording.h for the grammar. One mutation of a good recording yields exactly one id.
 *
 * Profile units are checked by superfriendo-replay after parsing: diag-l0 uses `tick`, S0 uses `master-clock`.
 * `end` is an exclusive requested horizon, not a promise that an atomic S0 instruction stops there.
 * Check order: file size, CR (crlf), line 1 (magic, version), stray bytes, header lines one
 * at a time (unknown key, duplicate, value shape), the `---` separator (missing keys, key
 * order), then events one at a time (shape, port, hex case, time order, after end, limit).
 */
#include "recording.h"
#include "sha256.h"

#include <string.h>

#define R_MAGIC "recording.magic"
#define R_VERSION "recording.version"
#define R_CRLF "recording.crlf"
#define R_KEY_UNKNOWN "recording.key-unknown"
#define R_KEY_DUPLICATE "recording.key-duplicate"
#define R_KEY_ORDER "recording.key-order"
#define R_KEY_MISSING "recording.key-missing"
#define R_HEX_CASE "recording.hex-case"
#define R_SEED "recording.seed"
#define R_TIME_ORDER "recording.time-order"
#define R_AFTER_END "recording.after-end"
#define R_CONTENT_HASH "recording.content-hash"
#define R_CONTENT_SIZE "recording.content-size"
#define R_LIMIT "recording.limit"
#define R_TRAILING "recording.trailing"
#define R_SYNTAX "recording.syntax"
#define R_PORT "recording.port"

enum { KEY_PROFILE, KEY_TIME_UNIT, KEY_SHA, KEY_SIZE, KEY_SEED, KEY_END, KEY_COUNT };

static const char *const KEY_NAME[KEY_COUNT] = {"profile",      "time_unit", "content_sha256",
                                                "content_size", "seed",      "end"};

typedef struct cursor {
  const uint8_t *buf;
  size_t len;
  size_t pos;
} cursor;

/* Next line. Returns 1 for an LF-terminated line, -1 for an unterminated final fragment, 0 at
 * end of input. `*over` is set when the line is longer than REC_MAX_LINE. */
static int next_line(cursor *c, const uint8_t **ls, size_t *ll, int *over) {
  size_t i = c->pos;
  if (c->pos >= c->len) return 0;
  while (i < c->len && c->buf[i] != '\n') i++;
  *ls = c->buf + c->pos;
  *ll = i - c->pos;
  *over = *ll > REC_MAX_LINE;
  if (i < c->len) {
    c->pos = i + 1u;
    return 1;
  }
  c->pos = c->len;
  return -1;
}

static int is_digit(uint8_t ch) { return ch >= '0' && ch <= '9'; }

/* Canonical decimal u64: digits only, no sign, no leading zero except "0", no overflow. */
static int parse_dec(const uint8_t *s, size_t n, uint64_t *out) {
  uint64_t v = 0u;
  size_t i;
  if (n == 0u || n > 20u) return 0;
  if (n > 1u && s[0] == '0') return 0;
  for (i = 0u; i < n; i++) {
    uint64_t d;
    if (!is_digit(s[i])) return 0;
    d = (uint64_t)(s[i] - '0');
    if (v > (UINT64_MAX - d) / 10u) return 0;
    v = v * 10u + d;
  }
  *out = v;
  return 1;
}

/* Hex digits of an exact width. Returns 0 ok, 1 bad length or non-hex, 2 uppercase hex. */
static int parse_hex(const uint8_t *s, size_t n, size_t want, uint8_t *nibbles) {
  size_t i;
  int upper = 0;
  if (n != want) return 1;
  for (i = 0u; i < n; i++) {
    uint8_t ch = s[i];
    if (ch >= '0' && ch <= '9') {
      nibbles[i] = (uint8_t)(ch - '0');
    } else if (ch >= 'a' && ch <= 'f') {
      nibbles[i] = (uint8_t)(ch - 'a' + 10);
    } else if (ch >= 'A' && ch <= 'F') {
      nibbles[i] = (uint8_t)(ch - 'A' + 10);
      upper = 1;
    } else {
      return 1;
    }
  }
  return upper ? 2 : 0;
}

static int line_is(const uint8_t *ls, size_t ll, const char *lit) {
  size_t n = strlen(lit);
  return ll == n && memcmp(ls, lit, n) == 0;
}

static int has_prefix(const uint8_t *ls, size_t ll, const char *lit) {
  size_t n = strlen(lit);
  return ll >= n && memcmp(ls, lit, n) == 0;
}

static const char *header_value(rec_recording *out, int key, const uint8_t *v, size_t n) {
  uint8_t nib[64];
  uint64_t u = 0u;
  size_t i;
  int h;
  switch (key) {
    case KEY_PROFILE:
      if (n < 1u || n > 32u) return R_SYNTAX;
      for (i = 0u; i < n; i++) {
        if (!((v[i] >= 'a' && v[i] <= 'z') || is_digit(v[i]) || v[i] == '-')) return R_SYNTAX;
      }
      memcpy(out->profile, v, n);
      return NULL;
    case KEY_TIME_UNIT:
      if (n < 1u || n > 16u) return R_SYNTAX;
      for (i = 0u; i < n; i++) {
        if (!((v[i] >= 'a' && v[i] <= 'z') || v[i] == '_' || v[i] == '-')) return R_SYNTAX;
      }
      memcpy(out->time_unit, v, n);
      return NULL;
    case KEY_SHA:
      h = parse_hex(v, n, 64u, nib);
      if (h == 1) return R_CONTENT_HASH;
      if (h == 2) return R_HEX_CASE;
      for (i = 0u; i < 32u; i++) out->content_sha256[i] = (uint8_t)((nib[2u * i] << 4) | nib[2u * i + 1u]);
      return NULL;
    case KEY_SIZE:
      if (!parse_dec(v, n, &u) || u > 0xFFFFFFFFull) return R_CONTENT_SIZE;
      out->content_size = (uint32_t)u;
      return NULL;
    case KEY_SEED:
      h = parse_hex(v, n, 16u, nib);
      if (h == 1) return R_SEED;
      if (h == 2) return R_HEX_CASE;
      for (i = 0u; i < 16u; i++) out->seed = (out->seed << 4) | nib[i];
      return NULL;
    default: /* KEY_END */
      if (!parse_dec(v, n, &u)) return R_SYNTAX;
      if (u < 1u || u > REC_MAX_END) return R_LIMIT; /* a run needs at least one unit */
      out->end = u;
      return NULL;
  }
}

/* One event line: "at=DEC port=DEC state=HHHH", exactly, single spaces. */
static const char *parse_event(const uint8_t *ls, size_t ll, rec_event *ev) {
  size_t i = 3u; /* past "at=" */
  size_t s;
  uint64_t at = 0u;
  uint64_t port = 0u;
  uint8_t nib[4];
  int h;
  s = i;
  while (i < ll && ls[i] != ' ') i++;
  if (!parse_dec(ls + s, i - s, &at)) return R_SYNTAX;
  if (!has_prefix(ls + i, ll - i, " port=")) return R_SYNTAX;
  i += 6u;
  s = i;
  while (i < ll && ls[i] != ' ') i++;
  if (!parse_dec(ls + s, i - s, &port)) return R_SYNTAX;
  if (!has_prefix(ls + i, ll - i, " state=")) return R_SYNTAX;
  i += 7u;
  h = parse_hex(ls + i, ll - i, 4u, nib);
  if (h == 1) return R_SYNTAX;
  if (port != 0u) return R_PORT; /* diag-l0 has one port */
  if (h == 2) return R_HEX_CASE;
  ev->at = at;
  ev->port = 0u;
  ev->state = ((uint32_t)nib[0] << 12) | ((uint32_t)nib[1] << 8) | ((uint32_t)nib[2] << 4) | nib[3];
  return NULL;
}

const char *rec_parse(const uint8_t *buf, size_t len, rec_recording *out) {
  cursor c;
  const uint8_t *ls = NULL;
  size_t ll = 0u;
  size_t i;
  int over = 0;
  int rc;
  int seen[KEY_COUNT] = {0, 0, 0, 0, 0, 0};
  int order[KEY_COUNT] = {0, 0, 0, 0, 0, 0};
  int nkeys = 0;
  const char *err;

  memset(out, 0, sizeof *out);
  if (buf == NULL || len > REC_MAX_FILE) return R_LIMIT;
  for (i = 0u; i < len; i++) {
    if (buf[i] == '\r') return R_CRLF;
  }
  c.buf = buf;
  c.len = len;
  c.pos = 0u;

  /* line 1: the magic line and its version */
  rc = next_line(&c, &ls, &ll, &over);
  if (rc == 0) return R_MAGIC;
  if (!line_is(ls, ll, "XKQR 1")) {
    if (has_prefix(ls, ll, "XKQR ") && ll > 5u) {
      int digits = 1;
      for (i = 5u; i < ll; i++) {
        if (!is_digit(ls[i])) digits = 0;
      }
      if (digits) return R_VERSION;
    }
    return R_MAGIC;
  }
  if (rc < 0) return R_SYNTAX; /* a file that ends inside line 1 */
  for (i = 0u; i < len; i++) {
    if (buf[i] != '\n' && (buf[i] < 0x20 || buf[i] > 0x7e)) return R_SYNTAX;
  }

  /* header */
  for (;;) {
    size_t eq;
    int k;
    rc = next_line(&c, &ls, &ll, &over);
    if (rc == 0 || rc < 0) return R_SYNTAX; /* no `---` before the end of the file */
    if (over) return R_LIMIT;
    if (line_is(ls, ll, "---")) break;
    for (eq = 0u; eq < ll && ls[eq] != '='; eq++) {
    }
    if (eq == ll) return R_SYNTAX;
    for (k = 0; k < KEY_COUNT; k++) {
      if (strlen(KEY_NAME[k]) == eq && memcmp(KEY_NAME[k], ls, eq) == 0) break;
    }
    if (k == KEY_COUNT) return R_KEY_UNKNOWN;
    if (seen[k]) return R_KEY_DUPLICATE;
    seen[k] = 1;
    order[nkeys++] = k;
    err = header_value(out, k, ls + eq + 1u, ll - eq - 1u);
    if (err != NULL) return err;
  }
  if (nkeys < KEY_COUNT) return R_KEY_MISSING;
  for (i = 0u; i < (size_t)KEY_COUNT; i++) {
    if (order[i] != (int)i) return R_KEY_ORDER;
  }

  /* events */
  for (;;) {
    rec_event ev;
    rc = next_line(&c, &ls, &ll, &over);
    if (rc == 0) break;
    if (rc < 0) return R_TRAILING; /* final line without its LF */
    if (over) return R_LIMIT;
    if (!has_prefix(ls, ll, "at=")) return R_TRAILING;
    if (out->event_count >= REC_MAX_EVENTS) return R_LIMIT;
    err = parse_event(ls, ll, &ev);
    if (err != NULL) return err;
    if (out->event_count > 0u && ev.at <= out->events[out->event_count - 1u].at) return R_TIME_ORDER;
    if (ev.at >= out->end) return R_AFTER_END; /* `end` is exclusive even if instruction progress can overshoot it */
    out->events[out->event_count++] = ev;
  }
  return NULL;
}

const char *rec_check_content(const rec_recording *r, const uint8_t *bytes, size_t size) {
  uint8_t digest[32];
  if (size != (size_t)r->content_size) return R_CONTENT_SIZE;
  rec_sha256(bytes, size, digest);
  if (memcmp(digest, r->content_sha256, 32u) != 0) return R_CONTENT_HASH;
  return NULL;
}

/* One SHA-256 helper for the whole harness (plan 01-06, D-20): consumer/sha256.c. */
void rec_sha256(const uint8_t *data, size_t len, uint8_t out[32]) { sha256_oneshot(data, len, out); }
