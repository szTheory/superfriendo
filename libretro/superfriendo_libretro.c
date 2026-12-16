#include "libretro.h"
#include <superfriendo/superfriendo.h>

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SUPERFRIENDO_RETRO_WIDTH 256u
#define SUPERFRIENDO_RETRO_HEIGHT 224u
#define SUPERFRIENDO_RETRO_RAW_STRIDE (SUPERFRIENDO_RETRO_WIDTH * 2u)
#define SUPERFRIENDO_RETRO_RAW_BYTES (SUPERFRIENDO_RETRO_RAW_STRIDE * SUPERFRIENDO_RETRO_HEIGHT)
#define SUPERFRIENDO_RETRO_XRGB_STRIDE (SUPERFRIENDO_RETRO_WIDTH * 4u)
#define SUPERFRIENDO_RETRO_XRGB_PIXELS (SUPERFRIENDO_RETRO_WIDTH * SUPERFRIENDO_RETRO_HEIGHT)
#define SUPERFRIENDO_RETRO_AUDIO_MAX_FRAMES 8192u
#define SUPERFRIENDO_RETRO_AUDIO_BACKLOG_FRAMES 8192u
#define SUPERFRIENDO_RETRO_AUDIO_QUEUE_FRAMES (SUPERFRIENDO_RETRO_AUDIO_MAX_FRAMES + SUPERFRIENDO_RETRO_AUDIO_BACKLOG_FRAMES)
#define SUPERFRIENDO_RETRO_RUN_CLOCKS UINT64_C(357368)
#define SUPERFRIENDO_RETRO_POWER_SEED UINT64_C(0x0123456789abcdef)
#define SUPERFRIENDO_RETRO_REPORT_BYTES 16u
/* Largest path buffer the shared validator accepts (capacity, so the longest accepted path is one
 * byte shorter). The frame-at stack path is frame_at_prefix[1024] plus ".<ordinal>.rgb565" (16 bytes),
 * so 1040 covers every caller and keeps the validator's fixed parent/probe buffers exact. */
#define SUPERFRIENDO_RETRO_EXPORT_PATH_MAX 1040u
#define SUPERFRIENDO_RETRO_FRAME_AT_ORDINALS 16u
#define SUPERFRIENDO_RETRO_FRAME_AT_MAX_ORDINAL 1000000u
/* Audio-export cap unit is one audio delivery run (one retro_run that produced audio), not one sample
 * frame. The default 600 runs is about ten seconds at 32 kHz on the boot workload (~532 frames/run). */
#define SUPERFRIENDO_RETRO_AUDIO_EXPORT_DEFAULT_RUNS 600u
#define SUPERFRIENDO_RETRO_AUDIO_EXPORT_MAX_RUNS 100000u

typedef struct superfriendo_retro_context {
  retro_environment_t environment;
  retro_video_refresh_t video;
  retro_audio_sample_batch_t audio_batch;
  retro_input_poll_t input_poll;
  retro_input_state_t input_state;
  retro_log_printf_t log;
  uint32_t log_to_stderr;
  char frame_export_path[1024];
  uint32_t frame_export_enabled;
  char frame_at_prefix[1024];
  uint32_t frame_at_enabled;
  uint32_t frame_at_ordinals[SUPERFRIENDO_RETRO_FRAME_AT_ORDINALS];
  uint32_t frame_at_count;
  char audio_export_path[1024];
  uint32_t audio_export_enabled;
  uint32_t audio_run_cap;
  uint32_t audio_runs_written;
  uint32_t audio_capped;
  uint32_t audio_failed;
  int audio_fd;
  char audio_temp_path[1040];
  uint32_t video_real_count;
  superfriendo_machine *machine;
  uint8_t *content;
  uint32_t content_size;
  uint32_t operation_active;
  superfriendo_progress progress;
  uint64_t run_count;
  uint32_t first_run_logged;
  uint32_t fault_logged;
  uint32_t controller_device;
  uint32_t can_dupe;
  uint32_t audio_head;
  uint32_t audio_count;
  uint32_t audio_delivery_failed;
  int16_t audio_queue[SUPERFRIENDO_RETRO_AUDIO_QUEUE_FRAMES * 2u];
  uint8_t video_raw[SUPERFRIENDO_RETRO_RAW_BYTES];
  uint32_t video_xrgb[SUPERFRIENDO_RETRO_XRGB_PIXELS];
  uint8_t audio_raw[SUPERFRIENDO_RETRO_AUDIO_MAX_FRAMES * 4u];
} superfriendo_retro_context;

/* The finaliser's audio_export_enabled guard keeps a context that never opened a stream inert, including
 * the retro_deinit a frontend issues before the first retro_init. The context stays zero-initialised so its
 * ~446 KB of frame/audio buffers remain in __bss; a designated .audio_fd = -1 initialiser would promote the
 * whole context into file-backed __data and quadruple the module size for no behavioural gain. */
static superfriendo_retro_context g_retro;

static void superfriendo_retro_audio_export_append(const uint8_t *bytes, uint32_t length);
static void superfriendo_retro_audio_export_finalise(void);

/* profile-rule-begin */
static const char *profile_for(const uint8_t *bytes, size_t size) {
  return (size > (size_t)0x7fd6u && bytes[0x7fd6u] == 0x02u) ? "s0-ntsc-lorom-sram" : "s0-ntsc-lorom";
}
/* profile-rule-end */

#if defined(SUPERFRIENDO_LIBRETRO_TESTING)
typedef struct superfriendo_retro_test_allocator_state {
  uint64_t attempts;
  uint64_t allocations;
  uint64_t frees;
  uint64_t live_allocations;
  uint64_t live_bytes;
  uint64_t accounting_errors;
  uint64_t fail_at;
} superfriendo_retro_test_allocator_state;

static superfriendo_retro_test_allocator_state g_test_allocator;
static uint32_t g_test_swap_channels;

static void *superfriendo_retro_allocate(size_t bytes) {
  void *ptr;
  g_test_allocator.attempts++;
  if (g_test_allocator.fail_at != 0u && g_test_allocator.attempts == g_test_allocator.fail_at) return NULL;
  ptr = malloc(bytes);
  if (ptr != NULL) {
    g_test_allocator.allocations++;
    g_test_allocator.live_allocations++;
    g_test_allocator.live_bytes += (uint64_t)bytes;
  }
  return ptr;
}

static void superfriendo_retro_deallocate(void *ptr, size_t bytes) {
  if (ptr == NULL) return;
  g_test_allocator.frees++;
  if (g_test_allocator.live_allocations == 0u || (uint64_t)bytes > g_test_allocator.live_bytes) {
    g_test_allocator.accounting_errors++;
  } else {
    g_test_allocator.live_allocations--;
    g_test_allocator.live_bytes -= (uint64_t)bytes;
  }
  free(ptr);
}

#define SUPERFRIENDO_RETRO_TEST_API __attribute__((visibility("default")))

SUPERFRIENDO_RETRO_TEST_API void superfriendo_libretro_test_reset_allocator(void) {
  if (g_test_allocator.live_allocations != 0u || g_test_allocator.live_bytes != 0u) {
    g_test_allocator.accounting_errors++;
    return;
  }
  memset(&g_test_allocator, 0, sizeof g_test_allocator);
}

SUPERFRIENDO_RETRO_TEST_API void superfriendo_libretro_test_fail_allocation_at(uint64_t ordinal) {
  g_test_allocator.attempts = 0u;
  g_test_allocator.fail_at = ordinal;
}

SUPERFRIENDO_RETRO_TEST_API void superfriendo_libretro_test_get_allocator(uint64_t *attempts, uint64_t *allocations,
                                                        uint64_t *frees, uint64_t *live_allocations,
                                                        uint64_t *live_bytes, uint64_t *errors) {
  if (attempts != NULL) *attempts = g_test_allocator.attempts;
  if (allocations != NULL) *allocations = g_test_allocator.allocations;
  if (frees != NULL) *frees = g_test_allocator.frees;
  if (live_allocations != NULL) *live_allocations = g_test_allocator.live_allocations;
  if (live_bytes != NULL) *live_bytes = g_test_allocator.live_bytes;
  if (errors != NULL) *errors = g_test_allocator.accounting_errors;
}
#else
static void *superfriendo_retro_allocate(size_t bytes) {
  return malloc(bytes);
}

static void superfriendo_retro_deallocate(void *ptr, size_t bytes) {
  (void)bytes;
  free(ptr);
}
#endif

static uint32_t superfriendo_retro_begin_operation(void) {
  if (g_retro.operation_active != 0u) return 0u;
  g_retro.operation_active = 1u;
  return 1u;
}

static void superfriendo_retro_end_operation(void) {
  g_retro.operation_active = 0u;
}

static void *superfriendo_retro_alloc(void *ctx, uint32_t bytes) {
  (void)ctx;
  return superfriendo_retro_allocate((size_t)bytes);
}

static void superfriendo_retro_free(void *ctx, void *ptr, uint32_t bytes) {
  (void)ctx;
  superfriendo_retro_deallocate(ptr, (size_t)bytes);
}

static void superfriendo_retro_log(enum retro_log_level level, const char *format, ...) {
  char message[512];
  va_list args;
  int written;
  if (format == NULL || (g_retro.log == NULL && g_retro.log_to_stderr == 0u)) return;
  va_start(args, format);
  written = vsnprintf(message, sizeof message, format, args);
  va_end(args);
  if (written < 0) return;
  message[sizeof message - 1u] = '\0';
  if (g_retro.log != NULL) g_retro.log(level, "%s", message);
  /* Opt-in mirror for bounded frontend diagnostics whose log callback is absent. */
  if (g_retro.log_to_stderr != 0u) {
    (void)fprintf(stderr, "[SUPERFRIENDO-STDERR] %s", message);
    (void)fflush(stderr);
  }
}

static uint16_t superfriendo_retro_u16le(const uint8_t *bytes) {
  return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8u));
}

static uint8_t superfriendo_retro_scale5(uint32_t channel) {
  return (uint8_t)((channel << 3u) | (channel >> 2u));
}

static uint32_t superfriendo_retro_xrgb(uint16_t pixel) {
  uint32_t red = superfriendo_retro_scale5((uint32_t)pixel & 31u);
  uint32_t green = superfriendo_retro_scale5(((uint32_t)pixel >> 5u) & 31u);
  uint32_t blue = superfriendo_retro_scale5(((uint32_t)pixel >> 10u) & 31u);
#if defined(SUPERFRIENDO_LIBRETRO_TESTING)
  if (g_test_swap_channels != 0u) return (red) | (green << 8u) | (blue << 16u);
#endif
  return (red << 16u) | (green << 8u) | blue;
}

enum superfriendo_retro_video_result {
  SUPERFRIENDO_RETRO_VIDEO_OK = 0u,
  SUPERFRIENDO_RETRO_VIDEO_DESCRIPTOR = 1u,
  SUPERFRIENDO_RETRO_VIDEO_EXTENT = 2u,
  SUPERFRIENDO_RETRO_VIDEO_OUTPUT_CAPACITY = 3u,
  SUPERFRIENDO_RETRO_VIDEO_PIXEL = 4u
};

static uint32_t superfriendo_retro_convert_video(const superfriendo_video_desc *desc, const uint8_t *raw,
                                        uint32_t raw_bytes, uint32_t *xrgb, uint32_t xrgb_pixels) {
  uint64_t expected_bytes;
  uint32_t x;
  uint32_t y;
  if (desc == NULL || desc->width != SUPERFRIENDO_RETRO_WIDTH || desc->height != SUPERFRIENDO_RETRO_HEIGHT ||
      desc->format != SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE || desc->stride != SUPERFRIENDO_RETRO_RAW_STRIDE)
    return SUPERFRIENDO_RETRO_VIDEO_DESCRIPTOR;
  if (desc->height == 0u || desc->stride > UINT32_MAX / desc->height)
    return SUPERFRIENDO_RETRO_VIDEO_EXTENT;
  expected_bytes = (uint64_t)desc->stride * (uint64_t)desc->height;
  if (expected_bytes != (uint64_t)raw_bytes || expected_bytes != (uint64_t)SUPERFRIENDO_RETRO_RAW_BYTES || raw == NULL)
    return SUPERFRIENDO_RETRO_VIDEO_EXTENT;
  if (xrgb == NULL || xrgb_pixels < SUPERFRIENDO_RETRO_XRGB_PIXELS)
    return SUPERFRIENDO_RETRO_VIDEO_OUTPUT_CAPACITY;
  /* Validate the whole source before publishing any converted pixel. */
  for (y = 0u; y < desc->height; ++y) {
    for (x = 0u; x < desc->width; ++x) {
      size_t raw_at = (size_t)y * (size_t)desc->stride + (size_t)x * 2u;
      if ((superfriendo_retro_u16le(&raw[raw_at]) & UINT16_C(0x8000)) != 0u)
        return SUPERFRIENDO_RETRO_VIDEO_PIXEL;
    }
  }
  for (y = 0u; y < desc->height; ++y) {
    for (x = 0u; x < desc->width; ++x) {
      size_t raw_at = (size_t)y * (size_t)desc->stride + (size_t)x * 2u;
      size_t pixel_at = (size_t)y * (size_t)desc->width + (size_t)x;
      xrgb[pixel_at] = superfriendo_retro_xrgb(superfriendo_retro_u16le(&raw[raw_at]));
    }
  }
  return SUPERFRIENDO_RETRO_VIDEO_OK;
}

static void superfriendo_retro_clear_transient(void) {
  g_retro.progress = (superfriendo_progress){0};
  g_retro.run_count = 0u;
  g_retro.first_run_logged = 0u;
  g_retro.audio_head = 0u;
  g_retro.audio_count = 0u;
  g_retro.audio_delivery_failed = 0u;
  g_retro.video_real_count = 0u;
  /* fault_logged is deliberately NOT reset here: retro_reset also calls this helper, and a reset inside one
   * load-to-unload session must not re-arm the one-shot fault line. It is reset in retro_init and
   * retro_load_game (session start) instead. */
}

/* Pure formatter for the first-fault line: numeric fields only, no host time, path, pointer or environment
 * data, so the line is deterministic. Returns 1 when the whole line plus its NUL fits in `capacity` and 0
 * otherwise, leaving the buffer empty on failure (a truncated prefix is never published). */
static uint32_t superfriendo_retro_format_fault(const superfriendo_fault_info *info, char *out, size_t capacity) {
  int written;
  if (info == NULL || out == NULL || capacity == 0u) return 0u;
  out[0] = '\0';
  written = snprintf(out, capacity,
                     "superfriendo:fault code=%u stage=%u pc=%06x pbr=%02x opcode=%u clock=%" PRIu64 "\n",
                     info->code, info->stage, info->pc, info->pbr, info->opcode, info->clock);
  if (written < 0 || (size_t)written >= capacity) {
    out[0] = '\0';
    return 0u;
  }
  return 1u;
}

/* Shared guard + format + emit used by the real advance-failure branch and the test-only hook. Returns 1
 * only when it emitted the line. One-shot per load-to-unload session via g_retro.fault_logged; silent for
 * SUPERFRIENDO_FAULT_NONE. Emits through superfriendo_retro_log so the opt-in SUPERFRIENDO_LIBRETRO_LOG_STDERR mirror applies. */
static uint32_t superfriendo_retro_log_fault_record(const superfriendo_fault_info *info) {
  char line[160];
  if (g_retro.fault_logged != 0u) return 0u;
  if (info == NULL || info->code == SUPERFRIENDO_FAULT_NONE) return 0u;
  if (superfriendo_retro_format_fault(info, line, sizeof line) == 0u) return 0u;
  g_retro.fault_logged = 1u;
  superfriendo_retro_log(RETRO_LOG_ERROR, "%s", line);
  return 1u;
}

/* Real advance-failure site: read the first-fault record through the facade and delegate to the shared
 * record helper. Only the record acquisition differs from the test hook. */
static void superfriendo_retro_log_fault_once(void) {
  superfriendo_fault_info info;
  if (g_retro.fault_logged != 0u) return;
  if (g_retro.machine == NULL) return;
  if (superfriendo_read_fault(g_retro.machine, &info) != SUPERFRIENDO_OK) return;
  (void)superfriendo_retro_log_fault_record(&info);
}

static void superfriendo_retro_release_session(void) {
  if (g_retro.machine != NULL) (void)superfriendo_destroy(&g_retro.machine);
  superfriendo_retro_deallocate(g_retro.content, (size_t)g_retro.content_size);
  g_retro.content = NULL;
  g_retro.content_size = 0u;
  g_retro.machine = NULL;
  superfriendo_retro_clear_transient();
}

static superfriendo_status superfriendo_retro_sram_view(uint8_t **bytes, uint32_t *size) {
  if (bytes == NULL || size == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (g_retro.machine == NULL) return SUPERFRIENDO_BAD_STATE;
  return superfriendo_sram_view(g_retro.machine, bytes, size);
}

static uint32_t superfriendo_retro_read_pad(void) {
  static const unsigned ids[12] = {
      RETRO_DEVICE_ID_JOYPAD_B, RETRO_DEVICE_ID_JOYPAD_Y,
      RETRO_DEVICE_ID_JOYPAD_SELECT, RETRO_DEVICE_ID_JOYPAD_START,
      RETRO_DEVICE_ID_JOYPAD_UP, RETRO_DEVICE_ID_JOYPAD_DOWN,
      RETRO_DEVICE_ID_JOYPAD_LEFT, RETRO_DEVICE_ID_JOYPAD_RIGHT,
      RETRO_DEVICE_ID_JOYPAD_A, RETRO_DEVICE_ID_JOYPAD_X,
      RETRO_DEVICE_ID_JOYPAD_L, RETRO_DEVICE_ID_JOYPAD_R};
  uint32_t mask = 0u;
  uint32_t bit;
  if (g_retro.input_state == NULL || g_retro.controller_device != RETRO_DEVICE_JOYPAD) return 0u;
  for (bit = 0u; bit < 12u; ++bit) {
    if (g_retro.input_state(0u, RETRO_DEVICE_JOYPAD, 0u, ids[bit]) != 0)
      mask |= UINT32_C(1) << bit;
  }
  return mask;
}

static uint32_t superfriendo_retro_read_report(void) {
  uint8_t report[SUPERFRIENDO_RETRO_REPORT_BYTES];
  uint32_t needed = 0u;
  superfriendo_status status = superfriendo_read_report(g_retro.machine, report, sizeof report, &needed);
  if (status != SUPERFRIENDO_OK || needed != SUPERFRIENDO_RETRO_REPORT_BYTES) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=guest-report status=%s needed=%" PRIu32 "\n",
                  superfriendo_status_name(status), needed);
    return 0u;
  }
  superfriendo_retro_log(RETRO_LOG_INFO,
                "superfriendo:guest run=%" PRIu64 " version=%u verdict=0x%04x failures=0x%04x manual=0x%04x auto=0x%04x flags=0x%04x nmi=%u irq=%u ppu_tile=%u\n",
                g_retro.run_count, (unsigned)report[0], (unsigned)superfriendo_retro_u16le(&report[1]),
                (unsigned)superfriendo_retro_u16le(&report[3]), (unsigned)superfriendo_retro_u16le(&report[5]),
                (unsigned)superfriendo_retro_u16le(&report[7]), (unsigned)superfriendo_retro_u16le(&report[9]),
                (unsigned)superfriendo_retro_u16le(&report[11]), (unsigned)superfriendo_retro_u16le(&report[13]),
                (unsigned)(report[15] & 1u));
  return 1u;
}

static uint32_t superfriendo_retro_read_video(superfriendo_video_desc *out_desc, uint32_t *out_bytes) {
  superfriendo_video_desc desc = {0};
  uint32_t needed = 0u;
  uint64_t expected_bytes;
  uint32_t conversion_result;
  superfriendo_status status = superfriendo_read_video(g_retro.machine, &desc, NULL, 0u, &needed);
  if (status != SUPERFRIENDO_OK || desc.width != SUPERFRIENDO_RETRO_WIDTH || desc.height != SUPERFRIENDO_RETRO_HEIGHT ||
      desc.format != SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE || desc.stride != SUPERFRIENDO_RETRO_RAW_STRIDE ||
      desc.stride > UINT32_MAX / desc.height) {
    superfriendo_retro_log(RETRO_LOG_ERROR,
                  "superfriendo:error code=video-descriptor status=%s width=%" PRIu32 " height=%" PRIu32
                  " stride=%" PRIu32 " format=%" PRIu32 "\n",
                  superfriendo_status_name(status), desc.width, desc.height, desc.stride, desc.format);
    return 0u;
  }
  expected_bytes = (uint64_t)desc.stride * (uint64_t)desc.height;
  if (expected_bytes != (uint64_t)needed || needed != SUPERFRIENDO_RETRO_RAW_BYTES ||
      needed > (uint32_t)sizeof g_retro.video_raw) {
    superfriendo_retro_log(RETRO_LOG_ERROR,
                  "superfriendo:error code=video-extent needed=%" PRIu32 " expected=%" PRIu64 "\n",
                  needed, expected_bytes);
    return 0u;
  }
  status = superfriendo_read_video(g_retro.machine, &desc, g_retro.video_raw,
                          (uint32_t)sizeof g_retro.video_raw, &needed);
  if (status != SUPERFRIENDO_OK || needed != SUPERFRIENDO_RETRO_RAW_BYTES) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=video-copy status=%s needed=%" PRIu32 "\n",
                  superfriendo_status_name(status), needed);
    return 0u;
  }
  conversion_result = superfriendo_retro_convert_video(&desc, g_retro.video_raw, needed,
                                                g_retro.video_xrgb, SUPERFRIENDO_RETRO_XRGB_PIXELS);
  if (conversion_result != SUPERFRIENDO_RETRO_VIDEO_OK) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=video-convert result=%" PRIu32 "\n",
                  conversion_result);
    return 0u;
  }
  *out_desc = desc;
  *out_bytes = needed;
  return 1u;
}

static uint32_t superfriendo_retro_read_audio(superfriendo_audio_desc *out_desc, uint32_t *out_bytes) {
  superfriendo_audio_desc desc = {0};
  uint32_t needed = 0u;
  uint64_t expected_bytes;
  superfriendo_status status = superfriendo_read_audio(g_retro.machine, &desc, NULL, 0u, &needed);
  if (status != SUPERFRIENDO_OK || desc.format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO || desc.channels != 2u ||
      desc.rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ || desc.samples > SUPERFRIENDO_RETRO_AUDIO_MAX_FRAMES) {
    superfriendo_retro_log(RETRO_LOG_ERROR,
                  "superfriendo:error code=audio-descriptor status=%s format=%" PRIu32 " channels=%" PRIu32
                  " rate=%" PRIu32 " samples=%" PRIu32 "\n",
                  superfriendo_status_name(status), desc.format, desc.channels, desc.rate, desc.samples);
    return 0u;
  }
  expected_bytes = (uint64_t)desc.samples * UINT64_C(4);
  if (expected_bytes != (uint64_t)needed || expected_bytes > (uint64_t)sizeof g_retro.audio_raw) {
    superfriendo_retro_log(RETRO_LOG_ERROR,
                  "superfriendo:error code=audio-extent needed=%" PRIu32 " expected=%" PRIu64 "\n",
                  needed, expected_bytes);
    return 0u;
  }
  status = superfriendo_read_audio(g_retro.machine, &desc, g_retro.audio_raw,
                          (uint32_t)sizeof g_retro.audio_raw, &needed);
  if (status != SUPERFRIENDO_OK || expected_bytes != (uint64_t)needed) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-copy status=%s needed=%" PRIu32 "\n",
                  superfriendo_status_name(status), needed);
    return 0u;
  }
  *out_desc = desc;
  *out_bytes = needed;
  return 1u;
}

static uint32_t superfriendo_retro_deliver_audio(const superfriendo_audio_desc *desc, const uint8_t *raw, uint32_t byte_count) {
  uint32_t frame;
  uint32_t offered = 0u;
  uint32_t contiguous;
  size_t accepted = 0u;
  uint32_t capacity = SUPERFRIENDO_RETRO_AUDIO_QUEUE_FRAMES;
  uint32_t nonzero = 0u;
  uint64_t expected_bytes;
  if (desc == NULL || desc->format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO || desc->channels != 2u ||
      desc->rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ || desc->samples > SUPERFRIENDO_RETRO_AUDIO_MAX_FRAMES) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-descriptor\n");
    g_retro.audio_delivery_failed = 1u;
    return 0u;
  }
  expected_bytes = (uint64_t)desc->samples * UINT64_C(4);
  if (expected_bytes > (uint64_t)sizeof g_retro.audio_raw || expected_bytes != (uint64_t)byte_count ||
      (expected_bytes > 0u && raw == NULL)) {
    superfriendo_retro_log(RETRO_LOG_ERROR,
                  "superfriendo:error code=audio-extent bytes=%" PRIu32 " expected=%" PRIu64 "\n",
                  byte_count, expected_bytes);
    g_retro.audio_delivery_failed = 1u;
    return 0u;
  }
  if (g_retro.audio_delivery_failed != 0u) return 0u;
  if (g_retro.audio_head >= capacity || g_retro.audio_count > capacity) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-queue-state head=%" PRIu32 " pending=%" PRIu32 "\n",
                  g_retro.audio_head, g_retro.audio_count);
    g_retro.audio_delivery_failed = 1u;
    return 0u;
  }
  if (g_retro.audio_batch != NULL && desc->samples > capacity - g_retro.audio_count) {
    superfriendo_retro_log(RETRO_LOG_ERROR,
                  "superfriendo:error code=audio-queue-full pending=%" PRIu32 " new=%" PRIu32 " capacity=%" PRIu32 "\n",
                  g_retro.audio_count, desc->samples, capacity);
    g_retro.audio_delivery_failed = 1u;
    return 0u;
  }
  for (frame = 0u; frame < desc->samples; ++frame) {
    uint32_t byte_at = frame * 4u;
    uint16_t left_bits = superfriendo_retro_u16le(&raw[byte_at]);
    uint16_t right_bits = superfriendo_retro_u16le(&raw[byte_at + 2u]);
    int32_t left_value = left_bits < UINT16_C(0x8000) ? (int32_t)left_bits : (int32_t)left_bits - 65536;
    int32_t right_value = right_bits < UINT16_C(0x8000) ? (int32_t)right_bits : (int32_t)right_bits - 65536;
    uint32_t queue_at;
    int16_t left = (int16_t)left_value;
    int16_t right = (int16_t)right_value;
    if (left != 0 || right != 0) nonzero++;
    if (g_retro.audio_batch == NULL) continue;
    queue_at = (g_retro.audio_head + g_retro.audio_count) % capacity;
    g_retro.audio_queue[queue_at * 2u] = left;
    g_retro.audio_queue[queue_at * 2u + 1u] = right;
    g_retro.audio_count++;
  }
  if (g_retro.audio_batch != NULL && g_retro.audio_count > 0u) {
    contiguous = capacity - g_retro.audio_head;
    if (contiguous > g_retro.audio_count) contiguous = g_retro.audio_count;
    offered = contiguous;
    accepted = g_retro.audio_batch(&g_retro.audio_queue[g_retro.audio_head * 2u], (size_t)offered);
    if (accepted > (size_t)offered) {
      superfriendo_retro_log(RETRO_LOG_ERROR,
                    "superfriendo:error code=audio-overaccept offered=%" PRIu32 " accepted=%zu pending=%" PRIu32 "\n",
                    offered, accepted, g_retro.audio_count);
      g_retro.audio_delivery_failed = 1u;
      return 0u;
    }
    g_retro.audio_head = (g_retro.audio_head + (uint32_t)accepted) % capacity;
    g_retro.audio_count -= (uint32_t)accepted;
  }
  superfriendo_retro_log(RETRO_LOG_INFO,
                "superfriendo:audio run=%" PRIu64 " format=%" PRIu32 " channels=%" PRIu32
                " rate=%" PRIu32 " samples=%" PRIu32 " bytes=%" PRIu32
                " offered=%" PRIu32 " accepted=%zu pending=%" PRIu32 " nonzero=%" PRIu32 "\n",
                g_retro.run_count, desc->format, desc->channels, desc->rate, desc->samples,
                byte_count, offered, accepted, g_retro.audio_count, nonzero);
  return 1u;
}

#if defined(SUPERFRIENDO_LIBRETRO_TESTING)
SUPERFRIENDO_RETRO_TEST_API void superfriendo_libretro_test_set_swap_channels(uint32_t enabled) {
  g_test_swap_channels = enabled != 0u ? 1u : 0u;
}

SUPERFRIENDO_RETRO_TEST_API uint32_t superfriendo_libretro_test_convert_video(const superfriendo_video_desc *desc, const uint8_t *raw,
                                                             uint32_t raw_bytes, uint32_t *xrgb,
                                                             uint32_t xrgb_pixels) {
  return superfriendo_retro_convert_video(desc, raw, raw_bytes, xrgb, xrgb_pixels);
}

SUPERFRIENDO_RETRO_TEST_API void superfriendo_libretro_test_reset_audio(void) {
  g_retro.audio_head = 0u;
  g_retro.audio_count = 0u;
  g_retro.audio_delivery_failed = 0u;
}

SUPERFRIENDO_RETRO_TEST_API uint32_t superfriendo_libretro_test_submit_audio(const superfriendo_audio_desc *desc, const uint8_t *raw,
                                                            uint32_t byte_count) {
  return superfriendo_retro_deliver_audio(desc, raw, byte_count);
}

SUPERFRIENDO_RETRO_TEST_API void superfriendo_libretro_test_get_audio_state(uint32_t *head, uint32_t *pending,
                                                           uint32_t *failed) {
  if (head != NULL) *head = g_retro.audio_head;
  if (pending != NULL) *pending = g_retro.audio_count;
  if (failed != NULL) *failed = g_retro.audio_delivery_failed;
}

SUPERFRIENDO_RETRO_TEST_API uint32_t superfriendo_libretro_test_audio_capacity(void) {
  return SUPERFRIENDO_RETRO_AUDIO_QUEUE_FRAMES;
}

SUPERFRIENDO_RETRO_TEST_API uint32_t superfriendo_libretro_test_format_fault(const superfriendo_fault_info *info, char *out,
                                                            uint32_t capacity) {
  return superfriendo_retro_format_fault(info, out, (size_t)capacity);
}

SUPERFRIENDO_RETRO_TEST_API uint32_t superfriendo_libretro_test_log_fault_record(const superfriendo_fault_info *info) {
  return superfriendo_retro_log_fault_record(info);
}
#endif

RETRO_API unsigned retro_api_version(void) {
  return RETRO_API_VERSION;
}

RETRO_API void retro_set_environment(retro_environment_t cb) {
  if (superfriendo_retro_begin_operation() == 0u) return;
  g_retro.environment = cb;
  g_retro.log = NULL;
  g_retro.can_dupe = 0u;
  if (cb != NULL) {
    struct retro_log_callback logging = {0};
    bool can_dupe = false;
    if (cb(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &logging)) g_retro.log = logging.log;
    if (cb(RETRO_ENVIRONMENT_GET_CAN_DUPE, &can_dupe)) g_retro.can_dupe = can_dupe ? 1u : 0u;
  }
  superfriendo_retro_end_operation();
}

RETRO_API void retro_set_video_refresh(retro_video_refresh_t cb) {
  if (g_retro.operation_active != 0u) return;
  g_retro.video = cb;
}

RETRO_API void retro_set_audio_sample(retro_audio_sample_t cb) {
  (void)cb;
}

RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) {
  if (g_retro.operation_active != 0u) return;
  g_retro.audio_batch = cb;
}

RETRO_API void retro_set_input_poll(retro_input_poll_t cb) {
  if (g_retro.operation_active != 0u) return;
  g_retro.input_poll = cb;
}

RETRO_API void retro_set_input_state(retro_input_state_t cb) {
  if (g_retro.operation_active != 0u) return;
  g_retro.input_state = cb;
}

/* Strict full-consumption decimal parse of one ordinal element. Rejects an empty span, a non-digit
 * first character (so no sign or whitespace), any trailing garbage, and any value outside
 * 1..SUPERFRIENDO_RETRO_FRAME_AT_MAX_ORDINAL. */
static int superfriendo_retro_parse_ordinal(const char *text, size_t length, uint32_t *out) {
  char digits[16];
  char *end = NULL;
  unsigned long value;
  if (length == 0u || length >= sizeof digits) return 0;
  memcpy(digits, text, length);
  digits[length] = '\0';
  if (digits[0] < '0' || digits[0] > '9') return 0;
  errno = 0;
  value = strtoul(digits, &end, 10);
  if (errno != 0 || end == digits || *end != '\0') return 0;
  if (value == 0ul || value > (unsigned long)SUPERFRIENDO_RETRO_FRAME_AT_MAX_ORDINAL) return 0;
  *out = (uint32_t)value;
  return 1;
}

/* Parses a comma-separated ordinal list (up to SUPERFRIENDO_RETRO_FRAME_AT_ORDINALS elements) into the context.
 * All-or-nothing: any empty element, trailing comma, non-numeric element, zero, out-of-range value or
 * over-long list returns 0 without writing the context, so the mode stays disabled. */
static int superfriendo_retro_parse_frame_at_list(const char *text) {
  uint32_t ordinals[SUPERFRIENDO_RETRO_FRAME_AT_ORDINALS];
  uint32_t count = 0u;
  const char *cursor = text;
  for (;;) {
    const char *comma = strchr(cursor, ',');
    size_t element_length = comma != NULL ? (size_t)(comma - cursor) : strlen(cursor);
    uint32_t ordinal;
    if (count >= SUPERFRIENDO_RETRO_FRAME_AT_ORDINALS) return 0;
    if (!superfriendo_retro_parse_ordinal(cursor, element_length, &ordinal)) return 0;
    ordinals[count++] = ordinal;
    if (comma == NULL) break;
    cursor = comma + 1;
  }
  if (count == 0u) return 0;
  memcpy(g_retro.frame_at_ordinals, ordinals, (size_t)count * sizeof ordinals[0]);
  g_retro.frame_at_count = count;
  return 1;
}

/* Grammar: <abs-prefix>@<ord1,ord2,...>. Split at the LAST '@' so the prefix may contain one. Any
 * malformed value (missing '@', empty prefix, empty or out-of-range ordinal, trailing comma, more than
 * 16 ordinals) leaves the mode disabled and emits no log line, so a typo can never write a file or
 * change the log stream. */
static void superfriendo_retro_parse_frame_at(const char *value) {
  const char *at;
  size_t prefix_length;
  g_retro.frame_at_prefix[0] = '\0';
  g_retro.frame_at_enabled = 0u;
  g_retro.frame_at_count = 0u;
  if (value == NULL) return;
  at = strrchr(value, '@');
  if (at == NULL) return;
  prefix_length = (size_t)(at - value);
  if (prefix_length == 0u || prefix_length >= sizeof g_retro.frame_at_prefix) return;
  if (!superfriendo_retro_parse_frame_at_list(at + 1)) return;
  memcpy(g_retro.frame_at_prefix, value, prefix_length);
  g_retro.frame_at_prefix[prefix_length] = '\0';
  g_retro.frame_at_enabled = 1u;
}

/* Parses SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS: a full-consumption decimal (no sign, no trailing garbage).
 * Absent or malformed keeps the default 600; a numeric value outside 1..100000 is clamped into range so a
 * typo can never make the writer unbounded. */
static uint32_t superfriendo_retro_parse_audio_runs(const char *value) {
  char *end = NULL;
  unsigned long parsed;
  if (value == NULL || value[0] < '0' || value[0] > '9')
    return SUPERFRIENDO_RETRO_AUDIO_EXPORT_DEFAULT_RUNS;
  errno = 0;
  parsed = strtoul(value, &end, 10);
  if (errno != 0 || end == value || *end != '\0') return SUPERFRIENDO_RETRO_AUDIO_EXPORT_DEFAULT_RUNS;
  if (parsed < 1ul) return 1u;
  if (parsed > (unsigned long)SUPERFRIENDO_RETRO_AUDIO_EXPORT_MAX_RUNS)
    return SUPERFRIENDO_RETRO_AUDIO_EXPORT_MAX_RUNS;
  return (uint32_t)parsed;
}

RETRO_API void retro_init(void) {
  const char *stderr_logging = getenv("SUPERFRIENDO_LIBRETRO_LOG_STDERR");
  const char *frame_export = getenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
  const char *frame_at = getenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT");
  const char *audio_export = getenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
  const char *audio_runs = getenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
  size_t frame_export_length;
  size_t audio_export_length;
  if (superfriendo_retro_begin_operation() == 0u) return;
  if (g_retro.machine == NULL) superfriendo_retro_clear_transient();
  g_retro.log_to_stderr = stderr_logging != NULL && strcmp(stderr_logging, "1") == 0 ? 1u : 0u;
  g_retro.frame_export_path[0] = '\0';
  g_retro.frame_export_enabled = 0u;
  g_retro.fault_logged = 0u;
  if (frame_export != NULL) {
    frame_export_length = strlen(frame_export);
    if (frame_export_length > 0u && frame_export_length < sizeof g_retro.frame_export_path) {
      memcpy(g_retro.frame_export_path, frame_export, frame_export_length + 1u);
      g_retro.frame_export_enabled = 1u;
    }
  }
  superfriendo_retro_parse_frame_at(frame_at);
  /* The audio counters are reset here rather than relying on the post-deinit memset, so a fresh init after
   * a deinit always starts with an inert, uncapped writer. */
  g_retro.audio_export_path[0] = '\0';
  g_retro.audio_export_enabled = 0u;
  g_retro.audio_run_cap = superfriendo_retro_parse_audio_runs(audio_runs);
  g_retro.audio_runs_written = 0u;
  g_retro.audio_capped = 0u;
  g_retro.audio_failed = 0u;
  g_retro.audio_fd = -1;
  g_retro.audio_temp_path[0] = '\0';
  if (audio_export != NULL) {
    audio_export_length = strlen(audio_export);
    if (audio_export_length > 0u && audio_export_length < sizeof g_retro.audio_export_path) {
      memcpy(g_retro.audio_export_path, audio_export, audio_export_length + 1u);
      g_retro.audio_export_enabled = 1u;
    }
  }
  g_retro.controller_device = RETRO_DEVICE_JOYPAD;
  superfriendo_retro_end_operation();
}

RETRO_API void retro_deinit(void) {
  if (superfriendo_retro_begin_operation() == 0u) return;
  superfriendo_retro_audio_export_finalise();
  superfriendo_retro_release_session();
  memset(&g_retro, 0, sizeof g_retro);
}

RETRO_API void retro_get_system_info(struct retro_system_info *info) {
  if (info == NULL) return;
  info->library_name = "Superfriendo";
  info->library_version = "experimental local core";
  info->valid_extensions = "sfc|smc";
  info->need_fullpath = false;
  info->block_extract = false;
}

RETRO_API void retro_get_system_av_info(struct retro_system_av_info *info) {
  if (info == NULL) return;
  info->geometry.base_width = SUPERFRIENDO_RETRO_WIDTH;
  info->geometry.base_height = SUPERFRIENDO_RETRO_HEIGHT;
  info->geometry.max_width = SUPERFRIENDO_RETRO_WIDTH;
  info->geometry.max_height = SUPERFRIENDO_RETRO_HEIGHT;
  info->geometry.aspect_ratio = 4.0f / 3.0f;
  info->timing.fps = 21477272.0 / (double)SUPERFRIENDO_RETRO_RUN_CLOCKS;
  info->timing.sample_rate = (double)SUPERFRIENDO_S0_AUDIO_RATE_HZ;
}

RETRO_API void retro_set_controller_port_device(unsigned port, unsigned device) {
  if (g_retro.operation_active != 0u) return;
  if (port != 0u) return;
  if (device == RETRO_DEVICE_JOYPAD || device == RETRO_DEVICE_NONE)
    g_retro.controller_device = device;
}

RETRO_API void retro_reset(void) {
  const char *reason = NULL;
  uint8_t *sram_bytes = NULL;
  uint8_t *sram_backup = NULL;
  uint32_t sram_size = 0u;
  uint32_t has_sram = 0u;
  superfriendo_status status;
  if (superfriendo_retro_begin_operation() == 0u) return;
  if (g_retro.machine == NULL || g_retro.content == NULL || g_retro.content_size == 0u) {
    superfriendo_retro_end_operation();
    return;
  }
  status = superfriendo_retro_sram_view(&sram_bytes, &sram_size);
  if (status == SUPERFRIENDO_OK) {
    if (sram_bytes == NULL || sram_size == 0u) {
      superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=reset status=%s reason=sram-span-invalid\n",
                    superfriendo_status_name(SUPERFRIENDO_UNSUPPORTED));
      superfriendo_retro_end_operation();
      return;
    }
    sram_backup = (uint8_t *)superfriendo_retro_allocate((size_t)sram_size);
    if (sram_backup == NULL) {
      superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=reset status=%s reason=sram-backup-allocation\n",
                    superfriendo_status_name(SUPERFRIENDO_RESOURCE_EXHAUSTED));
      superfriendo_retro_end_operation();
      return;
    }
    memcpy(sram_backup, sram_bytes, (size_t)sram_size);
    has_sram = 1u;
  } else if (status != SUPERFRIENDO_UNSUPPORTED) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=reset status=%s reason=sram-view\n",
                  superfriendo_status_name(status));
    superfriendo_retro_end_operation();
    return;
  }
  status = superfriendo_load(g_retro.machine, g_retro.content, g_retro.content_size,
                    SUPERFRIENDO_RETRO_POWER_SEED, &reason);
  if (status != SUPERFRIENDO_OK) {
    if (sram_backup != NULL) superfriendo_retro_deallocate(sram_backup, (size_t)sram_size);
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=reset status=%s reason=%s\n",
                  superfriendo_status_name(status), reason != NULL ? reason : "none");
    superfriendo_retro_end_operation();
    return;
  }
  if (has_sram != 0u) {
    uint8_t *reloaded_bytes = NULL;
    uint32_t reloaded_size = 0u;
    status = superfriendo_retro_sram_view(&reloaded_bytes, &reloaded_size);
    if (status != SUPERFRIENDO_OK || reloaded_bytes != sram_bytes || reloaded_size != sram_size) {
      superfriendo_retro_deallocate(sram_backup, (size_t)sram_size);
      superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=reset status=%s reason=sram-span-changed\n",
                    superfriendo_status_name(SUPERFRIENDO_BAD_STATE));
      superfriendo_retro_end_operation();
      return;
    }
    memcpy(reloaded_bytes, sram_backup, (size_t)sram_size);
    superfriendo_retro_deallocate(sram_backup, (size_t)sram_size);
  }
  superfriendo_retro_clear_transient();
  superfriendo_retro_log(RETRO_LOG_INFO, "superfriendo:reset retained-content=1 seed=0123456789abcdef\n");
  superfriendo_retro_end_operation();
}

RETRO_API bool retro_load_game(const struct retro_game_info *info) {
  enum retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;
  superfriendo_allocator allocator = {NULL, superfriendo_retro_alloc, superfriendo_retro_free};
  superfriendo_machine *candidate = NULL;
  superfriendo_admission_info admission = {0};
  uint8_t *copy = NULL;
  const char *reason = NULL;
  const char *profile = "s0-ntsc-lorom";
  const char *region_source = "unavailable";
  superfriendo_status status;
  bool loaded = false;
  if (superfriendo_retro_begin_operation() == 0u) return false;
  if (info == NULL || info->data == NULL || info->size == 0u ||
      info->size > (size_t)SUPERFRIENDO_S0_MAX_CONTENT_BYTES || info->size > (size_t)UINT32_MAX) {
    superfriendo_retro_log(RETRO_LOG_WARN, "superfriendo:refused code=content-size\n");
    goto done;
  }
  if (g_retro.machine != NULL || g_retro.content != NULL) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:refused code=session-already-loaded\n");
    goto done;
  }
  if (g_retro.environment == NULL || !g_retro.environment(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:refused code=xrgb8888-negotiation\n");
    goto done;
  }
  copy = (uint8_t *)superfriendo_retro_allocate(info->size);
  if (copy == NULL) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:refused code=content-allocation\n");
    goto done;
  }
  memcpy(copy, info->data, info->size);
  profile = profile_for(copy, info->size);
  status = superfriendo_create(profile, &allocator, &candidate, &reason);
  if (status != SUPERFRIENDO_OK || candidate == NULL) {
    superfriendo_retro_log(RETRO_LOG_WARN, "superfriendo:refused code=machine-create status=%s reason=%s\n",
                  superfriendo_status_name(status), reason != NULL ? reason : "none");
    superfriendo_retro_deallocate(copy, info->size);
    copy = NULL;
    if (candidate != NULL) (void)superfriendo_destroy(&candidate);
    candidate = NULL;
    goto done;
  }
  status = superfriendo_load(candidate, copy, (uint32_t)info->size, SUPERFRIENDO_RETRO_POWER_SEED, &reason);
  if (status != SUPERFRIENDO_OK) {
    superfriendo_retro_log(RETRO_LOG_WARN, "superfriendo:refused code=content-load status=%s reason=%s\n",
                  superfriendo_status_name(status), reason != NULL ? reason : "none");
    (void)superfriendo_destroy(&candidate);
    candidate = NULL;
    superfriendo_retro_deallocate(copy, info->size);
    copy = NULL;
    goto done;
  }
  g_retro.machine = candidate;
  g_retro.content = copy;
  g_retro.content_size = (uint32_t)info->size;
  /* The loaded line names the region's admission source instead of asserting an unqualified NTSC region:
   * inferred content is admitted with an NTSC assumption, so the line must say whether the region was
   * declared by the content or assumed. A failed accessor prints unavailable and never guesses. */
  if (superfriendo_read_admission(candidate, &admission) == SUPERFRIENDO_OK) {
    if (admission.region_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED) region_source = "declared";
    else if (admission.region_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED) region_source = "inferred-ntsc";
  }
  superfriendo_retro_clear_transient();
  /* A new load starts a fresh load-to-unload session, so the one-shot fault line re-arms here and the
   * bounded audio sidecar restarts its per-session run counter, cap and failure state. Without this, a
   * frontend that calls retro_init once and loads a second content in the same process (the normal
   * RetroArch lifecycle) would inherit the first session's run count and could cap the second stream after
   * one run. audio_fd is already -1: the prior unload's finaliser closed it. */
  g_retro.fault_logged = 0u;
  g_retro.audio_runs_written = 0u;
  g_retro.audio_capped = 0u;
  g_retro.audio_failed = 0u;
  superfriendo_retro_log(RETRO_LOG_INFO,
                "superfriendo:loaded profile=%s region=NTSC source=%s content=in-memory size=%" PRIu32
                " seed=0123456789abcdef geometry=256x224 aspect=4:3 model-clock=21477272/357368 audio-rate=%u\n",
                profile, region_source, g_retro.content_size, SUPERFRIENDO_S0_AUDIO_RATE_HZ);
  candidate = NULL;
  copy = NULL;
  loaded = true;
done:
  if (candidate != NULL) (void)superfriendo_destroy(&candidate);
  if (copy != NULL) superfriendo_retro_deallocate(copy, info != NULL ? info->size : 0u);
  superfriendo_retro_end_operation();
  return loaded;
}

RETRO_API bool retro_load_game_special(unsigned game_type, const struct retro_game_info *info, size_t num_info) {
  (void)game_type;
  (void)info;
  (void)num_info;
  return false;
}

RETRO_API void retro_unload_game(void) {
  uint64_t last_run;
  uint32_t had_session;
  if (superfriendo_retro_begin_operation() == 0u) return;
  superfriendo_retro_audio_export_finalise();
  last_run = g_retro.run_count;
  had_session = (g_retro.machine != NULL && g_retro.content != NULL) ? 1u : 0u;
  superfriendo_retro_release_session();
  superfriendo_retro_log(RETRO_LOG_INFO,
                "superfriendo:unloaded run_count=%" PRIu64 " had-session=%" PRIu32 " remaining-session=%u\n",
                last_run, had_session,
                (unsigned)(g_retro.machine != NULL || g_retro.content != NULL));
  superfriendo_retro_end_operation();
}

RETRO_API unsigned retro_get_region(void) {
  return RETRO_REGION_NTSC;
}

RETRO_API void *retro_get_memory_data(unsigned id) {
  uint8_t *bytes = NULL;
  uint32_t size = 0u;
  if (id != RETRO_MEMORY_SAVE_RAM || superfriendo_retro_sram_view(&bytes, &size) != SUPERFRIENDO_OK || size == 0u) return NULL;
  return bytes;
}

RETRO_API size_t retro_get_memory_size(unsigned id) {
  uint8_t *bytes = NULL;
  uint32_t size = 0u;
  if (id != RETRO_MEMORY_SAVE_RAM || superfriendo_retro_sram_view(&bytes, &size) != SUPERFRIENDO_OK || bytes == NULL) return 0u;
  return (size_t)size;
}

/* Save-state surface: the adapter owns no format of its own. A snapshot is the facade's superfriendo-save-v1
 * bytes (superfriendo_snapshot / superfriendo_restore); the facade validates the buffer, length, trailer CRC, header,
 * content and every indexed field before committing. The size query never logs and never allocates. A
 * snapshot is taken and restored at an advance boundary only: retro_run advances once per call, so a
 * frontend call between runs is a boundary and a reentrant call is refused by the operation guard. */
RETRO_API size_t retro_serialize_size(void) {
  uint32_t needed = 0u;
  size_t result = 0u;
  if (superfriendo_retro_begin_operation() == 0u) return 0u;
  if (g_retro.machine != NULL && superfriendo_snapshot(g_retro.machine, NULL, 0u, &needed) == SUPERFRIENDO_OK)
    result = (size_t)needed;
  superfriendo_retro_end_operation();
  return result;
}

RETRO_API bool retro_serialize(void *data, size_t len) {
  uint32_t needed = 0u;
  superfriendo_status status;
  bool ok = false;
  if (data == NULL || len > (size_t)UINT32_MAX) return false;
  if (superfriendo_retro_begin_operation() == 0u) return false;
  if (g_retro.machine == NULL) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=serialize reason=no-session\n");
    goto done;
  }
  status = superfriendo_snapshot(g_retro.machine, NULL, 0u, &needed);
  if (status != SUPERFRIENDO_OK) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=serialize status=%s reason=refused\n",
                  superfriendo_status_name(status));
    goto done;
  }
  if (len < (size_t)needed) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=serialize reason=short-buffer\n");
    goto done;
  }
  /* The facade writes exactly `needed` bytes and leaves any tail untouched. */
  status = superfriendo_snapshot(g_retro.machine, (uint8_t *)data, (uint32_t)len, &needed);
  if (status != SUPERFRIENDO_OK) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=serialize status=%s reason=refused\n",
                  superfriendo_status_name(status));
    goto done;
  }
  ok = true;
done:
  superfriendo_retro_end_operation();
  return ok;
}

RETRO_API bool retro_unserialize(const void *data, size_t len) {
  const char *reason = NULL;
  superfriendo_progress progress = {0};
  superfriendo_status status;
  bool ok = false;
  if (data == NULL || len > (size_t)UINT32_MAX) return false;
  if (superfriendo_retro_begin_operation() == 0u) return false;
  if (g_retro.machine == NULL) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=unserialize reason=no-session\n");
    goto done;
  }
  status = superfriendo_restore(g_retro.machine, (const uint8_t *)data, (uint32_t)len, &reason, &progress);
  if (status != SUPERFRIENDO_OK) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=unserialize status=%s reason=%s\n",
                  superfriendo_status_name(status), reason != NULL ? reason : "none");
    goto done;
  }
  g_retro.progress = progress;
  /* Undelivered pre-restore samples must never reach the frontend after a restore. */
  g_retro.audio_head = 0u;
  g_retro.audio_count = 0u;
  ok = true;
done:
  superfriendo_retro_end_operation();
  return ok;
}

RETRO_API void retro_cheat_reset(void) {}

RETRO_API void retro_cheat_set(unsigned index, bool enabled, const char *code) {
  (void)index;
  (void)enabled;
  (void)code;
}

static uint16_t superfriendo_retro_rgb565(uint32_t x) {
  /* The adapter's XRGB word already carries 8-bit channels replicated from 5 bits by scale5, so the
   * RGB565 channels are exact integer slices of that word: r5=(x>>19)&31, g6=(x>>10)&63,
   * b5=(x>>3)&31. Green is the replicated 6-bit value, not g5 << 1. */
  return (uint16_t)((((x >> 19u) & 31u) << 11u) | (((x >> 10u) & 63u) << 5u) | ((x >> 3u) & 31u));
}

static void superfriendo_retro_put_u32le(uint8_t *out, uint32_t value) {
  out[0] = (uint8_t)(value & UINT32_C(0xff));
  out[1] = (uint8_t)((value >> 8u) & UINT32_C(0xff));
  out[2] = (uint8_t)((value >> 16u) & UINT32_C(0xff));
  out[3] = (uint8_t)((value >> 24u) & UINT32_C(0xff));
}

/* Returns the fixed refusal reason for an unsafe target path, or NULL when the path may be created.
 * `capacity` is the size of the buffer holding `path`; every check runs before any create, truncate or
 * unlink. The reason strings and their order are part of the contract asserted by the frame-export
 * controls. */
static const char *superfriendo_retro_export_refusal(const char *path, size_t capacity) {
  char parent[SUPERFRIENDO_RETRO_EXPORT_PATH_MAX];
  char probe[SUPERFRIENDO_RETRO_EXPORT_PATH_MAX + 6u];
  size_t length = strlen(path);
  size_t parent_length;
  size_t slash;
  size_t at;
  struct stat info;
  if (length == 0u) return "empty";
  if (path[0] != '/') return "not-absolute";
  if (length >= capacity || length >= sizeof parent) return "too-long";
  if (path[length - 1u] == '/') return "trailing-slash";
  slash = length;
  while (slash > 0u && path[slash - 1u] != '/') slash--;
  if (slash == 1u) {
    parent[0] = '/';
    parent[1] = '\0';
  } else {
    memcpy(parent, path, slash - 1u);
    parent[slash - 1u] = '\0';
  }
  parent_length = strlen(parent);
  if (stat(parent, &info) != 0) return "parent-missing";
  if (!S_ISDIR(info.st_mode)) return "parent-not-directory";
  if (lstat(path, &info) == 0) {
    if (S_ISLNK(info.st_mode)) return "target-symlink";
    if (S_ISDIR(info.st_mode)) return "target-directory";
  } else if (errno != ENOENT) {
    return "target-unreadable";
  }
  /* Refuse a target inside a git work tree: any ancestor with a .git directory or file (a worktree
   * uses a .git file) disqualifies the path. */
  for (at = 1u; at <= parent_length; ++at) {
    int written;
    if (at != parent_length && parent[at] != '/') continue;
    memcpy(probe, parent, at);
    probe[at] = '\0';
    written = snprintf(probe + at, sizeof probe - at, "/.git");
    if (written < 0 || (size_t)written >= sizeof probe - at) return "repo-path";
    if (lstat(probe, &info) == 0) return "repo-path";
  }
  return NULL;
}

static int superfriendo_retro_write_all(int fd, const uint8_t *bytes, size_t length) {
  size_t done = 0u;
  while (done < length) {
    ssize_t count = write(fd, bytes + done, length - done);
    if (count < 0) {
      if (errno == EINTR) continue;
      return -1;
    }
    if (count == 0) return -1;
    done += (size_t)count;
  }
  return 0;
}

/* Writes the published frame as a 32-byte header plus 256x224 little-endian RGB565 bytes through a
 * <path>.tmp.<pid> file (O_EXCL|O_NOFOLLOW, fchmod 0600, fsync, atomic rename). The mode is pinned
 * with fchmod rather than left to open's 0600 & ~umask because the harness reader and the mock both
 * require exactly 0600. No allocation: the header and the 512-byte row buffer are stack objects. A
 * failure logs one fixed token, removes the temp file and leaves video/audio delivery untouched. */
static void superfriendo_retro_export_frame_to(const char *path, size_t capacity) {
  static const uint8_t magic[8] = {'X', 'K', 'Q', 'F', 'R', 'M', '1', 0u};
  const char *reason;
  char temp_path[SUPERFRIENDO_RETRO_EXPORT_PATH_MAX + 16u];
  uint8_t header[32];
  uint8_t row[SUPERFRIENDO_RETRO_RAW_STRIDE];
  uint8_t shadow[2];
  uint32_t backdrop;
  uint32_t y;
  uint32_t x;
  int written;
  int fd;
  reason = superfriendo_retro_export_refusal(path, capacity);
  if (reason != NULL) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=frame-export reason=%s\n", reason);
    return;
  }
  if (superfriendo_read_wram(g_retro.machine, 0x1F4Au, shadow, 2u) != SUPERFRIENDO_OK) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=frame-export reason=shadow-unavailable\n");
    return;
  }
  backdrop = superfriendo_retro_rgb565(superfriendo_retro_xrgb(superfriendo_retro_u16le(shadow)));
  memset(header, 0, sizeof header);
  memcpy(header, magic, sizeof magic);
  superfriendo_retro_put_u32le(&header[8], 1u);   /* version */
  superfriendo_retro_put_u32le(&header[12], SUPERFRIENDO_RETRO_WIDTH);
  superfriendo_retro_put_u32le(&header[16], SUPERFRIENDO_RETRO_HEIGHT);
  superfriendo_retro_put_u32le(&header[20], SUPERFRIENDO_RETRO_RAW_STRIDE);
  superfriendo_retro_put_u32le(&header[24], 1u);  /* format: RGB565 little-endian */
  superfriendo_retro_put_u32le(&header[28], backdrop);
  written = snprintf(temp_path, sizeof temp_path, "%s.tmp.%ld", path, (long)getpid());
  if (written < 0 || (size_t)written >= sizeof temp_path) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=frame-export reason=temp-path\n");
    return;
  }
  fd = open(temp_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
  if (fd < 0) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=frame-export reason=open-failed\n");
    return;
  }
  if (fchmod(fd, 0600) != 0) {
    (void)close(fd);
    (void)unlink(temp_path);
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=frame-export reason=mode-failed\n");
    return;
  }
  if (superfriendo_retro_write_all(fd, header, sizeof header) != 0) {
    (void)close(fd);
    (void)unlink(temp_path);
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=frame-export reason=write-failed\n");
    return;
  }
  for (y = 0u; y < SUPERFRIENDO_RETRO_HEIGHT; ++y) {
    for (x = 0u; x < SUPERFRIENDO_RETRO_WIDTH; ++x) {
      uint16_t value = superfriendo_retro_rgb565(g_retro.video_xrgb[(size_t)y * SUPERFRIENDO_RETRO_WIDTH + x]);
      row[(size_t)x * 2u] = (uint8_t)(value & UINT16_C(0x00ff));
      row[(size_t)x * 2u + 1u] = (uint8_t)(value >> 8u);
    }
    if (superfriendo_retro_write_all(fd, row, sizeof row) != 0) {
      (void)close(fd);
      (void)unlink(temp_path);
      superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=frame-export reason=write-failed\n");
      return;
    }
  }
  if (fsync(fd) != 0) {
    (void)close(fd);
    (void)unlink(temp_path);
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=frame-export reason=fsync-failed\n");
    return;
  }
  if (close(fd) != 0) {
    (void)unlink(temp_path);
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=frame-export reason=write-failed\n");
    return;
  }
  if (rename(temp_path, path) != 0) {
    (void)unlink(temp_path);
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=frame-export reason=rename-failed\n");
    return;
  }
}

/* Exports one listed real-frame ordinal to "<prefix>.<ordinal>.rgb565". The path buffer is sized for
 * the largest prefix the parser accepts plus ".<7 digits>.rgb565" (16 bytes), so the format can never
 * truncate a validated prefix. No allocation. */
static void superfriendo_retro_export_frame_ordinal(uint32_t ordinal) {
  char path[sizeof g_retro.frame_at_prefix + 16u];
  int written = snprintf(path, sizeof path, "%s.%" PRIu32 ".rgb565", g_retro.frame_at_prefix, ordinal);
  if (written < 0 || (size_t)written >= sizeof path) return;
  superfriendo_retro_export_frame_to(path, sizeof path);
}

/* Appends one run's raw S16LE stereo bytes to the bounded audio sidecar. The path is validated with the
 * shared validator before any create, the file is opened lazily as <path>.tmp.<pid> with
 * O_EXCL|O_NOFOLLOW and pinned to 0600, and the bytes are the core's raw audio_raw span, so a frontend
 * that rejects or backpressures audio cannot change the captured stream. The cap counts audio delivery
 * runs; reaching it logs one fixed token and keeps the valid bounded file for finalisation. No
 * allocation. */
static void superfriendo_retro_audio_export_append(const uint8_t *bytes, uint32_t length) {
  const char *reason;
  int written;
  if (g_retro.audio_export_enabled == 0u || g_retro.audio_capped != 0u || g_retro.audio_failed != 0u)
    return;
  if (g_retro.audio_fd < 0) {
    reason = superfriendo_retro_export_refusal(g_retro.audio_export_path, sizeof g_retro.audio_export_path);
    if (reason != NULL) {
      superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-export reason=%s\n", reason);
      g_retro.audio_failed = 1u;
      return;
    }
    written = snprintf(g_retro.audio_temp_path, sizeof g_retro.audio_temp_path, "%s.tmp.%ld",
                       g_retro.audio_export_path, (long)getpid());
    if (written < 0 || (size_t)written >= sizeof g_retro.audio_temp_path) {
      superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-export reason=temp-path\n");
      g_retro.audio_failed = 1u;
      return;
    }
    g_retro.audio_fd = open(g_retro.audio_temp_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (g_retro.audio_fd < 0) {
      superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-export reason=open-failed\n");
      g_retro.audio_failed = 1u;
      return;
    }
    if (fchmod(g_retro.audio_fd, 0600) != 0) {
      (void)close(g_retro.audio_fd);
      (void)unlink(g_retro.audio_temp_path);
      g_retro.audio_fd = -1;
      superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-export reason=mode-failed\n");
      g_retro.audio_failed = 1u;
      return;
    }
  }
  if (length > 0u && superfriendo_retro_write_all(g_retro.audio_fd, bytes, (size_t)length) != 0) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-export reason=write-failed\n");
    g_retro.audio_failed = 1u;
    return;
  }
  g_retro.audio_runs_written++;
  if (g_retro.audio_runs_written >= g_retro.audio_run_cap) {
    g_retro.audio_capped = 1u;
    superfriendo_retro_log(RETRO_LOG_INFO, "superfriendo:audio-export capped runs=%" PRIu32 "\n", g_retro.audio_run_cap);
  }
}

/* Finalises the audio sidecar before the session is released or the context is zeroed: fsync, close and
 * atomically rename the temp file into place on success; on any earlier or finalisation failure remove
 * the temp file so no partial stream is published. Inert unless an export stream was actually opened. */
static void superfriendo_retro_audio_export_finalise(void) {
  if (g_retro.audio_export_enabled == 0u || g_retro.audio_fd < 0) return;
  if (g_retro.audio_failed != 0u) {
    (void)close(g_retro.audio_fd);
    (void)unlink(g_retro.audio_temp_path);
    g_retro.audio_fd = -1;
    return;
  }
  if (fsync(g_retro.audio_fd) != 0) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-export reason=finalise-failed\n");
    (void)close(g_retro.audio_fd);
    (void)unlink(g_retro.audio_temp_path);
    g_retro.audio_fd = -1;
    return;
  }
  if (close(g_retro.audio_fd) != 0) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-export reason=finalise-failed\n");
    (void)unlink(g_retro.audio_temp_path);
    g_retro.audio_fd = -1;
    return;
  }
  g_retro.audio_fd = -1;
  if (rename(g_retro.audio_temp_path, g_retro.audio_export_path) != 0) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=audio-export reason=finalise-failed\n");
    (void)unlink(g_retro.audio_temp_path);
  }
}

RETRO_API void retro_run(void) {
  static const unsigned raw_sample_points[5][2] = {{0u, 0u}, {3u, 0u}, {9u, 1u}, {18u, 0u}, {33u, 0u}};
  superfriendo_progress next = {0};
  superfriendo_video_desc video_desc = {0};
  superfriendo_audio_desc audio_desc = {0};
  uint32_t video_bytes = 0u;
  uint32_t audio_bytes = 0u;
  uint32_t pad;
  uint64_t prior_ticks;
  uint64_t prior_frames;
  uint64_t frame_delta;
  uint32_t point;
  superfriendo_status status;
  if (superfriendo_retro_begin_operation() == 0u) return;
  if (g_retro.machine == NULL) {
    superfriendo_retro_end_operation();
    return;
  }
  if (g_retro.first_run_logged == 0u) {
    superfriendo_retro_log(RETRO_LOG_INFO,
                  "superfriendo:readiness first-run video=%u input-poll=%u input-state=%u audio-batch=%u\n",
                  (unsigned)(g_retro.video != NULL), (unsigned)(g_retro.input_poll != NULL),
                  (unsigned)(g_retro.input_state != NULL), (unsigned)(g_retro.audio_batch != NULL));
    g_retro.first_run_logged = 1u;
  }
  if (g_retro.input_poll != NULL) g_retro.input_poll();
  pad = superfriendo_retro_read_pad();
  prior_ticks = g_retro.progress.ticks;
  prior_frames = g_retro.progress.frames;
  superfriendo_retro_log(RETRO_LOG_INFO, "superfriendo:input at=%" PRIu64 " mask=0x%04" PRIx32 "\n", prior_ticks, pad);
  status = superfriendo_set_input(g_retro.machine, 0u, pad, prior_ticks);
  if (status != SUPERFRIENDO_OK) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=input status=%s at=%" PRIu64 " mask=0x%04" PRIx32 "\n",
                  superfriendo_status_name(status), prior_ticks, pad);
    goto done;
  }
  status = superfriendo_advance(g_retro.machine, SUPERFRIENDO_RETRO_RUN_CLOCKS, &next);
  if (status != SUPERFRIENDO_OK) {
    superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=advance status=%s requested=%" PRIu64 "\n",
                  superfriendo_status_name(status), SUPERFRIENDO_RETRO_RUN_CLOCKS);
    superfriendo_retro_log_fault_once();
    goto done;
  }
  if (next.ticks < prior_ticks || next.time_consumed != next.ticks - prior_ticks ||
      next.frames < prior_frames || next.frames - prior_frames > 1u) {
    superfriendo_retro_log(RETRO_LOG_ERROR,
                  "superfriendo:error code=progress ticks=%" PRIu64 " prior=%" PRIu64 " delta=%" PRIu64
                  " reported=%" PRIu64 " frames=%" PRIu64 " prior-frames=%" PRIu64 "\n",
                  next.ticks, prior_ticks, next.ticks >= prior_ticks ? next.ticks - prior_ticks : 0u,
                  next.time_consumed, next.frames, prior_frames);
    goto done;
  }
  frame_delta = next.frames - prior_frames;
  g_retro.progress = next;
  g_retro.run_count++;
  superfriendo_retro_log(RETRO_LOG_INFO,
                "superfriendo:progress run=%" PRIu64 " ticks=%" PRIu64 " delta=%" PRIu64
                " reported=%" PRIu64 " frames=%" PRIu64 " frame-delta=%" PRIu64
                " requested=%" PRIu64 " events=%" PRIu64 "\n",
                g_retro.run_count, next.ticks, next.ticks - prior_ticks, next.time_consumed,
                next.frames, frame_delta, SUPERFRIENDO_RETRO_RUN_CLOCKS, next.events_applied);

  if (frame_delta == 0u) {
    if (g_retro.can_dupe != 0u && g_retro.video != NULL) {
      g_retro.video(NULL, SUPERFRIENDO_RETRO_WIDTH, SUPERFRIENDO_RETRO_HEIGHT, SUPERFRIENDO_RETRO_XRGB_STRIDE);
      superfriendo_retro_log(RETRO_LOG_INFO, "superfriendo:video run=%" PRIu64 " mode=dupe\n", g_retro.run_count);
    } else {
      superfriendo_retro_log(RETRO_LOG_ERROR, "superfriendo:error code=video-frame-unavailable run=%" PRIu64 "\n",
                    g_retro.run_count);
    }
  } else if (!superfriendo_retro_read_video(&video_desc, &video_bytes)) {
    goto done;
  } else {
    if (g_retro.frame_export_enabled != 0u || g_retro.frame_at_enabled != 0u) {
      g_retro.video_real_count++;
      if (g_retro.frame_export_enabled != 0u && g_retro.video_real_count == 7u)
        superfriendo_retro_export_frame_to(g_retro.frame_export_path, sizeof g_retro.frame_export_path);
      if (g_retro.frame_at_enabled != 0u) {
        uint32_t ordinal_index;
        for (ordinal_index = 0u; ordinal_index < g_retro.frame_at_count; ++ordinal_index) {
          if (g_retro.frame_at_ordinals[ordinal_index] == g_retro.video_real_count) {
            superfriendo_retro_export_frame_ordinal(g_retro.frame_at_ordinals[ordinal_index]);
            break;
          }
        }
      }
    }
    if (g_retro.video != NULL)
      g_retro.video(g_retro.video_xrgb, video_desc.width, video_desc.height, SUPERFRIENDO_RETRO_XRGB_STRIDE);
    superfriendo_retro_log(RETRO_LOG_INFO,
                  "superfriendo:video run=%" PRIu64 " mode=real width=%" PRIu32 " height=%" PRIu32
                  " stride=%" PRIu32 " format=%" PRIu32 " field=%" PRIu32 " region=%" PRIu32
                  " time=%" PRIu64 " bytes=%" PRIu32,
                  g_retro.run_count, video_desc.width, video_desc.height, video_desc.stride,
                  video_desc.format, video_desc.field, video_desc.region, video_desc.time_consumed, video_bytes);
    for (point = 0u; point < 5u; ++point) {
      unsigned x = raw_sample_points[point][0];
      unsigned y = raw_sample_points[point][1];
      size_t raw_at = (size_t)y * (size_t)video_desc.stride + (size_t)x * 2u;
      size_t pixel_at = (size_t)y * (size_t)video_desc.width + (size_t)x;
      superfriendo_retro_log(RETRO_LOG_INFO, " raw%u_%u=0x%04x xrgb%u_%u=0x%08" PRIx32,
                    x, y, (unsigned)superfriendo_retro_u16le(&g_retro.video_raw[raw_at]),
                    x, y, g_retro.video_xrgb[pixel_at]);
    }
    superfriendo_retro_log(RETRO_LOG_INFO, "\n");
  }

  if (!superfriendo_retro_read_report()) goto done;
  if (!superfriendo_retro_read_audio(&audio_desc, &audio_bytes)) goto done;
  /* Append the core's raw bytes before delivery so the sidecar is independent of frontend acceptance. */
  if (g_retro.audio_export_enabled != 0u)
    superfriendo_retro_audio_export_append(g_retro.audio_raw, audio_bytes);
  (void)superfriendo_retro_deliver_audio(&audio_desc, g_retro.audio_raw, audio_bytes);
done:
  superfriendo_retro_end_operation();
}
