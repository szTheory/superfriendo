/*
 * snap_cases.h - S0 snapshot cases (plan 11-01; format xkq-save-v1, c/core/snap.inc). Included once by core_tests.c after
 * its helpers (CHECK, case_failf, load_s0_image, s0_run_partition). Expected values are hand-derived constants or come from
 * an independent reference written here; the core's own output is never the oracle. The guest is the generated
 * diag-s0-pass.sfc image (an original in-repo diagnostic); no third-party bytes.
 *
 * Hand-derived layout (re-derived from the macros in sys.h, not read from code output):
 *   XKQ_SYS_STATE_BYTES = 131072 (WRAM) + 8*8 (eight u64: seven clock words and probe_clock) + 80 (CPU) + 20*4 (twenty u32:
 *   flat_mode..pad7 is 16 plus the four probe words) = 131072 + 64 + 80 + 80 = 131296; the part before WRAM is 224 bytes.
 *   S0 extension: 4 + 48 + 48 + 288 (input) + 114688 (frame) + 48 + 65536 + 512 + 352 + 32 + 24 + 24 + 48 + 215460 = 397112.
 *   payload = 131296 + 397112 = 528408; header 64; trailer 4; snapshot = 64 + 528408 + 4 = 528476.
 */

#include "../../include/xkq/xkq.h"

#define SNAP_BYTES 528476u
#define SNAP_PAYLOAD_BYTES 528408u

/* Independent CRC-32C reference: table driven (the core is bitwise), reflected polynomial 0x82F63B78. */
static uint32_t snap_ref_crc32c(const uint8_t *bytes, uint32_t count) {
  static uint32_t table[256];
  static int ready;
  uint32_t crc = 0xFFFFFFFFu;
  uint32_t i;
  if (ready == 0) {
    uint32_t n;
    for (n = 0u; n < 256u; n++) {
      uint32_t c = n;
      uint32_t k;
      for (k = 0u; k < 8u; k++) c = (c & 1u) != 0u ? (0x82F63B78u ^ (c >> 1)) : (c >> 1);
      table[n] = c;
    }
    ready = 1;
  }
  for (i = 0u; i < count; i++) crc = table[(crc ^ bytes[i]) & 0xFFu] ^ (crc >> 8);
  return crc ^ 0xFFFFFFFFu;
}

static uint32_t snap_u32(const uint8_t *p, uint32_t at) {
  return (uint32_t)p[at] | ((uint32_t)p[at + 1u] << 8) | ((uint32_t)p[at + 2u] << 16) | ((uint32_t)p[at + 3u] << 24);
}

/* Case snap.crc32c-vector: the published check value of CRC-32C is 0xE3069283 for the ASCII bytes "123456789" (the
 * standard Castagnoli vector, independent of this repository); the CRC of zero bytes is 0 (initial all ones, final xor all
 * ones); 32 zero bytes give 0x8A9136AA (the iSCSI RFC 3720 vector). Negative control: one flipped bit changes the value. */
static void case_snap_crc32c_vector(void) {
  static const uint8_t digits[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  uint8_t zeros[32];
  uint8_t flipped[9];
  uint32_t i;
  for (i = 0u; i < 32u; i++) zeros[i] = 0u;
  CHECK(xkq_core_crc32c(digits, 9u) == 0xE3069283u);
  CHECK(xkq_core_crc32c(digits, 0u) == 0u);
  CHECK(xkq_core_crc32c(zeros, 32u) == 0x8A9136AAu);
  CHECK(snap_ref_crc32c(digits, 9u) == 0xE3069283u);
  for (i = 0u; i < 9u; i++) flipped[i] = digits[i];
  flipped[4] ^= 1u;
  CHECK(xkq_core_crc32c(flipped, 9u) != 0xE3069283u);
}

static void *snap_alloc(void *ctx, uint32_t bytes) {
  (void)ctx;
  return malloc((size_t)bytes);
}

static void snap_free(void *ctx, void *ptr, uint32_t bytes) {
  (void)ctx;
  (void)bytes;
  free(ptr);
}

/* Case snap.roundtrip-tracer (tracer through registry, core, facade and header): chunk count written down BEFORE running:
 * 100 chunks of 1364 master clocks (one line each) = at most 136400 clocks (an advance that completes a frame returns early); where that falls relative to a frame boundary is not
 * claimed here (the capture-point cases of plan 11-01 pin mid-frame, DMA and queued points). Facade machine A (seed 1) advances
 * 100 chunks; xkq_snapshot gives 528476 bytes starting 58 4B 51 53 01 00 00 00 and ending with the CRC-32C of everything
 * before the trailer (checked against the independent table-driven reference). Machine B (a different seed, so power-on
 * state differs) loads the same content and restores: progress equals A's last progress, B's snapshot equals A's byte for
 * byte, and after 3 further chunks on both the snapshots and the audio chunks are still equal. Negative control: a snapshot
 * with one payload bit flipped is refused with snapshot.crc and leaves B's snapshot unchanged. */
static void case_snap_roundtrip_tracer(void) {
  xkq_allocator alloc;
  xkq_machine *a = NULL;
  xkq_machine *b = NULL;
  xkq_progress pa;
  xkq_progress pb;
  xkq_progress pr;
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  uint8_t *snap_a = (uint8_t *)malloc(SNAP_BYTES);
  uint8_t *snap_b = (uint8_t *)malloc(SNAP_BYTES);
  uint8_t *snap_c = (uint8_t *)malloc(SNAP_BYTES);
  uint8_t audio_a[4u * 8192u];
  uint8_t audio_b[4u * 8192u];
  xkq_audio_desc da;
  xkq_audio_desc db;
  const char *refusal = NULL;
  uint32_t needed = 0u;
  uint32_t i;
  alloc.ctx = NULL;
  alloc.alloc = snap_alloc;
  alloc.free = snap_free;
  CHECK(snap_a != NULL && snap_b != NULL && snap_c != NULL && image_bytes == XKQ_SNES_ROM_MIN_BYTES);
  CHECK(xkq_create("s0-ntsc-lorom", &alloc, &a, &refusal) == XKQ_OK);
  CHECK(xkq_create("s0-ntsc-lorom", &alloc, &b, &refusal) == XKQ_OK);
  CHECK(xkq_load(a, image, image_bytes, 1u, &refusal) == XKQ_OK);
  CHECK(xkq_load(b, image, image_bytes, 0xFEEDFACECAFEBEEFull, &refusal) == XKQ_OK);
  memset(&pa, 0, sizeof pa);
  for (i = 0u; i < 100u; i++) CHECK(xkq_advance(a, 1364u, &pa) == XKQ_OK);
  CHECK(pa.ticks > 0u);
  /* size query, then the real snapshot */
  CHECK(xkq_snapshot(a, NULL, 0u, &needed) == XKQ_OK && needed == SNAP_BYTES);
  needed = 0u;
  CHECK(xkq_snapshot(a, snap_a, SNAP_BYTES, &needed) == XKQ_OK && needed == SNAP_BYTES);
  CHECK(snap_a[0] == 0x58u && snap_a[1] == 0x4Bu && snap_a[2] == 0x51u && snap_a[3] == 0x53u);
  CHECK(snap_a[4] == 0x01u && snap_a[5] == 0u && snap_a[6] == 0u && snap_a[7] == 0u);
  CHECK(snap_u32(snap_a, 8u) == 64u && snap_u32(snap_a, 60u) == SNAP_PAYLOAD_BYTES);
  CHECK(snap_u32(snap_a, SNAP_BYTES - 4u) == snap_ref_crc32c(snap_a, SNAP_BYTES - 4u));
  /* restore into B */
  memset(&pr, 0, sizeof pr);
  CHECK(xkq_restore(b, snap_a, SNAP_BYTES, &refusal, &pr) == XKQ_OK && refusal == NULL);
  CHECK(pr.ticks == pa.ticks && pr.frames == pa.frames && pr.events_applied == pa.events_applied &&
        pr.audio_samples_total == pa.audio_samples_total && pr.time_consumed == pa.time_consumed &&
        pr.latch_xor == 0u && pr.scratch_lo == 0u && pr.scratch_hi == 0u);
  CHECK(xkq_snapshot(b, snap_b, SNAP_BYTES, &needed) == XKQ_OK);
  CHECK(memcmp(snap_a, snap_b, SNAP_BYTES) == 0);
  /* negative control: a flipped payload bit is refused and changes nothing */
  memcpy(snap_c, snap_a, SNAP_BYTES);
  snap_c[64u + 131296u + 5000u] ^= 0x10u;
  refusal = NULL;
  memset(&pr, 0xAB, sizeof pr);
  CHECK(xkq_restore(b, snap_c, SNAP_BYTES, &refusal, &pr) == XKQ_UNSUPPORTED);
  CHECK(refusal != NULL && strcmp(refusal, "snapshot.crc") == 0 && pr.ticks == 0xABABABABABABABABull);
  CHECK(xkq_snapshot(b, snap_c, SNAP_BYTES, &needed) == XKQ_OK && memcmp(snap_a, snap_c, SNAP_BYTES) == 0);
  /* three further chunks on both give equal progress, snapshots and audio */
  for (i = 0u; i < 3u; i++) {
    CHECK(xkq_advance(a, 1364u, &pa) == XKQ_OK && xkq_advance(b, 1364u, &pb) == XKQ_OK);
    CHECK(pa.ticks == pb.ticks && pa.frames == pb.frames && pa.audio_samples_total == pb.audio_samples_total &&
          pa.time_consumed == pb.time_consumed);
    CHECK(xkq_read_audio(a, &da, audio_a, sizeof audio_a, &needed) == XKQ_OK);
    CHECK(xkq_read_audio(b, &db, audio_b, sizeof audio_b, &needed) == XKQ_OK);
    CHECK(da.samples == db.samples && memcmp(audio_a, audio_b, 4u * da.samples) == 0);
  }
  CHECK(xkq_snapshot(a, snap_a, SNAP_BYTES, &needed) == XKQ_OK && xkq_snapshot(b, snap_b, SNAP_BYTES, &needed) == XKQ_OK);
  CHECK(memcmp(snap_a, snap_b, SNAP_BYTES) == 0);
  CHECK(xkq_destroy(&a) == XKQ_OK && xkq_destroy(&b) == XKQ_OK);
  free(snap_a);
  free(snap_b);
  free(snap_c);
  free(image);
}
