/*
 * superfriendo-replay - replays an input recording through the installed superfriendo facade (plan 01-05, RUN-02).
 *
 *   superfriendo-replay --content PATH --recording PATH [--profile ID] [--expect-refusal ID] [--vectors PATH]
 *              [--expect PATH] [--alloc-fill HEX] [--allow-nonsilent-audio]
 *   superfriendo-replay --recording PATH --parse-only
 *   superfriendo-replay [--vectors PATH] --sha256-selftest-only
 *
 * --parse-only parses the recording, prints PARSE-OK and exits 0 without creating a machine. It
 * needs only --recording and is the accepted-cap proof for REC_MAX_END (a full-cap run would take
 * 1,678 NTSC frames); a refused recording still exits 2 with REFUSED: recording.ID.
 *
 * At startup the SHA-256 helper is proven against the vectors file (default: sha256.vectors next
 * to this executable, copied there by CMake); a mismatch is `FAIL-REASON: sha256.vector`, exit 1.
 * With --expect PATH the hand-derived assertions in that file (consumer/expect.h) judge the run
 * FIRST: `ASSERT-OK ID` / `ASSERT-FAIL ID` lines, then, if any failed, `FAIL-REASON: l0.assertions`
 * or `s0.assertions` and exit 1 before any digest is printed. A malformed expectation file is
 * `REFUSED: expect.syntax` (exit 2, no run). S0 requires a guest.report.verdict or
 * guest.wram.ADDR.WIDTH expectation (a semantic guest assertion).
 * After the counts and assertions the run prints three SEPARATE digests, computed here and never in the core
 * (D-19): progress, video, audio. Each is SHA-256 over the registry domain string including its
 * trailing NUL, then every item in order: the descriptor serialized field by field little-endian,
 * then the payload bytes (progress: the 8 u64 fields after each advance; video: one item per
 * frame read; audio: one item per advance). They are repeatability observations only.
 *
 * --alloc-fill HEX (two hex digits) makes the counting allocator fill every fresh allocation with that
 * byte before returning it (plan 01-07, D-37b allocator-poison differential). Run lines printed before
 * the progress lines: seed=HEX16 and seed_source=recording; L0 keeps its original power-on label,
 * while S0 prints the candidate power-on/model, IPL, silent-audio and APU-port assumptions.
 *
 * --allow-nonsilent-audio (owner authorization, option A, 2026-12-10) skips ONLY the per-byte S0
 * silence assertion (`s0.audio-nonsilent`) for a guest that is deliberately authored to sound. Every
 * S0 count, format and time check and every other refusal is unchanged, and the default stays strict:
 * without the flag a non-zero S0 sample byte is still refused. It relaxes one observation check for a
 * named diagnostic guest; it is not a hardware, audio-fidelity or compatibility claim.
 *
 * --audio-stats (Phase 73, AUD-01) is an opt-in observation of the model audio stream: after a
 * successful --output-dir run it prints one `AUDIO-STATS` line (frames, dc_offset_milli,
 * clip_fraction_ppm, nonuniform, rms, peak) immediately before the digest lines, computed by the
 * shared consumer/audio_stats helper. It changes no existing mode's output, is refused with
 * --parse-only, --sha256-selftest-only, --trace, --measure-throughput, --test-audio-mutation,
 * --snapshot-at and --resume, and is a measurement of the model stream, not a fidelity claim.
 *
 * --audio-only (Phase 74) is an --output-dir output-shape option: it still reads every video
 * frame for the video digest and any video expectations, but records no video stream, so
 * video.raw stays 0 bytes and streams.tsv carries no video rows. progress.tsv, audio.s16le, the
 * digests and the semantic verdict are unchanged. It needs --output-dir (with --profile-record)
 * and exists so a long audio capture fits the per-stream output buffer; it is not a fidelity or
 * compatibility claim.
 *
 * The recording is parsed HERE (consumer/recording.c); the core only receives (port, state, at).
 * Each replay is create -> load(seed from the recording) -> run -> destroy with no carried state.
 * L0 keeps its four-tick loop. S0 advances at most one candidate scanline at a time based on the
 * returned absolute master-clock progress, queues events through the next target plus one bounded
 * instruction quantum before advancing, then reads progress, video and audio independently.
 *
 * Exit: 0 pass; 1 a facade call failed or an assertion failed (FAIL-REASON: TOKEN);
 *       2 a refusal (REFUSED: ID, no run started) or usage; 3 internal.
 * With --expect-refusal ID the program exits 0 only if the run is refused with exactly ID.
 */
#define _DARWIN_C_SOURCE 1
#define _POSIX_C_SOURCE 200809L
#if !defined(__APPLE__)
/* glibc and wasi-libc hide realpath under strict C17 unless XSI declarations are requested. */
#define _XOPEN_SOURCE 700
#endif

#include <errno.h>
#if defined(_WIN32)
/* The Windows compile probe has no POSIX headers; win32_compat.h supplies the surface used
 * below. macOS and Linux keep their native includes unchanged. */
#include "win32_compat.h"
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio_stats.h"
#include "expect.h"
#include "recording.h"
#include "replay_grid.h"
#include "sha256.h"
#include "superfriendo/superfriendo.h"

#ifndef SUPERFRIENDO_BUILD_ID
#error "SUPERFRIENDO_BUILD_ID must be defined (consumer/CMakeLists.txt requires it non-empty)"
#endif

#define STEP_UNITS 4u
#define CONTENT_MAX_L0 4096u
#define OUTPUT_MAX_BYTES (16u * 1024u * 1024u)
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* ---- counting allocator: the leak oracle (LeakSanitizer is unavailable on macOS) ---- */

typedef struct counting {
  uint64_t allocs;
  uint64_t frees;
  uint64_t live_bytes;
  int fill; /* -1: leave allocations as malloc returns them, else the byte to fill them with */
} counting;

static void *count_alloc(void *ctx, uint32_t bytes) {
  counting *c = (counting *)ctx;
  void *p = malloc(bytes);
  if (p != NULL) {
    c->allocs += 1u;
    c->live_bytes += bytes;
    if (c->fill >= 0) memset(p, c->fill, bytes);
  }
  return p;
}

static void count_free(void *ctx, void *ptr, uint32_t bytes) {
  counting *c = (counting *)ctx;
  if (ptr != NULL) {
    c->frees += 1u;
    c->live_bytes -= bytes;
  }
  free(ptr);
}

/* Domain-separation prefixes of docs/identifiers.tsv (digest_domain_*), trailing NUL included. */
static const uint8_t DOMAIN_PROGRESS[] = "superfriendo-progress-v0";
static const uint8_t DOMAIN_VIDEO[] = "superfriendo-video-v0";
static const uint8_t DOMAIN_AUDIO[] = "superfriendo-audio-v0";

static void digest_begin(sha256_ctx *c, const uint8_t *domain, size_t len_with_nul) {
  sha256_init(c);
  sha256_update(c, domain, len_with_nul); /* sizeof of a string literal array counts the NUL */
}

static void digest_finish_hex(sha256_ctx *c, char hex[65]) {
  uint8_t d[32];
  sha256_final(c, d);
  sha256_hex(d, hex);
}

static void digest_print(const char *name, const char hex[65]) {
  printf("digest.%s=%s (repeatability observation)\n", name, hex);
}

static int g_alloc_fill = -1; /* --alloc-fill: -1 means off */
static rec_recording g_rec;   /* about 64 KiB; static to keep it off the stack */
static expect g_exp;        /* assertions and the observations they are judged against */

typedef struct output_buffer {
  uint8_t *data;
  size_t length;
  size_t capacity;
  uint64_t offset;
} output_buffer;

typedef struct package_identity {
  char prefix[PATH_MAX];
  char manifest_path[PATH_MAX];
  char source_identity_path[PATH_MAX];
  char profile_path[PATH_MAX];
  char g4_path[PATH_MAX];
  char package_manifest_sha256[65];
  char source_identity_sha256[65];
  char runner_sha256[65];
  char library_sha256[65];
  char header_sha256[65];
  char profile_sha256[65];
  char g4_record_sha256[65];
  char source_commit[41];
  char source_tree_sha256[65];
  char worktree[8];
  char build_id[17];
  char compiler[96];
  char target[96];
  char cmake_version[32];
  char flags_sha256[65];
  char fixture_id[32];
  char fixture_ledger_sha256[65];
  char fixture_content_sha256[65];
} package_identity;

typedef struct output_context {
  int enabled;
  int begun;
  int dirfd;
  int failed;
  char directory[PATH_MAX];
  const char *failure;
  output_buffer progress;
  output_buffer video;
  output_buffer audio;
  output_buffer streams;
  char profile_sha256[65];
  char owner_record_sha256[65];
  char content_sha256[65];
  char recording_sha256[65];
  char expectation_sha256[65];
  char package_manifest_path[PATH_MAX];
  char content_path[PATH_MAX];
  char recording_path[PATH_MAX];
  char expectation_path[PATH_MAX];
  char profile_record_path[PATH_MAX];
  int package_bound;
  package_identity package;
  char profile[33];
  char time_unit[17];
  uint64_t requested_end;
  uint64_t seed;
  int stage_created[5];
  int published[4];
  int fault_published;          /* a fault artifact was published: output_abort keeps the directory */
  int fault_stage_created[2];   /* fault.tsv.stage / fault-trace.tsv.stage exist and need unlinking */
  int audio_only;               /* --audio-only: skip the video stream so a long audio capture fits the buffer cap */
  int resumed;                  /* resume mode: the manifest carries the resume keys (docs/runner.md) */
  char resume_snapshot_sha256[65];
  uint64_t resume_chunk_index;
} output_context;

typedef struct output_io {
  int (*open_file)(int, const char *, int, mode_t);
  size_t (*write_file)(FILE *, const void *, size_t);
  int (*flush_file)(FILE *);
  int (*close_file)(FILE *);
  int (*rename_file)(int, const char *, int, const char *);
  int (*unlink_file)(int, const char *);
  void (*after_begin)(output_context *);
} output_io;

static int system_open_file(int dirfd, const char *name, int flags, mode_t mode) {
  return openat(dirfd, name, flags, mode);
}
static size_t system_write_file(FILE *file, const void *bytes, size_t length) {
  return fwrite(bytes, 1u, length, file);
}
static int system_flush_file(FILE *file) { return fflush(file); }
static int system_close_file(FILE *file) { return fclose(file); }
static int system_rename_file(int from_dir, const char *from, int to_dir, const char *to) {
  return renameat(from_dir, from, to_dir, to);
}
static int system_unlink_file(int dirfd, const char *name) { return unlinkat(dirfd, name, 0); }
static void system_after_begin(output_context *out) { (void)out; }
static output_io g_output_io = {system_open_file, system_write_file, system_flush_file,
                                system_close_file, system_rename_file, system_unlink_file,
                                system_after_begin};

#ifdef SUPERFRIENDO_REPLAY_TESTS
enum {
  OUTPUT_TEST_NONE = 0,
  OUTPUT_TEST_OPEN = 1,
  OUTPUT_TEST_SHORT_WRITE = 2,
  OUTPUT_TEST_FLUSH = 3,
  OUTPUT_TEST_CLOSE = 4,
  OUTPUT_TEST_OVERFLOW = 5,
  OUTPUT_TEST_CLEANUP = 6
};
static int g_test_output_failure = OUTPUT_TEST_NONE;
static const char *g_test_output_wait_path;
static int g_test_zero_length_audio;

static int test_open_file(int dirfd, const char *name, int flags, mode_t mode) {
  if (g_test_output_failure == OUTPUT_TEST_OPEN) {
    errno = EIO;
    return -1;
  }
  return system_open_file(dirfd, name, flags, mode);
}
static size_t test_write_file(FILE *file, const void *bytes, size_t length) {
  if (g_test_output_failure == OUTPUT_TEST_SHORT_WRITE || g_test_output_failure == OUTPUT_TEST_CLEANUP) {
    size_t partial = length > 0u ? length - 1u : 0u;
    if (partial > 0u) (void)system_write_file(file, bytes, partial);
    return partial;
  }
  return system_write_file(file, bytes, length);
}
static int test_flush_file(FILE *file) {
  int rc = system_flush_file(file);
  if (g_test_output_failure == OUTPUT_TEST_FLUSH) {
    errno = EIO;
    return EOF;
  }
  return rc;
}
static int test_close_file(FILE *file) {
  int rc = system_close_file(file);
  if (g_test_output_failure == OUTPUT_TEST_CLOSE) {
    errno = EIO;
    return EOF;
  }
  return rc;
}
static int test_unlink_file(int dirfd, const char *name) {
  if (g_test_output_failure == OUTPUT_TEST_CLEANUP && strcmp(name, ".progress.tsv.stage") == 0) {
    errno = EIO;
    return -1;
  }
  return system_unlink_file(dirfd, name);
}
static void test_after_begin(output_context *out) {
  if (g_test_output_failure == OUTPUT_TEST_OVERFLOW) out->progress.offset = UINT64_MAX;
  if (g_test_output_wait_path != NULL) {
    int ready = open(g_test_output_wait_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, (mode_t)0600);
    static const char marker[] = "ready\n";
    if (ready < 0) _exit(3);
    if (write(ready, marker, sizeof marker - 1u) != (ssize_t)(sizeof marker - 1u)) _exit(3);
    (void)close(ready);
    for (;;) (void)pause();
  }
}
static void install_test_output_io(void) {
  g_output_io.open_file = test_open_file;
  g_output_io.write_file = test_write_file;
  g_output_io.flush_file = test_flush_file;
  g_output_io.close_file = test_close_file;
  g_output_io.unlink_file = test_unlink_file;
  g_output_io.after_begin = test_after_begin;
}
#endif

/* Read a whole file into a bounded heap buffer. Returns NULL if unreadable or larger than `cap`. */
static uint8_t *read_file(const char *path, size_t cap, size_t *size) {
  FILE *fp = fopen(path, "rb");
  uint8_t *buf;
  size_t n;
  if (fp == NULL) return NULL;
  buf = (uint8_t *)malloc(cap + 1u);
  if (buf == NULL) {
    fclose(fp);
    return NULL;
  }
  n = fread(buf, 1u, cap + 1u, fp);
  fclose(fp);
  if (n > cap) {
    free(buf);
    return NULL;
  }
  *size = n;
  return buf;
}

static void hash_hex(const uint8_t *bytes, size_t length, char out[65]) {
  sha256_ctx ctx;
  uint8_t digest[32];
  static const uint8_t empty = 0u;
  if (bytes == NULL) bytes = &empty;
  sha256_init(&ctx);
  sha256_update(&ctx, bytes, length);
  sha256_final(&ctx, digest);
  sha256_hex(digest, out);
}

static int record_value(const uint8_t *bytes, size_t length, const char *key, char *out, size_t capacity) {
  size_t pos = 0u;
  size_t key_length = strlen(key);
  int found = 0;
  while (pos < length) {
    size_t start = pos;
    size_t end;
    while (pos < length && bytes[pos] != '\n') pos += 1u;
    end = pos;
    if (pos < length) pos += 1u;
    if (end > start && bytes[end - 1u] == '\r') end -= 1u;
    if (end - start <= key_length || memcmp(bytes + start, key, key_length) != 0 ||
        bytes[start + key_length] != '=') continue;
    if (found != 0 || end - start - key_length - 1u >= capacity) return 0;
    memcpy(out, bytes + start + key_length + 1u, end - start - key_length - 1u);
    out[end - start - key_length - 1u] = '\0';
    found = 1;
  }
  return found;
}

static int validate_profile_record(const char *path, const char *want_profile,
                                   char profile_hash[65], char owner_hash[65]) {
  uint8_t *profile_bytes = NULL;
  uint8_t *owner_bytes = NULL;
  size_t profile_length = 0u;
  size_t owner_length = 0u;
  char profile_dir[PATH_MAX];
  char owner_path[PATH_MAX];
  char value[256];
  char recorded_profile_hash[65];
  const char *slash;
  int ok = 0;

  if (path == NULL || strlen(path) >= sizeof profile_dir) goto done;
  profile_bytes = read_file(path, 32768u, &profile_length);
  if (profile_bytes == NULL) goto done;
  if (!record_value(profile_bytes, profile_length, "id", value, sizeof value) ||
      strcmp(value, want_profile) != 0 || strcmp(value, "s0-ntsc-lorom") != 0) goto done;
  if (!record_value(profile_bytes, profile_length, "status", value, sizeof value) ||
      strcmp(value, "confirmed") != 0) goto done;
  if (!record_value(profile_bytes, profile_length, "profile_scoped_claims", value, sizeof value) ||
      strcmp(value, "none") != 0) goto done;
  if (!record_value(profile_bytes, profile_length, "owner_confirmed", value, sizeof value) ||
      strcmp(value, "G4:2026-12-02") != 0) goto done;
  if (!record_value(profile_bytes, profile_length, "hardware_revision", value, sizeof value) ||
      strcmp(value, "model-not-qualified") != 0) goto done;
  if (!record_value(profile_bytes, profile_length, "region", value, sizeof value) ||
      strcmp(value, "NTSC") != 0) goto done;
  if (!record_value(profile_bytes, profile_length, "cartridge_mapping", value, sizeof value) ||
      strcmp(value, "LoROM") != 0) goto done;
  if (!record_value(profile_bytes, profile_length, "owner_record", value, sizeof value) ||
      strcmp(value, "docs/decisions/G4-profile-revision-apu-labels.md") != 0) goto done;

  slash = strrchr(path, '/');
  if (slash == NULL) strcpy(profile_dir, ".");
  else if (slash == path) strcpy(profile_dir, "/");
  else {
    size_t dir_length = (size_t)(slash - path);
    memcpy(profile_dir, path, dir_length);
    profile_dir[dir_length] = '\0';
  }
  if (snprintf(owner_path, sizeof owner_path, "%s/../docs/decisions/G4-profile-revision-apu-labels.md", profile_dir) >=
      (int)sizeof owner_path) goto done;
  owner_bytes = read_file(owner_path, 32768u, &owner_length);
  if (owner_bytes == NULL) goto done;
  if (!record_value(owner_bytes, owner_length, "profile_id", value, sizeof value) ||
      strcmp(value, "s0-ntsc-lorom") != 0) goto done;
  if (!record_value(owner_bytes, owner_length, "decision", value, sizeof value) ||
      strcmp(value, "confirm") != 0) goto done;
  if (!record_value(owner_bytes, owner_length, "hardware_accuracy", value, sizeof value) ||
      strcmp(value, "model-not-qualified") != 0) goto done;
  if (!record_value(owner_bytes, owner_length, "profile_scoped_claims", value, sizeof value) ||
      strcmp(value, "none") != 0) goto done;
  if (!record_value(owner_bytes, owner_length, "profile_sha256", recorded_profile_hash,
                    sizeof recorded_profile_hash)) goto done;
  hash_hex(profile_bytes, profile_length, profile_hash);
  if (strcmp(recorded_profile_hash, profile_hash) != 0) goto done;
  hash_hex(owner_bytes, owner_length, owner_hash);
  ok = 1;

done:
  free(owner_bytes);
  free(profile_bytes);
  if (!ok) printf("REFUSED: profile-record.invalid\n");
  return ok;
}

static int hex_value_string(const char *value, size_t expected_length) {
  size_t i;
  if (strlen(value) != expected_length) return 0;
  for (i = 0u; i < expected_length; i++) {
    if (!((value[i] >= '0' && value[i] <= '9') || (value[i] >= 'a' && value[i] <= 'f'))) return 0;
  }
  return 1;
}

static int hash_file_path(const char *path, char out[65], uint64_t *size_out) {
  int fd = -1;
  struct stat st;
  uint8_t buffer[16384];
  sha256_ctx ctx;
  uint8_t digest[32];
  uint64_t total = 0u;
  ssize_t got;
  int ok = 0;
  fd = open(path, O_RDONLY | O_NOFOLLOW);
  if (fd < 0 || fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0) goto done;
  sha256_init(&ctx);
  for (;;) {
    got = read(fd, buffer, sizeof buffer);
    if (got == 0) break;
    if (got < 0) {
      if (errno == EINTR) continue;
      goto done;
    }
    if ((uint64_t)got > UINT64_MAX - total) goto done;
    total += (uint64_t)got;
    sha256_update(&ctx, buffer, (size_t)got);
  }
  if (close(fd) != 0) { fd = -1; goto done; }
  fd = -1;
  sha256_final(&ctx, digest);
  sha256_hex(digest, out);
  if (size_out != NULL) *size_out = total;
  ok = 1;
done:
  if (fd >= 0) (void)close(fd);
  return ok;
}

static int safe_relative_path(const char *path) {
  const char *segment = path;
  const char *p;
  if (path[0] == '\0' || path[0] == '/' || strstr(path, "//") != NULL || strchr(path, '\\') != NULL)
    return 0;
  for (p = path; *p != '\0'; p++) {
    if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
          (*p >= '0' && *p <= '9') || *p == '.' || *p == '_' || *p == '-' || *p == '/')) return 0;
    if (*p == '/') {
      size_t n = (size_t)(p - segment);
      if (n == 0u || (n == 1u && segment[0] == '.') || (n == 2u && segment[0] == '.' && segment[1] == '.'))
        return 0;
      segment = p + 1;
    }
  }
  if (segment[0] == '\0' || strcmp(segment, ".") == 0 || strcmp(segment, "..") == 0) return 0;
  return 1;
}

static int package_payload_path(const char *prefix, const char *relative, char path[PATH_MAX]) {
  char current[PATH_MAX];
  char segment[256];
  const char *cursor = relative;
  struct stat st;
  int written;
  size_t used;
  size_t remaining;
  if (!safe_relative_path(relative) || strlen(prefix) >= sizeof current) return 0;
  strcpy(current, prefix);
  while (*cursor != '\0') {
    const char *slash = strchr(cursor, '/');
    size_t length = slash == NULL ? strlen(cursor) : (size_t)(slash - cursor);
    if (length == 0u || length >= sizeof segment) return 0;
    memcpy(segment, cursor, length);
    segment[length] = '\0';
    used = strlen(current);
    if (used >= sizeof current) return 0;
    remaining = sizeof current - used;
    written = snprintf(current + used, remaining, "/%s", segment);
    if (written < 0 || (size_t)written >= remaining) return 0;
    if (lstat(current, &st) != 0) return 0;
    if (slash != NULL) {
      if (!S_ISDIR(st.st_mode) || S_ISLNK(st.st_mode)) return 0;
      cursor = slash + 1;
    } else {
      if (!S_ISREG(st.st_mode) || S_ISLNK(st.st_mode)) return 0;
      cursor += length;
    }
  }
  if (strlen(current) >= PATH_MAX) return 0;
  strcpy(path, current);
  return 1;
}

static int safe_identity_label(const char *value) {
  size_t i;
  if (value[0] == '\0') return 0;
  for (i = 0u; value[i] != '\0'; i++) {
    char ch = value[i];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '+' || ch == '-')) return 0;
  }
  return 1;
}

static int validate_source_identity(package_identity *package) {
  static const char *keys[] = {
    "format", "source_commit", "source_tree_sha256", "worktree", "build_id", "compiler",
    "target", "cmake_version", "flags_sha256", "profile_sha256", "fixture_id",
    "fixture_ledger_sha256", "fixture_content_sha256"
  };
  uint8_t *bytes = NULL;
  size_t length = 0u;
  size_t lines = 0u;
  size_t pos;
  char value[128];
  char recorded_profile_hash[65];
  size_t i;
  int ok = 0;
  bytes = read_file(package->source_identity_path, 8192u, &length);
  if (bytes == NULL || length == 0u || bytes[length - 1u] != '\n') goto done;
  for (pos = 0u; pos < length; pos++) if (bytes[pos] == '\n') lines += 1u;
  if (lines != sizeof keys / sizeof keys[0]) goto done;
  for (i = 0u; i < sizeof keys / sizeof keys[0]; i++) {
    if (!record_value(bytes, length, keys[i], value, sizeof value)) goto done;
  }
  if (!record_value(bytes, length, "format", value, sizeof value) ||
      strcmp(value, "superfriendo-source-identity-v1") != 0) goto done;
  if (!record_value(bytes, length, "source_commit", package->source_commit, sizeof package->source_commit) ||
      !hex_value_string(package->source_commit, 40u)) goto done;
  if (!record_value(bytes, length, "source_tree_sha256", package->source_tree_sha256,
                    sizeof package->source_tree_sha256) || !hex_value_string(package->source_tree_sha256, 64u)) goto done;
  if (!record_value(bytes, length, "worktree", package->worktree, sizeof package->worktree) ||
      (strcmp(package->worktree, "clean") != 0 && strcmp(package->worktree, "dirty") != 0)) goto done;
  if (!record_value(bytes, length, "build_id", package->build_id, sizeof package->build_id) ||
      !hex_value_string(package->build_id, 16u) || strcmp(package->build_id, SUPERFRIENDO_BUILD_ID) != 0) goto done;
  if (!record_value(bytes, length, "compiler", package->compiler, sizeof package->compiler) ||
      !safe_identity_label(package->compiler)) goto done;
  if (!record_value(bytes, length, "target", package->target, sizeof package->target) ||
      !safe_identity_label(package->target)) goto done;
  if (!record_value(bytes, length, "cmake_version", package->cmake_version, sizeof package->cmake_version) ||
      !safe_identity_label(package->cmake_version)) goto done;
  if (!record_value(bytes, length, "flags_sha256", package->flags_sha256, sizeof package->flags_sha256) ||
      !hex_value_string(package->flags_sha256, 64u)) goto done;
  if (!record_value(bytes, length, "profile_sha256", recorded_profile_hash, sizeof recorded_profile_hash) ||
      !hex_value_string(recorded_profile_hash, 64u) || strcmp(recorded_profile_hash, package->profile_sha256) != 0) goto done;
  if (!record_value(bytes, length, "fixture_id", package->fixture_id, sizeof package->fixture_id) ||
      strcmp(package->fixture_id, "s0-diag-pass") != 0) goto done;
  if (!record_value(bytes, length, "fixture_ledger_sha256", package->fixture_ledger_sha256,
                    sizeof package->fixture_ledger_sha256) || !hex_value_string(package->fixture_ledger_sha256, 64u)) goto done;
  if (!record_value(bytes, length, "fixture_content_sha256", package->fixture_content_sha256,
                    sizeof package->fixture_content_sha256) || !hex_value_string(package->fixture_content_sha256, 64u)) goto done;
  ok = 1;
done:
  free(bytes);
  return ok;
}

typedef struct package_file {
  char relative[PATH_MAX];
  char sha256[65];
  uint64_t size;
} package_file;

static int package_file_compare(const void *left, const void *right) {
  const package_file *a = (const package_file *)left;
  const package_file *b = (const package_file *)right;
  return strcmp(a->relative, b->relative);
}

static int package_collect_files(const char *prefix, const char *relative,
                                 package_file *files, size_t capacity, size_t *count, unsigned depth) {
  char directory_path[PATH_MAX];
  DIR *directory;
  struct dirent *entry;
  struct stat st;
  int written;
  if (depth > 64u) return 0;
  if (relative[0] == '\0') written = snprintf(directory_path, sizeof directory_path, "%s", prefix);
  else written = snprintf(directory_path, sizeof directory_path, "%s/%s", prefix, relative);
  if (written < 0 || (size_t)written >= sizeof directory_path) return 0;
  directory = opendir(directory_path);
  if (directory == NULL) return 0;
  while ((entry = readdir(directory)) != NULL) {
    char child[PATH_MAX];
    char full_path[PATH_MAX];
    size_t relative_length;
    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
    if (relative[0] == '\0') written = snprintf(child, sizeof child, "%s", entry->d_name);
    else written = snprintf(child, sizeof child, "%s/%s", relative, entry->d_name);
    if (written < 0 || (size_t)written >= sizeof child || !safe_relative_path(child)) {
      (void)closedir(directory);
      return 0;
    }
    written = snprintf(full_path, sizeof full_path, "%s/%s", prefix, child);
    if (written < 0 || (size_t)written >= sizeof full_path || lstat(full_path, &st) != 0 || S_ISLNK(st.st_mode)) {
      (void)closedir(directory);
      return 0;
    }
    if (S_ISDIR(st.st_mode)) {
      if (!package_collect_files(prefix, child, files, capacity, count, depth + 1u)) {
        (void)closedir(directory);
        return 0;
      }
    } else if (S_ISREG(st.st_mode)) {
      if (strcmp(child, "share/superfriendo/package.sha256") == 0) continue;
      if (*count >= capacity) {
        (void)closedir(directory);
        return 0;
      }
      relative_length = strlen(child);
      if (relative_length >= sizeof files[*count].relative ||
          !hash_file_path(full_path, files[*count].sha256, &files[*count].size)) {
        (void)closedir(directory);
        return 0;
      }
      memcpy(files[*count].relative, child, relative_length + 1u);
      *count += 1u;
    } else {
      (void)closedir(directory);
      return 0;
    }
  }
  return closedir(directory) == 0;
}

static int package_config_fragment(const char *relative) {
  static const char prefix[] = "lib/cmake/superfriendo/superfriendoConfig-";
  size_t i;
  size_t n = strlen(prefix);
  size_t length = strlen(relative);
  if (length <= n + 6u || strncmp(relative, prefix, n) != 0 ||
      strcmp(relative + length - 6u, ".cmake") != 0) return 0;
  for (i = n; i < length - 6u; i++) {
    char ch = relative[i];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return 0;
  }
  return 1;
}

static int package_verify(const char *manifest_path, const char *argv0,
                          package_identity *package, const char **failure) {
  static const char *required_paths[] = {
    "bin/sha256.vectors", "bin/superfriendo-run", "include/superfriendo/superfriendo.h", "lib/cmake/superfriendo/superfriendoConfig.cmake",
    "lib/libsuperfriendo.a", "share/superfriendo/docs/decisions/G4-profile-revision-apu-labels.md",
    "share/superfriendo/profiles/s0-ntsc-lorom.profile", "share/superfriendo/source-identity.tsv"
  };
  static const char suffix[] = "/share/superfriendo/package.sha256";
  uint8_t *bytes = NULL;
  package_file *actual_files = NULL;
  size_t actual_count = 0u;
  size_t required_count = sizeof required_paths / sizeof required_paths[0];
  size_t length = 0u;
  size_t pos;
  size_t index = 0u;
  size_t suffix_length = sizeof suffix - 1u;
  char canonical_manifest[PATH_MAX];
  char canonical_runner[PATH_MAX];
  char expected_runner[PATH_MAX];
  struct stat manifest_stat;
  char relative[PATH_MAX];
  char actual_hash[65];
  char expected_hash[65];
  uint64_t ignored_size;
  size_t n;
  size_t i;
  size_t config_count = 0u;
  int ok = 0;
  memset(package, 0, sizeof *package);
  if (manifest_path == NULL || lstat(manifest_path, &manifest_stat) != 0 ||
      !S_ISREG(manifest_stat.st_mode) || S_ISLNK(manifest_stat.st_mode) ||
      realpath(manifest_path, canonical_manifest) == NULL) {
    *failure = "package.manifest";
    return 0;
  }
  n = strlen(canonical_manifest);
  if (n <= suffix_length || strcmp(canonical_manifest + n - suffix_length, suffix) != 0 ||
      n - suffix_length >= sizeof package->prefix) {
    *failure = "package.manifest";
    return 0;
  }
  memcpy(package->prefix, canonical_manifest, n - suffix_length);
  package->prefix[n - suffix_length] = '\0';
  strcpy(package->manifest_path, canonical_manifest);
  if (snprintf(expected_runner, sizeof expected_runner, "%s/bin/superfriendo-run", package->prefix) >=
      (int)sizeof expected_runner || realpath(argv0, canonical_runner) == NULL ||
      strcmp(canonical_runner, expected_runner) != 0) {
    *failure = "package.runner";
    return 0;
  }
  bytes = read_file(canonical_manifest, 65536u, &length);
  if (bytes == NULL || length < sizeof "format=superfriendo-package-manifest-v1\n" - 1u ||
      memcmp(bytes, "format=superfriendo-package-manifest-v1\n", sizeof "format=superfriendo-package-manifest-v1\n" - 1u) != 0) {
    *failure = "package.manifest";
    goto done;
  }
  if (!hash_file_path(canonical_manifest, package->package_manifest_sha256, NULL)) {
    *failure = "package.manifest";
    goto done;
  }
  actual_files = (package_file *)calloc(required_count + 1u, sizeof *actual_files);
  if (actual_files == NULL) {
    *failure = "package.allocation";
    goto done;
  }
  if (!package_collect_files(package->prefix, "", actual_files, required_count + 1u, &actual_count, 0u)) {
    *failure = "package.payload";
    goto done;
  }
  qsort(actual_files, actual_count, sizeof actual_files[0], package_file_compare);
  for (i = 0u; i < required_count; i++) {
    size_t j;
    int found = 0;
    for (j = 0u; j < actual_count; j++) if (strcmp(required_paths[i], actual_files[j].relative) == 0) found = 1;
    if (!found) { *failure = "package.payload"; goto done; }
  }
  for (i = 0u; i < actual_count; i++) if (package_config_fragment(actual_files[i].relative)) config_count += 1u;
  if (config_count != 1u || actual_count != required_count + 1u) { *failure = "package.payload"; goto done; }
  pos = sizeof "format=superfriendo-package-manifest-v1\n" - 1u;
  while (pos < length) {
    size_t start = pos;
    size_t end;
    size_t path_length;
    while (pos < length && bytes[pos] != '\n') pos += 1u;
    if (pos >= length) { *failure = "package.manifest"; goto done; }
    end = pos++;
    if (end - start < 66u || bytes[start + 64u] != '\t' || index >= actual_count) {
      *failure = "package.manifest";
      goto done;
    }
    memcpy(expected_hash, bytes + start, 64u);
    expected_hash[64] = '\0';
    path_length = end - start - 65u;
    if (!hex_value_string(expected_hash, 64u) || path_length == 0u || path_length >= sizeof relative) {
      *failure = "package.manifest";
      goto done;
    }
    memcpy(relative, bytes + start + 65u, path_length);
    relative[path_length] = '\0';
    {
      size_t path_index;
      for (path_index = 0u; path_index < path_length; path_index++) {
        char ch = relative[path_index];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-' || ch == '/')) {
          *failure = "package.manifest";
          goto done;
        }
      }
    }
    if (!safe_relative_path(relative) || strcmp(relative, actual_files[index].relative) != 0 ||
        strcmp(actual_files[index].sha256, expected_hash) != 0 ||
        !package_payload_path(package->prefix, relative, expected_runner) ||
        !hash_file_path(expected_runner, actual_hash, &ignored_size) || strcmp(actual_hash, expected_hash) != 0) {
      *failure = "package.payload";
      goto done;
    }
    if (strcmp(relative, "bin/superfriendo-run") == 0) strcpy(package->runner_sha256, actual_hash);
    if (strcmp(relative, "include/superfriendo/superfriendo.h") == 0) strcpy(package->header_sha256, actual_hash);
    if (strcmp(relative, "lib/libsuperfriendo.a") == 0) strcpy(package->library_sha256, actual_hash);
    if (strcmp(relative, "share/superfriendo/docs/decisions/G4-profile-revision-apu-labels.md") == 0) strcpy(package->g4_record_sha256, actual_hash);
    if (strcmp(relative, "share/superfriendo/profiles/s0-ntsc-lorom.profile") == 0) strcpy(package->profile_sha256, actual_hash);
    if (strcmp(relative, "share/superfriendo/source-identity.tsv") == 0) {
      strcpy(package->source_identity_path, expected_runner);
      strcpy(package->source_identity_sha256, actual_hash);
    }
    index += 1u;
  }
  if (index != actual_count) {
    *failure = "package.payload";
    goto done;
  }
  if (snprintf(package->g4_path, sizeof package->g4_path,
               "%s/share/superfriendo/docs/decisions/G4-profile-revision-apu-labels.md", package->prefix) >= (int)sizeof package->g4_path) {
    *failure = "package.manifest";
    goto done;
  }
  if (!package_payload_path(package->prefix, "share/superfriendo/docs/decisions/G4-profile-revision-apu-labels.md", relative) ||
      strcmp(relative, package->g4_path) != 0 || !validate_source_identity(package)) {
    *failure = "package.identity";
    goto done;
  }
  if (snprintf(expected_runner, sizeof expected_runner, "%s/bin/superfriendo-run", package->prefix) >= (int)sizeof expected_runner ||
      snprintf(package->profile_path, sizeof package->profile_path, "%s/share/superfriendo/profiles/s0-ntsc-lorom.profile", package->prefix) >=
        (int)sizeof package->profile_path ||
      !realpath(expected_runner, canonical_runner) || strcmp(canonical_runner, expected_runner) != 0 ||
      !hash_file_path(package->profile_path, actual_hash, NULL) || strcmp(actual_hash, package->profile_sha256) != 0) {
    *failure = "package.identity";
    goto done;
  }
  *failure = NULL;
  ok = 1;
done:
  free(actual_files);
  free(bytes);
  return ok;
}

static int output_fail(output_context *out, const char *reason) {
  if (out->failed == 0) out->failure = reason;
  out->failed = 1;
  return 0;
}

static int output_buffer_append(output_context *out, output_buffer *buffer,
                                const void *bytes, size_t length) {
  size_t wanted;
  size_t capacity;
  uint8_t *grown;
  if (out->failed != 0) return 0;
  if ((uint64_t)length > UINT64_MAX - buffer->offset) return output_fail(out, "offset-overflow");
  if (length > OUTPUT_MAX_BYTES || buffer->length > OUTPUT_MAX_BYTES - length)
    return output_fail(out, "output-too-large");
  wanted = buffer->length + length;
  if (wanted > buffer->capacity) {
    capacity = buffer->capacity == 0u ? 4096u : buffer->capacity;
    while (capacity < wanted) {
      if (capacity > OUTPUT_MAX_BYTES / 2u) { capacity = OUTPUT_MAX_BYTES; break; }
      capacity *= 2u;
    }
    grown = (uint8_t *)realloc(buffer->data, capacity);
    if (grown == NULL) return output_fail(out, "allocation");
    buffer->data = grown;
    buffer->capacity = capacity;
  }
  if (length > 0u) memcpy(buffer->data + buffer->length, bytes, length);
  buffer->length = wanted;
  buffer->offset += (uint64_t)length;
  return 1;
}

static int output_append_line(output_context *out, output_buffer *buffer, const char *line, size_t length) {
  return output_buffer_append(out, buffer, line, length);
}

static int output_record_progress(output_context *out, const superfriendo_progress *p, uint64_t index) {
  char line[512];
  char descriptor[1200];
  int length = snprintf(line, sizeof line,
      "%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%016" PRIx64
      "\t%016" PRIx64 "\t%016" PRIx64 "\t%" PRIu64 "\t%" PRIu64 "\n",
      index, p->ticks, p->frames, p->events_applied, p->latch_xor, p->scratch_lo, p->scratch_hi,
      p->audio_samples_total, p->time_consumed);
  uint64_t offset = out->progress.offset;
  if (length < 0 || (size_t)length >= sizeof line ||
      !output_append_line(out, &out->progress, line, (size_t)length)) return 0;
  length = snprintf(descriptor, sizeof descriptor,
      "progress\t%" PRIu64 "\t%" PRIu64 "\t%u\t%" PRIu64 "\t-\t-\t-\t-\t-\t-\t-\t-\t-\t"
      "%" PRIu64 "\t%" PRIu64 "\t%016" PRIx64 "\t%016" PRIx64 "\t%016" PRIx64
      "\t%" PRIu64 "\t%" PRIu64 "\n",
      index, offset, (unsigned)length, p->ticks, p->frames, p->events_applied, p->latch_xor,
      p->scratch_lo, p->scratch_hi, p->audio_samples_total, p->time_consumed);
  return length >= 0 && (size_t)length < sizeof descriptor &&
         output_append_line(out, &out->streams, descriptor, (size_t)length);
}

static int output_record_video(output_context *out, const superfriendo_progress *p, uint64_t index,
                               const superfriendo_video_desc *desc, const uint8_t *bytes, uint32_t length) {
  char line[1200];
  uint64_t offset = out->video.offset;
  int written;
  if ((length > 0u && bytes == NULL) ||
      !output_buffer_append(out, &out->video, bytes, length)) return 0;
  written = snprintf(line, sizeof line,
      "video\t%" PRIu64 "\t%" PRIu64 "\t%u\t%" PRIu64 "\t%u\t%u\t%u\t%u\t%u\t%u"
      "\t-\t-\t-\t%" PRIu64 "\t%" PRIu64 "\t%016" PRIx64 "\t%016" PRIx64 "\t%016" PRIx64
      "\t%" PRIu64 "\t%" PRIu64 "\n",
      index, offset, (unsigned)length, p->ticks, (unsigned)desc->width, (unsigned)desc->height,
      (unsigned)desc->stride, (unsigned)desc->format, (unsigned)desc->field, (unsigned)desc->region,
      p->frames, p->events_applied, p->latch_xor, p->scratch_lo, p->scratch_hi,
      p->audio_samples_total, desc->time_consumed);
  return written >= 0 && (size_t)written < sizeof line &&
         output_append_line(out, &out->streams, line, (size_t)written);
}

static int output_record_audio(output_context *out, const superfriendo_progress *p, uint64_t index,
                               const superfriendo_audio_desc *desc, const uint8_t *bytes, uint32_t length) {
  char line[1200];
  uint64_t offset = out->audio.offset;
  int written;
  if ((length > 0u && bytes == NULL) ||
      !output_buffer_append(out, &out->audio, bytes, length)) return 0;
  written = snprintf(line, sizeof line,
      "audio\t%" PRIu64 "\t%" PRIu64 "\t%u\t%" PRIu64 "\t-\t-\t-\t%u\t-\t-"
      "\t%u\t%u\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%016" PRIx64 "\t%016" PRIx64
      "\t%016" PRIx64 "\t%" PRIu64 "\t%" PRIu64 "\n",
      index, offset, (unsigned)length, p->ticks, (unsigned)desc->format,
      (unsigned)desc->rate, (unsigned)desc->channels, (uint64_t)desc->samples, p->frames, p->events_applied,
      p->latch_xor, p->scratch_lo, p->scratch_hi, p->audio_samples_total, desc->time_consumed);
  return written >= 0 && (size_t)written < sizeof line &&
         output_append_line(out, &out->streams, line, (size_t)written);
}

#ifdef SUPERFRIENDO_REPLAY_TESTS
static int test_zero_length_audio_append(const superfriendo_progress *progress, const superfriendo_audio_desc *audio) {
  output_context probe;
  superfriendo_progress empty_progress = *progress;
  superfriendo_audio_desc empty_audio = *audio;
  static const char expected_prefix[] =
    "audio\t0\t0\t0\t0\t-\t-\t-\t1\t-\t-\t32000\t2\t0\t0\t";
  int ok;
  memset(&probe, 0, sizeof probe);
  probe.dirfd = -1;
  empty_progress.ticks = 0u;
  empty_progress.frames = 0u;
  empty_progress.events_applied = 0u;
  empty_progress.latch_xor = 0u;
  empty_progress.scratch_lo = 0u;
  empty_progress.scratch_hi = 0u;
  empty_progress.audio_samples_total = 0u;
  empty_progress.time_consumed = 0u;
  empty_audio.samples = 0u;
  empty_audio.time_consumed = 0u;
  ok = output_record_audio(&probe, &empty_progress, 0u, &empty_audio, NULL, 0u) &&
       probe.audio.data == NULL && probe.audio.length == 0u && probe.audio.offset == 0u &&
       probe.streams.length >= sizeof expected_prefix - 1u &&
       memcmp(probe.streams.data, expected_prefix, sizeof expected_prefix - 1u) == 0;
  free(probe.audio.data);
  free(probe.streams.data);
  return ok;
}
#endif

static int output_write_stage(output_context *out, unsigned stage_index, const char *stage_name,
                              const uint8_t *bytes, size_t length) {
  int fd = g_output_io.open_file(out->dirfd, stage_name,
      O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, (mode_t)0600);
  FILE *file;
  int ok = 1;
  if (fd < 0) return output_fail(out, "file-open");
  out->stage_created[stage_index] = 1;
  file = fdopen(fd, "wb");
  if (file == NULL) {
    (void)close(fd);
    return output_fail(out, "file-open");
  }
  if (length > 0u && g_output_io.write_file(file, bytes, length) != length) {
    output_fail(out, "file-write");
    ok = 0;
  }
  if (ferror(file)) {
    output_fail(out, "file-write");
    ok = 0;
  }
  if (g_output_io.flush_file(file) != 0 || ferror(file)) {
    output_fail(out, "file-flush");
    ok = 0;
  }
  if (g_output_io.close_file(file) != 0) {
    output_fail(out, "file-close");
    ok = 0;
  }
  return ok;
}

static int output_rename(output_context *out, unsigned index, const char *from, const char *to) {
  if (g_output_io.rename_file(out->dirfd, from, out->dirfd, to) != 0)
    return output_fail(out, "publish");
  out->stage_created[index] = 0;
  if (index < 4u) out->published[index] = 1;
  return 1;
}

static int hash_output_stage(output_context *out, const char *name, char hash[65], uint64_t *size) {
  char path[PATH_MAX];
  int written = snprintf(path, sizeof path, "%s/%s", out->directory, name);
  if (written < 0 || (size_t)written >= sizeof path) return 0;
  return hash_file_path(path, hash, size);
}

static int package_inputs_unchanged(output_context *out) {
  char hash[65];
  char runner[PATH_MAX];
  if (out->package_bound == 0) return 1;
  if (snprintf(runner, sizeof runner, "%s/bin/superfriendo-run", out->package.prefix) >= (int)sizeof runner ||
      !package_verify(out->package_manifest_path, runner,
                      &out->package, &out->failure)) return 0;
  if (!hash_file_path(out->content_path, hash, NULL) || strcmp(hash, out->content_sha256) != 0 ||
      !hash_file_path(out->recording_path, hash, NULL) || strcmp(hash, out->recording_sha256) != 0 ||
      !hash_file_path(out->expectation_path, hash, NULL) || strcmp(hash, out->expectation_sha256) != 0 ||
      !hash_file_path(out->profile_record_path, hash, NULL) || strcmp(hash, out->profile_sha256) != 0)
    return 0;
  return 1;
}

static void output_abort(output_context *out) {
  static const char *stage_names[5] = {
    ".progress.tsv.stage", ".video.raw.stage", ".audio.s16le.stage",
    ".streams.tsv.stage", ".run.manifest.stage"
  };
  static const char *final_names[4] = {"progress.tsv", "video.raw", "audio.s16le", "streams.tsv"};
  static const char *fault_stage_names[2] = {"fault.tsv.stage", "fault-trace.tsv.stage"};
  unsigned i;
  int cleanup_failed = 0;
  if (out->begun != 0 && out->dirfd >= 0) {
    for (i = 0u; i < 5u; i++) {
      if (out->stage_created[i] != 0 && g_output_io.unlink_file(out->dirfd, stage_names[i]) != 0)
        cleanup_failed = 1;
    }
    for (i = 0u; i < 4u; i++) {
      if (out->published[i] != 0 && g_output_io.unlink_file(out->dirfd, final_names[i]) != 0)
        cleanup_failed = 1;
    }
    for (i = 0u; i < 2u; i++) {
      if (out->fault_stage_created[i] != 0 && g_output_io.unlink_file(out->dirfd, fault_stage_names[i]) != 0)
        cleanup_failed = 1;
    }
    (void)close(out->dirfd);
    out->dirfd = -1;
    /* A published fault artifact is the evidence a failed advance leaves behind: keep the
     * directory and report no cleanup failure (plan 31-03). */
    if (out->fault_published == 0 && cleanup_failed == 0 && rmdir(out->directory) != 0 && errno != ENOENT)
      cleanup_failed = 1;
  } else if (out->fault_published == 0 && out->begun != 0 && rmdir(out->directory) != 0 && errno != ENOENT) {
    cleanup_failed = 1;
  }
  free(out->progress.data);
  free(out->video.data);
  free(out->audio.data);
  free(out->streams.data);
  out->progress.data = NULL;
  out->video.data = NULL;
  out->audio.data = NULL;
  out->streams.data = NULL;
  if (cleanup_failed != 0) printf("FAIL-REASON: output.cleanup owned staged output could not be removed\n");
  else if (out->failure != NULL) printf("FAIL-REASON: output.%s\n", out->failure);
  out->begun = 0;
}

static void output_dispose(output_context *out) {
  if (out->dirfd >= 0) (void)close(out->dirfd);
  out->dirfd = -1;
  free(out->progress.data);
  free(out->video.data);
  free(out->audio.data);
  free(out->streams.data);
  out->progress.data = NULL;
  out->video.data = NULL;
  out->audio.data = NULL;
  out->streams.data = NULL;
  out->begun = 0;
}

/* ---- first-fault artifacts (plan 31-03, FAULT-04) -----------------------------------------
 * On a failed advance that carries a core fault the runner prints one deterministic FAULT line
 * and writes two fixed-name files into its own output directory. Names are literals opened
 * through g_output_io with O_EXCL|O_NOFOLLOW; only the caller-supplied directory varies. Stage
 * text comes from a bounded static table with an unknown default. */

static const char *fault_stage_name(uint32_t stage) {
  static const char *names[8] = {"none", "cpu-decode", "cpu-unimplemented", "cpu-invariant",
                                 "sched", "bus", "event", "dma"};
  return stage < 8u ? names[stage] : "unknown";
}

/* fault.tsv: the in-band format-id line, a fixed header, then one value row. Only the known fields
 * of a zeroed record are written; the record is never copied as a struct. */
static int fault_build(const superfriendo_fault_info *fi, char *buf, size_t cap) {
  static const char header[] = "superfriendo-fault-v0\ncode\tstage\tpc\tpbr\topcode\tclock\n";
  int n;
  if (cap <= sizeof header - 1u) return 0;
  memcpy(buf, header, sizeof header - 1u);
  n = snprintf(buf + sizeof header - 1u, cap - (sizeof header - 1u),
               "%u\t%s\t%u\t%u\t%u\t%" PRIu64 "\n", (unsigned)fi->code,
               fault_stage_name(fi->stage), (unsigned)fi->pc, (unsigned)fi->pbr,
               (unsigned)fi->opcode, fi->clock);
  return n >= 0 && (size_t)n < cap - (sizeof header - 1u);
}

/* fault-trace.tsv: the in-band format-id line, a fixed header, then the retained 32-record ring,
 * read before the machine is destroyed. A NULL machine or a failed count read leaves only the two
 * header lines, so the failed-advance exit path is never aborted by this. */
static size_t fault_trace_build(const superfriendo_machine *m, char *buf, size_t cap) {
  static const char header[] = "superfriendo-fault-trace-v0\nordinal\tt_start\tw0\tw1\tcost\tstall\n";
  uint64_t count = 0u;
  uint64_t dma = 0u;
  uint64_t first;
  uint64_t k;
  size_t used = sizeof header - 1u;
  if (cap < sizeof header) return 0u;
  memcpy(buf, header, sizeof header - 1u);
  if (m == NULL || superfriendo_trace_count(m, &count, &dma) != SUPERFRIENDO_OK) return used;
  first = count > 32u ? count - 32u : 0u;
  for (k = first; k < count; k++) {
    superfriendo_trace_record tr;
    int n;
    if (superfriendo_trace_read(m, k, &tr) != SUPERFRIENDO_OK) break;
    n = snprintf(buf + used, cap - used,
                 "%" PRIu64 "\t%" PRIu64 "\t%08" PRIx32 "\t%08" PRIx32 "\t%" PRIu32 "\t%" PRIu32 "\n",
                 k, tr.t_start, tr.w0, tr.w1, tr.cost, tr.stall);
    if (n < 0 || (size_t)n >= cap - used) break;
    used += (size_t)n;
  }
  return used;
}

static int fault_write_file(output_context *out, unsigned index, const char *stage_name,
                            const char *final_name, const char *bytes, size_t length) {
  int fd = g_output_io.open_file(out->dirfd, stage_name,
      O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, (mode_t)0600);
  FILE *file;
  int ok = 1;
  if (fd < 0) return 0;
  out->fault_stage_created[index] = 1;
  file = fdopen(fd, "wb");
  if (file == NULL) {
    (void)close(fd);
    return 0;
  }
  if (length > 0u && g_output_io.write_file(file, bytes, length) != length) ok = 0;
  if (ferror(file)) ok = 0;
  if (g_output_io.flush_file(file) != 0 || ferror(file)) ok = 0;
  if (g_output_io.close_file(file) != 0) ok = 0;
  if (ok == 0) return 0;
  if (g_output_io.rename_file(out->dirfd, stage_name, out->dirfd, final_name) != 0) return 0;
  out->fault_stage_created[index] = 0;
  return 1;
}

/* Publish both fault artifacts. A partial publish still marks the directory as fault-bearing so
 * output_abort preserves it and never prints a spurious output.cleanup line. */
static int fault_write_output(output_context *out, const superfriendo_machine *m, const superfriendo_fault_info *fi) {
  char fault_bytes[256];
  char trace_bytes[4096];
  size_t trace_length;
  int ok = 1;
  if (out == NULL || out->dirfd < 0) return 0;
  if (!fault_build(fi, fault_bytes, sizeof fault_bytes)) return 0;
  trace_length = fault_trace_build(m, trace_bytes, sizeof trace_bytes);
  if (fault_write_file(out, 0u, "fault.tsv.stage", "fault.tsv", fault_bytes, strlen(fault_bytes)))
    out->fault_published = 1;
  else
    ok = 0;
  if (fault_write_file(out, 1u, "fault-trace.tsv.stage", "fault-trace.tsv", trace_bytes, trace_length))
    out->fault_published = 1;
  else
    ok = 0;
  return ok;
}

#ifdef SUPERFRIENDO_REPLAY_TESTS
static char g_test_last_fault_line[192]; /* the exact FAULT line, without the newline */
#endif

/* One deterministic FAULT line on stdout (no host time), then the artifacts when output is on. */
static void fault_emit(output_context *out, const superfriendo_machine *m, const superfriendo_fault_info *fi) {
  char line[192];
  int n = snprintf(line, sizeof line,
                   "FAULT: code=%u stage=%s pc=%u pbr=%u opcode=%u clock=%" PRIu64,
                   (unsigned)fi->code, fault_stage_name(fi->stage), (unsigned)fi->pc,
                   (unsigned)fi->pbr, (unsigned)fi->opcode, fi->clock);
#ifdef SUPERFRIENDO_REPLAY_TESTS
  if (n >= 0 && (size_t)n < sizeof line) memcpy(g_test_last_fault_line, line, (size_t)n + 1u);
  else g_test_last_fault_line[0] = '\0';
#endif
  if (n >= 0 && (size_t)n < sizeof line) printf("%s\n", line);
  if (out != NULL && out->enabled != 0 && out->begun != 0) (void)fault_write_output(out, m, fi);
}

static int output_begin(output_context *out, const char *directory) {
  struct stat st;
  static const char progress_header[] =
    "index\tmaster_clock\tframes\tevents_applied\tlatch_xor\tscratch_lo\tscratch_hi\t"
    "audio_samples_total	time_consumed\n";
  static const char streams_header[] =
    "stream\tindex\toffset\tbytes\tmaster_clock\twidth\theight\tstride\tformat\tfield\tregion\t"
    "rate\tchannels\tsamples\tprogress_frames\tevents_applied\tlatch_xor\tscratch_lo\tscratch_hi\t"
    "audio_samples_total\ttime_consumed\n";
  out->dirfd = -1;
  out->enabled = 1;
  if (directory == NULL || strlen(directory) == 0u || strlen(directory) >= sizeof out->directory) {
    out->enabled = 0;
    printf("REFUSED: output.path-length\n");
    return 2;
  }
  strcpy(out->directory, directory);
  if (mkdir(out->directory, (mode_t)0700) != 0) {
    out->enabled = 0;
    printf("REFUSED: output.destination errno=%d\n", errno);
    return 2;
  }
  out->begun = 1;
  out->dirfd = open(out->directory, O_RDONLY | O_NOFOLLOW);
  if (out->dirfd < 0 || fstat(out->dirfd, &st) != 0 || !S_ISDIR(st.st_mode)) {
    if (out->dirfd >= 0) (void)close(out->dirfd);
    out->dirfd = -1;
    out->failure = "directory-open";
    output_abort(out);
    return 1;
  }
  if (!output_buffer_append(out, &out->progress, progress_header, sizeof progress_header - 1u) ||
      !output_buffer_append(out, &out->streams, streams_header, sizeof streams_header - 1u)) return 1;
  g_output_io.after_begin(out);
  return 0;
}

static int output_finish(output_context *out, const char *replay_progress, const char *replay_video,
                         const char *replay_audio) {
  static const char *stage_names[5] = {
    ".progress.tsv.stage", ".video.raw.stage", ".audio.s16le.stage",
    ".streams.tsv.stage", ".run.manifest.stage"
  };
  static const char *final_names[4] = {"progress.tsv", "video.raw", "audio.s16le", "streams.tsv"};
  output_buffer *buffers[4] = {&out->progress, &out->video, &out->audio, &out->streams};
  char raw_hash[4][65];
  uint64_t raw_size[4];
  char manifest[8192];
  int manifest_length;
  unsigned i;
  for (i = 0u; i < 4u; i++) {
    if (!output_write_stage(out, i, stage_names[i], buffers[i]->data, buffers[i]->length)) goto failed;
  }
  for (i = 0u; i < 4u; i++) {
    if (!hash_output_stage(out, stage_names[i], raw_hash[i], &raw_size[i]) ||
        raw_size[i] != buffers[i]->length) {
      output_fail(out, "file-hash");
      goto failed;
    }
  }
  if (!package_inputs_unchanged(out)) {
    output_fail(out, "identity-changed");
    goto failed;
  }
  if (out->package_bound != 0) {
    manifest_length = snprintf(manifest, sizeof manifest,
      "superfriendo-run-manifest-v1\nsemantic_verdict=PASS\nbuild_id=%s\nprofile=%s\n"
      "package_manifest_sha256=%s\nsource_identity_sha256=%s\nrunner_sha256=%s\nlibrary_sha256=%s\n"
      "header_sha256=%s\nsource_commit=%s\nsource_tree_sha256=%s\nsource_worktree=%s\n"
      "package_build_id=%s\npackage_compiler=%s\npackage_target=%s\npackage_cmake_version=%s\n"
      "package_flags_sha256=%s\nfixture_id=%s\nfixture_ledger_sha256=%s\nfixture_content_sha256=%s\n"
      "profile_record_sha256=%s\ng4_record_sha256=%s\nprofile_scoped_claims=none\n"
      "hardware_accuracy=model-not-qualified\nregion=NTSC\ncartridge_mapping=LoROM\n"
      "audio=dsp-model-native-32khz\nipl=clean-room-original\ntime_unit=%s\nrequested_end=%" PRIu64 "\n"
      "seed=%016" PRIx64 "\ncontent_sha256=%s\nrecording_sha256=%s\nexpectation_sha256=%s\n"
      "progress.tsv.bytes=%" PRIu64 "\nprogress.tsv.sha256=%s\nvideo.raw.bytes=%" PRIu64 "\nvideo.raw.sha256=%s\n"
      "audio.s16le.bytes=%" PRIu64 "\naudio.s16le.sha256=%s\nstreams.tsv.bytes=%" PRIu64 "\nstreams.tsv.sha256=%s\n"
      "replay_digest.progress=%s\nreplay_digest.video=%s\nreplay_digest.audio=%s\n",
      SUPERFRIENDO_BUILD_ID, out->profile, out->package.package_manifest_sha256, out->package.source_identity_sha256,
      out->package.runner_sha256, out->package.library_sha256, out->package.header_sha256,
      out->package.source_commit, out->package.source_tree_sha256, out->package.worktree,
      out->package.build_id, out->package.compiler, out->package.target, out->package.cmake_version,
      out->package.flags_sha256, out->package.fixture_id, out->package.fixture_ledger_sha256,
      out->package.fixture_content_sha256, out->profile_sha256, out->owner_record_sha256, out->time_unit,
      out->requested_end, out->seed, out->content_sha256, out->recording_sha256, out->expectation_sha256,
      raw_size[0], raw_hash[0], raw_size[1], raw_hash[1], raw_size[2], raw_hash[2],
      raw_size[3], raw_hash[3], replay_progress, replay_video, replay_audio);
  } else {
    manifest_length = snprintf(manifest, sizeof manifest,
      "superfriendo-unbound-run-manifest-v1\nsemantic_verdict=PASS\nbuild_id=%s\nprofile=%s\n"
      "profile_record_sha256=%s\ng4_record_sha256=%s\nprofile_scoped_claims=none\n"
      "hardware_accuracy=model-not-qualified\nregion=NTSC\ncartridge_mapping=LoROM\n"
      "audio=dsp-model-native-32khz\nipl=clean-room-original\ntime_unit=%s\nrequested_end=%" PRIu64 "\n"
      "seed=%016" PRIx64 "\ncontent_sha256=%s\nrecording_sha256=%s\nexpectation_sha256=%s\n"
      "progress.tsv.bytes=%" PRIu64 "\nprogress.tsv.sha256=%s\nvideo.raw.bytes=%" PRIu64 "\nvideo.raw.sha256=%s\n"
      "audio.s16le.bytes=%" PRIu64 "\naudio.s16le.sha256=%s\nstreams.tsv.bytes=%" PRIu64 "\nstreams.tsv.sha256=%s\n"
      "replay_digest.progress=%s\nreplay_digest.video=%s\nreplay_digest.audio=%s\n",
      SUPERFRIENDO_BUILD_ID, out->profile, out->profile_sha256, out->owner_record_sha256, out->time_unit,
      out->requested_end, out->seed, out->content_sha256, out->recording_sha256, out->expectation_sha256,
      raw_size[0], raw_hash[0], raw_size[1], raw_hash[1], raw_size[2], raw_hash[2],
      raw_size[3], raw_hash[3], replay_progress, replay_video, replay_audio);
  }
  if (manifest_length >= 0 && (size_t)manifest_length < sizeof manifest && out->resumed != 0) {
    int extra = snprintf(manifest + manifest_length, sizeof manifest - (size_t)manifest_length,
                         "resumed_from_snapshot_sha256=%s\nresume_chunk_index=%" PRIu64 "\n"
                         "replay_digest_scope=tail-after-resume\n",
                         out->resume_snapshot_sha256, out->resume_chunk_index);
    manifest_length = extra < 0 ? -1 : manifest_length + extra;
  }
  if (manifest_length < 0 || (size_t)manifest_length >= sizeof manifest) {
    output_fail(out, "manifest-size");
    goto failed;
  }
  if (!output_write_stage(out, 4u, stage_names[4], (const uint8_t *)manifest, (size_t)manifest_length))
    goto failed;
  for (i = 0u; i < 4u; i++) {
    if (!output_rename(out, i, stage_names[i], final_names[i])) goto failed;
  }
  if (!output_rename(out, 4u, stage_names[4], "run.manifest")) goto failed;
  out->stage_created[4] = 0;
  return 1;

failed:
  printf("FAIL-REASON: output.%s\n", out->failure != NULL ? out->failure : "write");
  return 0;
}

typedef struct wram_ctx {
  superfriendo_machine *m;
} wram_ctx;

static int wram_read_cb(void *ctx, uint32_t offset, uint8_t *dst, uint32_t length) {
  return superfriendo_read_wram(((wram_ctx *)ctx)->m, offset, dst, length) == SUPERFRIENDO_OK ? 0 : 1;
}

static int facade_fail(const char *what, superfriendo_status st) {
  printf("FAIL-REASON: facade.%s %s\n", superfriendo_status_name(st), what);
  return 1;
}

/* The one advance-failure path. It reads the first-fault record before destroying the machine
 * (the forced record stands in at the same seam for the test-only self-test), emits the FAULT
 * line and artifacts only for a real fault, and keeps the existing exit code unchanged. */
static int runner_advance_failure(superfriendo_machine *m, output_context *out, superfriendo_status st,
                                  const superfriendo_fault_info *forced) {
  superfriendo_fault_info fi;
  int have = 0;
  memset(&fi, 0, sizeof fi);
  if (forced != NULL) {
    fi = *forced;
    have = 1;
  } else if (m != NULL && superfriendo_read_fault(m, &fi) == SUPERFRIENDO_OK) {
    have = 1;
  }
  if (have != 0 && fi.code != 0u) fault_emit(out, m, &fi);
  (void)superfriendo_destroy(&m);
  return facade_fail("advance", st);
}

static int refuse(const char *id, const char *want) {
  printf("REFUSED: %s\n", id);
  if (want != NULL) {
    if (strcmp(want, id) == 0) return 0;
    printf("FAIL-REASON: refusal.mismatch expected %s\n", want);
    return 1;
  }
  return 2;
}

static int is_l0_recording(const rec_recording *rec) {
  return strcmp(rec->profile, "diag-l0") == 0 && strcmp(rec->time_unit, "tick") == 0;
}

static int is_s0_recording(const rec_recording *rec) {
  return strcmp(rec->profile, "s0-ntsc-lorom") == 0 && strcmp(rec->time_unit, "master-clock") == 0;
}

static int throughput_workload_matches(const rec_recording *rec) {
  return rec != NULL && is_s0_recording(rec) && rec->end == 100000u &&
         rec->seed == UINT64_C(0x0123456789abcdef) && rec->event_count == 1u &&
         rec->events[0].at == 47352u && rec->events[0].port == 0u &&
         rec->events[0].state == UINT32_C(0x0a52);
}

enum {
  AUDIO_MUTATION_NONE = 0,
  AUDIO_MUTATION_MISSING = 1,
  AUDIO_MUTATION_TRUNCATED = 2,
  AUDIO_MUTATION_COUNT = 3,
  AUDIO_MUTATION_CHANNELS = 4,
  AUDIO_MUTATION_FORMAT = 5,
  AUDIO_MUTATION_EXTRA = 6,
  AUDIO_MUTATION_MAX_COUNT = 7,
  AUDIO_MUTATION_ZERO_NULL = 8,
  AUDIO_MUTATION_NONSILENT = 9
};

/* Independent host oracle from phase3-timing.md: epoch 0, 4000/2684659 sample frames per master clock. */
#define S0_ORACLE_SAMPLE_NUMERATOR 4000ull
#define S0_ORACLE_SAMPLE_DENOMINATOR 2684659ull

static int s0_audio_oracle_total(uint64_t master_clock, uint64_t *out) {
  uint64_t whole = master_clock / S0_ORACLE_SAMPLE_DENOMINATOR;
  uint64_t fraction = master_clock % S0_ORACLE_SAMPLE_DENOMINATOR;
  uint64_t total;
  uint64_t fractional_samples;
  if (whole > UINT64_MAX / S0_ORACLE_SAMPLE_NUMERATOR) return 0;
  total = whole * S0_ORACLE_SAMPLE_NUMERATOR;
  fractional_samples = (fraction * S0_ORACLE_SAMPLE_NUMERATOR) / S0_ORACLE_SAMPLE_DENOMINATOR;
  if (total > UINT64_MAX - fractional_samples) return 0;
  *out = total + fractional_samples;
  return 1;
}

#define THROUGHPUT_NANOSECONDS_PER_SECOND UINT64_C(1000000000)

typedef struct replay_metrics {
  uint64_t master_clocks;
  uint64_t frames;
  uint64_t audio_samples;
  uint64_t audio_chunks;
} replay_metrics;

static int throughput_rate_per_second(uint64_t work, uint64_t elapsed_ns, uint64_t *out) {
  uint64_t scaled;
  if (out == NULL || work == 0u || elapsed_ns == 0u ||
      work > UINT64_MAX / THROUGHPUT_NANOSECONDS_PER_SECOND) return 0;
  scaled = work * THROUGHPUT_NANOSECONDS_PER_SECOND;
  *out = scaled / elapsed_ns;
  return 1;
}

static int throughput_elapsed_ns(const struct timespec *start, const struct timespec *end,
                                 uint64_t *out) {
  uint64_t start_seconds;
  uint64_t end_seconds;
  uint64_t seconds;
  uint64_t nanoseconds;
  uint64_t total;
  if (start == NULL || end == NULL || out == NULL ||
      (intmax_t)start->tv_sec < 0 || (intmax_t)end->tv_sec < 0 ||
      start->tv_nsec < 0L || end->tv_nsec < 0L ||
      start->tv_nsec >= (long)THROUGHPUT_NANOSECONDS_PER_SECOND ||
      end->tv_nsec >= (long)THROUGHPUT_NANOSECONDS_PER_SECOND) return 0;
  start_seconds = (uint64_t)start->tv_sec;
  end_seconds = (uint64_t)end->tv_sec;
  if (end_seconds < start_seconds ||
      (end_seconds == start_seconds && end->tv_nsec < start->tv_nsec)) return 0;
  seconds = end_seconds - start_seconds;
  if (end->tv_nsec < start->tv_nsec) {
    if (seconds == 0u) return 0;
    seconds -= 1u;
    nanoseconds = THROUGHPUT_NANOSECONDS_PER_SECOND - (uint64_t)start->tv_nsec +
                  (uint64_t)end->tv_nsec;
  } else {
    nanoseconds = (uint64_t)(end->tv_nsec - start->tv_nsec);
  }
  if (seconds > UINT64_MAX / THROUGHPUT_NANOSECONDS_PER_SECOND) return 0;
  total = seconds * THROUGHPUT_NANOSECONDS_PER_SECOND;
  if (total > UINT64_MAX - nanoseconds) return 0;
  *out = total + nanoseconds;
  return 1;
}

#ifdef SUPERFRIENDO_REPLAY_TESTS
static int throughput_math_selftest(void) {
  struct timespec start;
  struct timespec end;
  rec_recording workload;
  uint64_t elapsed = 0u;
  uint64_t rate = 0u;
  start.tv_sec = (time_t)1;
  start.tv_nsec = 900000000L;
  end.tv_sec = (time_t)2;
  end.tv_nsec = 100000000L;
  if (!throughput_elapsed_ns(&start, &end, &elapsed) || elapsed != 200000000u ||
      !throughput_rate_per_second(20000u, 200000000u, &rate) || rate != 100000u) {
    printf("FAIL-REASON: throughput.selftest-exact-arithmetic\n");
    return 1;
  }
  start.tv_sec = (time_t)4;
  start.tv_nsec = 0L;
  end.tv_sec = (time_t)4;
  end.tv_nsec = 0L;
  if (!throughput_elapsed_ns(&start, &end, &elapsed) || elapsed != 0u ||
      throughput_rate_per_second(100000u, elapsed, &rate)) {
    printf("FAIL-REASON: throughput.selftest-zero-elapsed\n");
    return 1;
  }
  start.tv_sec = (time_t)5;
  start.tv_nsec = 1L;
  end.tv_sec = (time_t)5;
  end.tv_nsec = 0L;
  if (throughput_elapsed_ns(&start, &end, &elapsed)) {
    printf("FAIL-REASON: throughput.selftest-negative-elapsed\n");
    return 1;
  }
  start.tv_sec = (time_t)-1;
  start.tv_nsec = 0L;
  end.tv_sec = (time_t)0;
  end.tv_nsec = 1L;
  if (throughput_elapsed_ns(&start, &end, &elapsed)) {
    printf("FAIL-REASON: throughput.selftest-negative-clock\n");
    return 1;
  }
  start.tv_sec = (time_t)0;
  start.tv_nsec = 0L;
  end.tv_sec = (time_t)INT64_MAX;
  end.tv_nsec = 0L;
  if (throughput_elapsed_ns(&start, &end, &elapsed) ||
      throughput_rate_per_second(UINT64_MAX, 1u, &rate)) {
    printf("FAIL-REASON: throughput.selftest-overflow\n");
    return 1;
  }
  if (!throughput_rate_per_second(1u, 10000000000u, &rate) || rate != 0u) {
    printf("FAIL-REASON: throughput.selftest-fractional-rate\n");
    return 1;
  }
  memset(&workload, 0, sizeof workload);
  strcpy(workload.profile, "s0-ntsc-lorom");
  strcpy(workload.time_unit, "master-clock");
  workload.end = 100000u;
  workload.seed = UINT64_C(0x0123456789abcdef);
  workload.event_count = 1u;
  workload.events[0].at = 47352u;
  workload.events[0].port = 0u;
  workload.events[0].state = UINT32_C(0x0a52);
  if (!throughput_workload_matches(&workload)) {
    printf("FAIL-REASON: throughput.selftest-workload-identity\n");
    return 1;
  }
  workload.events[0].state ^= 1u;
  if (throughput_workload_matches(&workload)) {
    printf("FAIL-REASON: throughput.selftest-workload-mismatch\n");
    return 1;
  }
  printf("throughput-math-selftest: exact, zero, negative, overflow and workload identity controls pass\n");
  return 0;
}
#endif

static int throughput_clock_now(struct timespec *out) {
#if defined(__wasi__)
  (void)out;
  return 0;
#else
  return out != NULL && clock_gettime(CLOCK_MONOTONIC, out) == 0;
#endif
}

static const char *s0_audio_chunk_error(const superfriendo_audio_desc *desc, uint64_t expected_samples,
                                        uint64_t expected_time, const uint8_t *bytes,
                                        uint32_t byte_count, int present, int allow_nonsilent) {
  uint64_t expected_bytes;
  uint32_t i;
  if (present == 0) return "s0.audio-missing";
  if ((uint64_t)desc->samples != expected_samples) return "s0.audio-count";
  if (expected_samples > UINT64_MAX / 4u) return "s0.audio-range";
  expected_bytes = expected_samples * 4u;
  if (expected_bytes > UINT32_MAX) return "s0.audio-range";
  if ((uint64_t)byte_count < expected_bytes) return "s0.audio-truncated";
  if ((uint64_t)byte_count > expected_bytes) return "s0.audio-count";
  if (expected_bytes != 0u && bytes == NULL) return "s0.audio-missing";
  if (desc->rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ || desc->channels != 2u ||
      desc->format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO) return "s0.audio-format";
  if (desc->time_consumed != expected_time) return "s0.audio-time";
  if (allow_nonsilent == 0) {
    for (i = 0u; i < byte_count; i++) {
      if (bytes[i] != 0u) return "s0.audio-nonsilent";
    }
  }
  return NULL;
}

static int s0_video_unavailable(const superfriendo_machine *m, const char *stage) {
  superfriendo_video_desc desc;
  superfriendo_video_desc before;
  uint32_t needed = 0xDEADBEEFu;
  superfriendo_status st;
  memset(&desc, 0xA5, sizeof desc);
  before = desc;
  st = superfriendo_read_video(m, &desc, NULL, 0u, &needed);
  if (st != SUPERFRIENDO_BAD_STATE || needed != 0xDEADBEEFu || memcmp(&desc, &before, sizeof desc) != 0) {
    printf("FAIL-REASON: s0.video-before-frame stage=%s status=%s needed=%u\n", stage,
           superfriendo_status_name(st), (unsigned)needed);
    return 1;
  }
  return 0;
}

static int s0_read_video_checked(const superfriendo_machine *m, superfriendo_video_desc *out_desc, uint8_t **out_buf,
                                 uint32_t *out_needed) {
  superfriendo_video_desc query_desc;
  superfriendo_video_desc query_again;
  superfriendo_video_desc small_desc;
  superfriendo_video_desc small_before;
  superfriendo_video_desc copy_desc;
  superfriendo_video_desc repeat_desc;
  uint8_t *buf;
  uint8_t *repeat;
  uint32_t needed = 0u;
  uint32_t again_needed = 0xDEADBEEFu;
  uint32_t small_needed = 0xDEADBEEFu;
  uint32_t copy_needed = 0u;
  uint32_t repeat_needed = 0u;
  uint32_t i;
  superfriendo_status st;

  st = superfriendo_read_video(m, &query_desc, NULL, 0u, &needed);
  if (st != SUPERFRIENDO_OK) return facade_fail("read_video size", st);
  if (query_desc.width != 256u || query_desc.height != 224u || query_desc.stride != 512u ||
      query_desc.format != SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE || query_desc.field != SUPERFRIENDO_VIDEO_FIELD_NONINTERLACED ||
      query_desc.region != SUPERFRIENDO_VIDEO_REGION_NTSC || query_desc.time_consumed == 0u ||
      needed != query_desc.stride * query_desc.height) {
    printf("FAIL-REASON: s0.video-descriptor inconsistent metadata or size\n");
    return 1;
  }
  st = superfriendo_read_video(m, &query_again, NULL, 0u, &again_needed);
  if (st != SUPERFRIENDO_OK || again_needed != needed || memcmp(&query_desc, &query_again, sizeof query_desc) != 0) {
    printf("FAIL-REASON: s0.video-size-query not idempotent status=%s needed=%u expected=%u\n",
           superfriendo_status_name(st), (unsigned)again_needed, (unsigned)needed);
    return 1;
  }

  buf = (uint8_t *)malloc(needed);
  if (buf == NULL) {
    printf("FAIL-REASON: consumer.oom\n");
    return 1;
  }
  memset(buf, 0xA5, needed);
  memset(&small_desc, 0x5A, sizeof small_desc);
  small_before = small_desc;
  st = superfriendo_read_video(m, &small_desc, buf, needed - 1u, &small_needed);
  if (st != SUPERFRIENDO_BUFFER_TOO_SMALL || small_needed != needed ||
      memcmp(&small_desc, &small_before, sizeof small_desc) != 0) {
    free(buf);
    printf("FAIL-REASON: s0.video-undersized status=%s needed=%u expected=%u\n", superfriendo_status_name(st),
           (unsigned)small_needed, (unsigned)needed);
    return 1;
  }
  for (i = 0u; i < needed; i++) {
    if (buf[i] != 0xA5u) {
      free(buf);
      printf("FAIL-REASON: s0.video-undersized modified caller buffer byte=%u\n", (unsigned)i);
      return 1;
    }
  }
  memset(&copy_desc, 0xC3, sizeof copy_desc);
  st = superfriendo_read_video(m, &copy_desc, buf, needed, &copy_needed);
  if (st != SUPERFRIENDO_OK || copy_needed != needed || memcmp(&query_desc, &copy_desc, sizeof query_desc) != 0) {
    free(buf);
    printf("FAIL-REASON: s0.video-copy status=%s needed=%u expected=%u\n", superfriendo_status_name(st),
           (unsigned)copy_needed, (unsigned)needed);
    return 1;
  }
  repeat = (uint8_t *)malloc(needed);
  if (repeat == NULL) {
    free(buf);
    printf("FAIL-REASON: consumer.oom\n");
    return 1;
  }
  st = superfriendo_read_video(m, &repeat_desc, repeat, needed, &repeat_needed);
  if (st != SUPERFRIENDO_OK || repeat_needed != needed || memcmp(&copy_desc, &repeat_desc, sizeof copy_desc) != 0 ||
      memcmp(buf, repeat, needed) != 0) {
    free(repeat);
    free(buf);
    printf("FAIL-REASON: s0.video-repeat-read not idempotent status=%s\n", superfriendo_status_name(st));
    return 1;
  }
  free(repeat);
  *out_desc = copy_desc;
  *out_buf = buf;
  *out_needed = needed;
  return 0;
}

static int usage(void) {
  fprintf(stderr,
          "usage: superfriendo-run|superfriendo-replay --content PATH --recording PATH [--profile ID] [--expect PATH]\n"
          "                       [--expect-refusal ID] [--vectors PATH] [--allow-nonsilent-audio]\n"
          "                       [--audio-stats]\n"
          "                       [--parse-only --recording PATH]\n"
          "                       [--output-dir DIR --profile-record PATH [--package-manifest PATH] [--audio-only]]\n"
          "                       [--measure-throughput --package-manifest PATH]\n"
          "                       [--snapshot-at N|end --snapshot-out FILE]... [--resume FILE]\n"
          "                       [--trace FILE [--trace-cap N] [--trace-hash-every K]] (S0 only, trace-only mode)\n"
          "       superfriendo-run|superfriendo-replay [--vectors PATH] --sha256-selftest-only\n");
  return 2;
}

/* Prove the SHA-256 helper against the independent vectors before any digest is trusted (D-20). */
static int sha256_startup_selftest(const char *vectors, int announce) {
  unsigned bad_line = 0u;
  unsigned checked = 0u;
  int rc = sha256_selftest(vectors, &bad_line, &checked);
  if (rc == 0) {
    if (announce) printf("sha256-selftest: %u vectors ok\n", checked);
    return 0;
  }
  if (rc == 1) {
    printf("FAIL-REASON: sha256.vector line %u of %s does not match\n", bad_line, vectors);
    return 1;
  }
  fprintf(stderr, "cannot use vectors file %s (unreadable, empty or malformed at line %u)\n", vectors, bad_line);
  return 2;
}

/* ---- snapshot capture and resume (S0 only; docs/runner.md "Snapshot capture and resume") ---- */
#define SNAP_MAX_REQUESTS 4u
#define SNAP_SIDECAR_MAX 4096u
#define SNAP_SIDECAR_FORMAT "superfriendo-snapshot-sidecar-v1"
#define SNAP_QUEUE_MAX 16u /* unapplied events the machine queue holds */
/* Byte offset, in a snapshot file, of the serialized `snes_input_count` word (64-byte header + payload offset 131364 =
 * SNAP_O_snes_input_count of c/core/snap.inc). The resume cursor is cross-checked against it (W1 of the Phase 11 verification);
 * checks/snapshot-roundtrip.sh pins this number to the macro in its preflight. */
#define SNAP_FILE_INPUT_COUNT_AT 131428u

typedef struct snap_request {
  uint64_t at;      /* chunk number, 1-based; ignored when is_end */
  int is_end;       /* the word `end`: after the last chunk */
  int done;
  const char *path; /* FILE; the sidecar is FILE.sidecar */
} snap_request;

typedef struct snap_options {
  snap_request req[SNAP_MAX_REQUESTS];
  unsigned count;
  const char *resume_path;
  char content_sha256[65];
  char recording_sha256[65];
} snap_options;

typedef struct snap_resume { /* the parsed sidecar plus the snapshot bytes it describes */
  char snapshot_sha256[65];
  char content_sha256[65];
  char recording_sha256[65];
  char profile[33];
  uint64_t chunk_index;
  uint64_t next_event;
  uint64_t audio_boundary_clock;
  uint8_t *bytes;
  size_t size;
} snap_resume;

static int snap_hex64(const char *s, size_t n) {
  size_t i;
  if (n != 64u) return 0;
  for (i = 0u; i < n; i++) {
    if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return 0;
  }
  return 1;
}

static int snap_decimal(const char *s, size_t n, uint64_t *out) {
  uint64_t v = 0u;
  size_t i;
  if (n == 0u || n > 20u || (n > 1u && s[0] == '0')) return 0;
  for (i = 0u; i < n; i++) {
    uint64_t d;
    if (s[i] < '0' || s[i] > '9') return 0;
    d = (uint64_t)(s[i] - '0');
    if (v > (UINT64_MAX - d) / 10u) return 0;
    v = v * 10u + d;
  }
  *out = v;
  return 1;
}

/* One line `KEY=VALUE\n` at *pos with exactly the expected key; returns the value span or 0. */
static int snap_line(const uint8_t *bytes, size_t n, size_t *pos, const char *key, const char **value,
                     size_t *value_length) {
  size_t start = *pos;
  size_t key_length = strlen(key);
  size_t end = start;
  while (end < n && bytes[end] != '\n') end++;
  if (end >= n) return 0; /* a final newline is required */
  if (end - start < key_length + 1u || memcmp(bytes + start, key, key_length) != 0 ||
      bytes[start + key_length] != '=') return 0;
  *value = (const char *)bytes + start + key_length + 1u;
  *value_length = end - start - key_length - 1u;
  *pos = end + 1u;
  return 1;
}

/* Strict sidecar parse: the format id, then the seven keys in order, nothing else. */
static int snap_parse_sidecar(const uint8_t *bytes, size_t n, snap_resume *out) {
  size_t pos = 0u;
  const char *v;
  size_t vl;
  static const char format_line[] = SNAP_SIDECAR_FORMAT "\n";
  if (n < sizeof format_line - 1u || memcmp(bytes, format_line, sizeof format_line - 1u) != 0) return 0;
  pos = sizeof format_line - 1u;
  if (!snap_line(bytes, n, &pos, "snapshot_sha256", &v, &vl) || !snap_hex64(v, vl)) return 0;
  memcpy(out->snapshot_sha256, v, 64u);
  out->snapshot_sha256[64] = '\0';
  if (!snap_line(bytes, n, &pos, "content_sha256", &v, &vl) || !snap_hex64(v, vl)) return 0;
  memcpy(out->content_sha256, v, 64u);
  out->content_sha256[64] = '\0';
  if (!snap_line(bytes, n, &pos, "recording_sha256", &v, &vl) || !snap_hex64(v, vl)) return 0;
  memcpy(out->recording_sha256, v, 64u);
  out->recording_sha256[64] = '\0';
  if (!snap_line(bytes, n, &pos, "profile", &v, &vl) || vl == 0u || vl >= sizeof out->profile) return 0;
  memcpy(out->profile, v, vl);
  out->profile[vl] = '\0';
  if (!snap_line(bytes, n, &pos, "chunk_index", &v, &vl) || !snap_decimal(v, vl, &out->chunk_index) ||
      out->chunk_index == 0u) return 0;
  if (!snap_line(bytes, n, &pos, "next_event", &v, &vl) || !snap_decimal(v, vl, &out->next_event)) return 0;
  if (!snap_line(bytes, n, &pos, "audio_boundary_clock", &v, &vl) ||
      !snap_decimal(v, vl, &out->audio_boundary_clock)) return 0;
  return pos == n;
}

/* Write DATA to PATH through PATH.stage and a rename (the output_context pattern). */
static int snap_write_file(const char *path, const uint8_t *data, size_t length) {
  char stage[PATH_MAX + 8];
  FILE *fp;
  int ok;
  if (strlen(path) + 7u >= sizeof stage) return 0;
  strcpy(stage, path);
  strcat(stage, ".stage");
  fp = fopen(stage, "wb");
  if (fp == NULL) return 0;
  ok = fwrite(data, 1u, length, fp) == length;
  ok = fflush(fp) == 0 && ok;
  ok = fclose(fp) == 0 && ok;
  if (ok) ok = rename(stage, path) == 0;
  if (!ok) (void)remove(stage);
  return ok;
}

static int snap_exists(const char *path) {
  FILE *fp = fopen(path, "rb");
  if (fp == NULL) return 0;
  fclose(fp);
  return 1;
}

/* Capture at a chunk boundary: the snapshot file first, then the sidecar that completes it. */
static int snap_capture(const superfriendo_machine *m, const snap_options *opt, const snap_request *req,
                        uint64_t chunk_index, uint32_t next_event, uint64_t audio_boundary_clock) {
  uint8_t *buf;
  uint32_t needed = 0u;
  char hash[65];
  char sidecar[1024];
  char sidecar_path[PATH_MAX + 16];
  int len;
  superfriendo_status st;
  if (strlen(req->path) + 9u >= sizeof sidecar_path) {
    printf("FAIL-REASON: snapshot.write path too long\n");
    return 1;
  }
  buf = (uint8_t *)malloc(SUPERFRIENDO_S0_SNAPSHOT_BYTES);
  if (buf == NULL) {
    printf("FAIL-REASON: consumer.oom\n");
    return 1;
  }
  st = superfriendo_snapshot(m, buf, SUPERFRIENDO_S0_SNAPSHOT_BYTES, &needed);
  if (st != SUPERFRIENDO_OK || needed != SUPERFRIENDO_S0_SNAPSHOT_BYTES) {
    free(buf);
    printf("FAIL-REASON: snapshot.write status=%s needed=%u\n", superfriendo_status_name(st), (unsigned)needed);
    return 1;
  }
  hash_hex(buf, SUPERFRIENDO_S0_SNAPSHOT_BYTES, hash);
  len = snprintf(sidecar, sizeof sidecar,
                 SNAP_SIDECAR_FORMAT "\nsnapshot_sha256=%s\ncontent_sha256=%s\nrecording_sha256=%s\n"
                 "profile=s0-ntsc-lorom\nchunk_index=%" PRIu64 "\nnext_event=%u\naudio_boundary_clock=%" PRIu64 "\n",
                 hash, opt->content_sha256, opt->recording_sha256, chunk_index, (unsigned)next_event,
                 audio_boundary_clock);
  strcpy(sidecar_path, req->path);
  strcat(sidecar_path, ".sidecar");
  if (len < 0 || (size_t)len >= sizeof sidecar || !snap_write_file(req->path, buf, SUPERFRIENDO_S0_SNAPSHOT_BYTES) ||
      !snap_write_file(sidecar_path, (const uint8_t *)sidecar, (size_t)len)) {
    free(buf);
    printf("FAIL-REASON: snapshot.write could not write %s\n", req->path);
    return 1;
  }
  free(buf);
  return 0;
}

/* Capture every pending numbered request that names this chunk. */
static int snap_hook(const superfriendo_machine *m, snap_options *opt, uint64_t chunk_index, uint32_t next_event,
                     uint64_t audio_boundary_clock) {
  unsigned i;
  if (opt == NULL) return 0;
  for (i = 0u; i < opt->count; i++) {
    snap_request *r = &opt->req[i];
    if (r->done == 0 && r->is_end == 0 && r->at == chunk_index) {
      if (snap_capture(m, opt, r, chunk_index, next_event, audio_boundary_clock) != 0) return 1;
      r->done = 1;
    }
  }
  return 0;
}

static int run(const rec_recording *rec, const uint8_t *content, uint32_t content_size, expect *ex,
               int judge, int audio_mutation, int allow_nonsilent_audio, output_context *output,
               audio_stats_accumulator *audio_stats, int measure_throughput, replay_metrics *metrics,
               uint64_t *elapsed_ns, char replay_digests[3][65], snap_options *snap,
               const snap_resume *resume) {
  counting cnt = {0u, 0u, 0u, -1};
  superfriendo_allocator alloc;
  superfriendo_machine *m = NULL;
  const char *refusal = NULL;
  superfriendo_status st;
  superfriendo_progress p;
  uint8_t guest_report[SUPERFRIENDO_S0_REPORT_BYTES];
  uint32_t guest_report_needed = 0u;
  uint64_t t;
  int s0 = is_s0_recording(rec);
  uint32_t next_event = 0u;
  uint64_t video_frames = 0u;
  uint64_t audio_chunks = 0u;
  uint64_t audio_samples = 0u;
  uint64_t audio_bytes = 0u;
  uint64_t audio_boundary_clock = 0u;
  uint64_t audio_boundary_samples = 0u;
  uint64_t audio_observed_boundary_samples = 0u;
  uint64_t prev_frames = 0u;
  int audio_mutation_applied = 0;
  unsigned assertion_failures = 0u;
  struct timespec throughput_start;
  struct timespec throughput_end;
  sha256_ctx dig_progress, dig_video, dig_audio;

  if (measure_throughput != 0 &&
      (metrics == NULL || elapsed_ns == NULL || !throughput_clock_now(&throughput_start))) {
    printf("REFUSED: throughput.clock-unavailable\n");
    return 2;
  }

  digest_begin(&dig_progress, DOMAIN_PROGRESS, sizeof DOMAIN_PROGRESS);
  digest_begin(&dig_video, DOMAIN_VIDEO, sizeof DOMAIN_VIDEO);
  digest_begin(&dig_audio, DOMAIN_AUDIO, sizeof DOMAIN_AUDIO);
  memset(&p, 0, sizeof p);
  cnt.fill = g_alloc_fill;
  alloc.ctx = &cnt;
  alloc.alloc = count_alloc;
  alloc.free = count_free;

  st = superfriendo_create(rec->profile, &alloc, &m, &refusal);
  if (st != SUPERFRIENDO_OK) {
    if (st == SUPERFRIENDO_UNSUPPORTED) return facade_fail("create refused", st);
    return facade_fail("create", st);
  }
  st = superfriendo_load(m, content, content_size, rec->seed, &refusal);
  if (st != SUPERFRIENDO_OK) {
    printf("content refused: %s\n", refusal != NULL ? refusal : "?");
    (void)superfriendo_destroy(&m);
    return facade_fail("load", st);
  }

  if (resume != NULL) {
    /* Restore, then seed p and every accumulator from the restore output and the sidecar (docs/runner.md). */
    superfriendo_progress restored;
    const char *restore_refusal = NULL;
    uint64_t boundary_samples = 0u;
    memset(&restored, 0, sizeof restored);
    st = superfriendo_restore(m, resume->bytes, (uint32_t)resume->size, &restore_refusal, &restored);
    if (st != SUPERFRIENDO_OK) {
      printf("REFUSED: %s\n", restore_refusal != NULL ? restore_refusal : "snapshot.restore");
      (void)superfriendo_destroy(&m);
      return 2;
    }
    /* The cursor is derived, not trusted: every event handed to the machine is either applied or still queued, so the exact value is
     * events_applied plus the snapshot's own queued count; a lowered sidecar value would queue an event twice and change the tail. */
    if (resume->size < (size_t)SNAP_FILE_INPUT_COUNT_AT + 4u ||
        resume->next_event != restored.events_applied + (uint64_t)(resume->bytes[SNAP_FILE_INPUT_COUNT_AT] |
                                                                  ((uint32_t)resume->bytes[SNAP_FILE_INPUT_COUNT_AT + 1u] << 8) |
                                                                  ((uint32_t)resume->bytes[SNAP_FILE_INPUT_COUNT_AT + 2u] << 16) |
                                                                  ((uint32_t)resume->bytes[SNAP_FILE_INPUT_COUNT_AT + 3u] << 24)) ||
        resume->next_event > rec->event_count || resume->next_event > UINT32_MAX ||
        resume->next_event < restored.events_applied ||
        resume->next_event - restored.events_applied > SNAP_QUEUE_MAX ||
        (resume->next_event > 0u && rec->events[resume->next_event - 1u].at >
                                        restored.ticks + (uint64_t)S0_ADVANCE_CHUNK + (uint64_t)S0_INPUT_LOOKAHEAD)) {
      printf("REFUSED: resume.accumulator next_event\n");
      (void)superfriendo_destroy(&m);
      return 2;
    }
    if ((restored.frames == 0u && resume->audio_boundary_clock != 0u) ||
        resume->audio_boundary_clock > restored.ticks ||
        s0_audio_oracle_total(resume->audio_boundary_clock, &boundary_samples) == 0 ||
        restored.audio_samples_total > UINT64_MAX / 4u) {
      printf("REFUSED: resume.accumulator audio_boundary_clock\n");
      (void)superfriendo_destroy(&m);
      return 2;
    }
    p = restored;
    next_event = (uint32_t)resume->next_event;
    prev_frames = restored.frames;
    video_frames = restored.frames;
    audio_chunks = resume->chunk_index;
    audio_samples = restored.audio_samples_total;
    audio_bytes = restored.audio_samples_total * 4u;
    audio_boundary_clock = resume->audio_boundary_clock;
    audio_boundary_samples = boundary_samples;
    audio_observed_boundary_samples = boundary_samples;
    expect_seed_resumed(ex, video_frames, audio_chunks, audio_samples);
    if (snap_hook(m, snap, audio_chunks, next_event, audio_boundary_clock) != 0) {
      (void)superfriendo_destroy(&m);
      return 1;
    }
  } else if (s0 != 0 && s0_video_unavailable(m, "before-first-advance") != 0) {
    (void)superfriendo_destroy(&m);
    return 1;
  }

  t = 0u;
  while (s0 ? p.ticks < rec->end : t < rec->end) {
    uint64_t current = s0 ? p.ticks : t;
    uint64_t remaining = rec->end - current;
    uint64_t chunk = s0 ? (uint64_t)S0_ADVANCE_CHUNK : (uint64_t)STEP_UNITS;
    uint64_t units = remaining < chunk ? remaining : chunk;
    uint64_t requested_target = current + units;
    uint64_t queue_until = requested_target + (s0 ? (uint64_t)S0_INPUT_LOOKAHEAD : 0u);
    uint64_t expected_audio_start = 0u;
    uint64_t expected_audio_end = 0u;
    uint64_t expected_audio_chunk = 0u;
    uint64_t expected_audio_bytes = 0u;
    uint64_t next_audio_boundary_clock = audio_boundary_clock;
    uint64_t next_audio_boundary_samples = audio_boundary_samples;
    superfriendo_video_desc vd;
    superfriendo_audio_desc ad;
    uint32_t needed = 0u;
    uint32_t copy_needed = 0u;
    uint32_t observed_bytes = 0u;
    uint8_t *buf;
    int completed_frame = 0;
    int audio_present = 1;

    while (next_event < rec->event_count &&
           (s0 ? rec->events[next_event].at <= queue_until : rec->events[next_event].at < t + units)) {
      if (s0 != 0 && rec->events[next_event].at < current) {
        printf("FAIL-REASON: s0.recording-late-input at=%" PRIu64 " current=%" PRIu64 "\n",
               rec->events[next_event].at, current);
        (void)superfriendo_destroy(&m);
        return 1;
      }
      st = superfriendo_set_input(m, rec->events[next_event].port, rec->events[next_event].state,
                         rec->events[next_event].at);
      if (st != SUPERFRIENDO_OK) {
        (void)superfriendo_destroy(&m);
        return facade_fail("set_input", st);
      }
      next_event += 1u;
    }
    st = superfriendo_advance(m, units, &p);
    if (st != SUPERFRIENDO_OK) return runner_advance_failure(m, output, st, NULL);
    if (s0 != 0 &&
        (p.ticks < current || p.ticks - current != p.time_consumed || p.frames < prev_frames ||
         p.frames - prev_frames > 1u || p.ticks > requested_target + (uint64_t)S0_INPUT_LOOKAHEAD)) {
      printf("FAIL-REASON: s0.progress-contract current=%" PRIu64 " requested=%" PRIu64
             " actual=%" PRIu64 " previous_frames=%" PRIu64 " frames=%" PRIu64 " delta=%" PRIu64 "\n",
             current, requested_target, p.ticks, prev_frames, p.frames, p.time_consumed);
      (void)superfriendo_destroy(&m);
      return 1;
    }
    if (output != NULL && output->enabled != 0 && !output_record_progress(output, &p, audio_chunks)) {
      (void)superfriendo_destroy(&m);
      return 1;
    }
    completed_frame = p.frames != prev_frames;
    if (s0 != 0) {
      if (s0_audio_oracle_total(current, &expected_audio_start) == 0 ||
          s0_audio_oracle_total(p.ticks, &expected_audio_end) == 0 || expected_audio_end < expected_audio_start) {
        printf("FAIL-REASON: s0.audio-range current=%" PRIu64 " actual=%" PRIu64 "\n", current, p.ticks);
        (void)superfriendo_destroy(&m);
        return 1;
      }
      expected_audio_chunk = expected_audio_end - expected_audio_start;
      if (p.audio_samples_total != expected_audio_end) {
        printf("FAIL-REASON: s0.audio-count ticks=%" PRIu64 " got=%" PRIu64 " expected=%" PRIu64 "\n",
               p.ticks, p.audio_samples_total, expected_audio_end);
        (void)superfriendo_destroy(&m);
        return 1;
      }
      if (expected_audio_chunk > UINT32_MAX / 4u) {
        printf("FAIL-REASON: s0.audio-range chunk-samples=%" PRIu64 "\n", expected_audio_chunk);
        (void)superfriendo_destroy(&m);
        return 1;
      }
      expected_audio_bytes = expected_audio_chunk * 4u;
    }
    sha256_update_u64le(&dig_progress, p.ticks);
    sha256_update_u64le(&dig_progress, p.frames);
    sha256_update_u64le(&dig_progress, p.events_applied);
    sha256_update_u64le(&dig_progress, p.latch_xor);
    sha256_update_u64le(&dig_progress, p.scratch_lo);
    sha256_update_u64le(&dig_progress, p.scratch_hi);
    sha256_update_u64le(&dig_progress, p.audio_samples_total);
    sha256_update_u64le(&dig_progress, p.time_consumed);

    if (p.frames != prev_frames) { /* the last advance completed exactly one frame */
      if (s0 != 0) {
        if (s0_read_video_checked(m, &vd, &buf, &needed) != 0) {
          (void)superfriendo_destroy(&m);
          return 1;
        }
        if (vd.time_consumed > UINT64_MAX - audio_boundary_clock) {
          printf("FAIL-REASON: s0.audio-range frame-boundary overflow\n");
          free(buf);
          (void)superfriendo_destroy(&m);
          return 1;
        }
        next_audio_boundary_clock = audio_boundary_clock + vd.time_consumed;
        if (next_audio_boundary_clock < current || next_audio_boundary_clock > p.ticks ||
            s0_audio_oracle_total(next_audio_boundary_clock, &next_audio_boundary_samples) == 0 ||
            next_audio_boundary_samples < audio_boundary_samples) {
          printf("FAIL-REASON: s0.audio-frame-time boundary=%" PRIu64 " current=%" PRIu64
                 " progress=%" PRIu64 "\n", next_audio_boundary_clock, current, p.ticks);
          free(buf);
          (void)superfriendo_destroy(&m);
          return 1;
        }
      } else {
        st = superfriendo_read_video(m, &vd, NULL, 0u, &needed);
        if (st != SUPERFRIENDO_OK) {
          (void)superfriendo_destroy(&m);
          return facade_fail("read_video size", st);
        }
        buf = (uint8_t *)malloc(needed > 0u ? needed : 1u);
        if (buf == NULL) {
          (void)superfriendo_destroy(&m);
          printf("FAIL-REASON: consumer.oom\n");
          return 1;
        }
        st = superfriendo_read_video(m, &vd, buf, needed, &needed);
        if (st != SUPERFRIENDO_OK) {
          free(buf);
          (void)superfriendo_destroy(&m);
          return facade_fail("read_video copy", st);
        }
      }
      sha256_update_u32le(&dig_video, vd.width);
      sha256_update_u32le(&dig_video, vd.height);
      sha256_update_u32le(&dig_video, vd.format);
      sha256_update_u32le(&dig_video, vd.stride);
      sha256_update_u32le(&dig_video, vd.field);
      sha256_update_u32le(&dig_video, vd.region);
      sha256_update_u64le(&dig_video, vd.time_consumed);
      sha256_update(&dig_video, buf, needed);
      expect_video_frame(ex, video_frames, &vd, buf, needed);
      if (output != NULL && output->enabled != 0 && output->audio_only == 0 &&
          !output_record_video(output, &p, video_frames, &vd, buf, needed)) {
        free(buf);
        (void)superfriendo_destroy(&m);
        return 1;
      }
      if (s0 != 0) {
        if (measure_throughput == 0) {
          printf("video.frame.%" PRIu64 " width=%u height=%u stride=%u format=%u field=%u region=%u"
                 " time_consumed=%" PRIu64 " bytes=%u\n",
                 video_frames, (unsigned)vd.width, (unsigned)vd.height, (unsigned)vd.stride,
                 (unsigned)vd.format, (unsigned)vd.field, (unsigned)vd.region, vd.time_consumed,
                 (unsigned)needed);
        }
      }
      free(buf);
      video_frames += 1u;
      prev_frames = p.frames;
    } else if (s0 != 0 && s0_video_unavailable(m, "advance-without-frame") != 0) {
      (void)superfriendo_destroy(&m);
      return 1;
    }

    {
      superfriendo_audio_desc query_desc;
      uint32_t query_needed = 0u;
      int inject = s0 != 0 && audio_mutation != AUDIO_MUTATION_NONE && audio_mutation_applied == 0 &&
                   (audio_mutation == AUDIO_MUTATION_ZERO_NULL ? expected_audio_chunk == 0u :
                                                                  expected_audio_chunk != 0u);
      const char *audio_error;
      const uint8_t *audio_data;
      st = superfriendo_read_audio(m, &ad, NULL, 0u, &query_needed);
      if (st != SUPERFRIENDO_OK) {
        (void)superfriendo_destroy(&m);
        return facade_fail("read_audio size", st);
      }
      query_desc = ad;
      if (s0 != 0 && query_needed != expected_audio_bytes) {
        printf("FAIL-REASON: %s\n", (uint64_t)query_needed < expected_audio_bytes ?
               "s0.audio-truncated" : "s0.audio-count");
        printf("audio-detail size-query got=%u expected=%" PRIu64 "\n", (unsigned)query_needed,
               expected_audio_bytes);
        (void)superfriendo_destroy(&m);
        return 1;
      }
      buf = (uint8_t *)malloc(query_needed > 0u ? query_needed : 1u);
      if (buf == NULL) {
        (void)superfriendo_destroy(&m);
        printf("FAIL-REASON: consumer.oom\n");
        return 1;
      }
      memset(buf, 0xA5, query_needed > 0u ? query_needed : 1u);
      copy_needed = query_needed;
      if (inject != 0 && audio_mutation == AUDIO_MUTATION_MISSING) {
        audio_present = 0;
        observed_bytes = 0u;
        audio_mutation_applied = 1;
      } else if (inject != 0 && audio_mutation == AUDIO_MUTATION_TRUNCATED && query_needed > 0u) {
        uint32_t i;
        superfriendo_audio_desc before = ad;
        uint32_t small_needed = 0xDEADBEEFu;
        st = superfriendo_read_audio(m, &ad, buf, query_needed - 1u, &small_needed);
        if (st != SUPERFRIENDO_BUFFER_TOO_SMALL || small_needed != query_needed ||
            memcmp(&ad, &before, sizeof ad) != 0) {
          free(buf);
          (void)superfriendo_destroy(&m);
          printf("FAIL-REASON: s0.audio-control truncated buffer refusal contract failed\n");
          return 1;
        }
        for (i = 0u; i < query_needed; i++) {
          if (buf[i] != 0xA5u) {
            free(buf);
            (void)superfriendo_destroy(&m);
            printf("FAIL-REASON: s0.audio-control undersized read touched output bytes\n");
            return 1;
          }
        }
        observed_bytes = query_needed - 1u;
        audio_mutation_applied = 1;
      } else {
        st = superfriendo_read_audio(m, &ad, buf, query_needed, &copy_needed);
        if (st != SUPERFRIENDO_OK) {
          free(buf);
          (void)superfriendo_destroy(&m);
          if (s0 != 0 && st == SUPERFRIENDO_BUFFER_TOO_SMALL) {
            printf("FAIL-REASON: s0.audio-truncated\n");
            return 1;
          }
          return facade_fail("read_audio copy", st);
        }
        if (s0 != 0 && memcmp(&ad, &query_desc, sizeof ad) != 0) {
          free(buf);
          (void)superfriendo_destroy(&m);
          printf("FAIL-REASON: s0.audio-count descriptor changed between query and copy\n");
          return 1;
        }
        observed_bytes = copy_needed;
        if (inject != 0 && audio_mutation == AUDIO_MUTATION_COUNT) {
          ad.samples += 1u;
          audio_mutation_applied = 1;
        }
        if (inject != 0 && audio_mutation == AUDIO_MUTATION_NONSILENT && observed_bytes > 0u &&
            buf != NULL) {
          buf[0] = 1u; /* force one non-zero sample byte so the S0 silence gate refuses */
          audio_mutation_applied = 1;
        }
      }
      if (s0 != 0) {
        audio_error = s0_audio_chunk_error(&ad, expected_audio_chunk, p.time_consumed,
                                           buf, observed_bytes, audio_present, allow_nonsilent_audio);
        if (audio_error != NULL) {
          printf("FAIL-REASON: %s\n", audio_error);
          printf("audio-detail chunk=%" PRIu64 " samples=%u expected-samples=%" PRIu64
                 " bytes=%u expected-bytes=%" PRIu64 " time=%" PRIu64 " expected-time=%" PRIu64 "\n",
                 audio_chunks, (unsigned)ad.samples, expected_audio_chunk, (unsigned)observed_bytes,
                 expected_audio_bytes, ad.time_consumed, p.time_consumed);
          free(buf);
          (void)superfriendo_destroy(&m);
          return 1;
        }
      }
      audio_data = buf;
      if (s0 == 0 && audio_mutation != AUDIO_MUTATION_NONE && audio_mutation_applied == 0) {
        switch (audio_mutation) {
          case AUDIO_MUTATION_MISSING:
            audio_data = NULL;
            observed_bytes = 0u;
            break;
          case AUDIO_MUTATION_TRUNCATED:
            if (copy_needed < 4u) {
              free(buf);
              (void)superfriendo_destroy(&m);
              printf("FAIL-REASON: l0.audio-control cannot truncate an empty chunk\n");
              return 1;
            }
            observed_bytes = copy_needed - 4u;
            break;
          case AUDIO_MUTATION_COUNT:
            ad.samples += 1u;
            break;
          case AUDIO_MUTATION_CHANNELS:
            ad.channels = 1u;
            break;
          case AUDIO_MUTATION_FORMAT:
            ad.format = 0u;
            break;
          case AUDIO_MUTATION_EXTRA:
            if (ad.samples == 0u) {
              free(buf);
              (void)superfriendo_destroy(&m);
              printf("FAIL-REASON: l0.audio-control cannot add payload to an empty chunk\n");
              return 1;
            }
            ad.samples -= 1u;
            break;
          case AUDIO_MUTATION_MAX_COUNT:
            ad.samples = UINT32_MAX;
            break;
          case AUDIO_MUTATION_ZERO_NULL:
          case AUDIO_MUTATION_NONE:
            break;
        }
        audio_mutation_applied = 1;
      }
      if (s0 != 0 && inject != 0 && audio_mutation == AUDIO_MUTATION_ZERO_NULL) {
        audio_data = NULL;
        audio_mutation_applied = 1;
      }
      if (s0 != 0 && inject != 0 && audio_mutation == AUDIO_MUTATION_ZERO_NULL &&
          (audio_mutation_applied == 0 || audio_data != NULL || observed_bytes != 0u || ad.samples != 0u)) {
        free(buf);
        (void)superfriendo_destroy(&m);
        printf("FAIL-REASON: s0.audio-control zero-null mutation was not applied to a valid empty chunk\n");
        return 1;
      }
      if (audio_samples > UINT64_MAX - ad.samples || audio_bytes > UINT64_MAX - observed_bytes) {
        free(buf);
        (void)superfriendo_destroy(&m);
        printf("FAIL-REASON: %s.audio-range aggregate overflow\n", s0 != 0 ? "s0" : "l0");
        return 1;
      }
      audio_error = expect_audio_chunk(ex, audio_chunks, &ad, audio_data, observed_bytes);
      if (audio_error != NULL) {
        printf("FAIL-REASON: %s.%s\n", s0 != 0 ? "s0" : "l0", audio_error);
        printf("audio-detail chunk=%" PRIu64 " samples=%u channels=%u format=%u bytes=%u\n",
               audio_chunks, (unsigned)ad.samples, (unsigned)ad.channels, (unsigned)ad.format,
               (unsigned)observed_bytes);
        free(buf);
        (void)superfriendo_destroy(&m);
        return 1;
      }
#ifdef SUPERFRIENDO_REPLAY_TESTS
      if (g_test_zero_length_audio != 0 && audio_chunks == 0u) {
        if (test_zero_length_audio_append(&p, &ad) == 0) {
          free(buf);
          (void)superfriendo_destroy(&m);
          printf("FAIL-REASON: output.zero-length audio append probe failed\n");
          return 1;
        }
        printf("OUTPUT-TEST zero-length audio append accepted bytes=0 samples=0 data=NULL\n");
      }
#endif
      if (audio_stats != NULL) {
        const char *stats_reason = audio_stats_update(audio_stats, buf, observed_bytes);
        if (stats_reason != NULL) {
          free(buf);
          (void)superfriendo_destroy(&m);
          printf("FAIL-REASON: %s\n", stats_reason);
          return 1;
        }
      }
      if (output != NULL && output->enabled != 0 &&
          !output_record_audio(output, &p, audio_chunks, &ad, audio_data, observed_bytes)) {
        free(buf);
        (void)superfriendo_destroy(&m);
        return 1;
      }
      if (s0 != 0 && inject != 0 && audio_mutation == AUDIO_MUTATION_ZERO_NULL) {
        printf("AUDIO-OBSERVED zero-null data=NULL bytes=0 samples=0 accepted=1\n");
      }
      sha256_update_u32le(&dig_audio, ad.rate);
      sha256_update_u32le(&dig_audio, ad.channels);
      sha256_update_u32le(&dig_audio, ad.format);
      sha256_update_u32le(&dig_audio, ad.samples);
      sha256_update_u64le(&dig_audio, ad.time_consumed);
      sha256_update(&dig_audio, buf, observed_bytes);
      free(buf);
      audio_chunks += 1u;
      audio_samples += ad.samples;
      audio_bytes += observed_bytes;
      if (s0 != 0) {
        if (expected_audio_chunk == 0u) {
          printf("audio.zero-chunk chunk=%" PRIu64 " samples=%u bytes=%u time_consumed=%" PRIu64
                 " ticks=%" PRIu64 "\n", audio_chunks - 1u, (unsigned)ad.samples,
                 (unsigned)observed_bytes, ad.time_consumed, p.ticks);
        }
        if (audio_samples < p.audio_samples_total) {
          printf("FAIL-REASON: s0.audio-missing\n");
          printf("audio-detail aggregate=%" PRIu64 " progress=%" PRIu64 "\n",
                 audio_samples, p.audio_samples_total);
          (void)superfriendo_destroy(&m);
          return 1;
        }
        if (audio_samples != p.audio_samples_total) {
          printf("FAIL-REASON: s0.audio-count\n");
          printf("audio-detail aggregate=%" PRIu64 " progress=%" PRIu64 "\n",
                 audio_samples, p.audio_samples_total);
          (void)superfriendo_destroy(&m);
          return 1;
        }
        if (completed_frame != 0) {
          uint64_t post_boundary_samples;
          uint64_t observed_boundary_total;
          uint64_t expected_frame_samples;
          uint64_t observed_frame_samples;
          if (p.ticks < next_audio_boundary_clock || expected_audio_end < next_audio_boundary_samples ||
              audio_samples < expected_audio_end - next_audio_boundary_samples) {
            printf("FAIL-REASON: s0.audio-frame-time\n");
            (void)superfriendo_destroy(&m);
            return 1;
          }
          post_boundary_samples = expected_audio_end - next_audio_boundary_samples;
          observed_boundary_total = audio_samples - post_boundary_samples;
          if (observed_boundary_total < audio_observed_boundary_samples) {
            printf("FAIL-REASON: s0.audio-count frame boundary total regressed\n");
            (void)superfriendo_destroy(&m);
            return 1;
          }
          expected_frame_samples = next_audio_boundary_samples - audio_boundary_samples;
          observed_frame_samples = observed_boundary_total - audio_observed_boundary_samples;
          if (observed_boundary_total != next_audio_boundary_samples ||
              observed_frame_samples != expected_frame_samples) {
            printf("FAIL-REASON: s0.audio-count frame=%" PRIu64 " got=%" PRIu64
                   " expected=%" PRIu64 "\n", video_frames - 1u, observed_frame_samples,
                   expected_frame_samples);
            (void)superfriendo_destroy(&m);
            return 1;
          }
          if (measure_throughput == 0) {
            printf("audio.frame.%" PRIu64 " observed=%" PRIu64 " expected=%" PRIu64
                   " observed_cumulative=%" PRIu64 " expected_cumulative=%" PRIu64
                   " interval_clocks=%" PRIu64 " boundary_clock=%" PRIu64
                   " progress_ticks=%" PRIu64 " progress_samples=%" PRIu64
                   " after_boundary_samples=%" PRIu64 " overshoot_clocks=%" PRIu64 "\n",
                   video_frames - 1u, observed_frame_samples, expected_frame_samples, observed_boundary_total,
                   next_audio_boundary_samples, next_audio_boundary_clock - audio_boundary_clock,
                   next_audio_boundary_clock, p.ticks, audio_samples, post_boundary_samples,
                   p.ticks - next_audio_boundary_clock);
          }
          audio_boundary_clock = next_audio_boundary_clock;
          audio_boundary_samples = next_audio_boundary_samples;
          audio_observed_boundary_samples = observed_boundary_total;
        }
      }
    }
    if (s0 != 0) {
      if (p.ticks <= current) {
        printf("FAIL-REASON: s0.progress-no-advance requested_target=%" PRIu64 " actual=%" PRIu64 "\n",
               requested_target, p.ticks);
        (void)superfriendo_destroy(&m);
        return 1;
      }
      if (snap_hook(m, snap, audio_chunks, next_event, audio_boundary_clock) != 0) {
        (void)superfriendo_destroy(&m);
        return 1;
      }
    } else {
      t += STEP_UNITS;
    }
  }

  if (snap != NULL) { /* `end` requests after the last chunk; a numbered request the run never reached is refused */
    unsigned i;
    for (i = 0u; i < snap->count; i++) {
      snap_request *r = &snap->req[i];
      if (r->done != 0) continue;
      if (r->is_end == 0) {
        printf("REFUSED: snapshot.at-range %" PRIu64 " (the run has %" PRIu64 " chunks)\n", r->at, audio_chunks);
        (void)superfriendo_destroy(&m);
        return 2;
      }
      if (snap_capture(m, snap, r, audio_chunks, next_event, audio_boundary_clock) != 0) {
        (void)superfriendo_destroy(&m);
        return 1;
      }
      r->done = 1;
    }
  }

  if (audio_mutation == AUDIO_MUTATION_ZERO_NULL && audio_mutation_applied == 0) {
    (void)superfriendo_destroy(&m);
    printf("FAIL-REASON: s0.audio-control zero-null mutation was never applied\n");
    return 1;
  }

  if (audio_mutation == AUDIO_MUTATION_NONSILENT && audio_mutation_applied == 0) {
    (void)superfriendo_destroy(&m);
    printf("FAIL-REASON: s0.audio-control nonsilent mutation was never applied\n");
    return 1;
  }

  if (s0 != 0) {
    st = superfriendo_read_report(m, NULL, 0u, &guest_report_needed);
    if (st != SUPERFRIENDO_OK || guest_report_needed != SUPERFRIENDO_S0_REPORT_BYTES) {
      (void)superfriendo_destroy(&m);
      if (st != SUPERFRIENDO_OK) return facade_fail("read_report size", st);
      printf("FAIL-REASON: s0.report-size expected=%u got=%u\n", (unsigned)SUPERFRIENDO_S0_REPORT_BYTES,
             (unsigned)guest_report_needed);
      return 1;
    }
    st = superfriendo_read_report(m, guest_report, sizeof guest_report, &guest_report_needed);
    if (st != SUPERFRIENDO_OK || guest_report_needed != SUPERFRIENDO_S0_REPORT_BYTES) {
      (void)superfriendo_destroy(&m);
      if (st != SUPERFRIENDO_OK) return facade_fail("read_report copy", st);
      printf("FAIL-REASON: s0.report-size copied=%u expected=%u\n", (unsigned)guest_report_needed,
             (unsigned)SUPERFRIENDO_S0_REPORT_BYTES);
      return 1;
    }
    expect_guest_report(ex, guest_report, guest_report_needed);
    {
      wram_ctx wc;
      wc.m = m;
      if (expect_collect_wram(ex, wram_read_cb, &wc) != 0) {
        (void)superfriendo_destroy(&m);
        printf("FAIL-REASON: s0.wram-read a guest.wram assertion could not be read\n");
        return 1;
      }
    }
  }

  st = superfriendo_destroy(&m);
  if (st != SUPERFRIENDO_OK || m != NULL) return facade_fail("destroy", st);
  if (cnt.live_bytes != 0u || cnt.allocs != cnt.frees) {
    printf("FAIL-REASON: facade.leak live_bytes=%" PRIu64 "\n", cnt.live_bytes);
    return 1;
  }

  expect_final_progress(ex, &p);
  if (judge != 0) {
    assertion_failures = expect_evaluate(ex, NULL);
    if (assertion_failures != 0u) {
      (void)expect_evaluate(ex, stdout);
      printf("FAIL-REASON: %s.assertions\n", s0 != 0 ? "s0" : "l0");
      return 1;
    }
  }
  digest_finish_hex(&dig_progress, replay_digests[0]);
  digest_finish_hex(&dig_video, replay_digests[1]);
  digest_finish_hex(&dig_audio, replay_digests[2]);
  if (measure_throughput != 0) {
    if (!throughput_clock_now(&throughput_end) ||
        !throughput_elapsed_ns(&throughput_start, &throughput_end, elapsed_ns) || *elapsed_ns == 0u) {
      printf("FAIL-REASON: throughput.clock-invalid\n");
      return 1;
    }
    metrics->master_clocks = p.ticks;
    metrics->frames = video_frames;
    metrics->audio_samples = audio_samples;
    metrics->audio_chunks = audio_chunks;
  }
  printf("build_id=%s\n", SUPERFRIENDO_BUILD_ID);
  printf("seed=%016" PRIx64 "\n", rec->seed);
  printf("seed_source=recording\n");
  if (s0 != 0) {
    printf("profile=%s\n", rec->profile);
    printf("profile_status=candidate-not-qualified\n");
    printf("power_on_policy=poweron-v1\n");
    printf("power_on_model=s0-phase0-tag3-beam-map\n");
    printf("ipl=clean-room-original\n");
    printf("audio=dsp-model-native-32khz\n");
    printf("apu-port-shortcut=none\n");
    printf("recording.requested_end=%" PRIu64 "\n", rec->end);
    printf("guest.report.version=%u\n", (unsigned)guest_report[0]);
    printf("guest.report.verdict=%04x\n", (unsigned)((uint16_t)guest_report[1] | ((uint16_t)guest_report[2] << 8)));
    printf("guest.report.failure_bits=%04x\n",
           (unsigned)((uint16_t)guest_report[3] | ((uint16_t)guest_report[4] << 8)));
  } else {
    printf("power_on_policy=l0-splitmix64-v0\n");
  }
  printf("progress.ticks=%" PRIu64 "\n", p.ticks);
  printf("progress.frames=%" PRIu64 "\n", p.frames);
  printf("progress.events_applied=%" PRIu64 "\n", p.events_applied);
  printf("progress.latch_xor=%016" PRIx64 "\n", p.latch_xor);
  printf("progress.scratch_lo=%016" PRIx64 "\n", p.scratch_lo);
  printf("progress.scratch_hi=%016" PRIx64 "\n", p.scratch_hi);
  printf("progress.audio_samples_total=%" PRIu64 "\n", p.audio_samples_total);
  printf("progress.time_consumed=%" PRIu64 "\n", p.time_consumed);
  printf("video.frames=%" PRIu64 "\n", video_frames);
  printf("audio.chunks=%" PRIu64 "\n", audio_chunks);
  printf("audio.samples_total=%" PRIu64 "\n", audio_samples);
  printf("audio.bytes_total=%" PRIu64 "\n", audio_bytes);
  if (judge != 0) (void)expect_evaluate(ex, stdout);
  return 0;
}

#include "trace.h"

#ifdef SUPERFRIENDO_REPLAY_TESTS
/* --fault-selftest: drive the production advance-failure function with a forced first-fault
 * record. The public facade cannot raise a real core fault (all 256 opcodes are implemented and
 * no clock setter exists), so FAULT-F01 is deferred and the forced record stands in at the same
 * read seam. It loads a real S0 machine, begins the output directory, calls
 * runner_advance_failure, asserts the exact FAULT line and both files, then proves output_abort
 * preserves the directory without an output.cleanup line. The control removes one file and
 * requires the missing-file assertion to fire with runner.fault-missing. */
static int fault_selftest_main(const char *content_path, const char *rec_path, const char *output_dir,
                               int control) {
  counting cnt = {0u, 0u, 0u, -1};
  superfriendo_allocator alloc;
  superfriendo_machine *m = NULL;
  const char *refusal = NULL;
  superfriendo_status st;
  superfriendo_fault_info forced;
  output_context out;
  uint8_t *rec_bytes = NULL;
  uint8_t *content = NULL;
  size_t rec_len = 0u;
  size_t content_len = 0u;
  const char *err;
  char want_line[192];
  char want_fault[256];
  char want_trace[4096];
  char path[PATH_MAX + 32];
  char got[4096];
  FILE *fp;
  struct stat sb;
  size_t want_fault_len;
  size_t want_trace_len;
  int fail = 0;

  if (content_path == NULL || rec_path == NULL || output_dir == NULL) return usage();

  rec_bytes = read_file(rec_path, REC_MAX_FILE, &rec_len);
  if (rec_bytes == NULL) {
    printf("FAIL-REASON: runner.fault-recording\n");
    return 1;
  }
  err = rec_parse(rec_bytes, rec_len, &g_rec);
  free(rec_bytes);
  if (err != NULL) {
    printf("FAIL-REASON: runner.fault-recording %s\n", err);
    return 1;
  }
  if (!is_s0_recording(&g_rec)) {
    printf("FAIL-REASON: runner.fault-profile\n");
    return 1;
  }
  content = read_file(content_path, (size_t)SUPERFRIENDO_S0_MAX_CONTENT_BYTES, &content_len);
  if (content == NULL) {
    printf("FAIL-REASON: runner.fault-content\n");
    return 1;
  }

  cnt.fill = -1;
  alloc.ctx = &cnt;
  alloc.alloc = count_alloc;
  alloc.free = count_free;
  st = superfriendo_create(g_rec.profile, &alloc, &m, &refusal);
  if (st != SUPERFRIENDO_OK) {
    free(content);
    return facade_fail("create", st);
  }
  st = superfriendo_load(m, content, (uint32_t)content_len, g_rec.seed, &refusal);
  free(content);
  if (st != SUPERFRIENDO_OK) {
    (void)superfriendo_destroy(&m);
    return facade_fail("load", st);
  }

  memset(&out, 0, sizeof out);
  out.dirfd = -1;
  if (output_begin(&out, output_dir) != 0) {
    if (out.begun != 0) output_abort(&out);
    (void)superfriendo_destroy(&m);
    return 1;
  }

  memset(&forced, 0, sizeof forced);
  forced.code = SUPERFRIENDO_FAULT_INVARIANT;
  forced.stage = SUPERFRIENDO_FAULT_STAGE_CPU_INVARIANT;
  forced.pc = 0x1234u;
  forced.pbr = 0x00u;
  forced.opcode = 0xa9u;
  forced.clock = 0x0000000000010000u;

  if (!fault_build(&forced, want_fault, sizeof want_fault)) {
    printf("FAIL-REASON: runner.fault-build\n");
    (void)superfriendo_destroy(&m);
    output_abort(&out);
    return 1;
  }
  want_fault_len = strlen(want_fault);
  want_trace_len = fault_trace_build(m, want_trace, sizeof want_trace);
  snprintf(want_line, sizeof want_line,
           "FAULT: code=%u stage=%s pc=%u pbr=%u opcode=%u clock=%" PRIu64,
           (unsigned)forced.code, fault_stage_name(forced.stage), (unsigned)forced.pc,
           (unsigned)forced.pbr, (unsigned)forced.opcode, forced.clock);
  g_test_last_fault_line[0] = '\0';

  (void)runner_advance_failure(m, &out, SUPERFRIENDO_BAD_STATE, &forced); /* destroys m, prints FAULT */

  if (strcmp(g_test_last_fault_line, want_line) != 0) {
    printf("FAIL-REASON: runner.fault-line got '%s'\n", g_test_last_fault_line);
    fail = 1;
  }

  if (control != 0) {
    snprintf(path, sizeof path, "%s/fault-trace.tsv", output_dir);
    (void)unlink(path);
  }

  snprintf(path, sizeof path, "%s/fault.tsv", output_dir);
  fp = fopen(path, "rb");
  if (fp == NULL) {
    printf("FAIL-REASON: runner.fault-missing fault.tsv\n");
    fail = 1;
  } else {
    size_t n = fread(got, 1u, sizeof got, fp);
    fclose(fp);
    if (n != want_fault_len || memcmp(got, want_fault, want_fault_len) != 0) {
      printf("FAIL-REASON: runner.fault-tsv\n");
      fail = 1;
    }
  }
  snprintf(path, sizeof path, "%s/fault-trace.tsv", output_dir);
  fp = fopen(path, "rb");
  if (fp == NULL) {
    printf("FAIL-REASON: runner.fault-missing fault-trace.tsv\n");
    fail = 1;
  } else {
    size_t n = fread(got, 1u, sizeof got, fp);
    fclose(fp);
    if (n != want_trace_len || memcmp(got, want_trace, want_trace_len) != 0) {
      printf("FAIL-REASON: runner.fault-trace-tsv\n");
      fail = 1;
    }
  }

  output_abort(&out);
  if (stat(output_dir, &sb) != 0 || !S_ISDIR(sb.st_mode)) {
    printf("FAIL-REASON: runner.fault-directory\n");
    fail = 1;
  }

  if (control != 0) {
    if (fail == 0) printf("FAIL-REASON: runner.fault-control-missed\n");
    return 1;
  }
  return fail != 0 ? 1 : 0;
}
#endif

int main(int argc, char **argv) {
  const char *content_path = NULL;
  const char *rec_path = NULL;
  const char *profile = "diag-l0";
  const char *want_refusal = NULL;
  const char *vectors = NULL;
  const char *expect_path = NULL;
  const char *output_directory = NULL;
  const char *profile_record_path = NULL;
  const char *package_manifest_path = NULL;
  const char *workload_content_sha256 = NULL;
  int selftest_only = 0;
  int parse_only = 0;
  int measure_throughput = 0;
  int profile_given = 0;
  char vectors_default[4096];
  char recording_hash[65] = "";
  char expectation_hash[65] = "";
  char content_hash[65] = "";
  char replay_digests[3][65];
  replay_metrics metrics = {0u, 0u, 0u, 0u};
  uint64_t elapsed_ns = 0u;
  output_context output;
  uint8_t *rec_bytes;
  uint8_t *content;
  size_t rec_len = 0u;
  size_t content_len = 0u;
  size_t content_cap = CONTENT_MAX_L0;
  const char *err;
  int i;
  int rc;
  int s0 = 0;
  int audio_mutation = AUDIO_MUTATION_NONE;
  int allow_nonsilent_audio = 0;
  int audio_stats = 0;
  int audio_only = 0;
  audio_stats_accumulator audio_stats_acc;
  snap_options snap_opt;
  snap_resume resume_state;
  trace_options trace_opt;
  int resume_active = 0;
  int snap_active = 0;
  int trace_active = 0;
#ifdef SUPERFRIENDO_REPLAY_TESTS
  int test_output_failure = OUTPUT_TEST_NONE;
  const char *test_output_wait_path = NULL;
  int test_zero_audio_append = 0;
  int fault_selftest = 0;
  int fault_selftest_control = 0;
#endif

  memset(&output, 0, sizeof output);
  output.dirfd = -1;
  memset(&snap_opt, 0, sizeof snap_opt);
  memset(&resume_state, 0, sizeof resume_state);
  memset(&trace_opt, 0, sizeof trace_opt);
  trace_opt.cap = TRACE_DEFAULT_CAP;
  trace_opt.hash_every = 1u;

  for (i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--sha256-selftest-only") == 0) {
      selftest_only = 1;
      continue;
    }
#ifdef SUPERFRIENDO_REPLAY_TESTS
    if (strcmp(argv[i], "--throughput-math-selftest-only") == 0) {
      if (argc != 2) return usage();
      return throughput_math_selftest();
    }
    if (strcmp(argv[i], "--throughput-math-control-only") == 0) {
      struct timespec earlier = {(time_t)2, 1L};
      struct timespec later = {(time_t)2, 0L};
      uint64_t invalid_elapsed = 0u;
      uint64_t invalid_rate = 0u;
      if (argc != 2) return usage();
      if (throughput_elapsed_ns(&earlier, &later, &invalid_elapsed) ||
          throughput_rate_per_second(100000u, 0u, &invalid_rate)) return 0;
      printf("FAIL-REASON: throughput.math-control synthetic invalid timing was rejected\n");
      return 1;
    }
    if (strcmp(argv[i], "--test-output-zero-length-audio") == 0) {
      test_zero_audio_append = 1;
      continue;
    }
    if (strcmp(argv[i], "--fault-selftest") == 0 || strcmp(argv[i], "--fault-selftest-control") == 0) {
      fault_selftest = 1;
      fault_selftest_control = strcmp(argv[i], "--fault-selftest-control") == 0 ? 1 : 0;
      continue;
    }
#endif
    if (strcmp(argv[i], "--measure-throughput") == 0) {
      measure_throughput = 1;
      continue;
    }
    if (strcmp(argv[i], "--allow-nonsilent-audio") == 0) {
      allow_nonsilent_audio = 1;
      continue;
    }
    if (strcmp(argv[i], "--audio-stats") == 0) {
      audio_stats = 1;
      continue;
    }
    if (strcmp(argv[i], "--audio-only") == 0) {
      audio_only = 1;
      continue;
    }
    if (strcmp(argv[i], "--parse-only") == 0) {
      parse_only = 1;
      continue;
    }
    if (i + 1 >= argc) return usage();
    if (strcmp(argv[i], "--content") == 0) {
      content_path = argv[i + 1];
    } else if (strcmp(argv[i], "--recording") == 0) {
      rec_path = argv[i + 1];
    } else if (strcmp(argv[i], "--profile") == 0) {
      profile = argv[i + 1];
      profile_given = 1;
    } else if (strcmp(argv[i], "--expect-refusal") == 0) {
      want_refusal = argv[i + 1];
    } else if (strcmp(argv[i], "--expect") == 0) {
      expect_path = argv[i + 1];
    } else if (strcmp(argv[i], "--output-dir") == 0) {
      output_directory = argv[i + 1];
    } else if (strcmp(argv[i], "--profile-record") == 0) {
      profile_record_path = argv[i + 1];
    } else if (strcmp(argv[i], "--package-manifest") == 0) {
      package_manifest_path = argv[i + 1];
    } else if (strcmp(argv[i], "--workload-content-sha256") == 0) {
      workload_content_sha256 = argv[i + 1];
    } else if (strcmp(argv[i], "--snapshot-at") == 0) {
      snap_request *r;
      if (snap_opt.count >= SNAP_MAX_REQUESTS ||
          (snap_opt.count > 0u && snap_opt.req[snap_opt.count - 1u].path == NULL)) return usage();
      r = &snap_opt.req[snap_opt.count];
      if (strcmp(argv[i + 1], "end") == 0) {
        r->is_end = 1;
      } else if (!snap_decimal(argv[i + 1], strlen(argv[i + 1]), &r->at)) {
        return usage();
      }
      snap_opt.count += 1u;
    } else if (strcmp(argv[i], "--snapshot-out") == 0) {
      if (snap_opt.count == 0u || snap_opt.req[snap_opt.count - 1u].path != NULL) return usage();
      snap_opt.req[snap_opt.count - 1u].path = argv[i + 1];
    } else if (strcmp(argv[i], "--resume") == 0) {
      snap_opt.resume_path = argv[i + 1];
    } else if (strcmp(argv[i], "--trace") == 0) {
      if (trace_opt.path != NULL) return usage();
      trace_opt.path = argv[i + 1];
    } else if (strcmp(argv[i], "--trace-cap") == 0) {
      if (!snap_decimal(argv[i + 1], strlen(argv[i + 1]), &trace_opt.cap) || trace_opt.cap == 0u ||
          trace_opt.cap > TRACE_HARD_CAP) return usage();
    } else if (strcmp(argv[i], "--trace-hash-every") == 0) {
      if (!snap_decimal(argv[i + 1], strlen(argv[i + 1]), &trace_opt.hash_every) || trace_opt.hash_every == 0u ||
          trace_opt.hash_every > TRACE_HARD_CAP) return usage();
#ifdef SUPERFRIENDO_REPLAY_TESTS
    } else if (strcmp(argv[i], "--test-trace-step-units") == 0) {
      if (!snap_decimal(argv[i + 1], strlen(argv[i + 1]), &g_trace_step_units) || g_trace_step_units == 0u ||
          g_trace_step_units > 4096u) return usage();
#endif
#ifdef SUPERFRIENDO_REPLAY_TESTS
    } else if (strcmp(argv[i], "--alloc-fill") == 0) {
      const char *h = argv[i + 1];
      int v = 0;
      int k;
      if (strlen(h) != 2u) return usage();
      for (k = 0; k < 2; k++) {
        char ch = h[k];
        int d;
        if (ch >= '0' && ch <= '9') d = ch - '0';
        else if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
        else if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
        else return usage();
        v = v * 16 + d;
      }
      g_alloc_fill = v;
    } else if (strcmp(argv[i], "--test-audio-mutation") == 0) {
      if (strcmp(argv[i + 1], "missing") == 0) audio_mutation = AUDIO_MUTATION_MISSING;
      else if (strcmp(argv[i + 1], "truncated") == 0) audio_mutation = AUDIO_MUTATION_TRUNCATED;
      else if (strcmp(argv[i + 1], "count") == 0) audio_mutation = AUDIO_MUTATION_COUNT;
      else if (strcmp(argv[i + 1], "channels") == 0) audio_mutation = AUDIO_MUTATION_CHANNELS;
      else if (strcmp(argv[i + 1], "format") == 0) audio_mutation = AUDIO_MUTATION_FORMAT;
      else if (strcmp(argv[i + 1], "extra") == 0) audio_mutation = AUDIO_MUTATION_EXTRA;
      else if (strcmp(argv[i + 1], "max-count") == 0) audio_mutation = AUDIO_MUTATION_MAX_COUNT;
      else if (strcmp(argv[i + 1], "zero-null") == 0) audio_mutation = AUDIO_MUTATION_ZERO_NULL;
      else if (strcmp(argv[i + 1], "nonsilent") == 0) audio_mutation = AUDIO_MUTATION_NONSILENT;
      else return usage();
    } else if (strcmp(argv[i], "--test-output-failure") == 0) {
      if (strcmp(argv[i + 1], "open") == 0) test_output_failure = OUTPUT_TEST_OPEN;
      else if (strcmp(argv[i + 1], "short-write") == 0) test_output_failure = OUTPUT_TEST_SHORT_WRITE;
      else if (strcmp(argv[i + 1], "flush") == 0) test_output_failure = OUTPUT_TEST_FLUSH;
      else if (strcmp(argv[i + 1], "close") == 0) test_output_failure = OUTPUT_TEST_CLOSE;
      else if (strcmp(argv[i + 1], "overflow") == 0) test_output_failure = OUTPUT_TEST_OVERFLOW;
      else if (strcmp(argv[i + 1], "cleanup") == 0) test_output_failure = OUTPUT_TEST_CLEANUP;
      else return usage();
    } else if (strcmp(argv[i], "--test-output-block-after-begin") == 0) {
      test_output_wait_path = argv[i + 1];
#endif
    } else if (strcmp(argv[i], "--vectors") == 0) {
      vectors = argv[i + 1];
    } else {
      return usage();
    }
    i += 1;
  }

#ifdef SUPERFRIENDO_REPLAY_TESTS
  if (fault_selftest != 0)
    return fault_selftest_main(content_path, rec_path, output_directory, fault_selftest_control);
#endif

  trace_active = trace_opt.path != NULL;
  if (audio_stats != 0 &&
      (parse_only != 0 || selftest_only != 0 || trace_active != 0 || measure_throughput != 0 ||
       audio_mutation != AUDIO_MUTATION_NONE || snap_opt.count != 0u || snap_opt.resume_path != NULL))
    return usage();
  if (trace_active != 0 && snap_opt.resume_path != NULL) {
    printf("REFUSED: trace.resume\n");
    return 2;
  }
  if (trace_active == 0 && (trace_opt.cap != TRACE_DEFAULT_CAP || trace_opt.hash_every != 1u)) return usage();
  if (trace_active != 0 &&
      (expect_path != NULL || output_directory != NULL || profile_record_path != NULL || package_manifest_path != NULL ||
       workload_content_sha256 != NULL || measure_throughput != 0 || want_refusal != NULL || snap_opt.count != 0u ||
       audio_mutation != AUDIO_MUTATION_NONE || allow_nonsilent_audio != 0)) return usage();
  if (workload_content_sha256 != NULL &&
      (output_directory == NULL || package_manifest_path == NULL || !hex_value_string(workload_content_sha256, 64u)))
    return usage();
  if ((output_directory == NULL) != (profile_record_path == NULL) ||
      (package_manifest_path != NULL && output_directory == NULL && measure_throughput == 0) ||
      (output_directory != NULL && want_refusal != NULL) ||
      (audio_only != 0 && output_directory == NULL) ||
      (measure_throughput != 0 &&
       (package_manifest_path == NULL || output_directory != NULL || profile_record_path != NULL ||
        want_refusal != NULL || profile_given == 0 || expect_path == NULL))) return usage();
  snap_active = snap_opt.count != 0u;
  resume_active = snap_opt.resume_path != NULL;
  if ((snap_active != 0 && snap_opt.req[snap_opt.count - 1u].path == NULL) ||
      ((snap_active != 0 || resume_active != 0) &&
       (measure_throughput != 0 || want_refusal != NULL || workload_content_sha256 != NULL)) ||
      (resume_active != 0 && output_directory == NULL)) return usage();
#ifdef SUPERFRIENDO_REPLAY_TESTS
  if ((test_output_failure != OUTPUT_TEST_NONE || test_output_wait_path != NULL) &&
      (output_directory == NULL || (test_output_failure != OUTPUT_TEST_NONE && test_output_wait_path != NULL)))
    return usage();
  if (test_zero_audio_append != 0 && output_directory == NULL) return usage();
  if (measure_throughput != 0 &&
      (test_output_failure != OUTPUT_TEST_NONE || test_output_wait_path != NULL ||
       test_zero_audio_append != 0 || audio_mutation != AUDIO_MUTATION_NONE || g_alloc_fill >= 0))
    return usage();
  if (test_output_failure != OUTPUT_TEST_NONE || test_output_wait_path != NULL) {
    g_test_output_failure = test_output_failure;
    g_test_output_wait_path = test_output_wait_path;
    install_test_output_io();
  }
  g_test_zero_length_audio = test_zero_audio_append;
#endif

  if (vectors == NULL) { /* the copy CMake places next to this executable */
    const char *slash = strrchr(argv[0], '/');
    size_t dir = slash == NULL ? 0u : (size_t)(slash - argv[0]) + 1u;
    if (dir + sizeof "sha256.vectors" > sizeof vectors_default) return usage();
    memcpy(vectors_default, argv[0], dir);
    memcpy(vectors_default + dir, "sha256.vectors", sizeof "sha256.vectors");
    vectors = vectors_default;
  }
  rc = sha256_startup_selftest(vectors, selftest_only);
  if (rc != 0 || selftest_only) return rc;

  if (package_manifest_path != NULL) {
    const char *failure = NULL;
    if (!package_verify(package_manifest_path, argv[0], &output.package, &failure)) {
      printf("REFUSED: %s\n", failure != NULL ? failure : "package.identity");
      return 2;
    }
    output.package_bound = 1;
    if (strlen(package_manifest_path) >= sizeof output.package_manifest_path) return usage();
    strcpy(output.package_manifest_path, package_manifest_path);
  }

  if (rec_path == NULL || (parse_only == 0 && content_path == NULL)) return usage();

  rec_bytes = read_file(rec_path, REC_MAX_FILE, &rec_len);
  if (rec_bytes == NULL) {
    /* an unreadable file is usage; one over the size cap is the limit refusal */
    FILE *fp = fopen(rec_path, "rb");
    if (fp == NULL) {
      fprintf(stderr, "cannot read recording: %s\n", rec_path);
      return 2;
    }
    fclose(fp);
    return refuse("recording.limit", want_refusal);
  }
  hash_hex(rec_bytes, rec_len, recording_hash);
  err = rec_parse(rec_bytes, rec_len, &g_rec);
  free(rec_bytes);
  if (err != NULL) return refuse(err, want_refusal);
  if (parse_only != 0) {
    /* The accepted-cap proof (OBS-04): the recording parses and no machine is created. */
    printf("PARSE-OK\n");
    return 0;
  }
  if (output_directory != NULL) {
    if (output.package_bound != 0) {
      char profile_real[PATH_MAX];
      if (realpath(profile_record_path, profile_real) == NULL || strcmp(profile_real, output.package.profile_path) != 0) {
        printf("REFUSED: package.profile\n");
        return 2;
      }
    }
    if (!validate_profile_record(profile_record_path, g_rec.profile,
                                 output.profile_sha256, output.owner_record_sha256)) return 2;
    if (profile_given != 0 && strcmp(g_rec.profile, profile) != 0) return refuse("recording.profile", want_refusal);
    profile = g_rec.profile;
  }
  if (strcmp(g_rec.profile, profile) != 0) return refuse("recording.profile", want_refusal);
  if (is_l0_recording(&g_rec)) {
    s0 = 0;
  } else if (is_s0_recording(&g_rec)) {
    s0 = 1;
    content_cap = (size_t)SUPERFRIENDO_S0_MAX_CONTENT_BYTES;
    if (expect_path == NULL && trace_active == 0) return refuse("expect.missing", want_refusal);
  } else {
    return refuse("recording.profile", want_refusal); /* unsupported profile/unit pairing */
  }
  if (measure_throughput != 0 && !throughput_workload_matches(&g_rec))
    return refuse("throughput.workload", want_refusal);
  if (audio_mutation >= AUDIO_MUTATION_CHANNELS && audio_mutation <= AUDIO_MUTATION_MAX_COUNT && s0 != 0)
    return usage();
  if (audio_mutation == AUDIO_MUTATION_ZERO_NULL && s0 == 0) return usage();
  if (audio_mutation == AUDIO_MUTATION_NONSILENT && s0 == 0) return usage();
  if (output_directory != NULL && s0 == 0) return refuse("output.profile", want_refusal);
  if (trace_active != 0 && s0 == 0) return refuse("trace.profile", NULL);
  if ((snap_active != 0 || resume_active != 0) && s0 == 0) return refuse("snapshot.profile", want_refusal);
  if (snap_active != 0) {
    unsigned a;
    unsigned b;
    for (a = 0u; a < snap_opt.count; a++) {
      char sc[PATH_MAX + 16];
      if (snap_opt.req[a].is_end == 0 && snap_opt.req[a].at == 0u) return refuse("snapshot.at-range", NULL);
      if (strlen(snap_opt.req[a].path) + 9u >= sizeof sc) return refuse("snapshot.destination", NULL);
      strcpy(sc, snap_opt.req[a].path);
      strcat(sc, ".sidecar");
      if (snap_exists(snap_opt.req[a].path) || snap_exists(sc)) return refuse("snapshot.destination", NULL);
      for (b = 0u; b < a; b++) {
        if (strcmp(snap_opt.req[a].path, snap_opt.req[b].path) == 0) return refuse("snapshot.destination", NULL);
      }
    }
  }

  expect_init(&g_exp);
  if (expect_path != NULL) {
    size_t exp_len = 0u;
    uint8_t *exp_bytes = read_file(expect_path, EXPECT_MAX_FILE, &exp_len);
    if (exp_bytes == NULL) {
      FILE *fp = fopen(expect_path, "rb");
      if (fp == NULL) {
        if (s0 != 0) return refuse("expect.missing", want_refusal);
        fprintf(stderr, "cannot read expectations: %s\n", expect_path);
        return 2;
      }
      fclose(fp);
      return refuse("expect.syntax", want_refusal); /* over the size cap */
    }
    hash_hex(exp_bytes, exp_len, expectation_hash);
    err = expect_parse(&g_exp, (const char *)exp_bytes, exp_len);
    free(exp_bytes);
    if (err != NULL) return refuse(err, want_refusal);
    if (s0 != 0 && !expect_has_guest_semantic(&g_exp)) return refuse("expect.guest-verdict", want_refusal);
  }

  content = read_file(content_path, content_cap, &content_len);
  if (content == NULL) {
    fprintf(stderr, "cannot read content (or larger than %u bytes): %s\n", (unsigned)content_cap, content_path);
    return 2;
  }
  err = rec_check_content(&g_rec, content, content_len);
  if (err != NULL) {
    free(content);
    return refuse(err, want_refusal);
  }

  if (output_directory != NULL || measure_throughput != 0 || snap_active != 0 || resume_active != 0 ||
      trace_active != 0) {
    hash_hex(content, content_len, content_hash);
    if (output.package_bound != 0 &&
        strcmp(content_hash, workload_content_sha256 != NULL ? workload_content_sha256
                                                              : output.package.fixture_content_sha256) != 0) {
      free(content);
      printf("REFUSED: package.fixture-content\n");
      return 2;
    }
  }
  if (trace_active != 0) {
    rc = trace_run(&g_rec, content, (uint32_t)content_len, &trace_opt, content_hash, recording_hash);
    free(content);
    return rc;
  }
  if (snap_active != 0) {
    strcpy(snap_opt.content_sha256, content_hash);
    strcpy(snap_opt.recording_sha256, recording_hash);
  }
  if (resume_active != 0) {
    /* Identity gates BEFORE superfriendo_restore and before any output is created: sidecar, profile, content,
     * recording, then the snapshot bytes (docs/runner.md). */
    char sidecar_path[PATH_MAX + 16];
    char snapshot_hash[65];
    size_t sidecar_len = 0u;
    uint8_t *sidecar_bytes;
    unsigned a;
    if (strlen(snap_opt.resume_path) + 9u >= sizeof sidecar_path) return refuse("resume.sidecar", NULL);
    strcpy(sidecar_path, snap_opt.resume_path);
    strcat(sidecar_path, ".sidecar");
    sidecar_bytes = read_file(sidecar_path, SNAP_SIDECAR_MAX, &sidecar_len);
    if (sidecar_bytes == NULL || !snap_parse_sidecar(sidecar_bytes, sidecar_len, &resume_state)) {
      free(sidecar_bytes);
      free(content);
      return refuse("resume.sidecar", NULL);
    }
    free(sidecar_bytes);
    rc = 0;
    if (strcmp(resume_state.profile, "s0-ntsc-lorom") != 0 || strcmp(g_rec.profile, resume_state.profile) != 0) {
      rc = refuse("resume.profile", NULL);
    } else if (strcmp(resume_state.content_sha256, content_hash) != 0) {
      rc = refuse("resume.content-sha256", NULL);
    } else if (strcmp(resume_state.recording_sha256, recording_hash) != 0) {
      rc = refuse("resume.recording-sha256", NULL);
    } else {
      resume_state.bytes = read_file(snap_opt.resume_path, (size_t)SUPERFRIENDO_S0_SNAPSHOT_BYTES, &resume_state.size);
      if (resume_state.bytes == NULL || resume_state.size != (size_t)SUPERFRIENDO_S0_SNAPSHOT_BYTES) {
        rc = refuse("resume.size", NULL);
      } else {
        hash_hex(resume_state.bytes, resume_state.size, snapshot_hash);
        if (strcmp(snapshot_hash, resume_state.snapshot_sha256) != 0) rc = refuse("resume.snapshot-sha256", NULL);
      }
    }
    for (a = 0u; rc == 0 && a < snap_opt.count; a++) {
      if (snap_opt.req[a].is_end == 0 && snap_opt.req[a].at < resume_state.chunk_index)
        rc = refuse("snapshot.at-range", NULL);
    }
    if (rc != 0) {
      free(resume_state.bytes);
      free(content);
      return rc;
    }
    output.resumed = 1;
    strcpy(output.resume_snapshot_sha256, resume_state.snapshot_sha256);
    output.resume_chunk_index = resume_state.chunk_index;
  }
  if (output_directory != NULL) {
    output.audio_only = audio_only;
    strcpy(output.profile, g_rec.profile);
    strcpy(output.time_unit, g_rec.time_unit);
    output.requested_end = g_rec.end;
    output.seed = g_rec.seed;
    strcpy(output.content_sha256, content_hash);
    strcpy(output.recording_sha256, recording_hash);
    strcpy(output.expectation_sha256, expectation_hash);
    if (output.package_bound != 0) {
      const char *paths[] = {content_path, rec_path, expect_path, profile_record_path};
      char *destinations[] = {output.content_path, output.recording_path,
                              output.expectation_path, output.profile_record_path};
      size_t p;
      for (p = 0u; p < sizeof paths / sizeof paths[0]; p++) {
        if (paths[p] == NULL || strlen(paths[p]) >= PATH_MAX) {
          free(content);
          return usage();
        }
        strcpy(destinations[p], paths[p]);
      }
    }
    rc = output_begin(&output, output_directory);
    if (rc != 0) {
      if (output.begun != 0) output_abort(&output);
      free(content);
      return rc;
    }
  }

  if (audio_stats != 0) audio_stats_init(&audio_stats_acc);
  rc = run(&g_rec, content, (uint32_t)content_len, &g_exp, expect_path != NULL, audio_mutation,
           allow_nonsilent_audio, &output, audio_stats != 0 ? &audio_stats_acc : NULL, measure_throughput,
           &metrics, &elapsed_ns, replay_digests, snap_active != 0 ? &snap_opt : NULL,
           resume_active != 0 ? &resume_state : NULL);
  free(content);
  free(resume_state.bytes);
  if (rc != 0) {
    if (output.begun != 0) output_abort(&output);
    return rc;
  }
  if (want_refusal != NULL && rc == 0) {
    printf("FAIL-REASON: refusal.none expected %s but the run completed\n", want_refusal);
    return 1;
  }
  if (output.enabled != 0) {
    if (!output_finish(&output, replay_digests[0], replay_digests[1], replay_digests[2])) {
      output_abort(&output);
      return 1;
    }
    output_dispose(&output);
  }
  if (audio_stats != 0) {
    char line[256];
    int n = audio_stats_format(&audio_stats_acc, line, sizeof line);
    if (n < 0 || n >= (int)sizeof line) {
      printf("FAIL-REASON: audio-stats.range\n");
      return 1;
    }
    printf("%s\n", line);
  }
  if (measure_throughput != 0) {
    uint64_t rate = 0u;
    uint64_t overshoot = metrics.master_clocks > g_rec.end ? metrics.master_clocks - g_rec.end : 0u;
    if (!throughput_rate_per_second(metrics.master_clocks, elapsed_ns, &rate)) {
      printf("FAIL-REASON: throughput.rate-invalid\n");
      return 1;
    }
    printf("throughput.schema=superfriendo-throughput-v1\n");
    printf("throughput.metric=emulated-master-clocks-per-host-monotonic-second\n");
    printf("throughput.timing_scope=create-load-advance-observe-assert-destroy\n");
    printf("throughput.output_mode=raw-video-raw-audio-in-memory-digests-no-files\n");
    printf("throughput.clock=host-CLOCK_MONOTONIC\n");
    printf("throughput.elapsed_ns=%" PRIu64 "\n", elapsed_ns);
    printf("throughput.elapsed_seconds=%" PRIu64 ".%09" PRIu64 "\n",
           elapsed_ns / THROUGHPUT_NANOSECONDS_PER_SECOND,
           elapsed_ns % THROUGHPUT_NANOSECONDS_PER_SECOND);
    printf("throughput.emulated_master_clocks=%" PRIu64 "\n", metrics.master_clocks);
    printf("throughput.master_clocks_per_second=%" PRIu64 "\n", rate);
    printf("throughput.requested_end=%" PRIu64 "\n", g_rec.end);
    printf("throughput.actual_end=%" PRIu64 "\n", metrics.master_clocks);
    printf("throughput.overshoot_clocks=%" PRIu64 "\n", overshoot);
    printf("throughput.frames=%" PRIu64 "\n", metrics.frames);
    printf("throughput.audio_samples=%" PRIu64 "\n", metrics.audio_samples);
    printf("throughput.audio_chunks=%" PRIu64 "\n", metrics.audio_chunks);
    printf("throughput.profile=%s\n", g_rec.profile);
    printf("throughput.content_sha256=%s\n", content_hash);
    printf("throughput.recording_sha256=%s\n", recording_hash);
    printf("throughput.expectation_sha256=%s\n", expectation_hash);
    printf("throughput.package_manifest_sha256=%s\n", output.package.package_manifest_sha256);
    printf("throughput.source_identity_sha256=%s\n", output.package.source_identity_sha256);
    printf("throughput.source_commit=%s\n", output.package.source_commit);
    printf("throughput.source_tree_sha256=%s\n", output.package.source_tree_sha256);
    printf("throughput.runner_sha256=%s\n", output.package.runner_sha256);
    printf("throughput.library_sha256=%s\n", output.package.library_sha256);
    printf("throughput.header_sha256=%s\n", output.package.header_sha256);
    printf("throughput.profile_sha256=%s\n", output.package.profile_sha256);
    printf("throughput.build_id=%s\n", output.package.build_id);
    printf("throughput.compiler=%s\n", output.package.compiler);
    printf("throughput.target=%s\n", output.package.target);
    printf("throughput.cmake_version=%s\n", output.package.cmake_version);
    printf("throughput.flags_sha256=%s\n", output.package.flags_sha256);
  }
  digest_print("progress", replay_digests[0]);
  digest_print("video", replay_digests[1]);
  digest_print("audio", replay_digests[2]);
  return rc;
}
