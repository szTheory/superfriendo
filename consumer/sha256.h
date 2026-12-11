/*
 * sha256.h - the one SHA-256 helper of the harness (plan 01-06, D-19, D-20).
 *
 * Written from FIPS 180-4 for this repository; no code is copied from another project. It is
 * used for content identity and for the three per-stream repeatability digests. SHA-256 here is
 * an integrity / repeatability tool, not a security control. The helper is proven at startup
 * against vectors produced by an independent tool (fixtures/sha256.vectors, sha256_selftest).
 *
 * Digests are computed only here and in the consumer, never in the core (the core cannot grade
 * itself). Numbers that enter a digest are serialized field by field, little-endian (D-37b).
 */
#ifndef SUPERFRIENDO_SHA256_H
#define SUPERFRIENDO_SHA256_H

#include <stddef.h>
#include <stdint.h>

typedef struct sha256_ctx {
  uint32_t h[8];
  uint8_t block[64];
  uint32_t fill;   /* bytes currently held in block, 0..63 */
  uint64_t length; /* total message bytes so far */
} sha256_ctx;

void sha256_init(sha256_ctx *c);
void sha256_update(sha256_ctx *c, const uint8_t *data, size_t len);
void sha256_final(sha256_ctx *c, uint8_t out[32]); /* c is not reusable afterwards */
void sha256_oneshot(const uint8_t *data, size_t len, uint8_t out[32]);

/* Digest input helpers: explicit little-endian serialization. */
void sha256_update_u32le(sha256_ctx *c, uint32_t v);
void sha256_update_u64le(sha256_ctx *c, uint64_t v);

/* Lowercase hex, 64 characters plus a terminating NUL. */
void sha256_hex(const uint8_t digest[32], char out[65]);

/*
 * Check the vectors in a file (grammar in fixtures/sha256.vectors).
 * Returns 0 when every vector matches, 1 when at least one digest differs (`bad_line` is the
 * 1-based line of the first mismatch), 2 when the file is unreadable, empty of vectors or
 * malformed (`bad_line` is 0 for an unreadable file).
 */
int sha256_selftest(const char *path, unsigned *bad_line, unsigned *vectors_checked);

#endif /* SUPERFRIENDO_SHA256_H */
