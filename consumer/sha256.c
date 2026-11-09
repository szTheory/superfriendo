/*
 * sha256.c - SHA-256 per FIPS 180-4, section 5 (padding), 6.2 (compression) and 4.1.2 (functions).
 * Written for this repository from the standard; see sha256.h. Plain C17 with libc.
 */
#include "sha256.h"

#include <stdio.h>
#include <string.h>

static const uint32_t K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

static const uint32_t H0[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                               0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};

static uint32_t rotr(uint32_t x, unsigned n) { return (x >> n) | (x << (32u - n)); }

/* One 512-bit block: message schedule (6.2.2 step 1) then 64 rounds (steps 2-4). */
static void compress(uint32_t h[8], const uint8_t b[64]) {
  uint32_t w[64];
  uint32_t v[8];
  unsigned i;
  for (i = 0u; i < 16u; i++) {
    w[i] = ((uint32_t)b[4u * i] << 24) | ((uint32_t)b[4u * i + 1u] << 16) |
           ((uint32_t)b[4u * i + 2u] << 8) | (uint32_t)b[4u * i + 3u];
  }
  for (i = 16u; i < 64u; i++) {
    uint32_t a = w[i - 15u];
    uint32_t z = w[i - 2u];
    uint32_t sig0 = rotr(a, 7u) ^ rotr(a, 18u) ^ (a >> 3);
    uint32_t sig1 = rotr(z, 17u) ^ rotr(z, 19u) ^ (z >> 10);
    w[i] = sig1 + w[i - 7u] + sig0 + w[i - 16u];
  }
  for (i = 0u; i < 8u; i++) v[i] = h[i];
  for (i = 0u; i < 64u; i++) {
    uint32_t e = v[4];
    uint32_t a = v[0];
    uint32_t big1 = rotr(e, 6u) ^ rotr(e, 11u) ^ rotr(e, 25u);
    uint32_t big0 = rotr(a, 2u) ^ rotr(a, 13u) ^ rotr(a, 22u);
    uint32_t ch = (e & v[5]) ^ ((~e) & v[6]);
    uint32_t maj = (a & v[1]) ^ (a & v[2]) ^ (v[1] & v[2]);
    uint32_t t1 = v[7] + big1 + ch + K[i] + w[i];
    uint32_t t2 = big0 + maj;
    v[7] = v[6];
    v[6] = v[5];
    v[5] = v[4];
    v[4] = v[3] + t1;
    v[3] = v[2];
    v[2] = v[1];
    v[1] = v[0];
    v[0] = t1 + t2;
  }
  for (i = 0u; i < 8u; i++) h[i] += v[i];
}

void sha256_init(sha256_ctx *c) {
  memcpy(c->h, H0, sizeof c->h);
  memset(c->block, 0, sizeof c->block);
  c->fill = 0u;
  c->length = 0u;
}

void sha256_update(sha256_ctx *c, const uint8_t *data, size_t len) {
  c->length += (uint64_t)len;
  while (len > 0u) {
    size_t room = 64u - (size_t)c->fill;
    size_t take = len < room ? len : room;
    memcpy(c->block + c->fill, data, take);
    c->fill += (uint32_t)take;
    data += take;
    len -= take;
    if (c->fill == 64u) {
      compress(c->h, c->block);
      c->fill = 0u;
    }
  }
}

void sha256_final(sha256_ctx *c, uint8_t out[32]) {
  uint64_t bits = c->length * 8u; /* message length in bits, modulo 2^64 as the standard allows */
  uint8_t pad = 0x80u;
  uint8_t zero = 0u;
  uint8_t len_be[8];
  unsigned i;
  for (i = 0u; i < 8u; i++) len_be[i] = (uint8_t)(bits >> (56u - 8u * i)); /* big-endian bit count */
  sha256_update(c, &pad, 1u);
  while (c->fill != 56u) sha256_update(c, &zero, 1u);
  sha256_update(c, len_be, 8u); /* completes the final block */
  for (i = 0u; i < 8u; i++) {
    out[4u * i] = (uint8_t)(c->h[i] >> 24);
    out[4u * i + 1u] = (uint8_t)(c->h[i] >> 16);
    out[4u * i + 2u] = (uint8_t)(c->h[i] >> 8);
    out[4u * i + 3u] = (uint8_t)c->h[i];
  }
}

void sha256_oneshot(const uint8_t *data, size_t len, uint8_t out[32]) {
  sha256_ctx c;
  sha256_init(&c);
  sha256_update(&c, data, len);
  sha256_final(&c, out);
}

void sha256_update_u32le(sha256_ctx *c, uint32_t v) {
  uint8_t b[4];
  unsigned i;
  for (i = 0u; i < 4u; i++) b[i] = (uint8_t)(v >> (8u * i));
  sha256_update(c, b, sizeof b);
}

void sha256_update_u64le(sha256_ctx *c, uint64_t v) {
  uint8_t b[8];
  unsigned i;
  for (i = 0u; i < 8u; i++) b[i] = (uint8_t)(v >> (8u * i));
  sha256_update(c, b, sizeof b);
}

void sha256_hex(const uint8_t digest[32], char out[65]) {
  static const char hex[] = "0123456789abcdef";
  unsigned i;
  for (i = 0u; i < 32u; i++) {
    out[2u * i] = hex[digest[i] >> 4];
    out[2u * i + 1u] = hex[digest[i] & 15u];
  }
  out[64] = '\0';
}

/* ---- startup self-test against fixtures/sha256.vectors ---- */

#define VECTORS_MAX_BYTES 65536u
#define REP_MAX 1000000u

/* Digest the message named by `spec` (empty | str:TEXT | rep:CHAR:COUNT). Returns 0 or -1 if malformed. */
static int digest_spec(const char *spec, size_t spec_len, uint8_t out[32]) {
  sha256_ctx c;
  sha256_init(&c);
  if (spec_len == 5u && memcmp(spec, "empty", 5u) == 0) {
    /* nothing */
  } else if (spec_len > 4u && memcmp(spec, "str:", 4u) == 0) {
    sha256_update(&c, (const uint8_t *)spec + 4, spec_len - 4u);
  } else if (spec_len > 6u && memcmp(spec, "rep:", 4u) == 0 && spec[5] == ':') {
    uint8_t ch = (uint8_t)spec[4];
    unsigned long count = 0ul;
    size_t i;
    uint8_t chunk[64];
    for (i = 6u; i < spec_len; i++) {
      if (spec[i] < '0' || spec[i] > '9') return -1;
      count = count * 10ul + (unsigned long)(spec[i] - '0');
      if (count > REP_MAX) return -1;
    }
    memset(chunk, ch, sizeof chunk);
    while (count >= 64ul) {
      sha256_update(&c, chunk, 64u);
      count -= 64ul;
    }
    if (count > 0ul) sha256_update(&c, chunk, (size_t)count);
  } else {
    return -1;
  }
  sha256_final(&c, out);
  return 0;
}

int sha256_selftest(const char *path, unsigned *bad_line, unsigned *vectors_checked) {
  static char text[VECTORS_MAX_BYTES + 1u];
  FILE *fp;
  size_t n;
  size_t pos = 0u;
  unsigned line_no = 0u;
  unsigned checked = 0u;
  int mismatch = 0;
  unsigned first_bad = 0u;

  *bad_line = 0u;
  *vectors_checked = 0u;
  fp = fopen(path, "rb");
  if (fp == NULL) return 2;
  n = fread(text, 1u, VECTORS_MAX_BYTES + 1u, fp);
  fclose(fp);
  if (n > VECTORS_MAX_BYTES) return 2;
  text[n] = '\0';

  while (pos < n) {
    size_t end = pos;
    char *line = text + pos;
    size_t len;
    char actual[65];
    uint8_t digest[32];
    unsigned i;
    while (end < n && text[end] != '\n') end++;
    text[end] = '\0';
    len = end - pos;
    pos = end + 1u;
    line_no += 1u;
    if (len == 0u || line[0] == '#') continue;
    if (len < 66u || line[64] != ' ') {
      *bad_line = line_no;
      return 2;
    }
    for (i = 0u; i < 64u; i++) {
      if (!((line[i] >= '0' && line[i] <= '9') || (line[i] >= 'a' && line[i] <= 'f'))) {
        *bad_line = line_no;
        return 2;
      }
    }
    if (digest_spec(line + 65, len - 65u, digest) != 0) {
      *bad_line = line_no;
      return 2;
    }
    sha256_hex(digest, actual);
    checked += 1u;
    if (memcmp(actual, line, 64u) != 0 && !mismatch) {
      mismatch = 1;
      first_bad = line_no;
    }
  }
  *vectors_checked = checked;
  if (checked == 0u) return 2;
  if (mismatch) {
    *bad_line = first_bad;
    return 1;
  }
  return 0;
}
