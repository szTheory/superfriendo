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
#include "state_layout.h"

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

/* ---- Task 2 helpers ---- */

/* A fresh S0 machine on the generated pass image (the image is returned so the caller frees both). */
static xkq_core_snes *snap_new_machine(uint64_t seed, uint8_t **image_out) {
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  xkq_core_snes *snes = (xkq_core_snes *)calloc(1u, sizeof(*snes));
  const char *refusal;
  CHECK(snes != NULL && image_bytes == XKQ_SNES_ROM_MIN_BYTES);
  refusal = xkq_core_snes_power_on(snes, seed, image, image_bytes);
  if (refusal != (const char *)0) case_failf("snapshot machine refused: %s", refusal);
  *image_out = image;
  return snes;
}

static void snap_write_payload(const xkq_core_sys *s, uint8_t *dst) {
  CHECK(xkq_core_sys_write_state(s, dst, XKQ_SNES_STATE_BYTES) == XKQ_SNES_STATE_BYTES);
}

/* One chunk: run to clock + chunk (frame yields continue to the target, as the runner does). */
static void snap_chunk(xkq_core_sys *s, uint32_t chunk) {
  s0_run_request(s, s->clock + (uint64_t)chunk);
  CHECK(s->fault == XKQ_FAULT_NONE);
}

/* Writes the snapshot of `snes` (facade scalars 1, 533, 1364) into a fresh SNAP_BYTES buffer. */
static uint8_t *snap_take(const xkq_core_snes *snes) {
  uint8_t *buf = (uint8_t *)malloc(SNAP_BYTES);
  const char *why = NULL;
  CHECK(buf != NULL);
  CHECK(xkq_core_snes_snapshot_write(snes, 1u, 533u, 1364u, buf, SNAP_BYTES, &why) == SNAP_BYTES);
  return buf;
}

static void snap_recrc(uint8_t *buf) {
  uint32_t crc = snap_ref_crc32c(buf, SNAP_BYTES - 4u);
  buf[SNAP_BYTES - 4u] = (uint8_t)crc;
  buf[SNAP_BYTES - 3u] = (uint8_t)(crc >> 8);
  buf[SNAP_BYTES - 2u] = (uint8_t)(crc >> 16);
  buf[SNAP_BYTES - 1u] = (uint8_t)(crc >> 24);
}

static const char *snap_restore_core(xkq_core_snes *dst, const uint8_t *buf) {
  uint32_t adv = 0xDEADu;
  uint32_t aud = 0xBEEFu;
  uint64_t delta = 0xFEEDu;
  return xkq_core_snes_snapshot_restore(dst, buf, SNAP_BYTES, &adv, &aud, &delta);
}

/* Case snap.write-read-write: a machine after one frame plus 100 clocks (the target the partition cases use: 1364 * 262 -
 * phase0 + 100), advanced with 4093-clock chunks, is written, read into a second machine with a DIFFERENT power-on seed and
 * written again: the 528408 bytes are identical. pad0 = 0 and pad0 = 4 (the sampled I bit; only these two values are
 * valid) both round trip, as does a capture on a chunk that just completed a frame (pending_frame 1 against a destination
 * holding 0); pad0 = 1 is refused as snapshot.field and leaves the destination state byte-identical. Negative
 * control: flipping bit 7 of one VRAM byte of the payload changes exactly that one byte of the re-serialization. */
static void case_snap_write_read_write(void) {
  uint8_t *image_a;
  uint8_t *image_b;
  xkq_core_snes *a = snap_new_machine(0x0123456789ABCDEFull, &image_a);
  xkq_core_snes *b = snap_new_machine(0x5A5A5A5A12345678ull, &image_b);
  uint8_t *p1 = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint8_t *p2 = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint8_t *p3 = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint32_t i;
  uint32_t first_diff = 0u;
  uint32_t diffs = 0u;
  uint32_t pad0_values[2] = {0u, 4u};
  CHECK(p1 != NULL && p2 != NULL && p3 != NULL);
  s0_run_partition(&a->state, (uint64_t)1364u * 262u - a->state.phase0 + 100u, 4093u);
  CHECK(a->state.fault == XKQ_FAULT_NONE && a->state.snes_frame_id == 1u);
  for (i = 0u; i < 2u; i++) {
    const char *refusal;
    a->state.pad0 = pad0_values[i];
    snap_write_payload(&a->state, p1);
    refusal = xkq_core_sys_read_state(&b->state, p1, XKQ_SNES_STATE_BYTES);
    CHECK(refusal == NULL && b->state.pad0 == pad0_values[i]);
    snap_write_payload(&b->state, p2);
    CHECK(memcmp(p1, p2, XKQ_SNES_STATE_BYTES) == 0);
  }
  /* a capture on a chunk that just completed a frame: snes_pending_frame is 1 there (zeroed at the start of every run call,
   * set by the frame boundary), while the freshly powered destination holds 0, so a restore that forgets it is visible */
  {
    uint32_t guard = 0u;
    do {
      /* one run call per request, like xkq_advance: a call that completes a frame returns at the boundary */
      CHECK(xkq_core_sys_run(&a->state, a->state.clock + 4093u) == XKQ_RUN_TARGET);
      guard += 1u;
    } while (a->state.snes_pending_frame == 0u && guard < 200u);
    CHECK(a->state.snes_pending_frame == 1u && a->state.snes_frame_id == 2u && b->state.snes_pending_frame == 0u);
    a->state.pad0 = 4u;
    snap_write_payload(&a->state, p1);
    CHECK(xkq_core_sys_read_state(&b->state, p1, XKQ_SNES_STATE_BYTES) == NULL && b->state.snes_pending_frame == 1u);
    snap_write_payload(&b->state, p2);
    CHECK(memcmp(p1, p2, XKQ_SNES_STATE_BYTES) == 0);
  }
  /* pad0 = 1 refused, destination unchanged */
  a->state.pad0 = 1u;
  snap_write_payload(&a->state, p1);
  snap_write_payload(&b->state, p2);
  CHECK(strcmp(xkq_core_sys_read_state(&b->state, p1, XKQ_SNES_STATE_BYTES), "snapshot.field") == 0);
  snap_write_payload(&b->state, p3);
  CHECK(memcmp(p2, p3, XKQ_SNES_STATE_BYTES) == 0);
  a->state.pad0 = 0u;
  /* negative control: the read really copies (a changed VRAM byte shows up, and only it) */
  snap_write_payload(&a->state, p1);
  p1[246420u + 7u] ^= 0x80u; /* vram section offset 246420 (state_layout.h), byte 7 */
  CHECK(xkq_core_sys_read_state(&b->state, p1, XKQ_SNES_STATE_BYTES) == NULL);
  snap_write_payload(&b->state, p3);
  snap_write_payload(&a->state, p2);
  for (i = 0u; i < XKQ_SNES_STATE_BYTES; i++) {
    if (p2[i] != p3[i]) {
      if (diffs == 0u) first_diff = i;
      diffs += 1u;
    }
  }
  CHECK(diffs == 1u && first_diff == 246420u + 7u);
  CHECK(memcmp(p1, p3, XKQ_SNES_STATE_BYTES) == 0);
  free(p1);
  free(p2);
  free(p3);
  free(a);
  free(b);
  free(image_a);
  free(image_b);
}

/* Case snap.restore-used-machine: destination B has run (seed 0x77, 50000 clocks), then every excluded field is dirtied
 * through the state struct: trace ring record 5, trace_count 777, trace_mark 3, trace_fold 0x1234, trace_overflow 1,
 * snes_line_obj_color[3] = 9, snes_line_obj_prio[4] = 2, sync_policy 1, snes_ppu_math_pad[0] = 5, snes_apu_pad[2] = 7,
 * snes_reserved0 = 1, snes_reserved = 2. After restoring a snapshot of A each excluded field holds its xkq_core_sys_init
 * value, listed by hand from sys.c: trace records all zero, trace_count 0, trace_mark 0, trace_fold = the FNV-1a 64-bit
 * offset basis 0xcbf29ce484222325 (the standard constant), trace_overflow 0, sync_policy 0, both line scratch arrays
 * zero, math_pad 0, apu_pad zero, reserved words zero. A never-dirtied machine C restored from the same snapshot and B then
 * run 3 chunks of 1364 clocks give equal state bytes after every chunk and equal trace_count and trace_fold. Negative
 * control: before the restore the dirtied values are really there (the assertions would pass vacuously otherwise). */
static void case_snap_restore_used_machine(void) {
  uint8_t *image_a;
  uint8_t *image_b;
  uint8_t *image_c;
  xkq_core_snes *a = snap_new_machine(0x0123456789ABCDEFull, &image_a);
  xkq_core_snes *b = snap_new_machine(0x77ull, &image_b);
  xkq_core_snes *c = snap_new_machine(0x99ull, &image_c);
  uint8_t *snap;
  uint8_t *sb = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint8_t *sc = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint32_t i;
  CHECK(sb != NULL && sc != NULL);
  s0_run_partition(&a->state, 120000u, 4093u);
  snap = snap_take(a);
  s0_run_partition(&b->state, 50000u, 4093u);
  b->state.trace[5].t_start = 99u;
  b->state.trace_count = 777u;
  b->state.trace_mark = 3u;
  b->state.trace_fold = 0x1234u;
  b->state.trace_overflow = 1u;
  b->state.snes_line_obj_color[3] = 9u;
  b->state.snes_line_obj_prio[4] = 2u;
  b->state.sync_policy = 1u;
  b->state.snes_ppu_math_pad[0] = 5u;
  b->state.snes_apu_pad[2] = 7u;
  b->state.snes_reserved0 = 1u;
  b->state.snes_reserved = 2u;
  CHECK(b->state.trace_count == 777u && b->state.sync_policy == 1u && b->state.snes_line_obj_color[3] == 9u);
  CHECK(snap_restore_core(b, snap) == NULL);
  CHECK(snap_restore_core(c, snap) == NULL);
  for (i = 0u; i < XKQ_TRACE_RECORDS; i++) {
    CHECK(b->state.trace[i].t_start == 0u && b->state.trace[i].w0 == 0u && b->state.trace[i].w1 == 0u &&
          b->state.trace[i].cost == 0u && b->state.trace[i].stall == 0u);
  }
  CHECK(b->state.trace_count == 0u && b->state.trace_mark == 0u && b->state.trace_fold == 0xcbf29ce484222325ull);
  CHECK(b->state.trace_overflow == 0u && b->state.sync_policy == 0u && b->state.snes_ppu_math_pad[0] == 0u);
  CHECK(b->state.snes_reserved0 == 0u && b->state.snes_reserved == 0u);
  for (i = 0u; i < 256u; i++) CHECK(b->state.snes_line_obj_color[i] == 0u && b->state.snes_line_obj_prio[i] == 0u);
  for (i = 0u; i < 8u; i++) CHECK(b->state.snes_apu_pad[i] == 0u);
  for (i = 0u; i < 3u; i++) {
    snap_chunk(&b->state, 1364u);
    snap_chunk(&c->state, 1364u);
    snap_write_payload(&b->state, sb);
    snap_write_payload(&c->state, sc);
    CHECK(memcmp(sb, sc, XKQ_SNES_STATE_BYTES) == 0);
    CHECK(b->state.trace_count == c->state.trace_count && b->state.trace_fold == c->state.trace_fold);
  }
  CHECK(b->state.trace_count > 0u);
  free(snap);
  free(sb);
  free(sc);
  free(a);
  free(b);
  free(c);
  free(image_a);
  free(image_b);
  free(image_c);
}

/* Case snap.header-canonical: one machine state has exactly one byte string. A valid snapshot (control) is accepted. Setting
 * any one of the three zero bytes after the version byte (offsets 5, 6, 7) to 1 with the trailer CRC recomputed is refused
 * as snapshot.reserved; setting a byte of the profile id field after its first NUL (the NUL is at offset 12 + 13 = 25) to 1,
 * at offsets 26 and 35, or replacing the NUL itself, is refused as snapshot.profile; without recomputing the CRC the same
 * edit is snapshot.crc (the trailer gate runs first). Every refusal leaves the destination's serialized state unchanged. */
static void case_snap_header_canonical(void) {
  uint8_t *image_a;
  uint8_t *image_b;
  xkq_core_snes *a = snap_new_machine(0x0123456789ABCDEFull, &image_a);
  xkq_core_snes *b = snap_new_machine(0x42ull, &image_b);
  uint8_t *snap;
  uint8_t *edited = (uint8_t *)malloc(SNAP_BYTES);
  uint8_t *before = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint8_t *after = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  static const uint32_t zero_offsets[3] = {5u, 6u, 7u};
  static const uint32_t profile_offsets[3] = {26u, 35u, 25u};
  uint32_t i;
  const char *refusal;
  CHECK(edited != NULL && before != NULL && after != NULL);
  s0_run_partition(&a->state, 60000u, 4093u);
  snap = snap_take(a);
  snap_write_payload(&b->state, before);
  for (i = 0u; i < 3u; i++) {
    memcpy(edited, snap, SNAP_BYTES);
    edited[zero_offsets[i]] = 1u;
    refusal = snap_restore_core(b, edited);
    CHECK(refusal != NULL && strcmp(refusal, "snapshot.crc") == 0);
    snap_recrc(edited);
    refusal = snap_restore_core(b, edited);
    CHECK(refusal != NULL && strcmp(refusal, "snapshot.reserved") == 0);
    snap_write_payload(&b->state, after);
    CHECK(memcmp(before, after, XKQ_SNES_STATE_BYTES) == 0);
  }
  for (i = 0u; i < 3u; i++) {
    memcpy(edited, snap, SNAP_BYTES);
    edited[profile_offsets[i]] = (i == 2u) ? 'x' : 1u;
    snap_recrc(edited);
    refusal = snap_restore_core(b, edited);
    CHECK(refusal != NULL && strcmp(refusal, "snapshot.profile") == 0);
    snap_write_payload(&b->state, after);
    CHECK(memcmp(before, after, XKQ_SNES_STATE_BYTES) == 0);
  }
  /* control: the unmodified snapshot is accepted and B then serializes like A */
  CHECK(snap_restore_core(b, snap) == NULL);
  snap_write_payload(&a->state, before);
  snap_write_payload(&b->state, after);
  CHECK(memcmp(before, after, XKQ_SNES_STATE_BYTES) == 0);
  free(snap);
  free(edited);
  free(before);
  free(after);
  free(a);
  free(b);
  free(image_a);
  free(image_b);
}

/* Case snap.size-pin: sizeof(xkq_core_sys) is pinned next to the exclusion list in sys.h (a _Static_assert stops the build,
 * this case stops the inventory). The pinned value 529744 was read from the compiler for the struct at plan 11-01. Any
 * change needs a format-version decision and a write_state/read_state edit. The serialized and snapshot sizes are pinned
 * to the hand-derived 528408 and 528476. */
static void case_snap_size_pin(void) {
  if (sizeof(xkq_core_sys) != 529744u)
    case_failf("sizeof(xkq_core_sys) = %zu, pinned 529744: a snapshot format-version decision and a write_state/read_state "
               "edit are required", sizeof(xkq_core_sys));
  CHECK(XKQ_SNES_STATE_BYTES == 528408u && XKQ_SNAPSHOT_BYTES == 528476u && XKQ_S0_SNAPSHOT_BYTES == 528476u);
  CHECK(XKQ_SNAPSHOT_HEADER_BYTES == 64u && XKQ_SNAPSHOT_TRAILER_BYTES == 4u);
}

/* Anchors for snap.layout-sum: (section, delta inside it, width, struct offset of the field). Each field is poked with a
 * distinct byte pattern; the bytes must appear at section offset + delta of write_state. Deltas are hand-counted from the
 * write order: for example frame_clocks holds five u64 (next_line_clock, last_frame_clock, frame_clock, frame_time,
 * frame_id) so frame_id is at delta 32; dsp_voices holds v_addr 16 (0..16), v_counter 32 (16..48), v_env 32 (48..80),
 * v_prev_out 32 (80..112), v_buf 512 (112..624), v_hist 96 (624..720), v_mode 8, v_on 8, v_kon_delay 8, pad0 8 (744..752), so
 * v_hist[7][2] is at 624 + (7 * 3 + 2) * 4 = 716 and pad0[7] at 751. */
typedef struct snap_anchor {
  const char *section;
  uint32_t delta;
  uint32_t width;
  size_t field;
} snap_anchor;

#define SNAP_A(sec, delta, width, member) {sec, delta, width, offsetof(xkq_core_sys, member)}
static const snap_anchor k_snap_anchors[] = {
    SNAP_A("clock_block", 0u, 8u, clock),
    SNAP_A("clock_block", 48u, 8u, phase0),
    SNAP_A("cpu", 0u, 4u, c),
    SNAP_A("cpu", 72u, 8u, irq_assert_at),
    SNAP_A("bus_words", 32u, 4u, pad0),
    SNAP_A("bus_words", 60u, 4u, pad7),
    SNAP_A("probe", 0u, 8u, probe_clock),
    SNAP_A("probe", 20u, 4u, probe_div),
    SNAP_A("beam_irq", 0u, 4u, snes_line),
    SNAP_A("beam_irq", 44u, 4u, snes_ack_pending),
    SNAP_A("event_cursor", 0u, 8u, snes_event_cursor),
    SNAP_A("pad_input", 0u, 4u, snes_pad_buttons),
    SNAP_A("pad_input", 40u, 4u, snes_auto_busy),
    SNAP_A("input_times", 24u, 8u, snes_auto_end_at),
    SNAP_A("input_queue_at", 120u, 8u, snes_input_at[15]),
    SNAP_A("input_queue_state", 60u, 4u, snes_input_state[15]),
    SNAP_A("input_reserved", 0u, 4u, snes_input_reserved0),
    SNAP_A("input_reserved", 12u, 8u, snes_input_reserved1),
    SNAP_A("frame_clocks", 0u, 8u, snes_next_line_clock),
    SNAP_A("frame_clocks", 32u, 8u, snes_frame_id),
    SNAP_A("ppu_registers", 0u, 4u, snes_ppu_inidisp),
    SNAP_A("ppu_registers", 44u, 4u, snes_ppu_read_pending),
    SNAP_A("dma_registers", 0u, 4u, snes_dma_regs[0][0]),
    SNAP_A("dma_registers", 348u, 4u, snes_dma_regs[7][10]),
    SNAP_A("dma_remaining", 28u, 4u, snes_dma_remaining[7]),
    SNAP_A("dma_control", 0u, 4u, snes_dma_pending_mask),
    SNAP_A("dma_control", 20u, 4u, snes_dma_reserved1),
    SNAP_A("dma_totals", 16u, 8u, snes_dma_bytes_total),
    SNAP_A("audio_model", 0u, 8u, snes_audio_epoch),
    SNAP_A("audio_model", 32u, 8u, snes_audio_frame_samples),
    SNAP_A("audio_model", 44u, 4u, snes_audio_reserved),
    SNAP_A("muldiv", 0u, 4u, snes_wrmpya),
    SNAP_A("muldiv", 12u, 4u, snes_rdmpy),
    SNAP_A("ppu2_registers", 0u, 4u, snes_ppu_obsel),
    SNAP_A("ppu2_registers", 64u, 4u, snes_ppu_log_count),
    SNAP_A("ppu_write_log", 0u, 4u, snes_ppu_log[0][0]),
    SNAP_A("ppu_write_log", 508u, 4u, snes_ppu_log[63][1]),
    SNAP_A("ppu_window_math_m7", 0u, 4u, snes_ppu_w12sel),
    SNAP_A("ppu_window_math_m7", 104u, 4u, snes_ppu_m7_latch),
    SNAP_A("ppu2_reserved", 8u, 4u, snes_ppu2_reserved[2]),
    SNAP_A("hdma_enable_state", 0u, 4u, snes_hdma_enable),
    SNAP_A("hdma_enable_state", 32u, 4u, snes_hdma_state[7]),
    SNAP_A("hdma_reserved", 8u, 4u, snes_hdma_reserved[2]),
    SNAP_A("spc_core", 0u, 2u, snes_spc.pc),
    SNAP_A("spc_core", 40u, 8u, snes_spc.cycles),
    SNAP_A("spc_dsp_registers", 127u, 1u, snes_spc.dsp_reg[127]),
    SNAP_A("dsp_registers", 127u, 1u, snes_dsp.reg[127]),
    SNAP_A("dsp_scalars", 0u, 4u, snes_dsp.counter),
    SNAP_A("dsp_scalars", 16u, 4u, snes_dsp.out_r),
    SNAP_A("dsp_fir", 60u, 4u, snes_dsp.fir_r[7]),
    SNAP_A("dsp_voices", 0u, 2u, snes_dsp.v_addr[0]),
    SNAP_A("dsp_voices", 112u, 4u, snes_dsp.v_buf[0][0]),
    SNAP_A("dsp_voices", 716u, 4u, snes_dsp.v_hist[7][2]),
    SNAP_A("dsp_voices", 751u, 1u, snes_dsp.pad0[7]),
    SNAP_A("dsp_noise", 0u, 4u, snes_dsp.noise),
    SNAP_A("apu_counters", 0u, 8u, snes_apu_cycles),
    SNAP_A("apu_counters", 8u, 8u, snes_apu_dsp_n),
};

static const xkq_state_section *snap_section(const char *name) {
  uint32_t i;
  for (i = 0u; i < XKQ_STATE_SECTION_COUNT; i++) {
    if (strcmp(k_xkq_state_sections[i].name, name) == 0) return &k_xkq_state_sections[i];
  }
  case_failf("unknown section %s", name);
}

/* The byte array a flagged section serializes, as seen through the state struct. */
static uint8_t *snap_array(xkq_core_sys *s, const char *name) {
  if (strcmp(name, "wram") == 0) return s->wram;
  if (strcmp(name, "framebuffer") == 0) return s->snes_framebuffer;
  if (strcmp(name, "vram") == 0) return s->snes_vram;
  if (strcmp(name, "cgram") == 0) return s->snes_cgram;
  if (strcmp(name, "oam") == 0) return s->snes_oam;
  if (strcmp(name, "work_frame") == 0) return s->snes_work_frame;
  if (strcmp(name, "aram") == 0) return s->snes_spc.ram;
  if (strcmp(name, "audio_ring") == 0) return s->snes_audio_ring;
  case_failf("flagged section %s has no array mapping", name);
}

/* Case snap.layout-sum: the section table of consumer/state_layout.h is contiguous from offset 0 with lengths that sum to
 * 528408 (the hand-derived payload size), the table has no empty section, and the layout is anchored two ways against
 * write_state: every flagged byte array gets a sentinel in its first byte (0xA0 + index) and last byte (0xB0 + index) that
 * must appear at the section offset and at offset + length - 1; and every anchor of k_snap_anchors (a first or last field of a
 * section plus inner fields) is poked with a distinct byte pattern that must appear at section offset + delta. An off-by-one
 * section boundary or a reordered field fails one of these. Negative control: a section table with one length bumped would
 * fail the contiguity walk (the walk is the same code, asserted on a perturbed copy). */
static void case_snap_layout_sum(void) {
  uint8_t *image;
  xkq_core_snes *snes = snap_new_machine(0x0123456789ABCDEFull, &image);
  xkq_core_sys *s = &snes->state;
  uint8_t *payload = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint32_t at = 0u;
  uint32_t i;
  uint32_t k = 0u;
  uint32_t flagged = 0u;
  CHECK(payload != NULL);
  for (i = 0u; i < XKQ_STATE_SECTION_COUNT; i++) {
    CHECK(k_xkq_state_sections[i].offset == at && k_xkq_state_sections[i].length > 0u);
    at += k_xkq_state_sections[i].length;
  }
  CHECK(at == XKQ_SNES_STATE_BYTES);
  /* negative control: perturb one length, the same walk must then disagree */
  {
    uint32_t walk = 0u;
    for (i = 0u; i < XKQ_STATE_SECTION_COUNT; i++) {
      uint32_t length = k_xkq_state_sections[i].length + (i == 10u ? 1u : 0u);
      if (k_xkq_state_sections[i].offset != walk) break;
      walk += length;
    }
    CHECK(i != XKQ_STATE_SECTION_COUNT);
  }
  for (i = 0u; i < XKQ_STATE_SECTION_COUNT; i++) {
    const xkq_state_section *sec = &k_xkq_state_sections[i];
    if (sec->flags == 1u) {
      uint8_t *arr = snap_array(s, sec->name);
      arr[0] = (uint8_t)(0xA0u + flagged);
      arr[sec->length - 1u] = (uint8_t)(0xB0u + flagged);
      flagged += 1u;
    }
  }
  CHECK(flagged == 8u);
  for (k = 0u; k < (uint32_t)(sizeof k_snap_anchors / sizeof k_snap_anchors[0]); k++) {
    uint32_t b;
    for (b = 0u; b < k_snap_anchors[k].width; b++) {
      ((uint8_t *)s)[k_snap_anchors[k].field + b] = (uint8_t)(k * 29u + b * 7u + 1u);
    }
  }
  snap_write_payload(s, payload);
  flagged = 0u;
  for (i = 0u; i < XKQ_STATE_SECTION_COUNT; i++) {
    const xkq_state_section *sec = &k_xkq_state_sections[i];
    if (sec->flags == 1u) {
      CHECK(payload[sec->offset] == (uint8_t)(0xA0u + flagged));
      CHECK(payload[sec->offset + sec->length - 1u] == (uint8_t)(0xB0u + flagged));
      flagged += 1u;
    }
  }
  for (k = 0u; k < (uint32_t)(sizeof k_snap_anchors / sizeof k_snap_anchors[0]); k++) {
    const xkq_state_section *sec = snap_section(k_snap_anchors[k].section);
    uint32_t b;
    CHECK(k_snap_anchors[k].delta + k_snap_anchors[k].width <= sec->length);
    for (b = 0u; b < k_snap_anchors[k].width; b++) {
      if (payload[sec->offset + k_snap_anchors[k].delta + b] != (uint8_t)(k * 29u + b * 7u + 1u))
        case_failf("anchor %u (%s+%u byte %u) not at its hand-derived offset", (unsigned)k, sec->name,
                   (unsigned)k_snap_anchors[k].delta, (unsigned)b);
    }
  }
  free(payload);
  free(snes);
  free(image);
}

/* Capture-point comparison: restore a snapshot of `a` into a differently seeded fresh machine, then advance both with the
 * same 100 chunks of 4093 clocks (409300 clocks, long enough to cross a frame boundary: a frame is 357368 clocks). After
 * every chunk the 528408 serialized bytes are equal, the framebuffers are equal and the audio produced by the chunk is equal
 * byte for byte (a field omitted from BOTH write and read cannot be seen by comparing write_state alone, so the streams are
 * the real guard, 11-ADVERSARIAL item 9). Returns the number of frames completed during the comparison. */
static uint64_t snap_compare_after_restore(xkq_core_snes *a, uint8_t *image_for_b, uint32_t image_bytes) {
  xkq_core_snes *b = (xkq_core_snes *)calloc(1u, sizeof(*b));
  const char *refusal;
  uint8_t *snap;
  uint8_t *sa = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint8_t *sb = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint8_t *audio_a = (uint8_t *)malloc(4u * 8192u);
  uint8_t *audio_b = (uint8_t *)malloc(4u * 8192u);
  uint64_t frames_before = a->state.snes_frame_id;
  uint32_t i;
  CHECK(b != NULL && sa != NULL && sb != NULL && audio_a != NULL && audio_b != NULL);
  refusal = xkq_core_snes_power_on(b, 0xC0FFEE0012345678ull, image_for_b, image_bytes);
  CHECK(refusal == NULL);
  snap = snap_take(a);
  CHECK(snap_restore_core(b, snap) == NULL);
  snap_write_payload(&a->state, sa);
  snap_write_payload(&b->state, sb);
  CHECK(memcmp(sa, sb, XKQ_SNES_STATE_BYTES) == 0);
  for (i = 0u; i < 100u; i++) {
    uint64_t total_before = a->state.snes_audio_samples_total;
    uint64_t produced;
    CHECK(total_before == b->state.snes_audio_samples_total);
    snap_chunk(&a->state, 4093u);
    snap_chunk(&b->state, 4093u);
    snap_write_payload(&a->state, sa);
    snap_write_payload(&b->state, sb);
    if (memcmp(sa, sb, XKQ_SNES_STATE_BYTES) != 0) case_failf("state bytes diverge after restore at chunk %u", (unsigned)i);
    CHECK(memcmp(a->state.snes_framebuffer, b->state.snes_framebuffer, XKQ_SNES_FRAME_BYTES) == 0);
    produced = a->state.snes_audio_samples_total - total_before;
    CHECK(produced <= 8192u && produced == b->state.snes_audio_samples_total - total_before);
    if (produced != 0u) {
      CHECK(xkq_core_snes_audio_copy(&a->state, total_before, (uint32_t)produced, audio_a) == 1u);
      CHECK(xkq_core_snes_audio_copy(&b->state, total_before, (uint32_t)produced, audio_b) == 1u);
      CHECK(memcmp(audio_a, audio_b, 4u * (size_t)produced) == 0);
    }
  }
  frames_before = a->state.snes_frame_id - frames_before;
  free(snap);
  free(sa);
  free(sb);
  free(audio_a);
  free(audio_b);
  free(b);
  return frames_before;
}

/* Case snap.capture-midframe: A (seed 0x0123456789ABCDEF) runs 150000 clocks in 4093-clock chunks. Property asserted first:
 * exactly one frame has completed and the beam is on a visible line between 20 and 200, so the capture is mid-frame
 * (line L starts L * 1364 clocks after the frame boundary; line 20 is 27280 clocks and line 200 is 272800 clocks after it,
 * both inside the 357368-clock frame). The comparison must cross at least one further frame boundary. */
static void case_snap_capture_midframe(void) {
  uint8_t *image;
  xkq_core_snes *a = snap_new_machine(0x0123456789ABCDEFull, &image);
  s0_run_partition(&a->state, 150000u, 4093u);
  CHECK(a->state.snes_frame_id == 1u && a->state.snes_line >= 20u && a->state.snes_line <= 200u);
  CHECK(snap_compare_after_restore(a, image, XKQ_SNES_ROM_MIN_BYTES) >= 1u);
  free(a);
  free(image);
}

/* Case snap.capture-dma: the original DMA guest (s0_new_dma_guest: mode 1, channel 0, 4 bytes from WRAM $0200 to VRAM)
 * is stepped in 4-clock requests until snes_dma_active is 1. A transfer moves 4 bytes at 8 clocks per byte (a 32-clock
 * window, sys.c snes_dma_activate: start = (clock + 7) and not 7), so a 4-clock step cannot jump over it. Property asserted
 * before capture: dma_active is 1 and channel 0 still has bytes remaining. After restore the transfer must finish in the
 * restored machine with VRAM A5 5A 3C C3 (the independent expectation of case s0.dma-transfer) and the comparison must
 * hold chunk by chunk. */
static void case_snap_capture_dma(void) {
  uint8_t *image;
  uint8_t *image_b;
  xkq_core_snes *a = s0_new_dma_guest(0x0123456789ABCDEFull, &image);
  const uint8_t expected[4] = {0xA5u, 0x5Au, 0x3Cu, 0xC3u};
  uint32_t steps = 0u;
  uint32_t i;
  uint8_t *snap;
  const char *refusal;
  xkq_core_snes *b = (xkq_core_snes *)calloc(1u, sizeof(*b));
  CHECK(b != NULL);
  a->state.wram[0x0200u] = expected[0];
  a->state.wram[0x0201u] = expected[1];
  a->state.wram[0x0202u] = expected[2];
  a->state.wram[0x0203u] = expected[3];
  while (a->state.snes_dma_active == 0u && steps < 20000u) {
    CHECK(xkq_core_sys_run(&a->state, a->state.clock + 4u) == XKQ_RUN_TARGET);
    steps += 1u;
  }
  CHECK(a->state.snes_dma_active == 1u && a->state.snes_dma_remaining[0] > 0u && a->state.fault == XKQ_FAULT_NONE);
  CHECK(a->state.snes_vram[0] != expected[0] || a->state.snes_vram[1] != expected[1] ||
        a->state.snes_vram[2] != expected[2] || a->state.snes_vram[3] != expected[3]);
  snap = snap_take(a);
  /* the restored machine finishes the transfer */
  image_b = (uint8_t *)malloc(XKQ_SNES_ROM_MIN_BYTES);
  CHECK(image_b != NULL);
  memcpy(image_b, image, XKQ_SNES_ROM_MIN_BYTES);
  refusal = xkq_core_snes_power_on(b, 0x1111222233334444ull, image_b, XKQ_SNES_ROM_MIN_BYTES);
  CHECK(refusal == NULL && snap_restore_core(b, snap) == NULL);
  CHECK(b->state.snes_dma_active == 1u && b->state.snes_dma_remaining[0] == a->state.snes_dma_remaining[0]);
  for (i = 0u; i < 4u; i++) snap_chunk(&b->state, 4093u);
  CHECK(memcmp(b->state.snes_vram, expected, 4u) == 0 && b->state.wram[0x1F20u] == 0xD7u);
  free(snap);
  CHECK(snap_compare_after_restore(a, image, XKQ_SNES_ROM_MIN_BYTES) >= 1u);
  free(a);
  free(b);
  free(image);
  free(image_b);
}

/* Case snap.capture-queued-audible: the original APU guest (apu_new_guest(0): clean-room IPL upload, one note) runs 3
 * frames, so the audio ring holds the non-zero hand-derived note (apu.ipl-upload-note). Three pad events are then queued
 * at clock + 50000, + 50000 (equal timestamps keep insertion order) and + 200000, all later than the capture, and one
 * 4093-clock chunk is run. Property asserted before capture: snes_input_count is 3 (queued, none applied) and the ring
 * has a non-zero byte. After restore the events must apply in the restored machine: events_applied reaches 3 within the
 * comparison (409300 clocks) on both, and the streams stay equal chunk by chunk. */
static void case_snap_capture_queued_audible(void) {
  uint8_t *image;
  xkq_core_snes *a = apu_new_guest(0u, &image);
  xkq_core_sys *s = &a->state;
  uint32_t i;
  uint32_t nonzero = 0u;
  uint64_t applied_before;
  apu_run_frames(s, APU_RUN_FRAMES);
  applied_before = s->snes_input_applied;
  CHECK(xkq_core_snes_queue_input(s, 0u, 0x0001u, s->clock + 50000u) == XKQ_SNES_INPUT_OK);
  CHECK(xkq_core_snes_queue_input(s, 0u, 0x0002u, s->clock + 50000u) == XKQ_SNES_INPUT_OK);
  CHECK(xkq_core_snes_queue_input(s, 0u, 0x0FFFu, s->clock + 200000u) == XKQ_SNES_INPUT_OK);
  snap_chunk(s, 4093u);
  CHECK(s->snes_input_count == 3u && s->snes_input_applied == applied_before);
  for (i = 0u; i < XKQ_SNES_APU_RING_SAMPLES * 4u; i++) {
    if (s->snes_audio_ring[i] != 0u) nonzero += 1u;
  }
  CHECK(nonzero > 0u);
  CHECK(snap_compare_after_restore(a, image, XKQ_SNES_ROM_MIN_BYTES) >= 1u);
  CHECK(s->snes_input_applied == applied_before + 3u && s->snes_input_count == 0u);
  free(a);
  free(image);
}

/* Case snap.read-write-identity: read_state is the exact inverse of write_state for EVERY serialized byte position, including
 * fields the three guests of the capture cases never exercise (SPC700 timers, HDMA state, mode 7, DSP voice arrays). The
 * payload is filled with a deterministic xorshift64 stream (state 0x9E3779B97F4A7C15, shifts 13, 7, 17), then the fields the
 * validator checks are patched by hand to valid values: CPU c x y s d pc to 16 bits, dbr pbr p to 8 bits, e to 1 bit, halt to 1
 * bit, pend to 4 bits, pins_emx and fault to 0, flat_mode 0, pad0 4 (the other valid value), pad1..pad7 0, the enable word
 * 1 0 0 0, and every reserved word zero. Reading that payload and writing it back must give the same 528408 bytes; a field
 * the read skips or misplaces keeps the destination's power-on value and shows as a difference. Negative control: a
 * payload whose enable word is 0 is refused (snapshot.field) and the destination is left unchanged. Note for plan 11-02:
 * the full range table will refuse some random values; patch each ranged field here to an in-range value when it lands. */
static void snap_put32_at(uint8_t *p, uint32_t at, uint32_t v) {
  p[at] = (uint8_t)v;
  p[at + 1u] = (uint8_t)(v >> 8);
  p[at + 2u] = (uint8_t)(v >> 16);
  p[at + 3u] = (uint8_t)(v >> 24);
}

static void snap_zero_section(uint8_t *p, const char *name, uint32_t delta, uint32_t length) {
  const xkq_state_section *sec = snap_section(name);
  uint32_t i;
  CHECK(delta + length <= sec->length);
  for (i = 0u; i < length; i++) p[sec->offset + delta + i] = 0u;
}

static void case_snap_read_write_identity(void) {
  uint8_t *image;
  xkq_core_snes *b = snap_new_machine(0x31415926ull, &image);
  uint8_t *in = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint8_t *out = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint8_t *keep = (uint8_t *)malloc(XKQ_SNES_STATE_BYTES);
  uint64_t x = 0x9E3779B97F4A7C15ull;
  uint32_t i;
  CHECK(in != NULL && out != NULL && keep != NULL);
  for (i = 0u; i < XKQ_SNES_STATE_BYTES; i++) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    in[i] = (uint8_t)(x >> 24);
  }
  for (i = 0u; i < 6u; i++) snap_put32_at(in, 56u + 4u * i, snap_u32(in, 56u + 4u * i) & 0xFFFFu);
  for (i = 0u; i < 3u; i++) snap_put32_at(in, 80u + 4u * i, snap_u32(in, 80u + 4u * i) & 0xFFu); /* dbr pbr p */
  snap_put32_at(in, 92u, snap_u32(in, 92u) & 1u);   /* e */
  snap_put32_at(in, 96u, snap_u32(in, 96u) & 1u);   /* halt */
  snap_put32_at(in, 100u, snap_u32(in, 100u) & 15u); /* pend */
  snap_put32_at(in, 104u, 0u);                      /* pins_emx */
  snap_put32_at(in, 108u, 0u);                      /* fault */
  snap_put32_at(in, 136u, 0u);                      /* flat_mode */
  snap_put32_at(in, 168u, 4u);                      /* pad0 */
  for (i = 0u; i < 7u; i++) snap_put32_at(in, 172u + 4u * i, 0u); /* pad1..pad7 */
  snap_put32_at(in, snap_section("ext_enable")->offset, 1u);
  snap_zero_section(in, "input_reserved", 0u, 20u);
  snap_zero_section(in, "dma_control", 16u, 8u);
  snap_zero_section(in, "audio_model", 44u, 4u);
  snap_zero_section(in, "ppu2_reserved", 0u, 12u);
  snap_zero_section(in, "hdma_reserved", 0u, 12u);
  snap_write_payload(&b->state, keep);
  {
    uint8_t saved = in[snap_section("ext_enable")->offset];
    in[snap_section("ext_enable")->offset] = 0u;
    CHECK(strcmp(xkq_core_sys_read_state(&b->state, in, XKQ_SNES_STATE_BYTES), "snapshot.field") == 0);
    snap_write_payload(&b->state, out);
    CHECK(memcmp(keep, out, XKQ_SNES_STATE_BYTES) == 0);
    in[snap_section("ext_enable")->offset] = saved;
  }
  CHECK(xkq_core_sys_read_state(&b->state, in, XKQ_SNES_STATE_BYTES) == NULL);
  snap_write_payload(&b->state, out);
  for (i = 0u; i < XKQ_SNES_STATE_BYTES; i++) {
    if (in[i] != out[i]) case_failf("byte %u differs after read then write (in %02x out %02x)", (unsigned)i, in[i], out[i]);
  }
  free(in);
  free(out);
  free(keep);
  free(b);
  free(image);
}
