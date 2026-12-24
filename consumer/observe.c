/*
 * superfriendo-observe - build-tree first-visible-frame observation tool (Phase 69; OBS-01, OBS-03).
 *
 * Runs one content image for N frames and prints exactly one tab-separated six-key record in the locked
 * order on stdout:
 *
 *   frames_observed=<N>\tfirst_visible_frame=<ordinal|none>\tdistinct_nonbackdrop_at_first=<count>\t
 *   backdrop_at_first=0x<hhhh>\thalt_at_end=<0|1|2>\tcategory=<fault|advancing|halted|spinning>
 *
 * "Visible" is the first completed frame with at least one pixel differing from the frame-boundary
 * backdrop, where the backdrop is CGRAM entry 0 scaled by INIDISP with the renderer's floor rule (0x0000
 * under forced blank or brightness 0). This is the pre-colour-math value sampled at the frame boundary:
 * backdrop colour math (layer 5) and per-line HDMA register changes are not modeled, so a uniform screen
 * whose backdrop is colour-mathed (for example a fade) can read as visible. first_visible_frame is the 0-based ordinal progress.frames - 1 of
 * the first visible frame, or none when no frame was visible. distinct_nonbackdrop_at_first is the count
 * of distinct non-backdrop pixel values in that first visible frame (0 when none was visible).
 * backdrop_at_first is the boundary backdrop of that frame, or the final boundary's backdrop when no
 * frame was visible, in the model's packed 15-bit form red | green<<5 | blue<<10 (the same form as a
 * superfriendo_read_video pixel). halt_at_end is the raw CPU halt value after the final advance
 * (0 run, 1 WAI, 2 STP). category has strict precedence: fault (a core fault was recorded) >
 * advancing (a visible frame was found) > halted (halt is not run) > spinning (halt is run and no
 * visible frame). A core fault surfaces as a failed advance, so the tool reads superfriendo_read_fault
 * on any advance failure: a recorded fault prints the record with category=fault and exits 0, while a
 * failure with no recorded fault keeps the no-record, exit-1 contract.
 *
 * Privacy: the tool reads only the file named by --content, prints no path and no content hash, reads no
 * audio, and writes nothing. A refused load prints no record on stdout and exits non-zero; its refusal
 * detail goes to stderr and never names a path. This is observation evidence, not a compatibility,
 * accuracy or timing claim.
 *
 * Usage: superfriendo-observe --content PATH [--frames N] [--sample-pc N] [--profile ID] [--self-test]
 *   --content PATH  the content image to load and observe (required unless --self-test).
 *   --frames N      completed frames to advance through; default 1500, 0..1000000.
 *   --sample-pc N   optional; print the lazy header frame/pc/pbr/halt then one tab-separated row per
 *                   completed frame whose 0-based ordinal is a multiple of N (decimal 1..1000000;
 *                   absent = off). The header prints only when the first row does, so a refused load
 *                   still prints nothing on stdout; the six-key record still prints last.
 *   --profile ID    optional; default s0-ntsc-lorom.
 *   --self-test     run the classifier self-test and exit; the same self-test also runs at every start.
 * Exit: 0 a record line was printed; 1 a refused load or a facade failure; 2 usage or a read failure.
 */
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "superfriendo/superfriendo.h"

#ifndef SUPERFRIENDO_BUILD_ID
#error "SUPERFRIENDO_BUILD_ID must be defined (consumer/CMakeLists.txt requires it non-empty)"
#endif

/* The candidate scanline in clocks: one advance call cannot complete more than one field. */
#define OBSERVE_ADVANCE_UNITS 1364u
#define OBSERVE_DEFAULT_FRAMES 1500ul
#define OBSERVE_MAX_FRAMES 1000000ul
#define OBSERVE_MAX_SAMPLE_PC 1000000ul
#define OBSERVE_SEED 0x0123456789abcdefull
/* A frame is 1364 * 262 master clocks, so 264 advance calls of OBSERVE_ADVANCE_UNITS cover one frame
 * boundary with slack; used only to bound the loop when no frame ever completes. */
#define OBSERVE_CALLS_PER_FRAME 264u

static void *observe_alloc(void *ctx, uint32_t bytes) {
  (void)ctx;
  return malloc((size_t)bytes);
}

static void observe_free(void *ctx, void *ptr, uint32_t bytes) {
  (void)ctx;
  (void)bytes;
  free(ptr);
}

static int usage(const char *message) {
  fprintf(stderr, "superfriendo-observe: %s\n", message);
  fprintf(stderr, "usage: superfriendo-observe --content PATH [--frames N] [--sample-pc N] [--profile ID] [--self-test]\n");
  return 2;
}

/* Reads the content file. Returns 0 on failure, 1 when the whole file is in *out, and 2 when the file length exceeds
 * the facade's content cap: the caller refuses without allocating or reading a prefix, so *out is NULL and *size_out
 * is 0 (unlike the admission tool, this tool never needs the over-cap prefix). */
static int read_content(const char *path, uint8_t **out, uint32_t *size_out) {
  FILE *fp;
  long length;
  uint8_t *buf;
  size_t bytes;
  fp = fopen(path, "rb");
  if (fp == NULL) return 0;
  if (fseek(fp, 0L, SEEK_END) != 0) {
    fclose(fp);
    return 0;
  }
  length = ftell(fp);
  if (length < 0) {
    fclose(fp);
    return 0;
  }
  if ((unsigned long)length > (unsigned long)SUPERFRIENDO_S0_MAX_CONTENT_BYTES) {
    fclose(fp);
    *out = NULL;
    *size_out = 0u;
    return 2;
  }
  if (fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    return 0;
  }
  bytes = (size_t)length;
  buf = (uint8_t *)malloc(bytes > 0u ? bytes : 1u);
  if (buf == NULL) {
    fclose(fp);
    return 0;
  }
  if (bytes > 0u && fread(buf, 1u, bytes, fp) != bytes) {
    free(buf);
    fclose(fp);
    return 0;
  }
  fclose(fp);
  *out = buf;
  *size_out = (uint32_t)bytes;
  return 1;
}

/* Parses a strict non-negative decimal count in 0..max; returns 0 on any non-digit, sign or overflow. */
static int parse_count(const char *text, unsigned long max, unsigned long *out) {
  char *end = NULL;
  unsigned long value;
  if (text == NULL || text[0] == '\0') return 0;
  if (text[0] == '-' || text[0] == '+') return 0;
  errno = 0;
  value = strtoul(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0') return 0;
  if (value > max) return 0;
  *out = value;
  return 1;
}

/* Pure classifier: returns 1 when any pixel differs from backdrop, and writes the count of distinct
 * non-backdrop values. It walks the descriptor's height rows of stride bytes and decodes width 15-bit
 * little-endian pixels per row, so it never assumes 256x224 or a 2-byte stride. The caller must have
 * validated the descriptor and the buffer length before calling. A 32768-bit bitset covers every
 * 15-bit pixel value. */
static int classify_frame(const uint8_t *pixels, const superfriendo_video_desc *vd, uint32_t backdrop,
                          uint32_t *distinct_out) {
  uint8_t seen[32768u / 8u];
  uint32_t distinct = 0u;
  uint32_t y;
  uint32_t x;
  int visible = 0;
  memset(seen, 0, sizeof seen);
  for (y = 0u; y < vd->height; y++) {
    const uint8_t *row = pixels + (size_t)y * (size_t)vd->stride;
    for (x = 0u; x < vd->width; x++) {
      uint32_t px = (uint32_t)row[x * 2u] | ((uint32_t)(row[x * 2u + 1u] & 0x7Fu) << 8);
      if (px == backdrop) continue;
      visible = 1;
      if ((seen[px >> 3] & (uint8_t)(1u << (px & 7u))) == 0u) {
        seen[px >> 3] |= (uint8_t)(1u << (px & 7u));
        distinct++;
      }
    }
  }
  *distinct_out = distinct;
  return visible;
}

/* Pure category ladder with the locked precedence fault > advancing > halted > spinning. */
static const char *category_for(uint32_t fault_code, int visible, uint32_t halt) {
  if (fault_code != SUPERFRIENDO_FAULT_NONE) return "fault";
  if (visible != 0) return "advancing";
  if (halt != SUPERFRIENDO_HALT_RUN) return "halted";
  return "spinning";
}

/* A failed advance is a core fault only when superfriendo_read_fault reports a non-none code. The
 * public facade cannot raise a real core fault (all 256 opcodes are implemented and no clock setter
 * exists), so the self-test forces a first-fault record at this same decision seam, exactly as the
 * runner's --fault-selftest does. */
static int advance_failure_is_core_fault(const superfriendo_fault_info *fi) {
  return fi->code != SUPERFRIENDO_FAULT_NONE;
}

/* Formats the locked six-key record, including the trailing newline, into buf. Returns the snprintf
 * result so the caller can detect truncation. */
static int format_record(char *buf, size_t cap, uint64_t frames_observed, int visible_seen,
                         uint64_t first_visible, uint32_t distinct_at_first, uint32_t backdrop_at_first,
                         uint32_t halt_at_end, uint32_t fault_code) {
  char ordinal_buf[32];
  snprintf(ordinal_buf, sizeof ordinal_buf, "%" PRIu64, first_visible);
  return snprintf(buf, cap,
                  "frames_observed=%" PRIu64 "\tfirst_visible_frame=%s\tdistinct_nonbackdrop_at_first=%u"
                  "\tbackdrop_at_first=0x%04x\thalt_at_end=%u\tcategory=%s\n",
                  frames_observed, visible_seen != 0 ? ordinal_buf : "none", (unsigned)distinct_at_first,
                  (unsigned)backdrop_at_first, (unsigned)halt_at_end,
                  category_for(fault_code, visible_seen, halt_at_end));
}

/* The self-test frame buffer is file-scope so the 114688-byte image never sits on the stack. Its
 * descriptor matches the buffer exactly: 256x224 pixels, 2-byte stride, 15-bit little-endian. */
static uint8_t g_selftest_frame[256u * 224u * 2u];
static const superfriendo_video_desc g_selftest_video = {
    256u, 224u, SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE, 512u,
    SUPERFRIENDO_VIDEO_FIELD_NONINTERLACED, SUPERFRIENDO_VIDEO_REGION_NTSC, 0u};

/* Fills the whole frame with one 15-bit value, little-endian, the high bit of the odd byte masked (the
 * same 15-bit packed form classify_frame reads back). */
static void selftest_fill(uint32_t value) {
  uint32_t i;
  for (i = 0u; i < 256u * 224u; i++) {
    g_selftest_frame[i * 2u] = (uint8_t)(value & 0xFFu);
    g_selftest_frame[i * 2u + 1u] = (uint8_t)((value >> 8) & 0x7Fu);
  }
}

/* Writes one 15-bit value at a pixel index. */
static void selftest_pixel(uint32_t index, uint32_t value) {
  g_selftest_frame[index * 2u] = (uint8_t)(value & 0xFFu);
  g_selftest_frame[index * 2u + 1u] = (uint8_t)((value >> 8) & 0x7Fu);
}

/* Synthetic classifier self-test (OBS-02, OBS-03). Runs unconditionally at tool start and as the
 * required-lane CTest observe_classifier_self_test. Six hand-derived frame cases plus a four-tuple
 * category-precedence table. It prints its marker only when announce is nonzero (the --self-test mode);
 * on a normal run it stays silent on success so the tool prints exactly one record line. On the first
 * failing case it prints FAIL-REASON: observe.self-test <case> to stdout and returns 1. It reads no
 * content, calls no allocator hook and touches stdout only with its marker or a failure line. */
static int classifier_self_test(int announce) {
  const uint32_t backdrop = 0x1234u;
  uint32_t distinct = 0u;
  int visible;
  uint32_t i;
  int ordinal;
  int first_visible;
  uint32_t distinct_at_first;
  int cases = 0;

  /* 1: all-backdrop -> not visible, distinct 0. */
  selftest_fill(backdrop);
  visible = classify_frame(g_selftest_frame, &g_selftest_video, backdrop, &distinct);
  if (visible != 0 || distinct != 0u) {
    printf("FAIL-REASON: observe.self-test all-backdrop\n");
    return 1;
  }
  cases++;

  /* 2: solid non-backdrop -> visible, distinct 1. */
  selftest_fill(0x0F0Fu);
  visible = classify_frame(g_selftest_frame, &g_selftest_video, backdrop, &distinct);
  if (visible == 0 || distinct != 1u) {
    printf("FAIL-REASON: observe.self-test solid-nonbackdrop\n");
    return 1;
  }
  cases++;

  /* 3: solid black 0x0000 over a non-black backdrop -> visible, distinct 1 (a pixel differs from the
   * backdrop even though it is black). */
  selftest_fill(0x0000u);
  visible = classify_frame(g_selftest_frame, &g_selftest_video, backdrop, &distinct);
  if (visible == 0 || distinct != 1u) {
    printf("FAIL-REASON: observe.self-test solid-black\n");
    return 1;
  }
  cases++;

  /* 4: backdrop-majority frame with exactly eight distinct non-backdrop values, placed at pixel
   * indices 1..8 so pixel (0,0) stays the backdrop -> visible, distinct 8. This is the discriminator:
   * a modal heuristic sees the backdrop as dominant and a pixel-(0,0) heuristic sees the backdrop at
   * the corner; both misread the frame. */
  selftest_fill(backdrop);
  for (i = 0u; i < 8u; i++) selftest_pixel(i + 1u, 0x0001u + i);
  visible = classify_frame(g_selftest_frame, &g_selftest_video, backdrop, &distinct);
  if (visible == 0 || distinct != 8u) {
    printf("FAIL-REASON: observe.self-test backdrop-majority-eight\n");
    return 1;
  }
  cases++;

  /* 5: pixel (0,0) equals the backdrop while one distant pixel differs -> visible, distinct 1. A
   * corner-sampling heuristic reads the backdrop at (0,0) and reports not visible, so it fails here. */
  selftest_fill(backdrop);
  selftest_pixel(0u, backdrop);
  selftest_pixel(1000u, 0x0123u);
  visible = classify_frame(g_selftest_frame, &g_selftest_video, backdrop, &distinct);
  if (visible == 0 || distinct != 1u) {
    printf("FAIL-REASON: observe.self-test corner-backdrop-distant\n");
    return 1;
  }
  cases++;

  /* 6: three-frame sequence all-backdrop, all-backdrop, one non-backdrop pixel -> first-visible
   * ordinal 2, at-first count 1. Mirrors the run loop's first-visible tracking. */
  first_visible = -1;
  distinct_at_first = 0u;
  for (ordinal = 0; ordinal < 3; ordinal++) {
    selftest_fill(backdrop);
    if (ordinal == 2) selftest_pixel(0u, 0x0002u);
    visible = classify_frame(g_selftest_frame, &g_selftest_video, backdrop, &distinct);
    if (visible != 0 && first_visible < 0) {
      first_visible = ordinal;
      distinct_at_first = distinct;
    }
  }
  if (first_visible != 2 || distinct_at_first != 1u) {
    printf("FAIL-REASON: observe.self-test three-frame-ordinal\n");
    return 1;
  }
  cases++;

  /* Category precedence table: fault > advancing > halted > spinning, all four reachable. The fault
   * case also drives the production advance-failure decision and record printer with a forced
   * first-fault record (see advance_failure_is_core_fault), so a failed advance that carries a fault
   * is proved to print category=fault rather than exit without a record. */
  {
    superfriendo_fault_info fi;
    char line[256];
    memset(&fi, 0, sizeof fi);
    if (advance_failure_is_core_fault(&fi) != 0) {
      printf("FAIL-REASON: observe.self-test fault-decision-none\n");
      return 1;
    }
    fi.code = SUPERFRIENDO_FAULT_INVARIANT;
    if (advance_failure_is_core_fault(&fi) != 1) {
      printf("FAIL-REASON: observe.self-test fault-decision-fault\n");
      return 1;
    }
    if (format_record(line, sizeof line, 3u, 0, 0u, 0u, 0x0000u, SUPERFRIENDO_HALT_RUN,
                      SUPERFRIENDO_FAULT_INVARIANT) <= 0 ||
        strstr(line, "frames_observed=3\t") != line ||
        strstr(line, "\tcategory=fault\n") == NULL) {
      printf("FAIL-REASON: observe.self-test fault-record\n");
      return 1;
    }
  }
  if (strcmp(category_for(SUPERFRIENDO_FAULT_UNIMPLEMENTED, 1, SUPERFRIENDO_HALT_RUN), "fault") != 0) {
    printf("FAIL-REASON: observe.self-test category-fault\n");
    return 1;
  }
  cases++;
  if (strcmp(category_for(SUPERFRIENDO_FAULT_NONE, 1, SUPERFRIENDO_HALT_WAI), "advancing") != 0) {
    printf("FAIL-REASON: observe.self-test category-advancing\n");
    return 1;
  }
  cases++;
  if (strcmp(category_for(SUPERFRIENDO_FAULT_NONE, 0, SUPERFRIENDO_HALT_STP), "halted") != 0) {
    printf("FAIL-REASON: observe.self-test category-halted\n");
    return 1;
  }
  cases++;
  if (strcmp(category_for(SUPERFRIENDO_FAULT_NONE, 0, SUPERFRIENDO_HALT_RUN), "spinning") != 0) {
    printf("FAIL-REASON: observe.self-test category-spinning\n");
    return 1;
  }
  cases++;

  if (cases != 10) {
    printf("FAIL-REASON: observe.self-test case-count\n");
    return 1;
  }
  if (announce) printf("OBSERVE-SELFTEST ok cases=10\n");
  return 0;
}

int main(int argc, char **argv) {
  const char *content = NULL;
  const char *profile = "s0-ntsc-lorom";
  unsigned long frames = OBSERVE_DEFAULT_FRAMES;
  unsigned long sample_pc = 0ul;
  int sample_header_printed = 0;
  int self_test = 0;
  uint8_t *bytes = NULL;
  uint32_t size = 0u;
  superfriendo_allocator alloc = {NULL, observe_alloc, observe_free};
  superfriendo_machine *machine = NULL;
  const char *refusal = NULL;
  superfriendo_status status;
  superfriendo_progress progress;
  superfriendo_observation obs;
  superfriendo_fault_info fault;
  superfriendo_video_desc vd;
  uint8_t *video = NULL;
  uint32_t video_capacity = 0u;
  uint32_t needed = 0u;
  uint64_t frames_target;
  uint64_t max_calls;
  uint64_t call;
  uint64_t prev_frames = 0u;
  uint64_t frames_observed = 0u;
  uint64_t first_visible = 0u;
  uint32_t distinct_at_first = 0u;
  uint32_t backdrop_at_first = 0u;
  uint32_t halt_at_end = SUPERFRIENDO_HALT_RUN;
  uint32_t fault_code = SUPERFRIENDO_FAULT_NONE;
  int visible_seen = 0;
  int self_test_mode;
  int i;

  /* The self-test runs unconditionally at tool start, before any content read. Its marker prints only in
   * the --self-test mode so a normal run still prints exactly one record line. */
  self_test_mode = (argc == 2 && strcmp(argv[1], "--self-test") == 0);
  if (classifier_self_test(self_test_mode) != 0) return 1;
  if (self_test_mode) return 0;

  for (i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--content") == 0) {
      if (i + 1 >= argc) return usage("--content needs a path");
      content = argv[++i];
    } else if (strcmp(argv[i], "--frames") == 0) {
      if (i + 1 >= argc || !parse_count(argv[++i], OBSERVE_MAX_FRAMES, &frames))
        return usage("--frames needs a count in 0..1000000");
    } else if (strcmp(argv[i], "--sample-pc") == 0) {
      if (i + 1 >= argc || !parse_count(argv[++i], OBSERVE_MAX_SAMPLE_PC, &sample_pc) || sample_pc == 0ul)
        return usage("--sample-pc needs a count in 1..1000000");
    } else if (strcmp(argv[i], "--profile") == 0) {
      if (i + 1 >= argc) return usage("--profile needs an id");
      profile = argv[++i];
    } else if (strcmp(argv[i], "--self-test") == 0) {
      self_test = 1;
    } else {
      return usage("unknown argument");
    }
  }
  /* The exact `--self-test` invocation returned above after printing its marker. A `--self-test` that
   * appears beside other arguments runs the self-test silently and exits 0; it is not a record mode. */
  if (self_test) return 0;
  if (content == NULL) return usage("--content is required");

  {
    int read_status = read_content(content, &bytes, &size);
    if (read_status == 0) return usage("cannot read the content file");
    if (read_status == 2) {
      /* A refused load prints no record and exits non-zero; the refusal detail never names a path. */
      fprintf(stderr, "superfriendo-observe: content exceeds the %u-byte cap\n",
              (unsigned)SUPERFRIENDO_S0_MAX_CONTENT_BYTES);
      free(bytes);
      return 1;
    }
  }

  status = superfriendo_create(profile, &alloc, &machine, &refusal);
  if (status != SUPERFRIENDO_OK || machine == NULL) {
    fprintf(stderr, "superfriendo-observe: create failed status=%s reason=%s\n",
            superfriendo_status_name(status), refusal != NULL ? refusal : "none");
    free(bytes);
    return 1;
  }

  status = superfriendo_load(machine, bytes, size, OBSERVE_SEED, &refusal);
  free(bytes); /* superfriendo_load copies the content; the tool's buffer is no longer needed */
  bytes = NULL;
  if (status == SUPERFRIENDO_UNSUPPORTED) {
    fprintf(stderr, "superfriendo-observe: load refused reason=%s\n", refusal != NULL ? refusal : "none");
    (void)superfriendo_destroy(&machine);
    return 1;
  }
  if (status != SUPERFRIENDO_OK) {
    fprintf(stderr, "superfriendo-observe: load failed status=%s\n", superfriendo_status_name(status));
    (void)superfriendo_destroy(&machine);
    return 1;
  }

  frames_target = (uint64_t)frames;
  max_calls = (frames_target + 2u) * (uint64_t)OBSERVE_CALLS_PER_FRAME;
  memset(&progress, 0, sizeof progress);
  for (call = 0u; call < max_calls && frames_observed < frames_target; call++) {
    status = superfriendo_advance(machine, OBSERVE_ADVANCE_UNITS, &progress);
    if (status != SUPERFRIENDO_OK) {
      /* A core fault surfaces here as BAD_STATE: read the first-fault record before treating the
       * failure as generic. A recorded fault falls through to the final observation and prints the
       * record with category=fault; any other failure keeps the no-record, exit-1 contract. */
      if (superfriendo_read_fault(machine, &fault) == SUPERFRIENDO_OK &&
          advance_failure_is_core_fault(&fault)) {
        fault_code = fault.code;
        break;
      }
      fprintf(stderr, "superfriendo-observe: advance failed status=%s\n", superfriendo_status_name(status));
      free(video);
      (void)superfriendo_destroy(&machine);
      return 1;
    }
    if (progress.frames <= prev_frames) continue; /* no frame completed on this call */
    prev_frames = progress.frames;
    frames_observed = progress.frames;

    status = superfriendo_read_observation(machine, &obs);
    if (status != SUPERFRIENDO_OK) {
      fprintf(stderr, "superfriendo-observe: read_observation failed status=%s\n", superfriendo_status_name(status));
      free(video);
      (void)superfriendo_destroy(&machine);
      return 1;
    }

    /* Sampled pc/pbr/halt mode (Phase 73; STALL-01): print the lazy header once, then one row for
     * every completed frame whose 0-based ordinal is a multiple of --sample-pc N. The header prints
     * only when the first row does, so a refused load still prints nothing on stdout. */
    if (sample_pc != 0ul && ((progress.frames - 1u) % (uint64_t)sample_pc) == 0u) {
      if (sample_header_printed == 0) {
        fputs("frame\tpc\tpbr\thalt\n", stdout);
        sample_header_printed = 1;
      }
      printf("%" PRIu64 "\t0x%04x\t0x%02x\t%u\n", progress.frames - 1u, (unsigned)obs.pc, (unsigned)obs.pbr,
             (unsigned)obs.halt);
    }

    status = superfriendo_read_video(machine, &vd, NULL, 0u, &needed);
    if (status != SUPERFRIENDO_OK) {
      fprintf(stderr, "superfriendo-observe: read_video size query failed status=%s\n", superfriendo_status_name(status));
      free(video);
      (void)superfriendo_destroy(&machine);
      return 1;
    }
    if (needed > video_capacity) {
      uint8_t *grown = (uint8_t *)realloc(video, (size_t)needed);
      if (grown == NULL) {
        fprintf(stderr, "superfriendo-observe: cannot allocate %u video bytes\n", (unsigned)needed);
        free(video);
        (void)superfriendo_destroy(&machine);
        return 1;
      }
      video = grown;
      video_capacity = needed;
    }
    status = superfriendo_read_video(machine, &vd, video, video_capacity, &needed);
    if (status != SUPERFRIENDO_OK) {
      fprintf(stderr, "superfriendo-observe: read_video copy failed status=%s\n", superfriendo_status_name(status));
      free(video);
      (void)superfriendo_destroy(&machine);
      return 1;
    }
    /* The classifier trusts the descriptor, so reject any geometry or format the scan cannot read
     * safely: a non-15-bit format, a zero dimension, a stride narrower than one 15-bit row, or a
     * stride*height larger than the bytes the facade copied. */
    {
      uint64_t row_bytes = (uint64_t)vd.width * 2u;
      uint64_t required = (uint64_t)vd.stride * (uint64_t)vd.height;
      if (vd.format != SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE || vd.width == 0u || vd.height == 0u ||
          (uint64_t)vd.stride < row_bytes || required > (uint64_t)needed) {
        fprintf(stderr,
                "superfriendo-observe: unsupported video descriptor width=%u height=%u stride=%u format=%u needed=%u\n",
                (unsigned)vd.width, (unsigned)vd.height, (unsigned)vd.stride, (unsigned)vd.format,
                (unsigned)needed);
        free(video);
        (void)superfriendo_destroy(&machine);
        return 1;
      }
    }

    {
      uint32_t distinct = 0u;
      int frame_visible = classify_frame(video, &vd, obs.backdrop_rgb565, &distinct);
      if (frame_visible != 0 && visible_seen == 0) {
        visible_seen = 1;
        first_visible = progress.frames - 1u;
        distinct_at_first = distinct;
        backdrop_at_first = obs.backdrop_rgb565;
      }
    }
  }

  /* The halt and, when nothing was visible, the backdrop are read at the final boundary. */
  status = superfriendo_read_observation(machine, &obs);
  if (status != SUPERFRIENDO_OK) {
    fprintf(stderr, "superfriendo-observe: final read_observation failed status=%s\n", superfriendo_status_name(status));
    free(video);
    (void)superfriendo_destroy(&machine);
    return 1;
  }
  halt_at_end = obs.halt;
  if (visible_seen == 0) {
    distinct_at_first = 0u;
    backdrop_at_first = obs.backdrop_rgb565;
  }

  {
    char record[256];
    if (format_record(record, sizeof record, frames_observed, visible_seen, first_visible, distinct_at_first,
                      backdrop_at_first, halt_at_end, fault_code) <= 0) {
      fprintf(stderr, "superfriendo-observe: cannot format the record\n");
      free(video);
      (void)superfriendo_destroy(&machine);
      return 1;
    }
    fputs(record, stdout);
  }

  free(video);
  (void)superfriendo_destroy(&machine);
  return 0;
}
