/* vecjson.c - strict parser of the CPU vector lines (plan 02-04). Grammar and limits: vecjson.h. */
#include "vecjson.h"

#include <string.h>

#define V_SYNTAX "vec.syntax"
#define V_KEY "vec.key-order"
#define V_RANGE "vec.range"
#define V_NUMBER "vec.number"
#define V_STRING "vec.string"
#define V_PINS "vec.pins"
#define V_NULL "vec.null-misplaced"
#define V_LIMIT_LINE "vec.limit-line"
#define V_LIMIT_RAM "vec.limit-ram"
#define V_LIMIT_CYCLES "vec.limit-cycles"
#define V_TRAILING "vec.trailing"

typedef struct cur {
  const uint8_t *b;
  size_t n;
  size_t i;
} cur;

#define FAIL(c, id)                 \
  do {                              \
    *col = (c)->i + 1u;             \
    return (id);                    \
  } while (0)

static void skip_sp(cur *c) {
  while (c->i < c->n && c->b[c->i] == ' ') c->i++;
}

/* One byte `ch` after optional spaces. */
static const char *want(cur *c, uint8_t ch, size_t *col, const char *id) {
  skip_sp(c);
  if (c->i >= c->n || c->b[c->i] != ch) FAIL(c, id);
  c->i++;
  return NULL;
}

/* A literal key `"name"` then ':'. */
static const char *key(cur *c, const char *name, size_t *col) {
  size_t k = strlen(name);
  skip_sp(c);
  if (c->i + k + 2u > c->n || c->b[c->i] != '"' || memcmp(c->b + c->i + 1u, name, k) != 0 ||
      c->b[c->i + 1u + k] != '"')
    FAIL(c, V_KEY);
  c->i += k + 2u;
  return want(c, ':', col, V_SYNTAX);
}

/* Unsigned canonical decimal, at most `max`. */
static const char *num(cur *c, uint64_t max, uint64_t *out, size_t *col) {
  uint64_t v = 0u;
  size_t start;
  skip_sp(c);
  start = c->i;
  while (c->i < c->n && c->b[c->i] >= '0' && c->b[c->i] <= '9') {
    if (c->i - start >= 10u) FAIL(c, V_NUMBER);
    v = v * 10u + (uint64_t)(c->b[c->i] - '0');
    c->i++;
  }
  if (c->i == start) FAIL(c, V_NUMBER);
  if (c->i - start > 1u && c->b[start] == '0') {
    c->i = start;
    FAIL(c, V_NUMBER);
  }
  if (v > max) {
    c->i = start;
    FAIL(c, V_RANGE);
  }
  *out = v;
  return NULL;
}

static int at_null(cur *c) {
  skip_sp(c);
  return c->i + 4u <= c->n && memcmp(c->b + c->i, "null", 4u) == 0;
}

static const char *named_num(cur *c, const char *name, uint64_t max, uint32_t *out, size_t *col, int comma) {
  uint64_t v = 0u;
  const char *r = key(c, name, col);
  if (r != NULL) return r;
  r = num(c, max, &v, col);
  if (r != NULL) return r;
  *out = (uint32_t)v;
  if (comma) return want(c, ',', col, V_SYNTAX);
  return NULL;
}

static const char *parse_state(cur *c, vec_state *st, size_t *col) {
  const char *r;
  uint64_t a;
  uint64_t v;
  r = want(c, '{', col, V_SYNTAX);
  if (r != NULL) return r;
  if ((r = named_num(c, "pc", 65535u, &st->pc, col, 1)) != NULL) return r;
  if ((r = named_num(c, "s", 65535u, &st->s, col, 1)) != NULL) return r;
  if ((r = named_num(c, "p", 255u, &st->p, col, 1)) != NULL) return r;
  if ((r = named_num(c, "a", 65535u, &st->a, col, 1)) != NULL) return r;
  if ((r = named_num(c, "x", 65535u, &st->x, col, 1)) != NULL) return r;
  if ((r = named_num(c, "y", 65535u, &st->y, col, 1)) != NULL) return r;
  if ((r = named_num(c, "dbr", 255u, &st->dbr, col, 1)) != NULL) return r;
  if ((r = named_num(c, "d", 65535u, &st->d, col, 1)) != NULL) return r;
  if ((r = named_num(c, "pbr", 255u, &st->pbr, col, 1)) != NULL) return r;
  if ((r = named_num(c, "e", 1u, &st->e, col, 1)) != NULL) return r;
  if ((r = key(c, "ram", col)) != NULL) return r;
  if ((r = want(c, '[', col, V_SYNTAX)) != NULL) return r;
  st->ram_count = 0u;
  skip_sp(c);
  if (c->i < c->n && c->b[c->i] == ']') {
    c->i++;
  } else {
    for (;;) {
      if (st->ram_count >= VEC_MAX_RAM) FAIL(c, V_LIMIT_RAM);
      if ((r = want(c, '[', col, V_SYNTAX)) != NULL) return r;
      if ((r = num(c, 0xFFFFFFu, &a, col)) != NULL) return r;
      if ((r = want(c, ',', col, V_SYNTAX)) != NULL) return r;
      if ((r = num(c, 255u, &v, col)) != NULL) return r;
      if ((r = want(c, ']', col, V_SYNTAX)) != NULL) return r;
      st->ram_addr[st->ram_count] = (uint32_t)a;
      st->ram_val[st->ram_count] = (uint8_t)v;
      st->ram_count++;
      skip_sp(c);
      if (c->i < c->n && c->b[c->i] == ',') {
        c->i++;
        continue;
      }
      if ((r = want(c, ']', col, V_SYNTAX)) != NULL) return r;
      break;
    }
  }
  return want(c, '}', col, V_SYNTAX);
}

/* The 8-character pin string of a cycle into pin byte bits (see vecjson.h). */
static const char *parse_pins(cur *c, uint16_t *out, size_t *col) {
  static const char letters[8] = {'d', 'p', 'v', 0, 'e', 'm', 'x', 'l'};
  uint32_t bits = 0u;
  uint32_t k;
  skip_sp(c);
  if (c->i + 10u > c->n || c->b[c->i] != '"' || c->b[c->i + 9u] != '"') FAIL(c, V_PINS);
  for (k = 0u; k < 8u; k++) {
    uint8_t ch = c->b[c->i + 1u + k];
    if (k == 3u) {
      if (ch == 'w') bits |= 8u;
      else if (ch == '-') bits |= VEC_PINS_NORW;
      else if (ch != 'r') {
        c->i += 1u + k;
        FAIL(c, V_PINS);
      }
    } else if (ch == (uint8_t)letters[k]) {
      bits |= 1u << k;
    } else if (ch != '-') {
      c->i += 1u + k;
      FAIL(c, V_PINS);
    }
  }
  c->i += 10u;
  *out = (uint16_t)bits;
  return NULL;
}

static const char *parse_cycles(cur *c, vec_test *t, size_t *col) {
  const char *r;
  uint64_t v;
  t->cycle_count = 0u;
  if ((r = want(c, '[', col, V_SYNTAX)) != NULL) return r;
  skip_sp(c);
  if (c->i < c->n && c->b[c->i] == ']') {
    c->i++;
    return NULL;
  }
  for (;;) {
    vec_cycle *y;
    if (t->cycle_count >= VEC_MAX_CYCLES) FAIL(c, V_LIMIT_CYCLES);
    y = &t->cycles[t->cycle_count];
    if ((r = want(c, '[', col, V_SYNTAX)) != NULL) return r;
    if (at_null(c)) {
      c->i += 4u;
      y->addr = VEC_NULL_ADDR;
    } else {
      if ((r = num(c, 0xFFFFFFu, &v, col)) != NULL) return r;
      y->addr = (uint32_t)v;
    }
    if ((r = want(c, ',', col, V_SYNTAX)) != NULL) return r;
    if (at_null(c)) {
      c->i += 4u;
      y->value = (int16_t)VEC_NULL_VALUE;
    } else {
      if ((r = num(c, 255u, &v, col)) != NULL) return r;
      y->value = (int16_t)v;
    }
    if ((r = want(c, ',', col, V_SYNTAX)) != NULL) return r;
    if (at_null(c)) FAIL(c, V_NULL);
    if ((r = parse_pins(c, &y->pins, col)) != NULL) return r;
    if ((r = want(c, ']', col, V_SYNTAX)) != NULL) return r;
    t->cycle_count++;
    skip_sp(c);
    if (c->i < c->n && c->b[c->i] == ',') {
      c->i++;
      continue;
    }
    return want(c, ']', col, V_SYNTAX);
  }
}

static const char *parse_name(cur *c, char *dst, size_t *col) {
  size_t k = 0u;
  skip_sp(c);
  if (c->i >= c->n || c->b[c->i] != '"') FAIL(c, V_STRING);
  c->i++;
  while (c->i < c->n && c->b[c->i] != '"') {
    uint8_t ch = c->b[c->i];
    if (ch < 0x20u || ch > 0x7Eu || ch == '\\' || k >= VEC_NAME_MAX) FAIL(c, V_STRING);
    dst[k++] = (char)ch;
    c->i++;
  }
  if (c->i >= c->n) FAIL(c, V_STRING);
  c->i++;
  dst[k] = '\0';
  return NULL;
}

const char *vec_parse_line(const uint8_t *buf, size_t len, vec_test *out, size_t *col) {
  cur c;
  const char *r;
  c.b = buf;
  c.n = len;
  c.i = 0u;
  *col = 1u;
  if (len > VEC_MAX_LINE) {
    *col = VEC_MAX_LINE + 1u;
    return V_LIMIT_LINE;
  }
  memset(out->name, 0, sizeof out->name);
  if (c.i < c.n && c.b[c.i] == '[') c.i++;
  if ((r = want(&c, '{', col, V_SYNTAX)) != NULL) return r;
  if ((r = key(&c, "name", col)) != NULL) return r;
  if ((r = parse_name(&c, out->name, col)) != NULL) return r;
  if ((r = want(&c, ',', col, V_SYNTAX)) != NULL) return r;
  if ((r = key(&c, "initial", col)) != NULL) return r;
  if ((r = parse_state(&c, &out->initial, col)) != NULL) return r;
  if ((r = want(&c, ',', col, V_SYNTAX)) != NULL) return r;
  if ((r = key(&c, "final", col)) != NULL) return r;
  if ((r = parse_state(&c, &out->final, col)) != NULL) return r;
  if ((r = want(&c, ',', col, V_SYNTAX)) != NULL) return r;
  if ((r = key(&c, "cycles", col)) != NULL) return r;
  if ((r = parse_cycles(&c, out, col)) != NULL) return r;
  if ((r = want(&c, '}', col, V_SYNTAX)) != NULL) return r;
  if (c.i < c.n && (c.b[c.i] == ',' || c.b[c.i] == ']')) c.i++;
  if (c.i != c.n) {
    *col = c.i + 1u;
    return V_TRAILING;
  }
  *col = c.i + 1u;
  return NULL;
}
