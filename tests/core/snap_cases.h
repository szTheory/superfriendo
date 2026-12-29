/*
 * snap_cases.h - S0 snapshot cases (plan 11-01; format superfriendo-save-v1, c/core/snap.inc). Included once by core_tests.c after
 * its helpers (CHECK, case_failf, load_s0_image, s0_run_partition). Expected values are hand-derived constants or come from
 * an independent reference written here; the core's own output is never the oracle. The guest is the generated
 * diag-s0-pass.sfc image (an original in-repo diagnostic); no third-party bytes.
 *
 * The facade pair is exercised by the installed contract case snapshot-roundtrip (the mutant harness links the core object only,
 * so no case in this file calls superfriendo_*).
 *
 * Hand-derived layout (re-derived from the macros in sys.h, not read from code output):
 *   SUPERFRIENDO_SYS_STATE_BYTES = 131072 (WRAM) + 8*8 (eight u64: seven clock words and probe_clock) + 80 (CPU) + 20*4 (twenty u32:
 *   flat_mode..pad7 is 16 plus the four probe words) = 131072 + 64 + 80 + 80 = 131296; the part before WRAM is 224 bytes.
 *   S0 extension: 4 + 48 + 48 + 288 (input) + 114688 (frame) + 48 + 65536 + 512 + 352 + 32 + 24 + 24 + 48 + 215460 = 397112.
 *   payload = 131296 + 397112 = 528408; header 64; trailer 4; snapshot = 64 + 528408 + 4 = 528476.
 */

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
  CHECK(superfriendo_core_crc32c(digits, 9u) == 0xE3069283u);
  CHECK(superfriendo_core_crc32c(digits, 0u) == 0u);
  CHECK(superfriendo_core_crc32c(zeros, 32u) == 0x8A9136AAu);
  CHECK(snap_ref_crc32c(digits, 9u) == 0xE3069283u);
  for (i = 0u; i < 9u; i++) flipped[i] = digits[i];
  flipped[4] ^= 1u;
  CHECK(superfriendo_core_crc32c(flipped, 9u) != 0xE3069283u);
}

/* A fresh S0 machine on the generated pass image (the image is returned so the caller frees both). */
static superfriendo_core_snes *snap_new_machine(uint64_t seed, uint8_t **image_out) {
  uint32_t image_bytes = 0u;
  uint8_t *image = load_s0_image("diag-s0-pass.sfc", &image_bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(*snes));
  const char *refusal;
  CHECK(snes != NULL && image_bytes == SUPERFRIENDO_SNES_ROM_MIN_BYTES);
  refusal = superfriendo_core_snes_power_on(snes, seed, image, image_bytes);
  if (refusal != (const char *)0) case_failf("snapshot machine refused: %s", refusal);
  *image_out = image;
  return snes;
}

/* One chunk: run to clock + chunk (frame yields continue to the target, as the runner does). */
static void snap_chunk(superfriendo_core_sys *s, uint32_t chunk) {
  s0_run_request(s, s->clock + (uint64_t)chunk);
  CHECK(s->fault == SUPERFRIENDO_FAULT_NONE);
}

/* Case snap.roundtrip-tracer (tracer through registry, core and header; the facade pair has the same round trip in the
 * installed contract case snapshot-roundtrip, because the mutant harness links the core object only). Chunk count written
 * down BEFORE running: 100 chunks of 1364 master clocks (one line each), 136400 clocks; where that falls relative to a frame
 * boundary is not claimed here (the capture-point cases pin mid-frame, DMA and queued points). Machine A (seed 1) advances
 * 100 chunks and is written with the facade scalars 1, 50, 1364 (hand-chosen constants): the snapshot is 528476 bytes
 * starting 58 4B 51 53 02 00 00 00 and ending with the CRC-32C of everything before the trailer (checked against the
 * independent table-driven reference). Machine B (a different seed, so its power-on state differs) restores it: the scalars
 * come back as 1, 50, 1364, B's snapshot equals A's byte for byte, and after 3 further chunks on both the snapshots are
 * still equal. Negative control: a snapshot with one payload bit flipped is refused with snapshot.crc, the scalars stay
 * untouched and B's snapshot is unchanged. */
static void case_snap_roundtrip_tracer(void) {
  uint8_t *image_a;
  uint8_t *image_b;
  superfriendo_core_snes *a = (superfriendo_core_snes *)0;
  superfriendo_core_snes *b = (superfriendo_core_snes *)0;
  uint8_t *snap_a;
  uint8_t *snap_b;
  uint8_t *snap_c;
  uint32_t adv = 0xAAu;
  uint32_t aud = 0xBBu;
  uint64_t delta = 0xCCu;
  const char *why = NULL;
  const char *refusal;
  uint32_t i;
  a = snap_new_machine(1u, &image_a);
  b = snap_new_machine(0xFEEDFACECAFEBEEFull, &image_b);
  s0_run_partition(&a->state, 136400u, 1364u);
  CHECK(a->state.fault == SUPERFRIENDO_FAULT_NONE && a->state.clock >= 136400u);
  snap_a = (uint8_t *)malloc(SNAP_BYTES);
  snap_b = (uint8_t *)malloc(SNAP_BYTES);
  snap_c = (uint8_t *)malloc(SNAP_BYTES);
  CHECK(snap_a != NULL && snap_b != NULL && snap_c != NULL);
  /* a buffer one byte short is refused and writes nothing */
  CHECK(superfriendo_core_snes_snapshot_write(a, 1u, 50u, 1364u, snap_a, SNAP_BYTES - 1u, &why) == 0u);
  CHECK(why != NULL && strcmp(why, "snapshot.length") == 0);
  CHECK(superfriendo_core_snes_snapshot_write(a, 1u, 50u, 1364u, snap_a, SNAP_BYTES, &why) == SNAP_BYTES);
  CHECK(snap_a[0] == 0x58u && snap_a[1] == 0x4Bu && snap_a[2] == 0x51u && snap_a[3] == 0x53u);
  CHECK(snap_a[4] == 0x02u && snap_a[5] == 0u && snap_a[6] == 0u && snap_a[7] == 0u);
  CHECK(snap_u32(snap_a, 8u) == 64u && snap_u32(snap_a, 60u) == SNAP_PAYLOAD_BYTES);
  CHECK(snap_u32(snap_a, 44u) == 1u && snap_u32(snap_a, 48u) == 50u && snap_u32(snap_a, 52u) == 1364u);
  CHECK(snap_u32(snap_a, SNAP_BYTES - 4u) == snap_ref_crc32c(snap_a, SNAP_BYTES - 4u));
  refusal = superfriendo_core_snes_snapshot_restore(b, snap_a, SNAP_BYTES, &adv, &aud, &delta);
  CHECK(refusal == NULL && adv == 1u && aud == 50u && delta == 1364u);
  CHECK(superfriendo_core_snes_snapshot_write(b, adv, aud, delta, snap_b, SNAP_BYTES, &why) == SNAP_BYTES);
  CHECK(memcmp(snap_a, snap_b, SNAP_BYTES) == 0);
  /* negative control */
  memcpy(snap_c, snap_a, SNAP_BYTES);
  snap_c[64u + 131296u + 5000u] ^= 0x10u;
  adv = 0xAAu;
  aud = 0xBBu;
  delta = 0xCCu;
  refusal = superfriendo_core_snes_snapshot_restore(b, snap_c, SNAP_BYTES, &adv, &aud, &delta);
  CHECK(refusal != NULL && strcmp(refusal, "snapshot.crc") == 0 && adv == 0xAAu && aud == 0xBBu && delta == 0xCCu);
  CHECK(superfriendo_core_snes_snapshot_write(b, 1u, 50u, 1364u, snap_c, SNAP_BYTES, &why) == SNAP_BYTES);
  CHECK(memcmp(snap_a, snap_c, SNAP_BYTES) == 0);
  /* three further chunks on both keep them equal */
  for (i = 0u; i < 3u; i++) {
    snap_chunk(&a->state, 1364u);
    snap_chunk(&b->state, 1364u);
  }
  CHECK(superfriendo_core_snes_snapshot_write(a, 1u, 50u, 1364u, snap_a, SNAP_BYTES, &why) == SNAP_BYTES);
  CHECK(superfriendo_core_snes_snapshot_write(b, 1u, 50u, 1364u, snap_b, SNAP_BYTES, &why) == SNAP_BYTES);
  CHECK(memcmp(snap_a, snap_b, SNAP_BYTES) == 0);
  free(snap_a);
  free(snap_b);
  free(snap_c);
  free(a);
  free(b);
  free(image_a);
  free(image_b);
}

/* ---- Task 2 helpers ---- */

static void snap_write_payload(const superfriendo_core_sys *s, uint8_t *dst) {
  CHECK(superfriendo_core_sys_write_state(s, dst, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
}

/* Writes the snapshot of `snes` into a fresh SNAP_BYTES buffer. Facade scalars (plan 11-02 validates them against the
 * payload): advanced 1 once the clock is above 0, last_audio_samples the smaller of 50 and the samples produced so far,
 * last_master_delta the smaller of 1364 and the clock. */
static uint8_t *snap_take(const superfriendo_core_snes *snes) {
  uint8_t *buf = (uint8_t *)malloc(SNAP_BYTES);
  const char *why = NULL;
  uint64_t total = snes->state.snes_audio_samples_total;
  uint64_t clock = snes->state.clock;
  CHECK(buf != NULL);
  CHECK(superfriendo_core_snes_snapshot_write(snes, clock > 0u ? 1u : 0u, (uint32_t)(total < 50u ? total : 50u),
                                     clock < 1364u ? clock : 1364u, buf, SNAP_BYTES, &why) == SNAP_BYTES);
  return buf;
}

static void snap_recrc(uint8_t *buf) {
  uint32_t crc = snap_ref_crc32c(buf, SNAP_BYTES - 4u);
  buf[SNAP_BYTES - 4u] = (uint8_t)crc;
  buf[SNAP_BYTES - 3u] = (uint8_t)(crc >> 8);
  buf[SNAP_BYTES - 2u] = (uint8_t)(crc >> 16);
  buf[SNAP_BYTES - 1u] = (uint8_t)(crc >> 24);
}

static const char *snap_restore_core(superfriendo_core_snes *dst, const uint8_t *buf) {
  uint32_t adv = 0xDEADu;
  uint32_t aud = 0xBEEFu;
  uint64_t delta = 0xFEEDu;
  return superfriendo_core_snes_snapshot_restore(dst, buf, SNAP_BYTES, &adv, &aud, &delta);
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
  superfriendo_core_snes *a = snap_new_machine(0x0123456789ABCDEFull, &image_a);
  superfriendo_core_snes *b = snap_new_machine(0x5A5A5A5A12345678ull, &image_b);
  uint8_t *p1 = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *p2 = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *p3 = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint32_t i;
  uint32_t first_diff = 0u;
  uint32_t diffs = 0u;
  uint32_t pad0_values[2] = {0u, 4u};
  CHECK(p1 != NULL && p2 != NULL && p3 != NULL);
  s0_run_partition(&a->state, (uint64_t)1364u * 262u - a->state.phase0 + 100u, 4093u);
  CHECK(a->state.fault == SUPERFRIENDO_FAULT_NONE && a->state.snes_frame_id == 1u);
  for (i = 0u; i < 2u; i++) {
    const char *refusal;
    a->state.pad0 = pad0_values[i];
    snap_write_payload(&a->state, p1);
    refusal = superfriendo_core_sys_read_state(&b->state, p1, SUPERFRIENDO_SNES_STATE_BYTES);
    CHECK(refusal == NULL && b->state.pad0 == pad0_values[i]);
    snap_write_payload(&b->state, p2);
    CHECK(memcmp(p1, p2, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  }
  /* a capture on a chunk that just completed a frame: snes_pending_frame is 1 there (zeroed at the start of every run call,
   * set by the frame boundary), while the freshly powered destination holds 0, so a restore that forgets it is visible */
  {
    uint32_t guard = 0u;
    do {
      /* one run call per request, like superfriendo_advance: a call that completes a frame returns at the boundary */
      CHECK(superfriendo_core_sys_run(&a->state, a->state.clock + 4093u) == SUPERFRIENDO_RUN_TARGET);
      guard += 1u;
    } while (a->state.snes_pending_frame == 0u && guard < 200u);
    CHECK(a->state.snes_pending_frame == 1u && a->state.snes_frame_id == 2u && b->state.snes_pending_frame == 0u);
    a->state.pad0 = 4u;
    snap_write_payload(&a->state, p1);
    CHECK(superfriendo_core_sys_read_state(&b->state, p1, SUPERFRIENDO_SNES_STATE_BYTES) == NULL && b->state.snes_pending_frame == 1u);
    snap_write_payload(&b->state, p2);
    CHECK(memcmp(p1, p2, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  }
  /* pad0 = 1 refused, destination unchanged */
  a->state.pad0 = 1u;
  snap_write_payload(&a->state, p1);
  snap_write_payload(&b->state, p2);
  CHECK(strcmp(superfriendo_core_sys_read_state(&b->state, p1, SUPERFRIENDO_SNES_STATE_BYTES), "snapshot.field") == 0);
  snap_write_payload(&b->state, p3);
  CHECK(memcmp(p2, p3, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  a->state.pad0 = 0u;
  /* negative control: the read really copies (a changed VRAM byte shows up, and only it) */
  snap_write_payload(&a->state, p1);
  p1[246420u + 7u] ^= 0x80u; /* vram section offset 246420 (state_layout.h), byte 7 */
  CHECK(superfriendo_core_sys_read_state(&b->state, p1, SUPERFRIENDO_SNES_STATE_BYTES) == NULL);
  snap_write_payload(&b->state, p3);
  snap_write_payload(&a->state, p2);
  for (i = 0u; i < SUPERFRIENDO_SNES_STATE_BYTES; i++) {
    if (p2[i] != p3[i]) {
      if (diffs == 0u) first_diff = i;
      diffs += 1u;
    }
  }
  CHECK(diffs == 1u && first_diff == 246420u + 7u);
  CHECK(memcmp(p1, p3, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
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
 * snes_reserved0 = 1, snes_reserved = 2. After restoring a snapshot of A each excluded field holds its superfriendo_core_sys_init
 * value, listed by hand from sys.c: trace records all zero, trace_count 0, trace_mark 0, trace_fold = the FNV-1a 64-bit
 * offset basis 0xcbf29ce484222325 (the standard constant), trace_overflow 0, sync_policy 0, both line scratch arrays
 * zero, math_pad 0, apu_pad zero, reserved words zero, and the first-fault provenance block (fault_code, stage, pc,
 * pbr, opcode, clock), cpu_opcode and fault_pad zero. A never-dirtied machine C restored from the same snapshot and B then
 * run 3 chunks of 1364 clocks give equal state bytes after every chunk and equal trace_count and trace_fold. Negative
 * control: before the restore the dirtied values are really there (the assertions would pass vacuously otherwise). */
static void case_snap_restore_used_machine(void) {
  uint8_t *image_a;
  uint8_t *image_b;
  uint8_t *image_c;
  superfriendo_core_snes *a = snap_new_machine(0x0123456789ABCDEFull, &image_a);
  superfriendo_core_snes *b = snap_new_machine(0x77ull, &image_b);
  superfriendo_core_snes *c = snap_new_machine(0x99ull, &image_c);
  uint8_t *snap;
  uint8_t *sb = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *sc = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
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
  b->state.fault_code = 11u;
  b->state.fault_stage = 12u;
  b->state.fault_pc = 13u;
  b->state.fault_pbr = 14u;
  b->state.fault_opcode = 15u;
  b->state.fault_clock = 16u;
  b->state.cpu_opcode = 17u;
  b->state.fault_pad[0] = 18u;
  b->state.fault_pad[1] = 19u;
  b->state.fault_pad[2] = 20u;
  b->state.fault_pad[3] = 21u;
  CHECK(b->state.trace_count == 777u && b->state.sync_policy == 1u && b->state.snes_line_obj_color[3] == 9u);
  CHECK(b->state.fault_code == 11u && b->state.cpu_opcode == 17u && b->state.fault_pad[3] == 21u);
  CHECK(snap_restore_core(b, snap) == NULL);
  CHECK(snap_restore_core(c, snap) == NULL);
  for (i = 0u; i < SUPERFRIENDO_TRACE_RECORDS; i++) {
    CHECK(b->state.trace[i].t_start == 0u && b->state.trace[i].w0 == 0u && b->state.trace[i].w1 == 0u &&
          b->state.trace[i].cost == 0u && b->state.trace[i].stall == 0u);
  }
  CHECK(b->state.trace_count == 0u && b->state.trace_mark == 0u && b->state.trace_fold == 0xcbf29ce484222325ull);
  CHECK(b->state.trace_overflow == 0u && b->state.sync_policy == 0u && b->state.snes_ppu_math_pad[0] == 0u);
  CHECK(b->state.snes_reserved0 == 0u && b->state.snes_reserved == 0u);
  for (i = 0u; i < 256u; i++) CHECK(b->state.snes_line_obj_color[i] == 0u && b->state.snes_line_obj_prio[i] == 0u);
  for (i = 0u; i < 8u; i++) CHECK(b->state.snes_apu_pad[i] == 0u);
  CHECK(b->state.fault_code == 0u && b->state.fault_stage == 0u && b->state.fault_pc == 0u && b->state.fault_pbr == 0u);
  CHECK(b->state.fault_opcode == 0u && b->state.fault_clock == 0u && b->state.cpu_opcode == 0u);
  CHECK(b->state.fault_pad[0] == 0u && b->state.fault_pad[1] == 0u && b->state.fault_pad[2] == 0u &&
        b->state.fault_pad[3] == 0u);
  for (i = 0u; i < 3u; i++) {
    snap_chunk(&b->state, 1364u);
    snap_chunk(&c->state, 1364u);
    snap_write_payload(&b->state, sb);
    snap_write_payload(&c->state, sc);
    CHECK(memcmp(sb, sc, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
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
  superfriendo_core_snes *a = snap_new_machine(0x0123456789ABCDEFull, &image_a);
  superfriendo_core_snes *b = snap_new_machine(0x42ull, &image_b);
  uint8_t *snap;
  uint8_t *edited = (uint8_t *)malloc(SNAP_BYTES);
  uint8_t *before = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *after = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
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
    CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  }
  for (i = 0u; i < 3u; i++) {
    memcpy(edited, snap, SNAP_BYTES);
    edited[profile_offsets[i]] = (i == 2u) ? 'x' : 1u;
    snap_recrc(edited);
    refusal = snap_restore_core(b, edited);
    CHECK(refusal != NULL && strcmp(refusal, "snapshot.profile") == 0);
    snap_write_payload(&b->state, after);
    CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  }
  /* control: the unmodified snapshot is accepted and B then serializes like A */
  CHECK(snap_restore_core(b, snap) == NULL);
  snap_write_payload(&a->state, before);
  snap_write_payload(&b->state, after);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  free(snap);
  free(edited);
  free(before);
  free(after);
  free(a);
  free(b);
  free(image_a);
  free(image_b);
}

/* Case snap.size-pin: sizeof(superfriendo_core_sys) is pinned next to the exclusion list in sys.h (a _Static_assert stops the build,
 * this case stops the inventory). The pinned value 529792 was read from the compiler for the struct at plan 31-01 (the +48
 * first-fault provenance block is non-serialized). Any change needs a format-version decision and a write_state/read_state
 * edit. The serialized and snapshot sizes are pinned to the hand-derived 528408 and 528476. */
static void case_snap_size_pin(void) {
  superfriendo_core_spc700 *spc;
  uint8_t rom[SUPERFRIENDO_SPC700_ROM_SIZE];
  uint32_t i;
  if (sizeof(superfriendo_core_sys) != 529792u)
    case_failf("sizeof(superfriendo_core_sys) = %zu, pinned 529792: a snapshot format-version decision and a write_state/read_state "
               "edit are required", sizeof(superfriendo_core_sys));
  CHECK(SUPERFRIENDO_SNES_STATE_BYTES == 528408u && SUPERFRIENDO_SNAPSHOT_BYTES == 528476u);
  CHECK(SUPERFRIENDO_SNAPSHOT_HEADER_BYTES == 64u && SUPERFRIENDO_SNAPSHOT_TRAILER_BYTES == 4u);
  /* The boot ROM as the SPC700 reads it. A snapshot stores the PC that indexes these bytes, not the bytes: when they change,
   * bump SUPERFRIENDO_SNAPSHOT_VERSION and move the two values below together. One exception: the Phase 80 gap closure
   * changed the bytes while version 2 had never been released, so the version stays 2 and only the CRC moved. */
  spc = (superfriendo_core_spc700 *)malloc(sizeof(*spc));
  CHECK(spc != NULL);
  superfriendo_core_spc700_init(spc);
  for (i = 0u; i < SUPERFRIENDO_SPC700_ROM_SIZE; i++) {
    uint32_t at = SUPERFRIENDO_SPC700_ROM_BASE + i;
    spc->ctl = 0x80u; /* boot ROM mapped */
    spc->pc = 0x0200u;
    spc->ram[0x0200u] = 0xE5u; /* MOV A,!abs */
    spc->ram[0x0201u] = (uint8_t)at;
    spc->ram[0x0202u] = (uint8_t)(at >> 8);
    (void)superfriendo_core_spc700_step(spc);
    rom[i] = spc->a;
  }
  free(spc);
  CHECK(SUPERFRIENDO_SNAPSHOT_VERSION == 2u && snap_ref_crc32c(rom, SUPERFRIENDO_SPC700_ROM_SIZE) == 0xB851F970u);
}

/* Case snap.admit-not-serialized (Phase 53, ADMIT-02): the admission descriptor is envelope storage, never serialized.
 * Snapshot A is taken, every byte of cart.admit is poked with 0x5A, snapshot B is taken: A and B must be byte-identical.
 * The three size pins stay (state 528408, snapshot 528476, sizeof 529792), and a restore into a fresh machine zeroes the
 * descriptor field by field. A descriptor that leaked into write_state would change at least one byte between A and B. */
static void case_snap_admit_not_serialized(void) {
  uint8_t *image;
  uint8_t *fresh_image;
  superfriendo_core_snes *snes = snap_new_machine(0x0123456789ABCDEFull, &image);
  superfriendo_core_snes *fresh = snap_new_machine(1u, &fresh_image);
  uint8_t *buf_a = (uint8_t *)malloc(SUPERFRIENDO_SNAPSHOT_BYTES);
  uint8_t *buf_b = (uint8_t *)malloc(SUPERFRIENDO_SNAPSHOT_BYTES);
  const char *why = (const char *)0;
  const char *refusal;
  uint32_t advanced = 7u;
  uint32_t audio = 7u;
  uint64_t delta = 7u;
  uint32_t i;
  CHECK(buf_a != NULL && buf_b != NULL);
  why = (const char *)0;
  CHECK(superfriendo_core_snes_snapshot_write(snes, 0u, 0u, 0u, buf_a, SUPERFRIENDO_SNAPSHOT_BYTES, &why) ==
        SUPERFRIENDO_SNAPSHOT_BYTES);
  CHECK(why == (const char *)0);
  for (i = 0u; i < (uint32_t)sizeof(snes->cart.admit); i++) ((uint8_t *)&snes->cart.admit)[i] = 0x5Au;
  why = (const char *)0;
  CHECK(superfriendo_core_snes_snapshot_write(snes, 0u, 0u, 0u, buf_b, SUPERFRIENDO_SNAPSHOT_BYTES, &why) ==
        SUPERFRIENDO_SNAPSHOT_BYTES);
  CHECK(why == (const char *)0);
  CHECK(memcmp(buf_a, buf_b, SUPERFRIENDO_SNAPSHOT_BYTES) == 0);
  CHECK(SUPERFRIENDO_SNES_STATE_BYTES == 528408u && SUPERFRIENDO_SNAPSHOT_BYTES == 528476u);
  CHECK(sizeof(superfriendo_core_sys) == 529792u);
  /* the fresh machine's power-on descriptor is non-zero; restore must zero it field by field */
  CHECK(fresh->cart.admit.source_bytes != 0u);
  refusal = superfriendo_core_snes_snapshot_restore(fresh, buf_a, SUPERFRIENDO_SNAPSHOT_BYTES, &advanced, &audio, &delta);
  CHECK(refusal == (const char *)0);
  for (i = 0u; i < (uint32_t)sizeof(fresh->cart.admit); i++) CHECK(((const uint8_t *)&fresh->cart.admit)[i] == 0u);
  free(buf_b);
  free(buf_a);
  free(fresh_image);
  free(fresh);
  free(image);
  free(snes);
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

#define SNAP_A(sec, delta, width, member) {sec, delta, width, offsetof(superfriendo_core_sys, member)}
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
    SNAP_A("dma_control", 16u, 4u, snes_wrio_inv),
    SNAP_A("dma_control", 20u, 4u, snes_vram_prefetch),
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
    SNAP_A("ppu2_reserved", 0u, 4u, snes_ppu_mosaic),
    SNAP_A("ppu2_reserved", 4u, 4u, snes_ppu_setini),
    SNAP_A("ppu2_bg4sc", 0u, 4u, snes_ppu_bg4sc),
    SNAP_A("hdma_enable_state", 0u, 4u, snes_hdma_enable),
    SNAP_A("hdma_enable_state", 32u, 4u, snes_hdma_state[7]),
    SNAP_A("wram_port_addr", 0u, 4u, snes_wram_port_addr),
    SNAP_A("snes_ppu_beam", 0u, 4u, snes_ppu_beam),
    SNAP_A("snes_ppu_stat", 0u, 4u, snes_ppu_stat),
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

static const superfriendo_state_section *snap_section(const char *name) {
  uint32_t i;
  for (i = 0u; i < SUPERFRIENDO_STATE_SECTION_COUNT; i++) {
    if (strcmp(k_superfriendo_state_sections[i].name, name) == 0) return &k_superfriendo_state_sections[i];
  }
  case_failf("unknown section %s", name);
}

/* The byte array a flagged section serializes, as seen through the state struct. */
static uint8_t *snap_array(superfriendo_core_sys *s, const char *name) {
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
  superfriendo_core_snes *snes = snap_new_machine(0x0123456789ABCDEFull, &image);
  superfriendo_core_sys *s = &snes->state;
  uint8_t *payload = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint32_t at = 0u;
  uint32_t i;
  uint32_t k = 0u;
  uint32_t flagged = 0u;
  CHECK(payload != NULL);
  for (i = 0u; i < SUPERFRIENDO_STATE_SECTION_COUNT; i++) {
    CHECK(k_superfriendo_state_sections[i].offset == at && k_superfriendo_state_sections[i].length > 0u);
    at += k_superfriendo_state_sections[i].length;
  }
  CHECK(at == SUPERFRIENDO_SNES_STATE_BYTES);
  /* negative control: perturb one length, the same walk must then disagree */
  {
    uint32_t walk = 0u;
    for (i = 0u; i < SUPERFRIENDO_STATE_SECTION_COUNT; i++) {
      uint32_t length = k_superfriendo_state_sections[i].length + (i == 10u ? 1u : 0u);
      if (k_superfriendo_state_sections[i].offset != walk) break;
      walk += length;
    }
    CHECK(i != SUPERFRIENDO_STATE_SECTION_COUNT);
  }
  for (i = 0u; i < SUPERFRIENDO_STATE_SECTION_COUNT; i++) {
    const superfriendo_state_section *sec = &k_superfriendo_state_sections[i];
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
  for (i = 0u; i < SUPERFRIENDO_STATE_SECTION_COUNT; i++) {
    const superfriendo_state_section *sec = &k_superfriendo_state_sections[i];
    if (sec->flags == 1u) {
      CHECK(payload[sec->offset] == (uint8_t)(0xA0u + flagged));
      CHECK(payload[sec->offset + sec->length - 1u] == (uint8_t)(0xB0u + flagged));
      flagged += 1u;
    }
  }
  for (k = 0u; k < (uint32_t)(sizeof k_snap_anchors / sizeof k_snap_anchors[0]); k++) {
    const superfriendo_state_section *sec = snap_section(k_snap_anchors[k].section);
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
static uint64_t snap_compare_after_restore(superfriendo_core_snes *a, uint8_t *image_for_b, uint32_t image_bytes) {
  superfriendo_core_snes *b = (superfriendo_core_snes *)calloc(1u, sizeof(*b));
  const char *refusal;
  uint8_t *snap;
  uint8_t *sa = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *sb = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *audio_a = (uint8_t *)malloc(4u * 8192u);
  uint8_t *audio_b = (uint8_t *)malloc(4u * 8192u);
  uint64_t frames_before = a->state.snes_frame_id;
  uint32_t i;
  CHECK(b != NULL && sa != NULL && sb != NULL && audio_a != NULL && audio_b != NULL);
  refusal = superfriendo_core_snes_power_on(b, 0xC0FFEE0012345678ull, image_for_b, image_bytes);
  CHECK(refusal == NULL);
  snap = snap_take(a);
  CHECK(snap_restore_core(b, snap) == NULL);
  snap_write_payload(&a->state, sa);
  snap_write_payload(&b->state, sb);
  CHECK(memcmp(sa, sb, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  for (i = 0u; i < 100u; i++) {
    uint64_t total_before = a->state.snes_audio_samples_total;
    uint64_t produced;
    CHECK(total_before == b->state.snes_audio_samples_total);
    snap_chunk(&a->state, 4093u);
    snap_chunk(&b->state, 4093u);
    snap_write_payload(&a->state, sa);
    snap_write_payload(&b->state, sb);
    if (memcmp(sa, sb, SUPERFRIENDO_SNES_STATE_BYTES) != 0) case_failf("state bytes diverge after restore at chunk %u", (unsigned)i);
    CHECK(memcmp(a->state.snes_framebuffer, b->state.snes_framebuffer, SUPERFRIENDO_SNES_FRAME_BYTES) == 0);
    produced = a->state.snes_audio_samples_total - total_before;
    CHECK(produced <= 8192u && produced == b->state.snes_audio_samples_total - total_before);
    if (produced != 0u) {
      CHECK(superfriendo_core_snes_audio_copy(&a->state, total_before, (uint32_t)produced, audio_a) == 1u);
      CHECK(superfriendo_core_snes_audio_copy(&b->state, total_before, (uint32_t)produced, audio_b) == 1u);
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
  superfriendo_core_snes *a = snap_new_machine(0x0123456789ABCDEFull, &image);
  s0_run_partition(&a->state, 150000u, 4093u);
  CHECK(a->state.snes_frame_id == 1u && a->state.snes_line >= 20u && a->state.snes_line <= 200u);
  CHECK(snap_compare_after_restore(a, image, SUPERFRIENDO_SNES_ROM_MIN_BYTES) >= 1u);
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
  superfriendo_core_snes *a = s0_new_dma_guest(0x0123456789ABCDEFull, &image);
  const uint8_t expected[4] = {0xA5u, 0x5Au, 0x3Cu, 0xC3u};
  uint32_t steps = 0u;
  uint32_t i;
  uint8_t *snap;
  const char *refusal;
  superfriendo_core_snes *b = (superfriendo_core_snes *)calloc(1u, sizeof(*b));
  CHECK(b != NULL);
  a->state.wram[0x0200u] = expected[0];
  a->state.wram[0x0201u] = expected[1];
  a->state.wram[0x0202u] = expected[2];
  a->state.wram[0x0203u] = expected[3];
  while (a->state.snes_dma_active == 0u && steps < 20000u) {
    CHECK(superfriendo_core_sys_run(&a->state, a->state.clock + 4u) == SUPERFRIENDO_RUN_TARGET);
    steps += 1u;
  }
  CHECK(a->state.snes_dma_active == 1u && a->state.snes_dma_remaining[0] > 0u && a->state.fault == SUPERFRIENDO_FAULT_NONE);
  CHECK(a->state.snes_vram[0] != expected[0] || a->state.snes_vram[1] != expected[1] ||
        a->state.snes_vram[2] != expected[2] || a->state.snes_vram[3] != expected[3]);
  snap = snap_take(a);
  /* the restored machine finishes the transfer */
  image_b = (uint8_t *)malloc(SUPERFRIENDO_SNES_ROM_MIN_BYTES);
  CHECK(image_b != NULL);
  memcpy(image_b, image, SUPERFRIENDO_SNES_ROM_MIN_BYTES);
  refusal = superfriendo_core_snes_power_on(b, 0x1111222233334444ull, image_b, SUPERFRIENDO_SNES_ROM_MIN_BYTES);
  CHECK(refusal == NULL && snap_restore_core(b, snap) == NULL);
  CHECK(b->state.snes_dma_active == 1u && b->state.snes_dma_remaining[0] == a->state.snes_dma_remaining[0]);
  for (i = 0u; i < 4u; i++) snap_chunk(&b->state, 4093u);
  CHECK(memcmp(b->state.snes_vram, expected, 4u) == 0 && b->state.wram[0x1F20u] == 0xD7u);
  free(snap);
  CHECK(snap_compare_after_restore(a, image, SUPERFRIENDO_SNES_ROM_MIN_BYTES) >= 1u);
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
  superfriendo_core_snes *a = apu_new_guest(0u, &image);
  superfriendo_core_sys *s = &a->state;
  uint32_t i;
  uint32_t nonzero = 0u;
  uint64_t applied_before;
  apu_run_frames(s, APU_RUN_FRAMES);
  applied_before = s->snes_input_applied;
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0001u, s->clock + 50000u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0002u, s->clock + 50000u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0FFFu, s->clock + 200000u) == SUPERFRIENDO_SNES_INPUT_OK);
  snap_chunk(s, 4093u);
  CHECK(s->snes_input_count == 3u && s->snes_input_applied == applied_before);
  for (i = 0u; i < SUPERFRIENDO_SNES_APU_RING_SAMPLES * 4u; i++) {
    if (s->snes_audio_ring[i] != 0u) nonzero += 1u;
  }
  CHECK(nonzero > 0u);
  CHECK(snap_compare_after_restore(a, image, SUPERFRIENDO_SNES_ROM_MIN_BYTES) >= 1u);
  CHECK(s->snes_input_applied == applied_before + 3u && s->snes_input_count == 0u);
  free(a);
  free(image);
}

/* Case snap.read-write-identity: read_state is the exact inverse of write_state for EVERY serialized byte position, including
 * fields the three guests of the capture cases never exercise (SPC700 timers, HDMA state, mode 7, DSP voice arrays). The payload
 * is filled with a deterministic xorshift64 stream (state 0x9E3779B97F4A7C15, shifts 13, 7, 17), then made valid: plan 11-01
 * patched the CPU words, pads and reserved words; plan 11-02 adds the overlay and the range-table patching (see the comment above
 * the case at the end of this file). Reading that payload and writing it back must give the same 528408 bytes. */
static void snap_put32_at(uint8_t *p, uint32_t at, uint32_t v) {
  p[at] = (uint8_t)v;
  p[at + 1u] = (uint8_t)(v >> 8);
  p[at + 2u] = (uint8_t)(v >> 16);
  p[at + 3u] = (uint8_t)(v >> 24);
}

static void snap_zero_section(uint8_t *p, const char *name, uint32_t delta, uint32_t length) {
  const superfriendo_state_section *sec = snap_section(name);
  uint32_t i;
  CHECK(delta + length <= sec->length);
  for (i = 0u; i < length; i++) p[sec->offset + delta + i] = 0u;
}

/* ======================================================================================================================
 * Plan 11-02: the per-field range table, the preflight differential, refusal atomicity and the facade-field rules.
 *
 * RANGE TABLE (written by hand from the consumers BEFORE the cases and BEFORE the validator in c/core/snap.inc; the same table with
 * its source lines is in docs/checks.md, "Per-field range table"). Column "src" below is S = sys.c, D = dsp.c,
 * P = spc700.c, B = bus.inc, Q = sched.inc (core and apu directories). A row that names a field names the whole contiguous array; the
 * hostile value goes into its LAST element (a loop bound one short is caught) and the largest legal value into the first and the last.
 * pf = 1 marks rows the scheduler preflight (snes_events_preflight, S:532-583) also rejects: the differential case proves that
 * the poked machine faults on its next advance as well. Bounds are written as numbers, never read from the core.
 *
 *   system   flat_bytes 0 | memsel 0..1 (B:295) | hold_owner 0..5 (B:336) | latch_cpu..latch_cpuint 0..0xFF (B:77) | probe_enabled 0..1 (Q:7)
 *   beam     line 0..261 | horizontal 0..1363 | vblank, pending_frame, nmi_status, irq_status 0..1 | ack_pending 0..2 | field 0..1 |
 *            region 1 | nmitimen no bit outside 0xB1 (S:1276) | h_timer, v_timer 0..0x1FF   (all pf except field, region, nmitimen)
 *   input    pad_buttons, manual_latched 0..0xFFF | manual_index 0..17 | manual_strobe, pad_read_pending 0..1 | auto_captured,
 *            auto_published 0..0xFFFF (pf); head, count, has_last, last_at, auto words, queue: scenario rows below
 *   ppu      inidisp 0..0x8F | bgmode bg1sc bg12nba vmain 0..0xFF | vram_addr 0..0x7FFF | cgram_addr 0..0xFF | cgram_latch 0..0xFF |
 *            cgram_write_high, cgram_read_high 0..1 | tm 0..0xFF | read_pending 0..9 | obsel 0..0xFF | oam_addr 0..0x3FF | oam_latch,
 *            ofs_latch, hofs_latch, bg2sc, bg3sc, bg34nba 0..0xFF | hofs[4], vofs[4] 0..0x3FF | window and colour words 0..0xFF |
 *            fixed[3] 0..31 | m7sel 0..0xFF | m7[4] 0..0xFFFF | m7x m7y m7hofs m7vofs 0..0x1FFF | m7_latch 0..0xFF |
 *            snes_ppu_mosaic, snes_ppu_setini, snes_ppu_bg4sc 0..0xFF | snes_ppu_stat 0..0x3FF | snes_ppu_beam 0..0x1FFFFF | multiply and
 *            divide words 0xFF, 0xFFFF, 0xFFFF, 0xFFFF   (pf for every row that S:537-555 lists)
 *   dma      regs (88 words) 0..0xFF | remaining[8] 0..65536 | pending_mask 0..0xFF | active 0..1 | channel 0..8 | pattern_index 0..3 |
 *            wrio_inv 0..0xFF and vram_prefetch 0..0xFFFF (plan 80-03, the inverted $4201 latch and the VRAM read buffer in
 *            former reserved words) |
 *            active-transfer relations (scenario rows)   hdma  enable 0..0xFF, state[8] 0..0x7F03 (pf, bits 8-15 hold the frame-start
 *            DMAP control latch, whose bit 7 is never latched: B-to-A is a refusal), wram port address 0..0x1FFFF
 *   spc700   flat 0 | ctl no bit outside 0x87 (P:74) | dsp_wr_flag 0..1 | timer_out[3] 0..15 | timer_div[0..1] 0..127, [2] 0..15 (P:105)
 *   s-dsp    v_counter[8] 0..65535 (D:202-204; 16 << 12 = 65536 is the first hostile value) | echo_pos 0..30719 (D:257; 15 * 2048 =
 *            30720 first hostile) | counter 0..0x77FF (D:166) | noise 0..0x7FFF | kon_latch 0..0xFF | v_mode 0..3 | v_on 0..1 |
 *            v_kon_delay 0..5 | v_env 0..0x7FF | v_buf, v_hist, fir_l, fir_r -16384..16383 | v_prev_out, out_l, out_r -32768..32767
 *   reserved words and pads: input_reserved0/1, input_reserved, audio_reserved,
 *            pad1..pad7, spc pad0[3], dsp pad0[8] zero (snapshot.reserved); pad0 0 or 4
 *   relations (scenario rows): event_cursor <= clock; audio epoch <= audio_clock <= clock; remainder < 2684659; frame_origin_total <=
 *            total; snes_apu_dsp_n == total; total <= clock; apu_cycles >= total * 32 + remainder * 32 / 2684659; input queue order
 *            and the last queued time; auto start/end rules; at most 262 pending lines; active DMA channel, pending bit, per-channel
 *            remaining against the count registers, pattern index below the mode's pattern length
 * ====================================================================================================================== */

/* Like snap_chunk but names the row on failure. */
static void snap_chunk_named(const char *what, superfriendo_core_sys *s, uint32_t chunk) {
  uint64_t target = s->clock + (uint64_t)chunk;
  uint32_t calls = 0u;
  while (s->clock < target) {
    uint64_t before = s->clock;
    uint32_t st = superfriendo_core_sys_run(s, target);
    if (st != SUPERFRIENDO_RUN_TARGET || s->fault != SUPERFRIENDO_FAULT_NONE)
      case_failf("%s: the advance after the legal value failed (status %u, fault %u)", what, (unsigned)st, (unsigned)s->fault);
    if (s->clock == before || ++calls > 4u) case_failf("%s: the advance made no progress", what);
  }
}

typedef struct snap_row {
  const char *name;
  size_t at;       /* offsetof(superfriendo_core_sys, first element) */
  uint32_t width;  /* bytes per element (1, 2, 4) */
  uint32_t count;  /* contiguous elements */
  int64_t lo;
  int64_t hi;
  const char *id;  /* refusal id for a hostile value */
  uint32_t pf;     /* 1: the scheduler preflight rejects the same value (advance faults) */
  uint32_t adv;    /* 1: a chunk is advanced after the largest legal value is restored */
} snap_row;

#define SNAP_R(n, m, w, c, lo, hi, id, pf, adv) {n, offsetof(superfriendo_core_sys, m), w, c, lo, hi, id, pf, adv}
#define SNAP_FIELD "snapshot.field"
#define SNAP_RESV "snapshot.reserved"

static const snap_row k_snap_rows[] = {
    /* system */
    SNAP_R("flat_bytes", flat_bytes, 4u, 1u, 0, 0, SNAP_FIELD, 0u, 1u),
    SNAP_R("memsel", memsel, 4u, 1u, 0, 1, SNAP_FIELD, 0u, 1u),
    SNAP_R("hold_owner", hold_owner, 4u, 1u, 0, 5, SNAP_FIELD, 0u, 1u),
    SNAP_R("latches", latch_cpu, 4u, 4u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("probe_enabled", probe_enabled, 4u, 1u, 0, 1, SNAP_FIELD, 0u, 0u),
    /* beam */
    SNAP_R("snes_line", snes_line, 4u, 1u, 0, 261, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_horizontal", snes_horizontal, 4u, 1u, 0, 1363, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_vblank", snes_vblank, 4u, 1u, 0, 1, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_pending_frame", snes_pending_frame, 4u, 1u, 0, 1, SNAP_FIELD, 0u, 1u), /* run zeroes it before the preflight */
    SNAP_R("snes_nmi_status", snes_nmi_status, 4u, 1u, 0, 1, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_irq_status", snes_irq_status, 4u, 1u, 0, 1, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ack_pending", snes_ack_pending, 4u, 1u, 0, 2, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_field", snes_field, 4u, 1u, 0, 1, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_region", snes_region, 4u, 1u, 1, 1, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_nmitimen", snes_nmitimen, 4u, 1u, 0, 0xB1, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_h_timer", snes_h_timer, 4u, 1u, 0, 0x1FF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_v_timer", snes_v_timer, 4u, 1u, 0, 0x1FF, SNAP_FIELD, 1u, 1u),
    /* input words that carry no relation */
    SNAP_R("snes_pad_buttons", snes_pad_buttons, 4u, 1u, 0, 0xFFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_manual_latched", snes_manual_latched, 4u, 1u, 0, 0xFFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_manual_index", snes_manual_index, 4u, 1u, 0, 17, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_manual_strobe", snes_manual_strobe, 4u, 1u, 0, 1, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_pad_read_pending", snes_pad_read_pending, 4u, 1u, 0, 1, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_auto_captured", snes_auto_captured, 4u, 1u, 0, 0xFFFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_auto_published", snes_auto_published, 4u, 1u, 0, 0xFFFF, SNAP_FIELD, 1u, 1u),
    /* PPU */
    SNAP_R("snes_ppu_inidisp", snes_ppu_inidisp, 4u, 1u, 0, 0x8F, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_bgmode", snes_ppu_bgmode, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_bg1sc", snes_ppu_bg1sc, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_bg12nba", snes_ppu_bg12nba, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_vmain", snes_ppu_vmain, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 0u),
    SNAP_R("snes_ppu_vram_addr", snes_ppu_vram_addr, 4u, 1u, 0, 0x7FFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_cgram_addr", snes_ppu_cgram_addr, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_cgram_latch", snes_ppu_cgram_latch, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_cgram_write_high", snes_ppu_cgram_write_high, 4u, 1u, 0, 1, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_cgram_read_high", snes_ppu_cgram_read_high, 4u, 1u, 0, 1, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_tm", snes_ppu_tm, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_read_pending", snes_ppu_read_pending, 4u, 1u, 0, 9, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_obsel", snes_ppu_obsel, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_oam_addr", snes_ppu_oam_addr, 4u, 1u, 0, 0x3FF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_oam_latch", snes_ppu_oam_latch, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_bg2sc", snes_ppu_bg2sc, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_bg3sc", snes_ppu_bg3sc, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_bg34nba", snes_ppu_bg34nba, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_ofs_latch", snes_ppu_ofs_latch, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_hofs_latch", snes_ppu_hofs_latch, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_hofs", snes_ppu_hofs, 4u, 4u, 0, 0x3FF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_vofs", snes_ppu_vofs, 4u, 4u, 0, 0x3FF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_w12sel", snes_ppu_w12sel, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_w34sel", snes_ppu_w34sel, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_wobjsel", snes_ppu_wobjsel, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_wh", snes_ppu_wh, 4u, 4u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_wbglog", snes_ppu_wbglog, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_wobjlog", snes_ppu_wobjlog, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_ts", snes_ppu_ts, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_tmw", snes_ppu_tmw, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_tsw", snes_ppu_tsw, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_cgwsel", snes_ppu_cgwsel, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_cgadsub", snes_ppu_cgadsub, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_fixed", snes_ppu_fixed, 4u, 3u, 0, 31, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_m7sel", snes_ppu_m7sel, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_m7", snes_ppu_m7, 4u, 4u, 0, 0xFFFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_m7x", snes_ppu_m7x, 4u, 1u, 0, 0x1FFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_m7y", snes_ppu_m7y, 4u, 1u, 0, 0x1FFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_m7hofs", snes_ppu_m7hofs, 4u, 1u, 0, 0x1FFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_m7vofs", snes_ppu_m7vofs, 4u, 1u, 0, 0x1FFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_m7_latch", snes_ppu_m7_latch, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_ppu_mosaic", snes_ppu_mosaic, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_setini", snes_ppu_setini, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_wrmpya", snes_wrmpya, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_wrdiv", snes_wrdiv, 4u, 1u, 0, 0xFFFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_rddiv", snes_rddiv, 4u, 1u, 0, 0xFFFF, SNAP_FIELD, 1u, 1u),
    SNAP_R("snes_rdmpy", snes_rdmpy, 4u, 1u, 0, 0xFFFF, SNAP_FIELD, 1u, 1u),
    /* DMA and HDMA (the active-transfer relations are scenario rows) */
    SNAP_R("snes_dma_regs", snes_dma_regs, 4u, 88u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_dma_remaining", snes_dma_remaining, 4u, 8u, 0, 65536, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_dma_channel", snes_dma_channel, 4u, 1u, 0, 8, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_dma_pattern_index", snes_dma_pattern_index, 4u, 1u, 0, 3, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_hdma_enable", snes_hdma_enable, 4u, 1u, 0, 0xFF, SNAP_FIELD, 1u, 0u),
    SNAP_R("snes_hdma_state", snes_hdma_state, 4u, 8u, 0, 0x7F03, SNAP_FIELD, 1u, 1u),
    /* SPC700 */
    SNAP_R("spc_flat", snes_spc.flat, 1u, 1u, 0, 0, SNAP_FIELD, 0u, 1u),
    SNAP_R("spc_ctl", snes_spc.ctl, 1u, 1u, 0, 0x87, SNAP_FIELD, 0u, 1u),
    SNAP_R("spc_dsp_wr_flag", snes_spc.dsp_wr_flag, 1u, 1u, 0, 1, SNAP_FIELD, 0u, 1u),
    SNAP_R("spc_timer_out", snes_spc.timer_out, 1u, 3u, 0, 15, SNAP_FIELD, 0u, 1u),
    SNAP_R("spc_timer_div01", snes_spc.timer_div, 2u, 2u, 0, 127, SNAP_FIELD, 0u, 1u),
    SNAP_R("spc_timer_div2", snes_spc.timer_div[2], 2u, 1u, 0, 15, SNAP_FIELD, 0u, 1u),
    /* S-DSP */
    SNAP_R("dsp_v_counter", snes_dsp.v_counter, 4u, 8u, 0, 65535, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_echo_pos", snes_dsp.echo_pos, 4u, 1u, 0, 30719, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_counter", snes_dsp.counter, 4u, 1u, 0, 0x77FF, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_noise", snes_dsp.noise, 4u, 1u, 0, 0x7FFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_kon_latch", snes_dsp.kon_latch, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_v_mode", snes_dsp.v_mode, 1u, 8u, 0, 3, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_v_on", snes_dsp.v_on, 1u, 8u, 0, 1, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_v_kon_delay", snes_dsp.v_kon_delay, 1u, 8u, 0, 5, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_v_env", snes_dsp.v_env, 4u, 8u, 0, 0x7FF, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_v_buf", snes_dsp.v_buf, 4u, 128u, -16384, 16383, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_v_hist", snes_dsp.v_hist, 4u, 24u, -16384, 16383, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_fir_l", snes_dsp.fir_l, 4u, 8u, -16384, 16383, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_fir_r", snes_dsp.fir_r, 4u, 8u, -16384, 16383, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_v_prev_out", snes_dsp.v_prev_out, 4u, 8u, -32768, 32767, SNAP_FIELD, 0u, 1u),
    SNAP_R("dsp_out", snes_dsp.out_l, 4u, 2u, -32768, 32767, SNAP_FIELD, 0u, 1u),
    /* reserved and pad words: zero rules (snapshot.reserved) */
    SNAP_R("pad1_to_pad7", pad1, 4u, 7u, 0, 0, SNAP_RESV, 0u, 1u),
    SNAP_R("input_reserved0", snes_input_reserved0, 4u, 1u, 0, 0, SNAP_RESV, 0u, 1u),
    SNAP_R("input_reserved", snes_input_reserved, 8u, 1u, 0, 0, SNAP_RESV, 0u, 1u),
    SNAP_R("input_reserved1", snes_input_reserved1, 8u, 1u, 0, 0, SNAP_RESV, 0u, 1u),
    SNAP_R("audio_reserved", snes_audio_reserved, 4u, 1u, 0, 0, SNAP_RESV, 1u, 1u),
    SNAP_R("ppu2_bg4sc", snes_ppu_bg4sc, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_beam", snes_ppu_beam, 4u, 1u, 0, 0x1FFFFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("snes_ppu_stat", snes_ppu_stat, 4u, 1u, 0, 0x3FF, SNAP_FIELD, 0u, 1u),
    SNAP_R("wram_port_addr", snes_wram_port_addr, 4u, 1u, 0, 0x1FFFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("wrio_inv", snes_wrio_inv, 4u, 1u, 0, 0xFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("vram_prefetch", snes_vram_prefetch, 4u, 1u, 0, 0xFFFF, SNAP_FIELD, 0u, 1u),
    SNAP_R("spc_pad0", snes_spc.pad0, 1u, 3u, 0, 0, SNAP_RESV, 0u, 1u),
    SNAP_R("dsp_pad0", snes_dsp.pad0, 1u, 8u, 0, 0, SNAP_RESV, 0u, 1u),
};
#define SNAP_ROW_COUNT ((uint32_t)(sizeof k_snap_rows / sizeof k_snap_rows[0]))

static void snap_poke(superfriendo_core_sys *s, size_t at, uint32_t width, int64_t v) {
  uint8_t *p = (uint8_t *)s + at;
  uint64_t u = (uint64_t)v;
  uint32_t i;
  for (i = 0u; i < width; i++) p[i] = (uint8_t)(u >> (8u * i)); /* little-endian hosts only: arm64, x86_64, wasm32 */
}

/* which: 0 = largest legal value in the first and last element, 1 = first value above the range in the last element,
 * 2 = first value below the range in the last element (rows with a non-zero lower bound or a negative one). */
static void snap_apply_row(const snap_row *r, superfriendo_core_sys *s, uint32_t which) {
  size_t last = r->at + (size_t)(r->count - 1u) * r->width;
  if (which == 0u) {
    snap_poke(s, r->at, r->width, r->hi);
    snap_poke(s, last, r->width, r->hi);
  } else if (which == 1u) {
    snap_poke(s, last, r->width, r->hi + 1);
  } else {
    snap_poke(s, last, r->width, r->lo - 1);
  }
}

static uint32_t snap_row_has_low(const snap_row *r) { return r->lo != 0 ? 1u : 0u; }

/* ---- scenario rows: a hostile value that needs a relation, built by hand on one of two base machines ---- */

typedef void (*snap_scn_fn)(superfriendo_core_snes *m, uint32_t bad);

typedef struct snap_scn {
  const char *name;
  snap_scn_fn fn;  /* bad = 1 writes the violating state, bad = 0 the largest legal neighbour */
  uint32_t kind;   /* 0 audio guest, 1 DMA guest caught mid-transfer */
  const char *id;
  uint32_t pf;     /* 1: the advance of the bad machine faults (preflight or the DMA service invariant) */
} snap_scn;

static uint64_t snap_apu_target(const superfriendo_core_sys *s) {
  return s->snes_audio_samples_total * 32u + ((uint64_t)s->snes_audio_remainder * 32u) / 2684659u;
}

static void scn_event_cursor(superfriendo_core_snes *m, uint32_t bad) { m->state.snes_event_cursor = m->state.clock + (bad != 0u ? 1u : 0u); }
static void scn_audio_clock(superfriendo_core_snes *m, uint32_t bad) { m->state.snes_audio_clock = m->state.clock + (bad != 0u ? 1u : 0u); }
static void scn_audio_epoch(superfriendo_core_snes *m, uint32_t bad) {
  m->state.snes_audio_epoch = m->state.snes_audio_clock + (bad != 0u ? 1u : 0u);
}
static void scn_audio_remainder(superfriendo_core_snes *m, uint32_t bad) {
  m->state.snes_audio_remainder = bad != 0u ? 2684659u : 2684658u; /* 2684659 is the denominator; legal values stop one below */
  m->state.snes_apu_cycles = snap_apu_target(&m->state) + 64u;     /* keep the catch-up target satisfied for the legal value */
}
static void scn_audio_origin(superfriendo_core_snes *m, uint32_t bad) {
  m->state.snes_audio_frame_origin_total = m->state.snes_audio_samples_total + (bad != 0u ? 1u : 0u);
}
static void scn_dsp_n(superfriendo_core_snes *m, uint32_t bad) {
  if (bad != 0u) m->state.snes_apu_dsp_n = m->state.snes_audio_samples_total + 1u;
}
static void scn_total_gt_clock(superfriendo_core_snes *m, uint32_t bad) {
  if (bad != 0u) {
    m->state.snes_audio_samples_total = m->state.clock + 1u;
    m->state.snes_apu_dsp_n = m->state.snes_audio_samples_total;
    m->state.snes_apu_cycles = snap_apu_target(&m->state);
  }
}
static void scn_apu_cycles(superfriendo_core_snes *m, uint32_t bad) {
  m->state.snes_apu_cycles = snap_apu_target(&m->state) - (bad != 0u ? 1u : 0u);
}
static void scn_head(superfriendo_core_snes *m, uint32_t bad) { m->state.snes_input_head = bad != 0u ? 16u : 15u; }
static void scn_count(superfriendo_core_snes *m, uint32_t bad) {
  uint32_t i;
  /* all sixteen events at ONE time: with count = 17 the loop reads the head slot a second time (index (head + 16) % 16), and every other
   * condition (order, last_at, has_last, state bits, cursor) still holds, so only `count > SUPERFRIENDO_SNES_INPUT_QUEUE_CAP` can refuse
   * (the earlier row used rising times, so the order check refused it first: verifier W2, mutant count > CAP + 1 survived) */
  for (i = 0u; i < 16u; i++) CHECK(superfriendo_core_snes_queue_input(&m->state, 0u, 1u + i, m->state.clock + 100000u) == SUPERFRIENDO_SNES_INPUT_OK);
  if (bad != 0u) m->state.snes_input_count = 17u;
}
static void scn_queue_order(superfriendo_core_snes *m, uint32_t bad) {
  /* three events at +5000, +9000, +9500; the bad machine moves the THIRD to +7000 (before the second) and sets last_at to the same value,
   * so has_last, last_at == the final slot, and every time at or after the cursor still hold: only the ascending-order test can refuse
   * [5000, 9000, 7000] (the earlier row put the second event before the first and also broke last_at, which refused it first) */
  CHECK(superfriendo_core_snes_queue_input(&m->state, 0u, 0x0001u, m->state.clock + 5000u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&m->state, 0u, 0x0002u, m->state.clock + 9000u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&m->state, 0u, 0x0003u, m->state.clock + 9500u) == SUPERFRIENDO_SNES_INPUT_OK);
  if (bad != 0u) {
    m->state.snes_input_at[(m->state.snes_input_head + 2u) % 16u] = m->state.clock + 7000u;
    m->state.snes_input_last_at = m->state.clock + 7000u;
  }
}
static void scn_queue_cursor(superfriendo_core_snes *m, uint32_t bad) {
  CHECK(superfriendo_core_snes_queue_input(&m->state, 0u, 0x0001u, m->state.clock + 5000u) == SUPERFRIENDO_SNES_INPUT_OK);
  if (bad != 0u) {
    m->state.snes_input_at[m->state.snes_input_head] = m->state.snes_event_cursor - 1u;
    m->state.snes_input_last_at = m->state.snes_event_cursor - 1u;
  }
}
static void scn_queue_state(superfriendo_core_snes *m, uint32_t bad) {
  CHECK(superfriendo_core_snes_queue_input(&m->state, 0u, 0x0FFFu, m->state.clock + 5000u) == SUPERFRIENDO_SNES_INPUT_OK);
  if (bad != 0u) m->state.snes_input_state[m->state.snes_input_head] = 0x1000u;
}
static void scn_queue_last(superfriendo_core_snes *m, uint32_t bad) {
  CHECK(superfriendo_core_snes_queue_input(&m->state, 0u, 0x0001u, m->state.clock + 5000u) == SUPERFRIENDO_SNES_INPUT_OK);
  if (bad != 0u) m->state.snes_input_last_at += 1u;
}
static void scn_queue_nolast(superfriendo_core_snes *m, uint32_t bad) {
  CHECK(superfriendo_core_snes_queue_input(&m->state, 0u, 0x0001u, m->state.clock + 5000u) == SUPERFRIENDO_SNES_INPUT_OK);
  if (bad != 0u) m->state.snes_input_has_last = 0u;
}
static void scn_last_max(superfriendo_core_snes *m, uint32_t bad) {
  m->state.snes_input_has_last = 1u;
  m->state.snes_input_last_at = ((uint64_t)1u << 62) + (bad != 0u ? 1u : 0u); /* SUPERFRIENDO_RUN_TARGET_MAX is 2^62 */
}
static void scn_auto_busy(superfriendo_core_snes *m, uint32_t bad) {
  m->state.snes_auto_busy = 1u;
  m->state.snes_auto_start_at = bad != 0u ? m->state.clock + 1000u : 0u;
  m->state.snes_auto_end_at = m->state.clock + 2000u;
}
static void scn_auto_idle_end(superfriendo_core_snes *m, uint32_t bad) {
  m->state.snes_auto_busy = 0u;
  m->state.snes_auto_start_at = bad != 0u ? 0u : m->state.clock + 1000u;
  m->state.snes_auto_end_at = bad != 0u ? m->state.clock + 5000u : m->state.clock + 2000u;
}
static void scn_auto_order(superfriendo_core_snes *m, uint32_t bad) {
  m->state.snes_auto_busy = 0u;
  m->state.snes_auto_start_at = m->state.clock + (bad != 0u ? 3000u : 2000u);
  m->state.snes_auto_end_at = m->state.clock + 2000u;
}
static void scn_auto_cursor(superfriendo_core_snes *m, uint32_t bad) {
  m->state.snes_auto_busy = 0u;
  m->state.snes_auto_start_at = bad != 0u ? m->state.snes_event_cursor - 1u : m->state.snes_event_cursor;
  m->state.snes_auto_end_at = m->state.clock + 2000u;
}
static void scn_next_line_one(superfriendo_core_snes *m, uint32_t bad) {
  /* a boundary state has no pending line: next_line_clock must exceed the clock (settle leaves it above) */
  m->state.snes_next_line_clock = m->state.clock + (bad != 0u ? 0u : 1u);
}
static void scn_next_line_many(superfriendo_core_snes *m, uint32_t bad) {
  /* 262 pending lines is the most the preflight catch-up counts; the advance still faults because the audio clock sits at the clock,
   * after the first line event it would have to process (the drift this plan found between the preflight and the real settle) */
  if (bad != 0u) {
    m->state.snes_next_line_clock = m->state.clock - (uint64_t)1364u * 261u;
    m->state.snes_last_frame_clock = 0u;
  }
}
static void scn_cursor_behind(superfriendo_core_snes *m, uint32_t bad) { m->state.snes_event_cursor = m->state.clock - (bad != 0u ? 1u : 0u); }
static void scn_audio_clock_behind(superfriendo_core_snes *m, uint32_t bad) { m->state.snes_audio_clock = m->state.clock - (bad != 0u ? 1u : 0u); }
static void scn_applied(superfriendo_core_snes *m, uint32_t bad) {
  /* one queued event due exactly now; applied + due must not overflow (S:583) */
  CHECK(superfriendo_core_snes_queue_input(&m->state, 0u, 0x0001u, m->state.clock) == SUPERFRIENDO_SNES_INPUT_OK);
  m->state.snes_input_applied = bad != 0u ? UINT64_MAX : UINT64_MAX - 1u;
}
static void scn_pad0(superfriendo_core_snes *m, uint32_t bad) { m->state.pad0 = bad != 0u ? 1u : 4u; }
static void scn_pad0_eight(superfriendo_core_snes *m, uint32_t bad) { m->state.pad0 = bad != 0u ? 8u : 0u; }
/* DMA guest mid-transfer: channel 0, mode 1 (pattern length 2), pending mask 1 */
static void scn_dma_channel8(superfriendo_core_snes *m, uint32_t bad) { if (bad != 0u) m->state.snes_dma_channel = 8u; }
static void scn_dma_bit_clear(superfriendo_core_snes *m, uint32_t bad) { if (bad != 0u) m->state.snes_dma_pending_mask = 0u; }
static void scn_dma_remaining0(superfriendo_core_snes *m, uint32_t bad) { if (bad != 0u) m->state.snes_dma_remaining[0] = 0u; }
static void scn_dma_count(superfriendo_core_snes *m, uint32_t bad) { if (bad != 0u) m->state.snes_dma_regs[0][5] ^= 1u; }
static void scn_dma_pattern(superfriendo_core_snes *m, uint32_t bad) { m->state.snes_dma_pattern_index = bad != 0u ? 2u : 1u; }
static void scn_dma_other(superfriendo_core_snes *m, uint32_t bad) { if (bad != 0u) m->state.snes_dma_remaining[7] = 1u; }
static void scn_dma_active2(superfriendo_core_snes *m, uint32_t bad) { if (bad != 0u) m->state.snes_dma_active = 2u; }

static const snap_scn k_snap_scns[] = {
    {"event_cursor", scn_event_cursor, 0u, SNAP_FIELD, 1u},
    {"audio_clock", scn_audio_clock, 0u, SNAP_FIELD, 1u},
    {"audio_epoch", scn_audio_epoch, 0u, SNAP_FIELD, 1u},
    {"audio_remainder", scn_audio_remainder, 0u, SNAP_FIELD, 1u},
    {"audio_frame_origin", scn_audio_origin, 0u, SNAP_FIELD, 1u},
    {"apu_dsp_n", scn_dsp_n, 0u, SNAP_FIELD, 1u},
    {"audio_total_over_clock", scn_total_gt_clock, 0u, SNAP_FIELD, 0u},
    {"apu_cycles_target", scn_apu_cycles, 0u, SNAP_FIELD, 0u},
    {"input_head", scn_head, 0u, SNAP_FIELD, 1u},
    {"input_count", scn_count, 0u, SNAP_FIELD, 1u},
    {"queue_order", scn_queue_order, 0u, SNAP_FIELD, 1u},
    {"queue_before_cursor", scn_queue_cursor, 0u, SNAP_FIELD, 1u},
    {"queue_state_bit", scn_queue_state, 0u, SNAP_FIELD, 1u},
    {"queue_last_at", scn_queue_last, 0u, SNAP_FIELD, 1u},
    {"queue_no_has_last", scn_queue_nolast, 0u, SNAP_FIELD, 1u},
    {"input_last_at_max", scn_last_max, 0u, SNAP_FIELD, 1u},
    {"auto_busy_start", scn_auto_busy, 0u, SNAP_FIELD, 1u},
    {"auto_idle_end", scn_auto_idle_end, 0u, SNAP_FIELD, 1u},
    {"auto_start_after_end", scn_auto_order, 0u, SNAP_FIELD, 1u},
    {"auto_start_before_cursor", scn_auto_cursor, 0u, SNAP_FIELD, 1u},
    {"next_line_pending_one", scn_next_line_one, 0u, SNAP_FIELD, 0u},
    {"next_line_pending_many", scn_next_line_many, 0u, SNAP_FIELD, 1u},
    {"event_cursor_behind", scn_cursor_behind, 0u, SNAP_FIELD, 0u},
    {"audio_clock_behind", scn_audio_clock_behind, 0u, SNAP_FIELD, 0u},
    {"input_applied_overflow", scn_applied, 0u, SNAP_FIELD, 1u},
    {"pad0_one", scn_pad0, 0u, SNAP_FIELD, 0u},
    {"pad0_eight", scn_pad0_eight, 0u, SNAP_FIELD, 0u},
    {"dma_channel8_active", scn_dma_channel8, 1u, SNAP_FIELD, 1u},
    {"dma_pending_bit_clear", scn_dma_bit_clear, 1u, SNAP_FIELD, 1u},
    {"dma_remaining_zero", scn_dma_remaining0, 1u, SNAP_FIELD, 1u},
    {"dma_count_mismatch", scn_dma_count, 1u, SNAP_FIELD, 0u},
    {"dma_pattern_index_len", scn_dma_pattern, 1u, SNAP_FIELD, 0u},
    {"dma_other_remaining", scn_dma_other, 1u, SNAP_FIELD, 0u},
    {"dma_active_two", scn_dma_active2, 1u, SNAP_FIELD, 0u},
};
#define SNAP_SCN_COUNT ((uint32_t)(sizeof k_snap_scns / sizeof k_snap_scns[0]))

/* Two base machines (kind 0: the audio guest after 3 frames and one 1364-clock chunk, a non-empty ring and live DSP; kind 1: the
 * DMA guest caught inside its transfer) and a destination of each kind, plus scratch for the mutated copy and the payload. */
typedef struct snap_bench {
  uint8_t *image[4];
  superfriendo_core_snes *base[2];
  superfriendo_core_snes *dst[2];
  superfriendo_core_snes *work;
  uint8_t *payload;
} snap_bench;

static superfriendo_core_snes *snap_dma_caught(uint8_t **image_out) {
  superfriendo_core_snes *m = s0_new_dma_guest(0x0123456789ABCDEFull, image_out);
  uint32_t steps = 0u;
  m->state.wram[0x0200u] = 0xA5u;
  m->state.wram[0x0201u] = 0x5Au;
  m->state.wram[0x0202u] = 0x3Cu;
  m->state.wram[0x0203u] = 0xC3u;
  while (m->state.snes_dma_active == 0u && steps < 20000u) {
    CHECK(superfriendo_core_sys_run(&m->state, m->state.clock + 4u) == SUPERFRIENDO_RUN_TARGET);
    steps += 1u;
  }
  CHECK(m->state.snes_dma_active == 1u && m->state.snes_dma_remaining[0] > 0u && m->state.fault == SUPERFRIENDO_FAULT_NONE);
  return m;
}

static void snap_bench_open(snap_bench *b) {
  b->base[0] = apu_new_guest(0u, &b->image[0]);
  apu_run_frames(&b->base[0]->state, APU_RUN_FRAMES);
  snap_chunk(&b->base[0]->state, 1364u);
  b->dst[0] = apu_new_guest(0u, &b->image[1]);
  b->base[1] = snap_dma_caught(&b->image[2]);
  b->dst[1] = s0_new_dma_guest(0x1111222233334444ull, &b->image[3]);
  b->work = (superfriendo_core_snes *)malloc(sizeof(*b->work));
  b->payload = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(b->work != NULL && b->payload != NULL);
}

static void snap_bench_close(snap_bench *b) {
  uint32_t i;
  for (i = 0u; i < 2u; i++) {
    free(b->base[i]);
    free(b->dst[i]);
  }
  for (i = 0u; i < 4u; i++) free(b->image[i]);
  free(b->work);
  free(b->payload);
}

/* Copies the base machine of `kind` into the work machine. */
static superfriendo_core_snes *snap_work(snap_bench *b, uint32_t kind) {
  memcpy(b->work, b->base[kind], sizeof(*b->work));
  return b->work;
}

/* Serializes the work machine and restores it into the destination of `kind` through the payload-level reader. */
static const char *snap_restore_work(snap_bench *b, uint32_t kind) {
  CHECK(superfriendo_core_sys_write_state(&b->work->state, b->payload, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  return superfriendo_core_sys_read_state(&b->dst[kind]->state, b->payload, SUPERFRIENDO_SNES_STATE_BYTES);
}

static void snap_expect_refusal(const char *what, const char *got, const char *want) {
  if (got == NULL) case_failf("%s: restore accepted a hostile value (expected %s)", what, want);
  if (strcmp(got, want) != 0) case_failf("%s: refusal %s, expected %s", what, got, want);
}

/* Case snap.field-ranges: for every row of the range table (rows whose id is snapshot.field) and every scenario row, the first value
 * above the range (and below it where the row has a lower bound) is refused with the row's id; the largest legal value is accepted
 * by the same restore path and, where the row says so, the restored machine then advances one 1364-clock chunk without a fault.
 * The destination is checked after each refusal: its serialization equals what it held before. The base machines are valid (their
 * own restore is accepted before the loop: the control that proves the harness can accept). Negative control: the harness runs the
 * table against an unmodified copy and expects acceptance, so a refusal that comes from the copy itself fails loudly. */
static void snap_check_one_row(snap_bench *b, uint32_t kind, const snap_row *r, const superfriendo_core_snes *keep) {
  uint32_t which;
  const char *got;
  (void)kind;
  for (which = 1u; which <= 2u; which++) {
    if (which == 2u && snap_row_has_low(r) == 0u) continue;
    memcpy((void *)keep, b->dst[0], sizeof(*keep)); /* a raw copy: a refused restore must leave every byte of the destination as it was */
    snap_work(b, 0u);
    snap_apply_row(r, &b->work->state, which);
    got = snap_restore_work(b, 0u);
    snap_expect_refusal(r->name, got, r->id);
    if (memcmp(keep, b->dst[0], sizeof(*keep)) != 0) case_failf("%s: a refused restore changed the destination", r->name);
  }
  snap_work(b, 0u);
  snap_apply_row(r, &b->work->state, 0u);
  got = snap_restore_work(b, 0u);
  if (got != NULL) case_failf("%s: the largest legal value was refused (%s)", r->name, got);
  if (r->adv != 0u) {
    snap_chunk_named(r->name, &b->dst[0]->state, 1364u);
  }
}

static void snap_run_rows(const char *id, uint32_t *ran) {
  snap_bench b;
  superfriendo_core_snes *keep = (superfriendo_core_snes *)malloc(sizeof(*keep));
  uint32_t i;
  CHECK(keep != NULL);
  snap_bench_open(&b);
  /* control: the unmodified base restores and advances */
  snap_work(&b, 0u);
  CHECK(snap_restore_work(&b, 0u) == NULL);
  snap_chunk(&b.dst[0]->state, 1364u);
  for (i = 0u; i < SNAP_ROW_COUNT; i++) {
    if (strcmp(k_snap_rows[i].id, id) != 0) continue;
    snap_check_one_row(&b, 0u, &k_snap_rows[i], keep);
    /* the next row starts from a clean destination */
    snap_work(&b, 0u);
    CHECK(snap_restore_work(&b, 0u) == NULL);
    *ran += 1u;
  }
  free(keep);
  snap_bench_close(&b);
}

static void snap_run_scns(uint32_t *ran, uint32_t differential) {
  snap_bench b;
  uint32_t i;
  const char *got;
  snap_bench_open(&b);
  for (i = 0u; i < SNAP_SCN_COUNT; i++) {
    const snap_scn *sc = &k_snap_scns[i];
    superfriendo_core_snes *w;
    if (differential != 0u && sc->pf == 0u) continue;
    /* (b) the bad state is refused */
    w = snap_work(&b, sc->kind);
    sc->fn(w, 1u);
    got = snap_restore_work(&b, sc->kind);
    snap_expect_refusal(sc->name, got, sc->id);
    if (differential != 0u) {
      /* (a) the same bad state faults on its next advance */
      w = snap_work(&b, sc->kind);
      sc->fn(w, 1u);
      (void)superfriendo_core_sys_run(&w->state, w->state.clock + 1364u);
      if (w->state.fault == SUPERFRIENDO_FAULT_NONE) case_failf("%s: restore refuses but the advance of the bad machine does not fault", sc->name);
    }
    /* (c) the largest legal neighbour is accepted and advances without a fault */
    w = snap_work(&b, sc->kind);
    sc->fn(w, 0u);
    got = snap_restore_work(&b, sc->kind);
    if (got != NULL) case_failf("%s: the legal neighbour was refused (%s)", sc->name, got);
    snap_chunk_named(sc->name, &b.dst[sc->kind]->state, 1364u);
    if (differential != 0u) {
      w = snap_work(&b, sc->kind);
      sc->fn(w, 0u);
      snap_chunk_named(sc->name, &w->state, 1364u);
    }
    *ran += 1u;
  }
  snap_bench_close(&b);
}

static void case_snap_field_ranges(void) {
  uint32_t ran = 0u;
  snap_bench b;
  uint32_t code;
  snap_run_rows(SNAP_FIELD, &ran);
  snap_run_scns(&ran, 0u);
  /* the table has 102 field rows (97 at plan 22-02, plus snes_ppu_setini at plan 46-01, plus the $2180 WRAM port
   * address at plan 49-01, plus snes_ppu_bg4sc at plan 59-01, plus snes_ppu_stat at plan 60-01, plus snes_ppu_beam
   * at plan 61-01) and 34 scenario rows; a dropped row would lower the count */
  CHECK(ran == 104u + 34u);
  /* The read_pending row's largest legal value is 9 (the $213F/$213C/$213D post-read codes at plan 61-01), and every
   * accepted code 7, 8 and 9 must restore, not only the hi value the row loop probes. */
  snap_bench_open(&b);
  for (code = 7u; code <= 9u; code++) {
    snap_work(&b, 0u);
    b.work->state.snes_ppu_read_pending = code;
    CHECK(snap_restore_work(&b, 0u) == NULL);
  }
  snap_bench_close(&b);
}

/* Case snap.reserved-words: every zero-validated word set to 1 in its last element is refused as snapshot.reserved and the zero
 * value is accepted; pad0 = 4 is accepted, pad0 = 1 and 8 are refused as snapshot.field (scenario rows pad0_one and pad0_eight run in
 * snap.field-ranges; here the accepted values are asserted explicitly). The count is seven reserved ROWS: at plan 61-01 the
 * former hdma_reserved word left the zero-validated set and became the ranged snes_ppu_beam field row, and at plan 80-03 the
 * former DMA reserved words became the ranged wrio_inv and vram_prefetch field rows. */
static void case_snap_reserved_words(void) {
  uint32_t ran = 0u;
  snap_bench b;
  snap_run_rows(SNAP_RESV, &ran);
  CHECK(ran == 7u);
  snap_bench_open(&b);
  snap_work(&b, 0u);
  b.work->state.pad0 = 4u;
  CHECK(snap_restore_work(&b, 0u) == NULL && b.dst[0]->state.pad0 == 4u);
  snap_work(&b, 0u);
  b.work->state.pad0 = 0u;
  CHECK(snap_restore_work(&b, 0u) == NULL && b.dst[0]->state.pad0 == 0u);
  snap_work(&b, 0u);
  b.work->state.pad0 = 1u;
  snap_expect_refusal("pad0=1", snap_restore_work(&b, 0u), SNAP_FIELD);
  snap_work(&b, 0u);
  b.work->state.pad0 = 8u;
  snap_expect_refusal("pad0=8", snap_restore_work(&b, 0u), SNAP_FIELD);
  snap_bench_close(&b);
}

/* Case snap.fault-refused: (1) a machine driven to a real fault (snes_line poked to 262 on a copy, one advance: the preflight
 * rejects it and the sticky fault is TIME_RANGE, value 3) cannot be snapshotted: superfriendo_core_snes_snapshot_write returns 0 with
 * snapshot.fault and writes nothing (the buffer keeps its 0xEE fill). (2) A valid payload with the CPU fault word (payload offset
 * 56 + 52 = 108) set to 1, 2 and 3 is refused as snapshot.fault by the payload reader, and with pins_emx (offset 56 + 48 = 104)
 * set to 16 as well. The control is the unpatched payload, accepted. Faults 1 and 2 are payload edits only: the write side
 * check is the single comparison fault != 0, so one real fault proves it for every value. */
static void case_snap_fault_refused(void) {
  snap_bench b;
  uint32_t i;
  uint32_t k;
  const char *why = NULL;
  uint8_t *buf = (uint8_t *)malloc(SNAP_BYTES);
  static const uint32_t faults[3] = {1u, 2u, 3u};
  CHECK(buf != NULL);
  snap_bench_open(&b);
  snap_work(&b, 0u);
  b.work->state.snes_line = 262u;
  CHECK(superfriendo_core_sys_run(&b.work->state, b.work->state.clock + 1364u) == SUPERFRIENDO_RUN_FAULT);
  CHECK(b.work->state.fault == SUPERFRIENDO_FAULT_TIME_RANGE && SUPERFRIENDO_FAULT_TIME_RANGE == 3u);
  memset(buf, 0xEE, SNAP_BYTES);
  CHECK(superfriendo_core_snes_snapshot_write(b.work, 1u, 0u, 0u, buf, SNAP_BYTES, &why) == 0u);
  CHECK(why != NULL && strcmp(why, "snapshot.fault") == 0);
  for (i = 0u; i < SNAP_BYTES; i++) {
    if (buf[i] != 0xEEu) case_failf("a refused snapshot wrote byte %u", (unsigned)i);
  }
  snap_work(&b, 0u);
  CHECK(superfriendo_core_sys_write_state(&b.work->state, b.payload, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_sys_read_state(&b.dst[0]->state, b.payload, SUPERFRIENDO_SNES_STATE_BYTES) == NULL);
  for (k = 0u; k < 3u; k++) {
    snap_work(&b, 0u);
    CHECK(superfriendo_core_sys_write_state(&b.work->state, b.payload, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
    CHECK(snap_u32(b.payload, 108u) == 0u);
    snap_put32_at(b.payload, 108u, faults[k]);
    snap_expect_refusal("payload fault", superfriendo_core_sys_read_state(&b.dst[0]->state, b.payload, SUPERFRIENDO_SNES_STATE_BYTES), "snapshot.fault");
  }
  snap_work(&b, 0u);
  CHECK(superfriendo_core_sys_write_state(&b.work->state, b.payload, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(snap_u32(b.payload, 104u) == 0u);
  snap_put32_at(b.payload, 104u, 16u);
  snap_expect_refusal("pins_emx", superfriendo_core_sys_read_state(&b.dst[0]->state, b.payload, SUPERFRIENDO_SNES_STATE_BYTES), "snapshot.fault");
  snap_bench_close(&b);
  free(buf);
}

/* Case snap.facade-fields: the three facade scalars are written into the header of snapshots of the audio base machine (clock C,
 * samples T read from the machine) and restored through superfriendo_core_snes_snapshot_restore: advanced = 2, advanced = 1 on a machine at
 * clock 0, advanced = 0 on a machine with clock above 0, last_audio_samples = 8193 on a machine with T = 9000 (the cap), last_audio_samples
 * = T + 1, last_master_delta = C + 1 are each refused as snapshot.facade and each boundary value (advanced 0 at clock 0, advanced 1 at
 * clock above 0, last_audio_samples 8192 with T = 9000, last_audio_samples = T, last_master_delta = C) is accepted. */
static const char *snap_facade_try(snap_bench *b, const superfriendo_core_snes *src, uint32_t adv, uint32_t aud, uint64_t delta) {
  uint8_t *buf = (uint8_t *)malloc(SNAP_BYTES);
  const char *why = NULL;
  const char *got;
  CHECK(buf != NULL);
  CHECK(superfriendo_core_snes_snapshot_write(src, adv, aud, delta, buf, SNAP_BYTES, &why) == SNAP_BYTES);
  got = snap_restore_core(b->dst[0], buf);
  free(buf);
  return got;
}

static void case_snap_facade_fields(void) {
  snap_bench b;
  superfriendo_core_snes *w;
  uint64_t clock;
  uint64_t total;
  uint8_t *image;
  superfriendo_core_snes *fresh;
  snap_bench_open(&b);
  w = snap_work(&b, 0u);
  clock = w->state.clock;
  total = w->state.snes_audio_samples_total;
  CHECK(clock > 1364u && total > 100u && total < 8192u);
  CHECK(snap_facade_try(&b, w, 1u, 50u, 1364u) == NULL);
  snap_expect_refusal("advanced=2", snap_facade_try(&b, w, 2u, 50u, 1364u), "snapshot.facade");
  snap_expect_refusal("advanced=0 with clock", snap_facade_try(&b, w, 0u, 50u, 1364u), "snapshot.facade");
  snap_expect_refusal("audio above total", snap_facade_try(&b, w, 1u, (uint32_t)total + 1u, 1364u), "snapshot.facade");
  CHECK(snap_facade_try(&b, w, 1u, (uint32_t)total, 1364u) == NULL);
  snap_expect_refusal("delta above clock", snap_facade_try(&b, w, 1u, 50u, clock + 1u), "snapshot.facade");
  CHECK(snap_facade_try(&b, w, 1u, 50u, clock) == NULL);
  /* the 8192 cap: a machine whose sample total is 9000 (set consistently: dsp_n, origin and the SPC700 target) */
  snap_work(&b, 0u);
  w = b.work;
  w->state.snes_audio_samples_total = 9000u;
  w->state.snes_apu_dsp_n = 9000u;
  w->state.snes_audio_frame_origin_total = 0u;
  w->state.snes_apu_cycles = snap_apu_target(&w->state);
  CHECK(snap_facade_try(&b, w, 1u, 8192u, 1364u) == NULL);
  snap_expect_refusal("audio above 8192", snap_facade_try(&b, w, 1u, 8193u, 1364u), "snapshot.facade");
  /* clock 0: a freshly powered machine */
  fresh = apu_new_guest(0u, &image);
  CHECK(fresh->state.clock == 0u);
  CHECK(snap_facade_try(&b, fresh, 0u, 0u, 0u) == NULL);
  snap_expect_refusal("advanced=1 at clock 0", snap_facade_try(&b, fresh, 1u, 0u, 0u), "snapshot.facade");
  /* advanced = 2 on a clock-0 machine: the second condition alone (2 == 1 is false, clock > 0 is false) would accept it, so only the
   * range test `advanced > 1` can refuse this one (verifier W2: the bound was unpinned at clock 0) */
  snap_expect_refusal("advanced=2 at clock 0", snap_facade_try(&b, fresh, 2u, 0u, 0u), "snapshot.facade");
  free(fresh);
  free(image);
  snap_bench_close(&b);
}

/* Case snap.refusal-leaves-state: the destination (the audio machine advanced 5 more chunks than the snapshot source) is restored from
 * an edited snapshot for each refusal id: magic, version, length (short and one byte of trailing data are length and trailing), crc,
 * profile, content (a destination loaded with another image), field, reserved, fault, facade, and a field refusal discovered
 * LATE in the payload (the last serialized field, the DSP noise register). Before and after each refusal the destination's 528408
 * serialized bytes are equal, and one further chunk run on it equals the same chunk on an untouched twin (write_state after the chunk).
 * Control: the same restore of the unedited snapshot is accepted. Predicted ids are written in the table below before the run. */
static void snap_leaves_one(snap_bench *b, superfriendo_core_snes *dst, superfriendo_core_snes *twin, const uint8_t *snap, uint32_t size,
                            const char *want, const char *label) {
  uint8_t *before = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *after = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *twin_after = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint32_t adv = 0xDEADu;
  uint32_t aud = 0xBEEFu;
  uint64_t delta = 0xFEEDu;
  const char *got;
  (void)b;
  CHECK(before != NULL && after != NULL && twin_after != NULL);
  snap_write_payload(&dst->state, before);
  got = superfriendo_core_snes_snapshot_restore(dst, snap, size, &adv, &aud, &delta);
  snap_expect_refusal(label, got, want);
  CHECK(adv == 0xDEADu && aud == 0xBEEFu && delta == 0xFEEDu);
  snap_write_payload(&dst->state, after);
  if (memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) != 0) case_failf("%s: a refused restore changed the destination", label);
  /* the following advance equals an untouched twin's */
  snap_chunk(&dst->state, 1364u);
  snap_chunk(&twin->state, 1364u);
  snap_write_payload(&dst->state, after);
  snap_write_payload(&twin->state, twin_after);
  if (memcmp(after, twin_after, SUPERFRIENDO_SNES_STATE_BYTES) != 0) case_failf("%s: advance differs from the untouched twin", label);
  free(before);
  free(after);
  free(twin_after);
}

static void case_snap_refusal_leaves_state(void) {
  snap_bench b;
  uint8_t *snap;
  uint8_t *edited = (uint8_t *)malloc(SNAP_BYTES + 1u);
  superfriendo_core_snes *twin;
  superfriendo_core_snes *w;
  uint32_t i;
  CHECK(edited != NULL);
  snap_bench_open(&b);
  snap = snap_take(b.base[0]);
  /* destination and twin: the same machine advanced 5 chunks further than the snapshot source */
  memcpy(b.dst[0], b.base[0], sizeof(*b.dst[0]));
  for (i = 0u; i < 5u; i++) snap_chunk(&b.dst[0]->state, 1364u);
  twin = (superfriendo_core_snes *)malloc(sizeof(*twin));
  CHECK(twin != NULL);
  memcpy(twin, b.dst[0], sizeof(*twin));
  /* snapshot edits (CRC recomputed so the refusal comes from the field under test, not the trailer gate) */
#define LEAVES_FROM(label, want, edit_stmt)                                                           \
  do {                                                                                                \
    memcpy(edited, snap, SNAP_BYTES);                                                                 \
    edit_stmt;                                                                                        \
    snap_recrc(edited);                                                                               \
    snap_leaves_one(&b, b.dst[0], twin, edited, SNAP_BYTES, want, label);                             \
    memcpy(twin, b.dst[0], sizeof(*twin)); /* the dst and twin advanced equally; keep them equal */ \
  } while (0)
  LEAVES_FROM("magic", "snapshot.magic", edited[0] ^= 1u);
  /* every magic byte is checked (the fourth was unpinned: verifier W2); header_len is checked before the payload length */
  LEAVES_FROM("magic byte 1", "snapshot.magic", edited[1] ^= 1u);
  LEAVES_FROM("magic byte 2", "snapshot.magic", edited[2] ^= 1u);
  LEAVES_FROM("magic byte 3", "snapshot.magic", edited[3] ^= 1u);
  LEAVES_FROM("header_len", "snapshot.length", edited[8] ^= 1u);
  LEAVES_FROM("version", "snapshot.version", edited[4] = 3u);
  /* version 1 is what builds before the Phase 80 boot routine wrote: their saved SPC700 PC indexes the old routine */
  LEAVES_FROM("version 1", "snapshot.version", edited[4] = 1u);
  LEAVES_FROM("length","snapshot.length", edited[60] ^= 1u);
  LEAVES_FROM("profile", "snapshot.profile", edited[12] = 'x');
  LEAVES_FROM("reserved header", "snapshot.reserved", edited[5] = 1u);
  LEAVES_FROM("facade", "snapshot.facade", edited[44] = 2u);
  LEAVES_FROM("fault", "snapshot.fault", edited[64u + 108u] = 1u);
  LEAVES_FROM("reserved payload", "snapshot.reserved", edited[64u + 172u] = 1u); /* pad1 */
  /* snes_line (payload offset 131300, a 32-bit word): 256 + 16 = 272, above the 261 maximum */
  LEAVES_FROM("field", "snapshot.field", (edited[64u + 131300u + 1u] = 1u, edited[64u + 131300u] = 0x10u));
#undef LEAVES_FROM
  /* late refusal: the last serialized field before the counters, the DSP noise word (payload offset 495620, section dsp_noise) */
  memcpy(edited, snap, SNAP_BYTES);
  edited[64u + 495620u + 1u] = 0x80u; /* noise = 0x8000 + low byte, above 0x7FFF */
  snap_recrc(edited);
  snap_leaves_one(&b, b.dst[0], twin, edited, SNAP_BYTES, "snapshot.field", "late field (noise)");
  memcpy(twin, b.dst[0], sizeof(*twin));
  /* crc: one flipped payload bit without recomputing the trailer */
  memcpy(edited, snap, SNAP_BYTES);
  edited[64u + 5000u] ^= 0x10u;
  snap_leaves_one(&b, b.dst[0], twin, edited, SNAP_BYTES, "snapshot.crc", "crc");
  memcpy(twin, b.dst[0], sizeof(*twin));
  /* sizes: one byte short and one byte long */
  snap_leaves_one(&b, b.dst[0], twin, snap, SNAP_BYTES - 1u, "snapshot.length", "short");
  memcpy(twin, b.dst[0], sizeof(*twin));
  memcpy(edited, snap, SNAP_BYTES);
  edited[SNAP_BYTES] = 0u;
  snap_leaves_one(&b, b.dst[0], twin, edited, SNAP_BYTES + 1u, "snapshot.trailing", "trailing");
  memcpy(twin, b.dst[0], sizeof(*twin));
  /* content: a destination built from the DMA guest image has another content CRC */
  w = b.dst[1];
  memcpy(twin, w, sizeof(*twin));
  snap_leaves_one(&b, w, twin, snap, SNAP_BYTES, "snapshot.content", "content");
  /* control: the unedited snapshot restores */
  CHECK(snap_restore_core(b.dst[0], snap) == NULL);
  free(snap);
  free(edited);
  free(twin);
  snap_bench_close(&b);
}

/* Case snap.differential-preflight: read_state and the scheduler preflight (snes_events_preflight, sys.c) cannot drift. One table of
 * (field, invalid value, valid value): every range row marked pf (the rows that mirror a condition of S:532-583) and every scenario
 * row marked pf (the relation conditions: input queue order, last queued time, auto-read start and end rules, the 262-line catch-up and
 * its frame-wrap and frame-id rules, applied-count overflow, the audio projection rules, and the DMA service invariant). For each:
 * (a) the invalid value poked into a copy of the running machine makes its next advance (one 1364-clock request, whose first settle
 * runs the preflight at t = clock) fault, (b) the same machine written and restored is refused with the row's id, (c) the valid value is
 * accepted by the restore and the machine advances a chunk without a fault, both from the poked machine and from the restored one.
 * Direction one (restore refuses everything preflight rejects) is (a) with (b); direction two (everything restore accepts advances) is (c).
 * Rows that only the restore refuses (the extra rows of the table: for example dma_count_mismatch, audio_total_over_clock) are
 * marked pf 0 and are covered by snap.field-ranges only. Not exercised by any advance (documented gap): the overflow terms of the
 * catch-up loop and the audio projection that need a clock within 4608 of 2^64, which the run entry refuses before the preflight;
 * the restore replays them for equality by reading, and no case claims more. */
static void snap_run_pf_rows(snap_bench *b, uint32_t *ran) {
  uint32_t i;
  for (i = 0u; i < SNAP_ROW_COUNT; i++) {
    const snap_row *r = &k_snap_rows[i];
    superfriendo_core_snes *w;
    uint32_t which;
    if (r->pf == 0u) continue;
    for (which = 1u; which <= 2u; which++) {
      if (which == 2u && snap_row_has_low(r) == 0u) continue;
      w = snap_work(b, 0u);
      snap_apply_row(r, &w->state, which);
      (void)superfriendo_core_sys_run(&w->state, w->state.clock + 1364u);
      if (w->state.fault == SUPERFRIENDO_FAULT_NONE) case_failf("%s: restore refuses but the advance does not fault", r->name);
      w = snap_work(b, 0u);
      snap_apply_row(r, &w->state, which);
      snap_expect_refusal(r->name, snap_restore_work(b, 0u), r->id);
    }
    w = snap_work(b, 0u);
    snap_apply_row(r, &w->state, 0u);
    snap_chunk_named(r->name, &w->state, 1364u);
    w = snap_work(b, 0u);
    snap_apply_row(r, &w->state, 0u);
    if (snap_restore_work(b, 0u) != NULL) case_failf("%s: the valid value is refused", r->name);
    snap_chunk_named(r->name, &b->dst[0]->state, 1364u);
    *ran += 1u;
  }
}

static void case_snap_differential_preflight(void) {
  snap_bench b;
  uint32_t ran = 0u;
  uint32_t scn_ran = 0u;
  snap_bench_open(&b);
  snap_run_pf_rows(&b, &ran);
  snap_bench_close(&b);
  snap_run_scns(&scn_ran, 1u);
  CHECK(ran == 48u && scn_ran == 23u); /* pf rows and pf scenario rows at plan 11-02: a dropped row lowers the count */
}

/* Case snap.restore-then-advance: machine A (the audio base, 3 frames plus a chunk, live DSP voice 0 and a non-empty ring) is
 * snapshotted; machine B restores it (through the payload reader, destination seeded differently by construction: B is a second
 * audio guest at power-on state). A and B then advance 1364-clock chunks; after EVERY chunk the 528408 serialized bytes are equal and
 * the framebuffers are equal. Checkpoints written before the run: after chunk 1, after chunk 2 and after chunk 262 (one field of
 * lines, 357368 clocks), a window that must contain at least one completed frame (frame_id grows, so a chunk that completes a frame is
 * inside it). Negative control: B restored from a snapshot of A taken one chunk EARLIER diverges from A at once (the comparison is
 * able to fail). */
static void case_snap_restore_then_advance(void) {
  snap_bench b;
  uint8_t *sa = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *sb = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  superfriendo_core_snes *a;
  superfriendo_core_snes *bb;
  uint32_t k;
  uint64_t frames;
  CHECK(sa != NULL && sb != NULL);
  snap_bench_open(&b);
  a = b.base[0];
  bb = b.dst[0];
  frames = a->state.snes_frame_id;
  snap_write_payload(&a->state, sa);
  CHECK(superfriendo_core_sys_read_state(&bb->state, sa, SUPERFRIENDO_SNES_STATE_BYTES) == NULL);
  for (k = 1u; k <= 262u; k++) {
    snap_chunk(&a->state, 1364u);
    snap_chunk(&bb->state, 1364u);
    snap_write_payload(&a->state, sa);
    snap_write_payload(&bb->state, sb);
    if (memcmp(sa, sb, SUPERFRIENDO_SNES_STATE_BYTES) != 0) case_failf("state bytes differ after chunk %u", (unsigned)k);
    CHECK(memcmp(a->state.snes_framebuffer, bb->state.snes_framebuffer, SUPERFRIENDO_SNES_FRAME_BYTES) == 0);
    if (k == 1u || k == 2u) CHECK(a->state.snes_frame_id >= frames);
  }
  CHECK(a->state.snes_frame_id > frames && bb->state.snes_frame_id == a->state.snes_frame_id);
  /* negative control: restore from the state of A one chunk behind: the next chunk of B differs from A's */
  memcpy(b.work, a, sizeof(*b.work));
  snap_write_payload(&b.work->state, sa);
  snap_chunk(&a->state, 1364u);
  CHECK(superfriendo_core_sys_read_state(&bb->state, sa, SUPERFRIENDO_SNES_STATE_BYTES) == NULL);
  snap_write_payload(&a->state, sa);
  snap_write_payload(&bb->state, sb);
  CHECK(memcmp(sa, sb, SUPERFRIENDO_SNES_STATE_BYTES) != 0);
  free(sa);
  free(sb);
  snap_bench_close(&b);
}

/* Case snap.mosaic-restore-advance: the $2106 mosaic word round-trips through the payload reader and keeps two machines in
 * lockstep. Machine A (the audio base) carries mosaic 0x52 (nibble 5 -> size 6, bit 1 -> BG2 enabled; assigned directly
 * because the register arm is pinned by ppu.mosaic-enable) and advances one chunk; the payload restores into B, which then
 * holds mosaic 0x52. A and B advance 32 chunks of 1364 clocks; after every chunk the 528408 serialized bytes and the 114688
 * framebuffer bytes are equal. Controls: a work machine with mosaic 0 serializes a payload that restores mosaic 0 and the
 * same frame; mosaic 0x100 is refused snapshot.field; a snes_ppu_bg4sc of 0x100 is refused snapshot.field; every
 * refusal leaves the destination's serialization unchanged. */
static void case_snap_mosaic_restore_advance(void) {
  snap_bench b;
  uint8_t *sa = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *sb = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *before = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *after = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  superfriendo_core_snes *a;
  superfriendo_core_snes *bb;
  const char *got;
  uint32_t k;
  CHECK(sa != NULL && sb != NULL && before != NULL && after != NULL);
  snap_bench_open(&b);
  a = b.base[0];
  bb = b.dst[0];
  a->state.snes_ppu_mosaic = 0x52u;
  snap_chunk(&a->state, 1364u);
  CHECK(a->state.snes_ppu_mosaic == 0x52u);
  snap_write_payload(&a->state, sa);
  CHECK(superfriendo_core_sys_read_state(&bb->state, sa, SUPERFRIENDO_SNES_STATE_BYTES) == NULL);
  CHECK(bb->state.snes_ppu_mosaic == 0x52u);
  for (k = 1u; k <= 32u; k++) {
    snap_chunk(&a->state, 1364u);
    snap_chunk(&bb->state, 1364u);
    snap_write_payload(&a->state, sa);
    snap_write_payload(&bb->state, sb);
    if (memcmp(sa, sb, SUPERFRIENDO_SNES_STATE_BYTES) != 0) case_failf("state bytes differ after chunk %u", (unsigned)k);
    CHECK(memcmp(a->state.snes_framebuffer, bb->state.snes_framebuffer, SUPERFRIENDO_SNES_FRAME_BYTES) == 0);
  }
  /* control: mosaic 0 restores as 0 and the frame matches the work machine's */
  snap_work(&b, 0u);
  b.work->state.snes_ppu_mosaic = 0u;
  snap_write_payload(&b.work->state, sa);
  CHECK(superfriendo_core_sys_read_state(&bb->state, sa, SUPERFRIENDO_SNES_STATE_BYTES) == NULL);
  CHECK(bb->state.snes_ppu_mosaic == 0u);
  CHECK(memcmp(bb->state.snes_framebuffer, b.work->state.snes_framebuffer, SUPERFRIENDO_SNES_FRAME_BYTES) == 0);
  /* mosaic 0x100 is out of range: snapshot.field, destination unchanged */
  snap_work(&b, 0u);
  b.work->state.snes_ppu_mosaic = 0x100u;
  snap_write_payload(&b.work->state, sa);
  snap_write_payload(&bb->state, before);
  got = superfriendo_core_sys_read_state(&bb->state, sa, SUPERFRIENDO_SNES_STATE_BYTES);
  snap_expect_refusal("mosaic=0x100", got, SNAP_FIELD);
  snap_write_payload(&bb->state, after);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  /* a nonzero reserved byte is refused snapshot.reserved, destination unchanged */
  snap_work(&b, 0u);
  b.work->state.snes_ppu_bg4sc = 0x100u;
  snap_write_payload(&b.work->state, sa);
  snap_write_payload(&bb->state, before);
  got = superfriendo_core_sys_read_state(&bb->state, sa, SUPERFRIENDO_SNES_STATE_BYTES);
  snap_expect_refusal("ppu2_bg4sc=0x100", got, SNAP_FIELD);
  snap_write_payload(&bb->state, after);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
  free(sa);
  free(sb);
  free(before);
  free(after);
  snap_bench_close(&b);
}

/* Case snap.used-machine-poison: two destinations restore the same snapshot; one is a power-on machine, the other has EVERY
 * excluded field filled with a non-zero poison first: trace ring words 0xA5A5A5A5A5A5A5A5, trace_count 0x5555, trace_mark 0x3333,
 * trace_fold 0x7777, trace_overflow 1, sync_policy 1, both line scratch arrays 0xA5, math_pad 0xA5A5A5A5, snes_reserved0 and
 * snes_reserved 0x5A5A, snes_apu_pad 0xA5. The excluded fields must not leak into behaviour: after the restore both machines give equal
 * serialized bytes and equal framebuffers after each of 80 chunks of 4093 clocks (327440 clocks, a window with the beam through the
 * visible lines, so the line scratch is exercised) and their own trace_count and trace_fold are equal after the first chunk (the
 * poison is gone). Control: before the restore the poison is really in place. */
static void case_snap_used_machine_poison(void) {
  snap_bench b;
  superfriendo_core_snes *p;
  superfriendo_core_snes *c;
  uint8_t *sp = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *sc = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *img_c;
  uint32_t i;
  CHECK(sp != NULL && sc != NULL);
  snap_bench_open(&b);
  p = b.dst[0];
  c = apu_new_guest(0u, &img_c);
  for (i = 0u; i < SUPERFRIENDO_TRACE_RECORDS; i++) {
    p->state.trace[i].t_start = 0xA5A5A5A5A5A5A5A5ull;
    p->state.trace[i].w0 = 0xA5A5A5A5u;
    p->state.trace[i].w1 = 0xA5A5A5A5u;
    p->state.trace[i].cost = 0xA5A5A5A5u;
    p->state.trace[i].stall = 0xA5A5A5A5u;
  }
  p->state.trace_count = 0x5555u;
  p->state.trace_mark = 0x3333u;
  p->state.trace_fold = 0x7777u;
  p->state.trace_overflow = 1u;
  p->state.sync_policy = 1u;
  for (i = 0u; i < 256u; i++) {
    p->state.snes_line_obj_color[i] = 0xA5u;
    p->state.snes_line_obj_prio[i] = 0xA5u;
  }
  p->state.snes_ppu_math_pad[0] = 0xA5A5A5A5u;
  p->state.snes_reserved0 = 0x5A5Au;
  p->state.snes_reserved = 0x5A5Au;
  for (i = 0u; i < 8u; i++) p->state.snes_apu_pad[i] = 0xA5u;
  CHECK(p->state.trace_count == 0x5555u && p->state.sync_policy == 1u && p->state.snes_line_obj_color[7] == 0xA5u);
  snap_write_payload(&b.base[0]->state, sp);
  CHECK(superfriendo_core_sys_read_state(&p->state, sp, SUPERFRIENDO_SNES_STATE_BYTES) == NULL);
  CHECK(superfriendo_core_sys_read_state(&c->state, sp, SUPERFRIENDO_SNES_STATE_BYTES) == NULL);
  CHECK(p->state.trace_count == 0u && p->state.sync_policy == 0u && p->state.snes_line_obj_prio[255] == 0u);
  for (i = 0u; i < 80u; i++) {
    snap_chunk(&p->state, 4093u);
    snap_chunk(&c->state, 4093u);
    snap_write_payload(&p->state, sp);
    snap_write_payload(&c->state, sc);
    if (memcmp(sp, sc, SUPERFRIENDO_SNES_STATE_BYTES) != 0) case_failf("state bytes differ after chunk %u", (unsigned)i);
    CHECK(memcmp(p->state.snes_framebuffer, c->state.snes_framebuffer, SUPERFRIENDO_SNES_FRAME_BYTES) == 0);
    if (i == 0u) CHECK(p->state.trace_count == c->state.trace_count && p->state.trace_fold == c->state.trace_fold);
  }
  free(sp);
  free(sc);
  free(c);
  free(img_c);
  snap_bench_close(&b);
}

/* Plan 11-02 rework of snap.read-write-identity: the random payload must now satisfy the range table and the relations. The recipe
 * (all values hand-chosen): fill with the xorshift64 stream as before; patch the CPU words as before; overlay from a VALID payload
 * (the audio base machine) the relation-bound sections (clock_block, event_cursor, pad_input, input_times, input_queue_at,
 * input_queue_state, frame_clocks, dma_control, audio_model, apu_counters); then give every independent row of the range table a random in-range
 * value (an element is lo + stream mod (hi - lo + 1); the two mask rows, snes_nmitimen and spc_ctl, are masked to their legal bits;
 * zero rows are zeroed). The payload offset of each row is found by poking a pattern into a zeroed struct and locating it in
 * write_state output (independent of the validator's own offsets), so a row whose offset the validator got wrong still fails. Read
 * then write must reproduce every byte. Negative control as before (enable word 0 is refused). */
static uint32_t snap_payload_offset(const snap_row *r) {
  superfriendo_core_sys *z = (superfriendo_core_sys *)calloc(1u, sizeof(*z));
  uint8_t *pay = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint32_t found = 0u;
  uint32_t hits = 0u;
  uint32_t i;
  uint32_t j;
  CHECK(z != NULL && pay != NULL);
  z->snes_enabled = 1u;
  for (j = 0u; j < r->width; j++) ((uint8_t *)z)[r->at + j] = (uint8_t)(0xA1u + j);
  CHECK(superfriendo_core_sys_write_state(z, pay, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  for (i = 0u; i + r->width <= SUPERFRIENDO_SNES_STATE_BYTES; i++) {
    uint32_t match = 1u;
    for (j = 0u; j < r->width; j++) {
      if (pay[i + j] != (uint8_t)(0xA1u + j)) {
        match = 0u;
        break;
      }
    }
    if (match != 0u) {
      found = i;
      hits += 1u;
    }
  }
  if (hits != 1u) case_failf("row %s: pattern found %u times in the payload", r->name, (unsigned)hits);
  free(z);
  free(pay);
  return found;
}

static void case_snap_read_write_identity(void) {
  static const char *const overlay[] = {"clock_block", "event_cursor", "pad_input", "input_times", "input_queue_at",
                                        "input_queue_state", "frame_clocks", "dma_control", "audio_model", "apu_counters"};
  snap_bench b;
  uint8_t *in = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *out = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *keep = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *valid = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint64_t x = 0x9E3779B97F4A7C15ull;
  uint32_t i;
  uint32_t k;
  uint32_t e;
  CHECK(in != NULL && out != NULL && keep != NULL && valid != NULL);
  snap_bench_open(&b);
  snap_write_payload(&b.base[0]->state, valid);
  for (i = 0u; i < SUPERFRIENDO_SNES_STATE_BYTES; i++) {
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
  snap_zero_section(in, "ppu2_reserved", 0u, 8u);
  snap_zero_section(in, "ppu2_bg4sc", 0u, 4u);
  snap_zero_section(in, "snes_ppu_beam", 0u, 4u);
  snap_zero_section(in, "snes_ppu_stat", 0u, 4u);
  for (k = 0u; k < (uint32_t)(sizeof overlay / sizeof overlay[0]); k++) {
    const superfriendo_state_section *sec = snap_section(overlay[k]);
    memcpy(in + sec->offset, valid + sec->offset, sec->length);
  }
  for (k = 0u; k < SNAP_ROW_COUNT; k++) {
    const snap_row *r = &k_snap_rows[k];
    uint32_t at = snap_payload_offset(r);
    uint64_t span = (uint64_t)(r->hi - r->lo) + 1u;
    for (e = 0u; e < r->count; e++) {
      uint64_t v;
      uint32_t j;
      x ^= x << 13;
      x ^= x >> 7;
      x ^= x << 17;
      v = (uint64_t)(r->lo + (int64_t)((x >> 20) % span));
      if (strcmp(r->name, "snes_nmitimen") == 0) v &= 0xB1u;
      if (strcmp(r->name, "spc_ctl") == 0) v &= 0x87u;
      /* the seeded draw gave 0 here, so a read that dropped the commit of dsp_wr_flag was invisible (verifier W2, c-apu-wrflag-skip):
       * the one in-range value that differs from the power-on 0 is forced; the stream x above is unchanged */
      if (strcmp(r->name, "spc_dsp_wr_flag") == 0) v = 1u;
      for (j = 0u; j < r->width; j++) in[at + e * r->width + j] = (uint8_t)(v >> (8u * j));
    }
  }
  snap_write_payload(&b.dst[0]->state, keep);
  {
    uint8_t saved = in[snap_section("ext_enable")->offset];
    in[snap_section("ext_enable")->offset] = 0u;
    CHECK(strcmp(superfriendo_core_sys_read_state(&b.dst[0]->state, in, SUPERFRIENDO_SNES_STATE_BYTES), "snapshot.field") == 0);
    snap_write_payload(&b.dst[0]->state, out);
    CHECK(memcmp(keep, out, SUPERFRIENDO_SNES_STATE_BYTES) == 0);
    in[snap_section("ext_enable")->offset] = saved;
  }
  {
    const char *got = superfriendo_core_sys_read_state(&b.dst[0]->state, in, SUPERFRIENDO_SNES_STATE_BYTES);
    if (got != NULL) case_failf("the random in-range payload was refused: %s", got);
  }
  snap_write_payload(&b.dst[0]->state, out);
  for (i = 0u; i < SUPERFRIENDO_SNES_STATE_BYTES; i++) {
    if (in[i] != out[i]) case_failf("byte %u differs after read then write (in %02x out %02x)", (unsigned)i, in[i], out[i]);
  }
  free(in);
  free(out);
  free(keep);
  free(valid);
  snap_bench_close(&b);
}

/* ---- Plan 11-06: trace read entry and the step/chunk equivalence it relies on (the core trace read entry) ---- */

/* The record fields (t_start, w0, w1, cost, stall) of the retained ordinal, or a failure of the case. */
static superfriendo_core_trace trace_get(const superfriendo_core_sys *s, uint64_t ordinal) {
  superfriendo_core_trace r;
  r.t_start = 0xDEADBEEFDEADBEEFull;
  r.w0 = r.w1 = r.cost = r.stall = 0xDEADBEEFu;
  if (superfriendo_core_snes_trace_read(s, ordinal, &r) != 1u) case_failf("ordinal %llu is not readable", (unsigned long long)ordinal);
  return r;
}

/* True when the entry refuses the ordinal and leaves the output untouched. */
static int trace_refused(const superfriendo_core_sys *s, uint64_t ordinal) {
  superfriendo_core_trace r;
  r.t_start = 0xDEADBEEFDEADBEEFull;
  r.w0 = r.w1 = r.cost = r.stall = 0xDEADBEEFu;
  if (superfriendo_core_snes_trace_read(s, ordinal, &r) != 0u) return 0;
  return r.t_start == 0xDEADBEEFDEADBEEFull && r.w0 == 0xDEADBEEFu && r.w1 == 0xDEADBEEFu && r.cost == 0xDEADBEEFu &&
         r.stall == 0xDEADBEEFu;
}

/* The SEI guest (s0_new_dma_guest): one advance(1) per step, so each call is one step. */
static void trace_step1(superfriendo_core_sys *s) {
  uint64_t before = s->clock;
  CHECK(superfriendo_core_sys_run(s, before + 1u) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->clock > before && s->fault == SUPERFRIENDO_FAULT_NONE);
}

/* Case trace.read-first-instruction. Guest: the hand-assembled program of s0_new_dma_guest, whose first byte is SEI ($78) at
 * $00:8000. Hand derivation, written down before reading any core output: advance(1) from power-on first runs the reset
 * sequence of the 65816, seven bus cycles: six memory cycles at 8 master clocks (every address involved is slow: WRAM page 0 and
 * page 1 mirror, ROM $00:FFFC/$00:FFFD in bank 00) and one internal cycle of 6 clocks, so 6*8 + 6 = 54 clocks and 7 records.
 * The next call is SEI: two cycles, the opcode fetch at $00:8000 (slow ROM, 8 clocks) and one internal cycle (6 clocks), 14
 * clocks, so the clock goes 54 -> 68 and the ordinals 7 and 8 are:
 *   7: t_start 54, w0 = $008000 | pins $73 << 24 (VDA and VPA, plus E, M and X because the reset leaves the CPU in emulation
 *      mode: bits 4-6), w1 = value $78 | has_value 1 << 8 | driven $FF << 16 | source 0, cost 8, stall 0;
 *   8: t_start 62 (54 + 8), the internal cycle at the next address $00:8001 with pins $70 (E, M, X only), no value (w1 = 0),
 *      cost 6, stall 0.
 * Before the first call no record is readable; ordinal 9 is not yet appended and is refused with the output untouched; the
 * reads change nothing (state bytes, count and fold unchanged). */
static void case_trace_read_first_instruction(void) {
  uint8_t *image;
  superfriendo_core_snes *a = s0_new_dma_guest(0x0123456789ABCDEFull, &image);
  superfriendo_core_sys *s = &a->state;
  uint8_t *before = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *after = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint64_t count = 99u;
  uint64_t dma = 99u;
  uint64_t fold;
  superfriendo_core_trace r;
  CHECK(before != NULL && after != NULL);
  CHECK(trace_refused(s, 0u));
  superfriendo_core_snes_trace_counters(s, &count, &dma);
  CHECK(count == 0u && dma == 0u);
  trace_step1(s);
  CHECK(s->clock == 54u && s->trace_count == 7u);
  trace_step1(s);
  CHECK(s->clock == 68u && s->trace_count == 9u);
  CHECK(superfriendo_core_sys_write_state(s, before, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  fold = s->trace_fold;
  r = trace_get(s, 7u);
  CHECK(r.t_start == 54u && r.w0 == 0x73008000u && r.w1 == 0x00FF0178u && r.cost == 8u && r.stall == 0u);
  r = trace_get(s, 8u);
  CHECK(r.t_start == 62u && r.w0 == 0x70008001u && r.w1 == 0u && r.cost == 6u && r.stall == 0u);
  CHECK(trace_refused(s, 9u));
  superfriendo_core_snes_trace_counters(s, &count, &dma);
  CHECK(count == 9u && dma == 0u);
  CHECK(superfriendo_core_sys_write_state(s, after, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(memcmp(before, after, SUPERFRIENDO_SNES_STATE_BYTES) == 0 && s->trace_count == 9u && s->trace_fold == fold);
  free(before);
  free(after);
  free(a);
  free(image);
}

/* Contiguity: inside this guest's CPU stretch every cycle starts when the previous one ended (no stall, no DMA), so the retained
 * records satisfy t_start[n+1] = t_start[n] + cost[n]. A reader that returns the wrong ring slot breaks it. */
static void trace_check_contiguous(const superfriendo_core_sys *s, uint64_t first, uint64_t end) {
  uint64_t n;
  for (n = first; n + 1u < end; n++) {
    superfriendo_core_trace a = trace_get(s, n);
    superfriendo_core_trace b = trace_get(s, n + 1u);
    if (b.t_start != a.t_start + (uint64_t)a.cost + (uint64_t)b.stall)
      case_failf("ordinals %llu and %llu are not contiguous", (unsigned long long)n, (unsigned long long)(n + 1u));
  }
}

/* Case trace.read-window. After 14 steps of the SEI guest the ring has been written more than 32 times: the first call alone
 * appends the 7 reset-sequence records and each later call at least 2 (every 65816 instruction has at least two cycles), so
 * 7 + 13 * 2 = 33 > 32 records at least, and the core's own count is read back, not assumed. The retained window is then the last
 * 32 ordinals, first = count - 32. Edges: the first retained ordinal and the last are accepted; one before the first, ordinal 0,
 * the count itself, a far ordinal and the largest u64 are refused with the output untouched; the 32 retained records are
 * contiguous in time. Earlier, with only 9 records (two steps), ordinal 0 is accepted and ordinals 9 and 10 are refused. */
static void case_trace_read_window(void) {
  uint8_t *image;
  superfriendo_core_snes *a = s0_new_dma_guest(0x0123456789ABCDEFull, &image);
  superfriendo_core_sys *s = &a->state;
  uint64_t count = 0u;
  uint64_t dma = 0u;
  uint64_t first;
  uint32_t i;
  trace_step1(s);
  trace_step1(s);
  CHECK(s->trace_count == 9u);
  CHECK(trace_get(s, 0u).t_start == 0u && trace_refused(s, 9u) && trace_refused(s, 10u));
  for (i = 0u; i < 12u; i++) trace_step1(s);
  superfriendo_core_snes_trace_counters(s, &count, &dma);
  CHECK(count == s->trace_count && count > 32u && dma == 0u);
  first = count - 32u;
  (void)trace_get(s, first);
  (void)trace_get(s, count - 1u);
  CHECK(trace_refused(s, first - 1u));
  CHECK(trace_refused(s, 0u));
  CHECK(trace_refused(s, count));
  CHECK(trace_refused(s, count + 1000u));
  CHECK(trace_refused(s, UINT64_MAX));
  trace_check_contiguous(s, first, count);
  CHECK(superfriendo_core_snes_trace_read(s, first, (superfriendo_core_trace *)0) == 0u);
  free(a);
  free(image);
}

/* Case trace.overflow-burst. Guest: the original diag-s0-pass image. Stepped one unit at a time, a general-DMA transfer moves
 * ONE byte per call (the DMA service yields as soon as the clock reaches the call's target, which one byte of 8 clocks always
 * does), two records per byte (one read, one write). The call that STARTS the transfer is the guest's store to the DMA enable
 * register $420B (STA absolute: four cycles, so four CPU records); the DMA service runs in the same call after the CPU step,
 * so that one call holds 4 + 2 = 6 records and one DMA byte (kind "mixed"); the check below walks the guest to its first DMA
 * byte and requires d = 1 and r = 6.
 * Then one call with a 200-clock target during the transfer: the first byte left the clock on the 8-clock grid, the service
 * moves bytes until the clock reaches the target, 200 / 8 = 25 bytes, so d = 25 and r = 2 * 25 = 50, which is more than the 32
 * retained records: the ring lost the oldest 18 of them. Retained window after the call is [c1 - 32, c1); the ordinal one before
 * (c1 - 33) and the first ordinal of the burst (c0, evicted: 50 > 32) are refused, the retained 32 are contiguous in time (a DMA
 * byte is two records of 4 clocks, bytes 8 clocks apart). The sticky trace_overflow flag is set, which is why per-step overflow
 * is computed from the count delta and not from the flag. */
static void case_trace_overflow_burst(void) {
  uint8_t *image;
  superfriendo_core_snes *a = snap_new_machine(0x0123456789ABCDEFull, &image);
  superfriendo_core_sys *s = &a->state;
  uint64_t c0;
  uint64_t d0;
  uint64_t c1;
  uint64_t d1;
  uint64_t pc = 0u;
  uint64_t pd = 0u;
  uint32_t guard = 0u;
  CHECK(s->trace_overflow == 0u);
  while (s->snes_dma_bytes_total == 0u) {
    superfriendo_core_snes_trace_counters(s, &pc, &pd);
    trace_step1(s);
    if (++guard > 200000u) case_failf("the guest never started a DMA byte");
  }
  superfriendo_core_snes_trace_counters(s, &c1, &d1);
  CHECK(d1 - pd == 1u && c1 - pc == 6u);
  CHECK(s->snes_dma_active == 1u);
  superfriendo_core_snes_trace_counters(s, &c0, &d0);
  CHECK((s->clock & 7u) == 0u);
  CHECK(superfriendo_core_sys_run(s, s->clock + 200u) == SUPERFRIENDO_RUN_TARGET);
  superfriendo_core_snes_trace_counters(s, &c1, &d1);
  CHECK(d1 - d0 == 25u && c1 - c0 == 50u);
  CHECK(s->trace_overflow == 1u);
  (void)trace_get(s, c1 - 32u);
  (void)trace_get(s, c1 - 1u);
  CHECK(trace_refused(s, c1 - 33u));
  CHECK(trace_refused(s, c0));
  CHECK(trace_refused(s, c1));
  trace_check_contiguous(s, c1 - 32u, c1);
  free(a);
  free(image);
}

/* One traced chunk (advance-by-one until the chunk target or, when stop_on_frame is set, a frame change, as trace mode does).
 * Returns the number of steps; counts steps that moved a DMA byte and steps that also held CPU records, and the largest
 * record count of one step. */
static uint64_t trace_chunk_stepwise(superfriendo_core_sys *s, uint32_t stop_on_frame, uint64_t *dma_steps, uint64_t *mixed_steps,
                                     uint64_t *max_records) {
  uint64_t target = s->clock + 1364u;
  uint64_t frame0 = s->snes_frame_id;
  uint64_t steps = 0u;
  do {
    uint64_t c0 = s->trace_count;
    uint64_t d0 = s->snes_dma_bytes_total;
    trace_step1(s);
    steps += 1u;
    if (s->snes_dma_bytes_total != d0) {
      uint64_t r = s->trace_count - c0;
      CHECK(s->snes_dma_bytes_total - d0 == 1u && (r == 2u || r == 6u));
      *dma_steps += 1u;
      if (r == 6u) *mixed_steps += 1u;
    }
    if (s->trace_count - c0 > *max_records) *max_records = s->trace_count - c0;
  } while (s->clock < target && (stop_on_frame == 0u || s->snes_frame_id == frame0));
  return steps;
}

/* Case trace.step-equivalence: the three questions the trace rests on. Three machines of the same image and seed receive the same
 * three queued pad events; A runs 80 normal chunks (one run call of 1364 clocks each, the runner's grid, the next chunk starting
 * from the actual clock), B runs the same chunks as repeated one-clock calls until the chunk target or a frame change. After every
 * chunk the complete serialized state bytes, the clock, the bus-record count and the record fold are equal. 80 chunks cover the
 * DMA transfer (6144 bytes, chunks about 20 to 56, hand-derived in checks/snapshot-roundtrip.sh) and the first frame boundary
 * (inside chunk 73), so the early return at a frame is exercised exactly once. Answers recorded: (1) advance(1) overshoots by
 * the rest of the instruction (a step ends at an instruction end); (2) in this guest no call produced more than 32 records;
 * every call that moved a DMA byte moved exactly one byte, with two records, or six when it also ran the 4-cycle store that
 * starts the transfer; (3) the state at chunk ends is equal. Negative control: machine C steps WITHOUT the frame-change stop; its
 * first chunk end that differs from A's clock is the frame chunk (the normal call returned early there), so the stop is needed. */
static void case_trace_step_equivalence(void) {
  uint8_t *image_a;
  uint8_t *image_b;
  uint8_t *image_c;
  superfriendo_core_snes *a = snap_new_machine(0x0123456789ABCDEFull, &image_a);
  superfriendo_core_snes *b = snap_new_machine(0x0123456789ABCDEFull, &image_b);
  superfriendo_core_snes *c = snap_new_machine(0x0123456789ABCDEFull, &image_c);
  uint8_t *sa = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *sb = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint64_t dma_steps = 0u;
  uint64_t mixed_steps = 0u;
  uint64_t max_records = 0u;
  uint64_t steps = 0u;
  uint64_t unused_dma = 0u;
  uint64_t unused_mixed = 0u;
  uint64_t unused_max = 0u;
  uint32_t chunk;
  uint32_t frame_chunk = 0u;
  uint32_t c_differs_at = 0u;
  CHECK(sa != NULL && sb != NULL);
  CHECK(superfriendo_core_snes_queue_input(&a->state, 0u, 0x0A52u, 1619u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&b->state, 0u, 0x0A52u, 1619u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&c->state, 0u, 0x0A52u, 1619u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&a->state, 0u, 0x0001u, 47352u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&b->state, 0u, 0x0001u, 47352u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&c->state, 0u, 0x0001u, 47352u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&a->state, 0u, 0x0FFFu, 90000u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&b->state, 0u, 0x0FFFu, 90000u) == SUPERFRIENDO_SNES_INPUT_OK);
  CHECK(superfriendo_core_snes_queue_input(&c->state, 0u, 0x0FFFu, 90000u) == SUPERFRIENDO_SNES_INPUT_OK);
  for (chunk = 1u; chunk <= 80u; chunk++) {
    uint64_t frames_before = a->state.snes_frame_id;
    CHECK(superfriendo_core_sys_run(&a->state, a->state.clock + 1364u) == SUPERFRIENDO_RUN_TARGET);
    steps += trace_chunk_stepwise(&b->state, 1u, &dma_steps, &mixed_steps, &max_records);
    (void)trace_chunk_stepwise(&c->state, 0u, &unused_dma, &unused_mixed, &unused_max);
    if (a->state.snes_frame_id != frames_before) {
      CHECK(frame_chunk == 0u);
      frame_chunk = chunk;
    }
    if (c_differs_at == 0u && c->state.clock != a->state.clock) c_differs_at = chunk;
    CHECK(a->state.clock == b->state.clock && a->state.trace_count == b->state.trace_count &&
          a->state.trace_fold == b->state.trace_fold);
    CHECK(superfriendo_core_sys_write_state(&a->state, sa, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
    CHECK(superfriendo_core_sys_write_state(&b->state, sb, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
    if (memcmp(sa, sb, SUPERFRIENDO_SNES_STATE_BYTES) != 0) case_failf("state differs at chunk %u", (unsigned)chunk);
  }
  CHECK(frame_chunk >= 60u && frame_chunk <= 80u && a->state.snes_frame_id == 1u);
  CHECK(steps > 80u && max_records <= 32u);
  CHECK(b->state.snes_dma_bytes_total >= 6144u && dma_steps == b->state.snes_dma_bytes_total);
  CHECK(mixed_steps >= 1u && mixed_steps <= 8u);
  CHECK(c_differs_at == frame_chunk);
  free(sa);
  free(sb);
  free(a);
  free(b);
  free(c);
  free(image_a);
  free(image_b);
  free(image_c);
}

/* Case trace.kind-relation: the counter relation behind the trace kinds (docs/runner.md). Guest: the hand-assembled DMA program of
 * s0_new_dma_guest: setup instructions, then `STA $420B` (STA absolute, four cycles, so four CPU records) which starts a mode-1
 * DMA of four bytes (the program's count register), a marker store and STP. One advance(1) per step; r is the count delta of
 * the call and d the DMA byte delta. Derived from the program, not from output: the call that executes the $420B store also runs
 * the first DMA byte after it (the service runs in the same call): d = 1, r = 4 + 2 = 6, kind mixed; the three remaining bytes are
 * one call each: d = 1, r = 2, kind dma; every other call before the STP is CPU only: d = 0, r > 0; after the STP executes
 * (halt set) a call moves the clock without a bus cycle: r = 0, kind idle. The totals are 1 mixed, 3 dma, d summing to 4. */
static void case_trace_kind_relation(void) {
  uint8_t *image;
  superfriendo_core_snes *a = s0_new_dma_guest(0x0123456789ABCDEFull, &image);
  superfriendo_core_sys *s = &a->state;
  uint32_t mixed = 0u;
  uint32_t dma = 0u;
  uint32_t cpu = 0u;
  uint32_t idle = 0u;
  uint32_t calls = 0u;
  uint64_t d_sum = 0u;
  a->state.wram[0x0200u] = 0xA5u;
  while (idle < 2u) {
    uint64_t c0 = s->trace_count;
    uint64_t d0 = s->snes_dma_bytes_total;
    uint64_t r;
    uint64_t d;
    uint32_t was_halted = s->halt == SUPERFRIENDO_HALT_STP ? 1u : 0u;
    trace_step1(s);
    r = s->trace_count - c0;
    d = s->snes_dma_bytes_total - d0;
    d_sum += d;
    if (r == 0u) {
      CHECK(d == 0u && was_halted == 1u);
      idle += 1u;
    } else if (d == 0u) {
      CHECK(was_halted == 0u);
      cpu += 1u;
    } else if (r == 2u * d) {
      CHECK(d == 1u);
      dma += 1u;
    } else {
      CHECK(d == 1u && r == 6u);
      mixed += 1u;
    }
    if (++calls > 400u) case_failf("the DMA guest did not reach STP");
  }
  CHECK(mixed == 1u && dma == 3u && d_sum == 4u && cpu > 10u && s->halt == SUPERFRIENDO_HALT_STP);
  free(a);
  free(image);
}

/* Case snap.reload-clears-audio-ring: the reload path already zeroes the audio ring (superfriendo_core_snes_power_on_cart ->
 * superfriendo_core_sys_power_on -> superfriendo_core_sys_init zeroes snes_audio_ring), and this required-lane case pins that
 * behaviour with no core source change. The original APU guest powers on and runs three frames; the delivered audio has a
 * nonzero byte and the retained ring has a nonzero byte. A second power_on_cart on the SAME machine with the same image and
 * seed (the reload path) must leave every ring byte zero and snes_apu_dsp_n zero, and the next three frames must deliver audio
 * byte-identical to the first three frames, with the compared window containing a nonzero sample so the parity assertion is not
 * a comparison of zeros. */
static void case_snap_reload_clears_audio_ring(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = apu_new_guest(0u, &image);
  superfriendo_core_sys *s = &snes->state;
  const char *refusal;
  uint8_t *first;
  uint8_t *second;
  uint64_t total_first;
  uint64_t total_second;
  uint64_t i;
  uint32_t nonzero;
  apu_run_frames(s, APU_RUN_FRAMES);
  total_first = s->snes_audio_samples_total;
  CHECK(total_first >= 1u && total_first <= (uint64_t)SUPERFRIENDO_SNES_APU_RING_SAMPLES);
  first = (uint8_t *)malloc((size_t)total_first * 4u);
  CHECK(first != NULL);
  CHECK(superfriendo_core_snes_audio_copy(s, 0u, (uint32_t)total_first, first) == 1u);
  nonzero = 0u;
  for (i = 0u; i < (uint64_t)SUPERFRIENDO_SNES_APU_RING_SAMPLES * 4u; i++) {
    if (s->snes_audio_ring[i] != 0u) nonzero += 1u;
  }
  CHECK(nonzero >= 1u);
  refusal = superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFull, image, SUPERFRIENDO_SNES_ROM_MIN_BYTES, 0u, 0u);
  CHECK(refusal == (const char *)0);
  for (i = 0u; i < (uint64_t)SUPERFRIENDO_SNES_APU_RING_SAMPLES * 4u; i++) CHECK(s->snes_audio_ring[i] == 0u);
  CHECK(s->snes_apu_dsp_n == 0u);
  apu_run_frames(s, APU_RUN_FRAMES);
  total_second = s->snes_audio_samples_total;
  CHECK(total_second == total_first);
  second = (uint8_t *)malloc((size_t)total_second * 4u);
  CHECK(second != NULL);
  CHECK(superfriendo_core_snes_audio_copy(s, 0u, (uint32_t)total_second, second) == 1u);
  CHECK(memcmp(first, second, (size_t)total_first * 4u) == 0);
  nonzero = 0u;
  for (i = 0u; i < total_second * 4u; i++) {
    if (second[i] != 0u) nonzero += 1u;
  }
  CHECK(nonzero >= 1u);
  free(first);
  free(second);
  free(snes);
  free(image);
}
