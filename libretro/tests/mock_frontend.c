#define _POSIX_C_SOURCE 200809L
#include "libretro.h"
#include <superfriendo/superfriendo.h>

#include <dlfcn.h>
#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MOCK_WIDTH 256u
#define MOCK_HEIGHT 224u
#define MOCK_RAW_STRIDE (MOCK_WIDTH * 2u)
#define MOCK_RAW_BYTES (MOCK_RAW_STRIDE * MOCK_HEIGHT)
#define MOCK_XRGB_STRIDE (MOCK_WIDTH * 4u)
#define MOCK_PIXELS (MOCK_WIDTH * MOCK_HEIGHT)
#define MOCK_FRAMES 2u
/* Boot-envelope case (BOOT-05): the model trace fixes the base frames=7, last_frame=6, so the positive
 * case asserts seven callbacks and frame index 6. The live guest (W-1) runs 121 frames. The refused-load
 * sub-test always adds two runs, so the capture buffers hold BOOT_CAPTURE_FRAMES = the longest positive
 * run (121) plus two (123). Never reuse MOCK_FRAMES (2) for the boot. */
#define BOOT_FRAMES 7u
#define BOOT_LIVE_FRAMES 121u
#define BOOT_CAPTURE_FRAMES 123u
/* Aggregate boot audio: 121 runs at 32 kHz / 60 fps is about 64.5k stereo frames; 131072 gives headroom
 * for the refused-load window. The per-frame mock_frame stream keeps MOCK_AUDIO_MAX_FRAMES (8192). */
#define BOOT_AUDIO_MAX_FRAMES 131072u
/* The exact module's audio ring buffer (SUPERFRIENDO_RETRO_AUDIO_QUEUE_FRAMES = MAX_FRAMES + BACKLOG).
 * The boot audio assertion models it so the per-run offered/accepted/pending fields match over 121 runs. */
#define BOOT_AUDIO_QUEUE_FRAMES 16384u
#define MOCK_AUDIO_MAX_FRAMES 8192u
#define MOCK_SEED UINT64_C(0x0123456789abcdef)
#define MOCK_INPUT_PASS UINT32_C(0x0a52)
#define MOCK_INPUT_WRONG UINT32_C(0x0a50)
#define MOCK_RUN_CLOCKS UINT64_C(357368)
#define MOCK_REPORT_BYTES 16u
/* The audio-isolation case accepts up to 600 runs and each run logs input, progress, guest, video and audio
 * (~700 bytes), so the buffer must hold the whole maximum accepted run (600 * ~700 = ~420 KiB). The 131072
 * that sufficed for the 121-frame live boot overflows at ~187 runs, which would fail the dense isolation. */
#define MOCK_LOG_BYTES 524288u
#define MOCK_SYNTH_AUDIO_FRAMES (MOCK_AUDIO_MAX_FRAMES * 2u + 16u)
#define MOCK_CALLBACK_TRACE_CAPACITY 1024u
/* Save-state parity case: the superfriendo-save-v1 size and header field offsets (c/core/snap.inc), four
 * continuation runs, and an FNV-1a 64 digest over each run's XRGB frame and accepted audio bytes. */
#define SAVE_STATE_BYTES 528476u
#define SAVE_STATE_HEADER_BYTES 64u
#define SAVE_STATE_PAYLOAD_BYTES 528408u
#define SAVE_STATE_PROFILE_BYTES 24u
#define SAVE_STATE_TAIL_BYTES 16u
#define SAVE_STATE_CONTINUATION 4u
#define SAVE_STATE_AUDIO_RING_AT 495640u  /* payload offset of snes_audio_ring (consumer/state_layout.h) */
#define SAVE_STATE_AUDIO_RING_BYTES 32768u
#define SAVE_STATE_FNV_OFFSET UINT64_C(0xcbf29ce484222325)
#define SAVE_STATE_FNV_PRIME UINT64_C(0x100000001b3)

typedef unsigned (*retro_api_version_fn)(void);
typedef void (*retro_set_environment_fn)(retro_environment_t);
typedef void (*retro_set_video_refresh_fn)(retro_video_refresh_t);
typedef void (*retro_set_audio_sample_fn)(retro_audio_sample_t);
typedef void (*retro_set_audio_sample_batch_fn)(retro_audio_sample_batch_t);
typedef void (*retro_set_input_poll_fn)(retro_input_poll_t);
typedef void (*retro_set_input_state_fn)(retro_input_state_t);
typedef void (*retro_init_fn)(void);
typedef void (*retro_deinit_fn)(void);
typedef void (*retro_get_system_info_fn)(struct retro_system_info *);
typedef void (*retro_get_system_av_info_fn)(struct retro_system_av_info *);
typedef void (*retro_set_controller_port_device_fn)(unsigned, unsigned);
typedef void (*retro_reset_fn)(void);
typedef void (*retro_run_fn)(void);
typedef size_t (*retro_serialize_size_fn)(void);
typedef bool (*retro_serialize_fn)(void *, size_t);
typedef bool (*retro_unserialize_fn)(const void *, size_t);
typedef void (*retro_cheat_reset_fn)(void);
typedef void (*retro_cheat_set_fn)(unsigned, bool, const char *);
typedef bool (*retro_load_game_fn)(const struct retro_game_info *);
typedef bool (*retro_load_game_special_fn)(unsigned, const struct retro_game_info *, size_t);
typedef void (*retro_unload_game_fn)(void);
typedef unsigned (*retro_get_region_fn)(void);
typedef void *(*retro_get_memory_data_fn)(unsigned);
typedef size_t (*retro_get_memory_size_fn)(unsigned);
typedef void (*test_reset_allocator_fn)(void);
typedef void (*test_fail_allocation_at_fn)(uint64_t);
typedef void (*test_get_allocator_fn)(uint64_t *, uint64_t *, uint64_t *, uint64_t *, uint64_t *, uint64_t *);
typedef void (*test_set_swap_channels_fn)(uint32_t);
typedef uint32_t (*test_convert_video_fn)(const superfriendo_video_desc *, const uint8_t *, uint32_t, uint32_t *, uint32_t);
typedef void (*test_reset_audio_fn)(void);
typedef uint32_t (*test_submit_audio_fn)(const superfriendo_audio_desc *, const uint8_t *, uint32_t);
typedef void (*test_get_audio_state_fn)(uint32_t *, uint32_t *, uint32_t *);
typedef uint32_t (*test_audio_capacity_fn)(void);
typedef uint32_t (*test_format_fault_fn)(const superfriendo_fault_info *, char *, uint32_t);
typedef uint32_t (*test_log_fault_record_fn)(const superfriendo_fault_info *);

typedef struct mock_api {
  retro_api_version_fn api_version;
  retro_set_environment_fn set_environment;
  retro_set_video_refresh_fn set_video_refresh;
  retro_set_audio_sample_fn set_audio_sample;
  retro_set_audio_sample_batch_fn set_audio_sample_batch;
  retro_set_input_poll_fn set_input_poll;
  retro_set_input_state_fn set_input_state;
  retro_init_fn init;
  retro_deinit_fn deinit;
  retro_get_system_info_fn get_system_info;
  retro_get_system_av_info_fn get_system_av_info;
  retro_set_controller_port_device_fn set_controller_port_device;
  retro_reset_fn reset;
  retro_run_fn run;
  retro_serialize_size_fn serialize_size;
  retro_serialize_fn serialize;
  retro_unserialize_fn unserialize;
  retro_cheat_reset_fn cheat_reset;
  retro_cheat_set_fn cheat_set;
  retro_load_game_fn load_game;
  retro_load_game_special_fn load_game_special;
  retro_unload_game_fn unload_game;
  retro_get_region_fn get_region;
  retro_get_memory_data_fn get_memory_data;
  retro_get_memory_size_fn get_memory_size;
} mock_api;

typedef enum mock_callback_event {
  MOCK_CALLBACK_INPUT_POLL = 1,
  MOCK_CALLBACK_INPUT_STATE,
  MOCK_CALLBACK_VIDEO,
  MOCK_CALLBACK_AUDIO
} mock_callback_event;

typedef struct mock_callback_record {
  uint32_t run;
  mock_callback_event event;
} mock_callback_record;

/* This synchronous mock trace checks order; it makes no thread-safety claim. */
static mock_callback_record g_callback_trace[MOCK_CALLBACK_TRACE_CAPACITY];
static size_t g_callback_trace_count;
static uint32_t g_callback_run;
static uint32_t g_callback_trace_overflow;

static void trace_callback(mock_callback_event event) {
  if (g_callback_run == 0u || g_callback_trace_count >= MOCK_CALLBACK_TRACE_CAPACITY) {
    g_callback_trace_overflow = 1u;
    return;
  }
  g_callback_trace[g_callback_trace_count].run = g_callback_run;
  g_callback_trace[g_callback_trace_count].event = event;
  g_callback_trace_count++;
}

static void run_mock(mock_api *api) {
  if (g_callback_run == UINT32_MAX) {
    g_callback_trace_overflow = 1u;
  } else {
    g_callback_run++;
  }
  api->run();
}

static int check_callback_order(size_t expected_runs) {
  size_t groups = 0u;
  size_t position = 0u;
  size_t i;
  uint32_t current_run = 0u;
  uint32_t previous_run = 0u;
  for (i = 0u; i < g_callback_trace_count; ++i) {
    const mock_callback_record *record = &g_callback_trace[i];
    mock_callback_event expected;
    if (record->run != current_run) {
      if ((current_run != 0u && position != 15u) || record->run <= previous_run) return 0;
      groups++;
      previous_run = record->run;
      current_run = record->run;
      position = 0u;
    }
    if (position == 0u) expected = MOCK_CALLBACK_INPUT_POLL;
    else if (position <= 12u) expected = MOCK_CALLBACK_INPUT_STATE;
    else if (position == 13u) expected = MOCK_CALLBACK_VIDEO;
    else if (position == 14u) expected = MOCK_CALLBACK_AUDIO;
    else return 0;
    if (record->event != expected) return 0;
    position++;
  }
  return g_callback_trace_overflow == 0u && groups == expected_runs && position == 15u;
}

typedef struct mock_fault_api {
  test_reset_allocator_fn reset_allocator;
  test_fail_allocation_at_fn fail_allocation_at;
  test_get_allocator_fn get_allocator;
  test_format_fault_fn format_fault;
  test_log_fault_record_fn log_fault_record;
} mock_fault_api;

typedef struct mock_output_api {
  test_set_swap_channels_fn set_swap_channels;
  test_convert_video_fn convert_video;
  test_reset_audio_fn reset_audio;
  test_submit_audio_fn submit_audio;
  test_get_audio_state_fn get_audio_state;
  test_audio_capacity_fn audio_capacity;
} mock_output_api;

typedef struct mock_frame {
  superfriendo_progress progress;
  superfriendo_video_desc video_desc;
  uint32_t video_bytes;
  uint8_t video[MOCK_RAW_BYTES];
  superfriendo_audio_desc audio_desc;
  uint32_t audio_bytes;
  uint8_t audio[MOCK_AUDIO_MAX_FRAMES * 4u];
  uint8_t report[MOCK_REPORT_BYTES];
} mock_frame;

typedef struct mock_state {
  uint32_t input_mask;
  uint32_t invalid_input_queries;
  uint32_t input_poll_calls;
  uint32_t input_state_calls;
  uint32_t pixel_format_calls;
  uint32_t pixel_format_ok;
  uint32_t reject_pixel_format;
  uint32_t video_calls;
  uint32_t duplicate_video_calls;
  uint32_t callback_errors;
  uint32_t audio_batch_calls;
  uint64_t audio_offered_frames;
  uint64_t audio_accepted_frames;
  size_t audio_captured_frames;
  uint32_t xrgb[MOCK_FRAMES][MOCK_PIXELS];
  int16_t audio[MOCK_AUDIO_MAX_FRAMES * 2u];
  char logs[MOCK_LOG_BYTES];
  size_t logs_used;
  uint32_t log_overflow;
} mock_state;

static mock_state g_mock;
static mock_frame g_expected[MOCK_FRAMES];
/* Boot-specific capture: the module's video/audio callbacks write here so the boot case never reuses
 * the two-frame S0 buffer. g_mock.video_calls is the shared frame index (the boot callbacks store into
 * g_boot.xrgb[g_mock.video_calls]); the audio counters and stream are boot-local. */
typedef struct boot_state {
  uint32_t audio_batch_calls;
  uint64_t audio_offered_frames;
  uint64_t audio_accepted_frames;
  size_t audio_captured_frames;
  uint32_t callback_errors;
  uint32_t xrgb[BOOT_CAPTURE_FRAMES][MOCK_PIXELS];
  int16_t audio[BOOT_AUDIO_MAX_FRAMES * 2u];
} boot_state;
static boot_state g_boot;
static mock_frame g_boot_expected[BOOT_CAPTURE_FRAMES];
/* Independent guest-shadow read captured by load_boot_expected after the seventh advance: the authored
 * backdrop word at $7E:1F4A (raw 0x6208) converted to RGB565 0x4438. */
static uint16_t g_boot_shadow_raw;
/* Frame-export payload read back from the sidecar (header stripped) for the boot-export case. */
static uint8_t g_boot_export_payload[MOCK_RAW_BYTES];
/* Five-observation snapshot used to compare a refused-load live session against a fresh unchallenged one
 * over the same nine-run window (last progress/guest lines, frame-8 XRGB, nine input lines, audio stream). */
typedef struct boot_observation {
  char progress[512];
  char guest[512];
  uint32_t frame[MOCK_PIXELS];
  char input_lines[8192];
  uint64_t audio_frames;
  size_t audio_captured;
  int16_t audio[BOOT_AUDIO_MAX_FRAMES * 2u];
} boot_observation;
static boot_observation g_boot_obs_a;
static boot_observation g_boot_obs_b;
static uint8_t g_content[SUPERFRIENDO_S0_MAX_CONTENT_BYTES];
static uint8_t g_control_content[SUPERFRIENDO_S0_MAX_CONTENT_BYTES];
static size_t g_content_size;
static uint8_t g_expected_audio[MOCK_AUDIO_MAX_FRAMES * 4u];
static uint32_t g_expected_audio_bytes;
static uint64_t g_expected_audio_frames;
static uint32_t g_case_mode;
static uint32_t g_reentry_enabled;
static uint32_t g_reentry_attempted;
static retro_unload_game_fn g_reentry_unload;
static retro_set_video_refresh_fn g_reentry_set_video;
static uint64_t g_backpressure_offered_frames;
static uint32_t g_backpressure_calls;
static uint32_t g_backpressure_pending;
static uint8_t g_synthetic_video_raw[MOCK_RAW_BYTES];
static uint32_t g_synthetic_video_xrgb[MOCK_PIXELS];
static uint8_t g_synthetic_audio_bytes[MOCK_AUDIO_MAX_FRAMES * 4u];
static int16_t g_synthetic_audio_expected[MOCK_SYNTH_AUDIO_FRAMES * 2u];
static size_t g_synthetic_audio_expected_frames;
static size_t g_synthetic_audio_retired_frames;
static uint64_t g_synthetic_audio_offered_frames;
static uint64_t g_synthetic_audio_accepted_frames;
static uint32_t g_synthetic_audio_calls;
static uint32_t g_synthetic_audio_errors;
static size_t g_synthetic_audio_accept_script[8];
static uint32_t g_synthetic_audio_accept_script_length;
static uint32_t g_synthetic_audio_accept_script_position;
static uint32_t g_synthetic_audio_overaccept;
static uint64_t g_variable_audio_offered_frames;
static uint64_t g_variable_audio_accepted_frames;
static uint32_t g_variable_audio_calls;
static uint64_t g_allocation_failure_ordinals;
static char g_sram_failure[192];
static uint32_t g_sram_video_calls;
static uint32_t g_sram_audio_calls;
static uint32_t g_sram_input_polls;
static uint32_t g_sram_input_states;
static uint32_t g_sram_callback_errors;
static uint32_t g_sram_refusal_cases;
static uint8_t g_sram_captured_bytes[2048];
static size_t g_sram_captured_size;
static uint32_t g_sram_capture_valid;

#define SUPERFRIENDO_SRAM_CASE(name) enum { superfriendo_sram_case_##name = 1 }
SUPERFRIENDO_SRAM_CASE(blank_guest_write);
SUPERFRIENDO_SRAM_CASE(reset_span);
SUPERFRIENDO_SRAM_CASE(admission_refusals);
SUPERFRIENDO_SRAM_CASE(available_memory);
SUPERFRIENDO_SRAM_CASE(active_load_refused);
SUPERFRIENDO_SRAM_CASE(host_capture);
SUPERFRIENDO_SRAM_CASE(fresh_restore);
SUPERFRIENDO_SRAM_CASE(reset_guest);
SUPERFRIENDO_SRAM_CASE(session_isolation);
SUPERFRIENDO_SRAM_CASE(fail_twin);
SUPERFRIENDO_SRAM_CASE(wrong_size);
SUPERFRIENDO_SRAM_CASE(facade_view_contract);
SUPERFRIENDO_SRAM_CASE(reset_allocation_refused);

static void *oracle_alloc(void *ctx, uint32_t bytes) {
  (void)ctx;
  return malloc((size_t)bytes);
}

static void oracle_free(void *ctx, void *ptr, uint32_t bytes) {
  (void)ctx;
  (void)bytes;
  free(ptr);
}

typedef struct sram_facade_allocator_state {
  uint32_t allocations;
  uint32_t frees;
  uint32_t live;
} sram_facade_allocator_state;

static void *sram_facade_alloc(void *ctx, uint32_t bytes) {
  sram_facade_allocator_state *state = (sram_facade_allocator_state *)ctx;
  void *ptr = malloc((size_t)bytes);
  if (ptr != NULL) {
    state->allocations++;
    state->live++;
  }
  return ptr;
}

static void sram_facade_free(void *ctx, void *ptr, uint32_t bytes) {
  sram_facade_allocator_state *state = (sram_facade_allocator_state *)ctx;
  (void)bytes;
  if (ptr != NULL) {
    state->frees++;
    if (state->live != 0u) state->live--;
  }
  free(ptr);
}

static int sram_all_bytes_equal(const uint8_t *bytes, size_t size, uint8_t expected);

static uint16_t read_u16le(const uint8_t *bytes) {
  return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8u));
}

static uint32_t read_u32le(const uint8_t *bytes) {
  return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8u) | ((uint32_t)bytes[2] << 16u) |
         ((uint32_t)bytes[3] << 24u);
}

static uint8_t scale5(uint32_t channel) {
  return (uint8_t)((channel << 3u) | (channel >> 2u));
}

static uint32_t to_xrgb(uint16_t pixel) {
  return (uint32_t)scale5((uint32_t)pixel & 31u) << 16u |
         (uint32_t)scale5(((uint32_t)pixel >> 5u) & 31u) << 8u |
         (uint32_t)scale5(((uint32_t)pixel >> 10u) & 31u);
}

/* RGB565 packing, hand-derived from the adapter's XRGB word: the 8-bit channels were replicated from
 * 5 bits by scale5, so r5=(x>>19)&31, g6=(x>>10)&63, b5=(x>>3)&31 and the word is
 * (r5<<11)|(g6<<5)|b5. Green is the replicated 6-bit value, not g5<<1. */
static uint16_t rgb565_from_xrgb(uint32_t x) {
  return (uint16_t)((((x >> 19u) & 31u) << 11u) | (((x >> 10u) & 63u) << 5u) | ((x >> 3u) & 31u));
}

/* Independent path: pack the direct-core raw 15-bit word through this harness's own to_xrgb. */
static uint16_t rgb565_from_raw(uint16_t raw) {
  return rgb565_from_xrgb(to_xrgb(raw));
}

static int load_bytes(const char *path, uint8_t *buffer, size_t capacity, size_t *out_size) {
  FILE *file = fopen(path, "rb");
  long length;
  size_t count;
  if (file == NULL) return 0;
  if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < 0 ||
      (uint64_t)length > (uint64_t)capacity || fseek(file, 0, SEEK_SET) != 0) {
    (void)fclose(file);
    return 0;
  }
  count = fread(buffer, 1u, (size_t)length, file);
  if (fclose(file) != 0 || count != (size_t)length) return 0;
  *out_size = count;
  return 1;
}

static int write_bytes(const char *path, const void *bytes, size_t length) {
  FILE *file = fopen(path, "wb");
  int ok;
  if (file == NULL) return 0;
  ok = fwrite(bytes, 1u, length, file) == length && fclose(file) == 0;
  return ok;
}

static int read_file_span(const char *path, uint64_t offset, uint8_t *buffer, size_t length) {
  FILE *file;
  int ok;
  if (offset > (uint64_t)LONG_MAX) return 0;
  file = fopen(path, "rb");
  if (file == NULL) return 0;
  ok = fseek(file, (long)offset, SEEK_SET) == 0 && fread(buffer, 1u, length, file) == length;
  if (fclose(file) != 0) ok = 0;
  return ok;
}

static int parse_u64(const char *text, uint64_t *out) {
  char *end = NULL;
  unsigned long long value;
  if (text == NULL || *text == '\0' || *text == '-') return 0;
  errno = 0;
  value = strtoull(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0') return 0;
  *out = (uint64_t)value;
  return 1;
}

static int compare_headless(const char *directory) {
  char streams_path[PATH_MAX];
  char video_path[PATH_MAX];
  char audio_path[PATH_MAX];
  FILE *streams = NULL;
  char line[2048];
  uint32_t video_rows = 0u;
  uint32_t audio_rows = 0u;
  uint64_t audio_bytes_seen = 0u;
  uint64_t audio_next_offset = 0u;
  uint64_t video_next_offset = 0u;
  static const char header[] =
      "stream\tindex\toffset\tbytes\tmaster_clock\twidth\theight\tstride\tformat\tfield\tregion\t"
      "rate\tchannels\tsamples\tprogress_frames\tevents_applied\tlatch_xor\tscratch_lo\tscratch_hi\t"
      "audio_samples_total\ttime_consumed\n";
  if (snprintf(streams_path, sizeof streams_path, "%s/streams.tsv", directory) >= (int)sizeof streams_path ||
      snprintf(video_path, sizeof video_path, "%s/video.raw", directory) >= (int)sizeof video_path ||
      snprintf(audio_path, sizeof audio_path, "%s/audio.s16le", directory) >= (int)sizeof audio_path)
    return 0;
  streams = fopen(streams_path, "r");
  if (streams == NULL) return 0;
  if (fgets(line, sizeof line, streams) == NULL || strcmp(line, header) != 0) {
    (void)fclose(streams);
    return 0;
  }
  while (fgets(line, sizeof line, streams) != NULL) {
    char *fields[21];
    char *save = NULL;
    char *part;
    uint32_t n = 0u;
    uint64_t index, offset, bytes, master_clock, v0, v1, v2, v3, v4, v5;
    part = strtok_r(line, "\t\r\n", &save);
    while (part != NULL && n < 21u) {
      fields[n++] = part;
      part = strtok_r(NULL, "\t\r\n", &save);
    }
    if (n != 21u || part != NULL) {
      (void)fclose(streams);
      return 0;
    }
    if (strcmp(fields[0], "video") == 0) {
      if (!parse_u64(fields[1], &index) || !parse_u64(fields[2], &offset) ||
          !parse_u64(fields[3], &bytes) || !parse_u64(fields[4], &master_clock) ||
          !parse_u64(fields[5], &v0) || !parse_u64(fields[6], &v1) ||
          !parse_u64(fields[7], &v2) || !parse_u64(fields[8], &v3) ||
          !parse_u64(fields[9], &v4) || !parse_u64(fields[10], &v5) ||
          index != (uint64_t)video_rows || index >= MOCK_FRAMES || offset != video_next_offset ||
          bytes != MOCK_RAW_BYTES || master_clock != g_expected[index].progress.ticks ||
          v0 != MOCK_WIDTH || v1 != MOCK_HEIGHT || v2 != MOCK_RAW_STRIDE ||
          v3 != SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE || v4 != 0u || v5 != SUPERFRIENDO_VIDEO_REGION_NTSC ||
          !read_file_span(video_path, offset, g_content, (size_t)bytes) ||
          memcmp(g_content, g_expected[index].video, (size_t)bytes) != 0) {
        (void)fclose(streams);
        return 0;
      }
      video_next_offset += bytes;
      video_rows++;
    } else if (strcmp(fields[0], "audio") == 0) {
      uint64_t format, rate, channels, samples;
      if (!parse_u64(fields[1], &index) || !parse_u64(fields[2], &offset) ||
          !parse_u64(fields[3], &bytes) || !parse_u64(fields[4], &master_clock) ||
          !parse_u64(fields[8], &format) || !parse_u64(fields[11], &rate) ||
          !parse_u64(fields[12], &channels) || !parse_u64(fields[13], &samples) ||
          offset != audio_next_offset || bytes != samples * 4u ||
          format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO || rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ || channels != 2u) {
        (void)fclose(streams);
        return 0;
      }
      audio_next_offset += bytes;
      audio_bytes_seen += bytes;
      audio_rows++;
    }
  }
  if (fclose(streams) != 0 || video_rows != MOCK_FRAMES || audio_rows == 0u ||
      audio_bytes_seen < (uint64_t)g_expected_audio_bytes ||
      !read_file_span(audio_path, 0u, g_content, (size_t)g_expected_audio_bytes) ||
      memcmp(g_content, g_expected_audio, (size_t)g_expected_audio_bytes) != 0) return 0;
  printf("HEADLESS-MATCH frames=%" PRIu32 " first_ticks=%" PRIu64 " second_ticks=%" PRIu64
         " audio_prefix_frames=%" PRIu64 " headless_audio_frames=%" PRIu64 "\n",
         video_rows, g_expected[0].progress.ticks, g_expected[1].progress.ticks,
         g_expected_audio_frames, audio_bytes_seen / 4u);
  return 1;
}

static void mock_log(enum retro_log_level level, const char *format, ...) {
  char message[1024];
  va_list args;
  int written;
  size_t length;
  (void)level;
  va_start(args, format);
  written = vsnprintf(message, sizeof message, format, args);
  va_end(args);
  if (written < 0) return;
  message[sizeof message - 1u] = '\0';
  length = strlen(message);
  if (length > sizeof g_mock.logs - g_mock.logs_used - 1u) {
    g_mock.log_overflow = 1u;
    return;
  }
  memcpy(g_mock.logs + g_mock.logs_used, message, length + 1u);
  g_mock.logs_used += length;
  if (g_case_mode == 0u) fputs(message, stdout);
}

static bool mock_environment(unsigned command, void *data) {
  if (command == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT) {
    enum retro_pixel_format *format = (enum retro_pixel_format *)data;
    g_mock.pixel_format_calls++;
    if (g_mock.reject_pixel_format != 0u) return false;
    if (format == NULL || *format != RETRO_PIXEL_FORMAT_XRGB8888) return false;
    g_mock.pixel_format_ok = 1u;
    return true;
  }
  if (command == RETRO_ENVIRONMENT_GET_LOG_INTERFACE) {
    struct retro_log_callback *callback = (struct retro_log_callback *)data;
    if (callback == NULL) return false;
    callback->log = mock_log;
    return true;
  }
  if (command == RETRO_ENVIRONMENT_GET_CAN_DUPE) {
    bool *can_dupe = (bool *)data;
    if (can_dupe == NULL) return false;
    *can_dupe = false;
    return true;
  }
  return false;
}

static void mock_video(const void *data, unsigned width, unsigned height, size_t pitch) {
  uint32_t frame = g_mock.video_calls;
  unsigned y;
  trace_callback(MOCK_CALLBACK_VIDEO);
  if (data == NULL) {
    g_mock.duplicate_video_calls++;
    g_mock.callback_errors++;
    return;
  }
  if (frame >= MOCK_FRAMES || width != MOCK_WIDTH || height != MOCK_HEIGHT || pitch != MOCK_XRGB_STRIDE) {
    g_mock.callback_errors++;
    return;
  }
  for (y = 0u; y < MOCK_HEIGHT; ++y) {
    memcpy(&g_mock.xrgb[frame][(size_t)y * MOCK_WIDTH],
           (const uint8_t *)data + (size_t)y * pitch, MOCK_XRGB_STRIDE);
  }
  g_mock.video_calls++;
  if (g_reentry_enabled != 0u && g_reentry_attempted == 0u) {
    g_reentry_attempted = 1u;
    g_reentry_unload();
    g_reentry_set_video(NULL);
  }
}

static size_t mock_audio_batch(const int16_t *data, size_t frames) {
  trace_callback(MOCK_CALLBACK_AUDIO);
  if ((frames > 0u && data == NULL) || frames > MOCK_AUDIO_MAX_FRAMES - g_mock.audio_captured_frames) {
    g_mock.callback_errors++;
    return 0u;
  }
  g_mock.audio_batch_calls++;
  g_mock.audio_offered_frames += (uint64_t)frames;
  memcpy(&g_mock.audio[g_mock.audio_captured_frames * 2u], data, frames * 2u * sizeof(int16_t));
  g_mock.audio_captured_frames += frames;
  g_mock.audio_accepted_frames += (uint64_t)frames;
  return frames;
}

/* Boot video capture: frame index is the shared g_mock.video_calls. An index at or above
 * BOOT_CAPTURE_FRAMES is a capture-overflow failure rather than a silent drop. */
static void mock_boot_video(const void *data, unsigned width, unsigned height, size_t pitch) {
  uint32_t frame = g_mock.video_calls;
  unsigned y;
  trace_callback(MOCK_CALLBACK_VIDEO);
  if (data == NULL) {
    g_mock.duplicate_video_calls++;
    g_boot.callback_errors++;
    return;
  }
  if (frame >= BOOT_CAPTURE_FRAMES || width != MOCK_WIDTH || height != MOCK_HEIGHT ||
      pitch != MOCK_XRGB_STRIDE) {
    g_boot.callback_errors++;
    return;
  }
  for (y = 0u; y < MOCK_HEIGHT; ++y)
    memcpy(&g_boot.xrgb[frame][(size_t)y * MOCK_WIDTH],
           (const uint8_t *)data + (size_t)y * pitch, MOCK_XRGB_STRIDE);
  g_mock.video_calls++;
}

/* Audio-isolation video callback (AUD-04): the isolation case asserts audio and descriptors only, so this
 * accepts any number of real frames (no BOOT_CAPTURE_FRAMES bound) and stores nothing. The geometry must
 * still be the exact module output, so a wrong frame is a callback error rather than a silent drop. */
static void mock_isolation_video(const void *data, unsigned width, unsigned height, size_t pitch) {
  trace_callback(MOCK_CALLBACK_VIDEO);
  if (data == NULL || width != MOCK_WIDTH || height != MOCK_HEIGHT || pitch != MOCK_XRGB_STRIDE) {
    g_mock.callback_errors++;
    return;
  }
  g_mock.video_calls++;
}

/* Boot audio capture sized for the aggregate stream (BOOT_AUDIO_MAX_FRAMES stereo frames); accepts every
 * offered frame so the per-run accepted count equals the module's offered count. */
static size_t mock_boot_audio_batch(const int16_t *data, size_t frames) {
  trace_callback(MOCK_CALLBACK_AUDIO);
  if ((frames > 0u && data == NULL) || g_boot.audio_captured_frames > BOOT_AUDIO_MAX_FRAMES ||
      frames > BOOT_AUDIO_MAX_FRAMES - g_boot.audio_captured_frames) {
    g_boot.callback_errors++;
    return 0u;
  }
  g_boot.audio_batch_calls++;
  g_boot.audio_offered_frames += (uint64_t)frames;
  memcpy(&g_boot.audio[g_boot.audio_captured_frames * 2u], data, frames * 2u * sizeof(int16_t));
  g_boot.audio_captured_frames += frames;
  g_boot.audio_accepted_frames += (uint64_t)frames;
  return frames;
}

/* Boot audio capture that deliberately rejects every offered batch while still tracing and counting the
 * call, so the independence control can prove the exported bytes do not depend on acceptance. */
static size_t mock_boot_audio_reject(const int16_t *data, size_t frames) {
  trace_callback(MOCK_CALLBACK_AUDIO);
  if (frames > 0u && data == NULL) {
    g_boot.callback_errors++;
    return 0u;
  }
  g_boot.audio_batch_calls++;
  g_boot.audio_offered_frames += (uint64_t)frames;
  return 0u;
}

static size_t mock_audio_zero_accept(const int16_t *data, size_t frames) {
  if (frames > 0u && data == NULL) {
    g_mock.callback_errors++;
    return 0u;
  }
  g_backpressure_calls++;
  g_backpressure_offered_frames += (uint64_t)frames;
  return 0u;
}

static void mock_input_poll(void) {
  trace_callback(MOCK_CALLBACK_INPUT_POLL);
  g_mock.input_poll_calls++;
}

static int16_t mock_input_state(unsigned port, unsigned device, unsigned index, unsigned id) {
  trace_callback(MOCK_CALLBACK_INPUT_STATE);
  if (port != 0u || device != RETRO_DEVICE_JOYPAD || index != 0u || id >= 12u) {
    g_mock.invalid_input_queries++;
    return 0;
  }
  g_mock.input_state_calls++;
  return (g_mock.input_mask & (UINT32_C(1) << id)) != 0u ? 1 : 0;
}

static void mock_sram_video(const void *data, unsigned width, unsigned height, size_t pitch) {
  g_sram_video_calls++;
  if (data == NULL || width != MOCK_WIDTH || height != MOCK_HEIGHT || pitch != MOCK_XRGB_STRIDE)
    g_sram_callback_errors++;
}

static size_t mock_sram_audio_batch(const int16_t *data, size_t frames) {
  g_sram_audio_calls++;
  if (frames != 0u && data == NULL) {
    g_sram_callback_errors++;
    return 0u;
  }
  return frames;
}

static void mock_sram_input_poll(void) {
  g_sram_input_polls++;
}

static int16_t mock_sram_input_state(unsigned port, unsigned device, unsigned index, unsigned id) {
  if (port != 0u || device != RETRO_DEVICE_JOYPAD || index != 0u || id >= 12u) {
    g_sram_callback_errors++;
    return 0;
  }
  g_sram_input_states++;
  return (g_mock.input_mask & (UINT32_C(1) << id)) != 0u ? 1 : 0;
}

static int load_api(void *module, mock_api *api) {
#define LOAD_API(field, symbol) do { \
    void *resolved; \
    (void)dlerror(); \
    resolved = dlsym(module, symbol); \
    if (dlerror() != NULL || resolved == NULL || sizeof api->field != sizeof resolved) return 0; \
    memcpy(&api->field, &resolved, sizeof resolved); \
  } while (0)
  memset(api, 0, sizeof *api);
  LOAD_API(api_version, "retro_api_version");
  LOAD_API(set_environment, "retro_set_environment");
  LOAD_API(set_video_refresh, "retro_set_video_refresh");
  LOAD_API(set_audio_sample, "retro_set_audio_sample");
  LOAD_API(set_audio_sample_batch, "retro_set_audio_sample_batch");
  LOAD_API(set_input_poll, "retro_set_input_poll");
  LOAD_API(set_input_state, "retro_set_input_state");
  LOAD_API(init, "retro_init");
  LOAD_API(deinit, "retro_deinit");
  LOAD_API(get_system_info, "retro_get_system_info");
  LOAD_API(get_system_av_info, "retro_get_system_av_info");
  LOAD_API(set_controller_port_device, "retro_set_controller_port_device");
  LOAD_API(reset, "retro_reset");
  LOAD_API(run, "retro_run");
  LOAD_API(serialize_size, "retro_serialize_size");
  LOAD_API(serialize, "retro_serialize");
  LOAD_API(unserialize, "retro_unserialize");
  LOAD_API(cheat_reset, "retro_cheat_reset");
  LOAD_API(cheat_set, "retro_cheat_set");
  LOAD_API(load_game, "retro_load_game");
  LOAD_API(load_game_special, "retro_load_game_special");
  LOAD_API(unload_game, "retro_unload_game");
  LOAD_API(get_region, "retro_get_region");
  LOAD_API(get_memory_data, "retro_get_memory_data");
  LOAD_API(get_memory_size, "retro_get_memory_size");
#undef LOAD_API
  return 1;
}

static int load_fault_api(void *module, mock_fault_api *api) {
#define LOAD_TEST_API(field, symbol) do { \
    void *resolved; \
    (void)dlerror(); \
    resolved = dlsym(module, symbol); \
    if (dlerror() != NULL || resolved == NULL || sizeof api->field != sizeof resolved) return 0; \
    memcpy(&api->field, &resolved, sizeof resolved); \
  } while (0)
  memset(api, 0, sizeof *api);
  LOAD_TEST_API(reset_allocator, "superfriendo_libretro_test_reset_allocator");
  LOAD_TEST_API(fail_allocation_at, "superfriendo_libretro_test_fail_allocation_at");
  LOAD_TEST_API(get_allocator, "superfriendo_libretro_test_get_allocator");
  LOAD_TEST_API(format_fault, "superfriendo_libretro_test_format_fault");
  LOAD_TEST_API(log_fault_record, "superfriendo_libretro_test_log_fault_record");
#undef LOAD_TEST_API
  return 1;
}

static int load_output_api(void *module, mock_output_api *api) {
#define LOAD_OUTPUT_API(field, symbol) do { \
    void *resolved; \
    (void)dlerror(); \
    resolved = dlsym(module, symbol); \
    if (dlerror() != NULL || resolved == NULL || sizeof api->field != sizeof resolved) return 0; \
    memcpy(&api->field, &resolved, sizeof resolved); \
  } while (0)
  memset(api, 0, sizeof *api);
  LOAD_OUTPUT_API(set_swap_channels, "superfriendo_libretro_test_set_swap_channels");
  LOAD_OUTPUT_API(convert_video, "superfriendo_libretro_test_convert_video");
  LOAD_OUTPUT_API(reset_audio, "superfriendo_libretro_test_reset_audio");
  LOAD_OUTPUT_API(submit_audio, "superfriendo_libretro_test_submit_audio");
  LOAD_OUTPUT_API(get_audio_state, "superfriendo_libretro_test_get_audio_state");
  LOAD_OUTPUT_API(audio_capacity, "superfriendo_libretro_test_audio_capacity");
#undef LOAD_OUTPUT_API
  return 1;
}

static int load_expected(uint32_t mask) {
  superfriendo_allocator allocator = {NULL, oracle_alloc, oracle_free};
  superfriendo_machine *machine = NULL;
  const char *reason = NULL;
  superfriendo_status status;
  uint32_t frame;
  g_expected_audio_bytes = 0u;
  g_expected_audio_frames = 0u;
  status = superfriendo_create("s0-ntsc-lorom", &allocator, &machine, &reason);
  if (status != SUPERFRIENDO_OK || machine == NULL) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-oracle-create status=%s reason=%s\n",
            superfriendo_status_name(status), reason != NULL ? reason : "none");
    return 0;
  }
  status = superfriendo_load(machine, g_content, (uint32_t)g_content_size, MOCK_SEED, &reason);
  if (status != SUPERFRIENDO_OK) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-oracle-load status=%s reason=%s\n",
            superfriendo_status_name(status), reason != NULL ? reason : "none");
    (void)superfriendo_destroy(&machine);
    return 0;
  }
  for (frame = 0u; frame < MOCK_FRAMES; ++frame) {
    uint32_t video_needed = 0u;
    uint32_t audio_needed = 0u;
    superfriendo_progress next = {0};
    status = superfriendo_set_input(machine, 0u, mask, frame == 0u ? 0u : g_expected[frame - 1u].progress.ticks);
    if (status != SUPERFRIENDO_OK) goto oracle_fail;
    status = superfriendo_advance(machine, MOCK_RUN_CLOCKS, &next);
    if (status != SUPERFRIENDO_OK || next.frames != (uint64_t)frame + 1u) goto oracle_fail;
    g_expected[frame].progress = next;
    status = superfriendo_read_video(machine, &g_expected[frame].video_desc, NULL, 0u, &video_needed);
    if (status != SUPERFRIENDO_OK || video_needed != MOCK_RAW_BYTES ||
        g_expected[frame].video_desc.width != MOCK_WIDTH ||
        g_expected[frame].video_desc.height != MOCK_HEIGHT ||
        g_expected[frame].video_desc.stride != MOCK_RAW_STRIDE ||
        g_expected[frame].video_desc.format != SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE ||
        g_expected[frame].video_desc.time_consumed !=
            (frame == 0u ? UINT64_C(98801) : MOCK_RUN_CLOCKS)) goto oracle_fail;
    status = superfriendo_read_video(machine, &g_expected[frame].video_desc, g_expected[frame].video,
                            sizeof g_expected[frame].video, &g_expected[frame].video_bytes);
    if (status != SUPERFRIENDO_OK || g_expected[frame].video_bytes != MOCK_RAW_BYTES) goto oracle_fail;
    status = superfriendo_read_audio(machine, &g_expected[frame].audio_desc, NULL, 0u, &audio_needed);
    if (status != SUPERFRIENDO_OK || g_expected[frame].audio_desc.format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO ||
        g_expected[frame].audio_desc.channels != 2u ||
        g_expected[frame].audio_desc.rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ ||
        audio_needed != g_expected[frame].audio_desc.samples * 4u ||
        audio_needed > sizeof g_expected[frame].audio) goto oracle_fail;
    status = superfriendo_read_audio(machine, &g_expected[frame].audio_desc, g_expected[frame].audio,
                            sizeof g_expected[frame].audio, &g_expected[frame].audio_bytes);
    if (status != SUPERFRIENDO_OK || g_expected[frame].audio_bytes != audio_needed ||
        g_expected_audio_bytes > sizeof g_expected_audio - audio_needed) goto oracle_fail;
    memcpy(&g_expected_audio[g_expected_audio_bytes], g_expected[frame].audio, audio_needed);
    g_expected_audio_bytes += audio_needed;
    g_expected_audio_frames += g_expected[frame].audio_desc.samples;
    {
      uint32_t report_needed = 0u;
      status = superfriendo_read_report(machine, g_expected[frame].report, sizeof g_expected[frame].report,
                               &report_needed);
      if (status != SUPERFRIENDO_OK || report_needed != MOCK_REPORT_BYTES) goto oracle_fail;
    }
  }
  (void)superfriendo_destroy(&machine);
  return 1;

oracle_fail:
  fprintf(stderr, "FAIL-REASON: libretro.contract-oracle-replay frame=%" PRIu32 " status=%s\n",
          frame, superfriendo_status_name(status));
  if (machine != NULL) (void)superfriendo_destroy(&machine);
  return 0;
}

static int check_report(uint32_t wrong_mask) {
  const uint8_t *report = g_expected[MOCK_FRAMES - 1u].report;
  uint16_t verdict = read_u16le(&report[1]);
  uint16_t failures = read_u16le(&report[3]);
  uint16_t manual = read_u16le(&report[5]);
  uint16_t automatic = read_u16le(&report[7]);
  if (report[0] != 1u || read_u16le(&report[9]) != 2u ||
      read_u16le(&report[11]) != 1u || read_u16le(&report[13]) != 1u ||
      (report[15] & 1u) != 1u) return 0;
  if (wrong_mask == 0u)
    return verdict == UINT16_C(0x600d) && failures == 0u &&
           manual == MOCK_INPUT_PASS && automatic == MOCK_INPUT_PASS;
  return verdict == UINT16_C(0xdead) && failures == 1u &&
         manual == MOCK_INPUT_WRONG && automatic == MOCK_INPUT_WRONG;
}

static int check_api_info(mock_api *api) {
  struct retro_system_info system = {0};
  struct retro_system_av_info av = {0};
  double expected_fps = 21477272.0 / (double)MOCK_RUN_CLOCKS;
  if (api->api_version() != RETRO_API_VERSION) return 0;
  api->get_system_info(&system);
  if (system.library_name == NULL || strcmp(system.library_name, "Superfriendo") != 0 ||
      system.library_version == NULL || strcmp(system.library_version, "experimental local core") != 0 ||
      system.valid_extensions == NULL || strcmp(system.valid_extensions, "sfc|smc") != 0 ||
      system.need_fullpath || system.block_extract) return 0;
  api->get_system_av_info(&av);
  if (av.geometry.base_width != MOCK_WIDTH || av.geometry.base_height != MOCK_HEIGHT ||
      av.geometry.max_width != MOCK_WIDTH || av.geometry.max_height != MOCK_HEIGHT ||
      av.geometry.aspect_ratio < 1.333332f || av.geometry.aspect_ratio > 1.333334f ||
      av.timing.fps < expected_fps - 0.000001 || av.timing.fps > expected_fps + 0.000001 ||
      av.timing.sample_rate != (double)SUPERFRIENDO_S0_AUDIO_RATE_HZ) return 0;
  return 1;
}

static int check_logs(uint32_t mask) {
  char expected[1024];
  uint32_t frame;
  if (g_mock.log_overflow != 0u || strstr(g_mock.logs,
      "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1\n") == NULL)
    return 0;
  for (frame = 0u; frame < MOCK_FRAMES; ++frame) {
    uint64_t prior_ticks = frame == 0u ? 0u : g_expected[frame - 1u].progress.ticks;
    uint64_t tick_delta = g_expected[frame].progress.ticks - prior_ticks;
    int written = snprintf(expected, sizeof expected,
      "superfriendo:input at=%" PRIu64 " mask=0x%04" PRIx32 "\n", prior_ticks, mask);
    if (written < 0 || (size_t)written >= sizeof expected || strstr(g_mock.logs, expected) == NULL) return 0;
    written = snprintf(expected, sizeof expected,
      "superfriendo:progress run=%" PRIu32 " ticks=%" PRIu64 " delta=%" PRIu64 " reported=%" PRIu64
      " frames=%" PRIu64 " frame-delta=1 requested=%" PRIu64 " events=%" PRIu64 "\n",
      frame + 1u, g_expected[frame].progress.ticks, tick_delta,
      g_expected[frame].progress.time_consumed, g_expected[frame].progress.frames, MOCK_RUN_CLOCKS,
      g_expected[frame].progress.events_applied);
    if (written < 0 || (size_t)written >= sizeof expected || strstr(g_mock.logs, expected) == NULL) return 0;
    written = snprintf(expected, sizeof expected,
      "superfriendo:guest run=%" PRIu32 " version=1 verdict=0x%04x failures=0x%04x manual=0x%04x auto=0x%04x",
      frame + 1u, (unsigned)read_u16le(&g_expected[frame].report[1]),
      (unsigned)read_u16le(&g_expected[frame].report[3]),
      (unsigned)read_u16le(&g_expected[frame].report[5]),
      (unsigned)read_u16le(&g_expected[frame].report[7]));
    if (written < 0 || (size_t)written >= sizeof expected || strstr(g_mock.logs, expected) == NULL) return 0;
    written = snprintf(expected, sizeof expected,
      "superfriendo:audio run=%" PRIu32 " format=1 channels=2 rate=%u samples=%" PRIu32
      " bytes=%" PRIu32 " offered=%" PRIu32 " accepted=%" PRIu32,
      frame + 1u, SUPERFRIENDO_S0_AUDIO_RATE_HZ, g_expected[frame].audio_desc.samples,
      g_expected[frame].audio_bytes, g_expected[frame].audio_desc.samples,
      g_expected[frame].audio_desc.samples);
    if (written < 0 || (size_t)written >= sizeof expected || strstr(g_mock.logs, expected) == NULL) return 0;
    if (frame == 0u && g_expected[frame].video_desc.time_consumed != UINT64_C(98801)) return 0;
    if (frame == 1u && g_expected[frame].video_desc.time_consumed != MOCK_RUN_CLOCKS) return 0;
  }
  return 1;
}

static int write_capture_files(const char *directory) {
  char video_path[PATH_MAX];
  char audio_path[PATH_MAX];
  if (snprintf(video_path, sizeof video_path, "%s/mock-video.xrgb", directory) >= (int)sizeof video_path ||
      snprintf(audio_path, sizeof audio_path, "%s/mock-audio.s16le", directory) >= (int)sizeof audio_path)
    return 0;
  return write_bytes(video_path, g_mock.xrgb, sizeof g_mock.xrgb) &&
         write_bytes(audio_path, g_mock.audio, g_mock.audio_captured_frames * 2u * sizeof(int16_t));
}

static void reset_mock_state(uint32_t mask) {
  memset(&g_mock, 0, sizeof g_mock);
  g_mock.input_mask = mask;
  g_callback_trace_count = 0u;
  g_callback_run = 0u;
  g_callback_trace_overflow = 0u;
}

static void reset_boot_capture(void) {
  memset(&g_boot, 0, sizeof g_boot);
}

static void reset_sram_capture(void) {
  g_sram_video_calls = 0u;
  g_sram_audio_calls = 0u;
  g_sram_input_polls = 0u;
  g_sram_input_states = 0u;
  g_sram_callback_errors = 0u;
}

static void register_mock_callbacks(mock_api *api) {
  api->set_video_refresh(mock_video);
  api->set_audio_sample_batch(mock_audio_batch);
  api->set_input_poll(mock_input_poll);
  api->set_input_state(mock_input_state);
  api->set_controller_port_device(0u, RETRO_DEVICE_JOYPAD);
}

/* Boot callbacks: video and audio are boot-local buffers; input reuses the shared poll/state counters. */
static void register_boot_callbacks(mock_api *api) {
  api->set_video_refresh(mock_boot_video);
  api->set_audio_sample_batch(mock_boot_audio_batch);
  api->set_input_poll(mock_input_poll);
  api->set_input_state(mock_input_state);
  api->set_controller_port_device(0u, RETRO_DEVICE_JOYPAD);
}

static int sram_begin_bytes(mock_api *api, const uint8_t *content, size_t content_size) {
  struct retro_game_info game = {0};
  if (content == NULL || content_size == 0u || content_size > sizeof g_content ||
      content_size > (size_t)UINT32_MAX) return 0;
  api->deinit();
  reset_mock_state(MOCK_INPUT_PASS);
  g_content_size = content_size;
  api->set_environment(mock_environment);
  api->init();
  game.data = content;
  game.size = g_content_size;
  if (!api->load_game(&game)) return 0;
  reset_sram_capture();
  api->set_video_refresh(mock_sram_video);
  api->set_audio_sample_batch(mock_sram_audio_batch);
  api->set_input_poll(mock_sram_input_poll);
  api->set_input_state(mock_sram_input_state);
  api->set_controller_port_device(0u, RETRO_DEVICE_JOYPAD);
  return 1;
}

static int sram_begin_session(mock_api *api, const char *content_path) {
  size_t content_size = 0u;
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size)) return 0;
  return sram_begin_bytes(api, g_content, content_size);
}

static int sram_guest_report(uint16_t kind) {
  char expected[192];
  int written = snprintf(expected, sizeof expected,
                         "version=1 verdict=0x600d failures=0x0000 manual=0x%04x auto=0xfc00",
                         (unsigned)kind);
  return written > 0 && (size_t)written < sizeof expected &&
         strstr(g_mock.logs, "superfriendo:guest run=") != NULL && strstr(g_mock.logs, expected) != NULL;
}

static int sram_guest_report_values(size_t log_position, uint16_t verdict, uint16_t failures,
                                    uint16_t kind, uint16_t sum) {
  char expected[192];
  const char *logs;
  int written;
  if (log_position > g_mock.logs_used) return 0;
  written = snprintf(expected, sizeof expected,
                     "version=1 verdict=0x%04x failures=0x%04x manual=0x%04x auto=0x%04x",
                     (unsigned)verdict, (unsigned)failures, (unsigned)kind, (unsigned)sum);
  if (written <= 0 || (size_t)written >= sizeof expected) return 0;
  logs = &g_mock.logs[log_position];
  return strstr(logs, "superfriendo:guest run=") != NULL && strstr(logs, expected) != NULL;
}

static int sram_signal_observations(void) {
  if (g_mock.log_overflow != 0u || g_sram_callback_errors != 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "callback/log failure overflow=%u callback-errors=%u",
                   g_mock.log_overflow, g_sram_callback_errors);
    return 0;
  }
  if (strstr(g_mock.logs, "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1\n") == NULL ||
      strstr(g_mock.logs, "superfriendo:progress run=") == NULL || strstr(g_mock.logs, "superfriendo:video run=") == NULL ||
      strstr(g_mock.logs, "superfriendo:audio run=") == NULL ||
      g_sram_video_calls == 0u || g_sram_audio_calls == 0u || g_sram_input_polls == 0u ||
      g_sram_input_states == 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "signal missing readiness=%u progress=%u guest=1 video=%u audio=%u input=%u",
                   strstr(g_mock.logs, "superfriendo:readiness first-run") != NULL ? 1u : 0u,
                   strstr(g_mock.logs, "superfriendo:progress run=") != NULL ? 1u : 0u,
                   g_sram_video_calls, g_sram_audio_calls, g_sram_input_polls);
    return 0;
  }
  return 1;
}

static int sram_signal_observations_since(size_t log_position) {
  const char *logs;
  if (log_position > g_mock.logs_used) return 0;
  logs = &g_mock.logs[log_position];
  if (g_mock.log_overflow != 0u || g_sram_callback_errors != 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "callback/log failure overflow=%u callback-errors=%u",
                   g_mock.log_overflow, g_sram_callback_errors);
    return 0;
  }
  if (strstr(logs, "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1\n") == NULL ||
      strstr(logs, "superfriendo:progress run=") == NULL || strstr(logs, "superfriendo:guest run=") == NULL ||
      strstr(logs, "superfriendo:video run=") == NULL || strstr(logs, "superfriendo:audio run=") == NULL ||
      g_sram_video_calls == 0u || g_sram_audio_calls == 0u || g_sram_input_polls == 0u ||
      g_sram_input_states == 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "run segment missing readiness/progress/guest/video/audio/input evidence");
    return 0;
  }
  return 1;
}

static int sram_run_to_report(mock_api *api, uint16_t kind) {
  uint32_t run;
  for (run = 0u; run < 8u && !sram_guest_report(kind); ++run) run_mock(api);
  if (!sram_guest_report(kind)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "guest report kind=%u was absent after eight runs", (unsigned)kind);
    return 0;
  }
  return sram_signal_observations();
}

static int sram_run_to_report_values(mock_api *api, size_t log_position, uint16_t verdict,
                                     uint16_t failures, uint16_t kind, uint16_t sum) {
  uint32_t run;
  for (run = 0u; run < 8u &&
       !sram_guest_report_values(log_position, verdict, failures, kind, sum); ++run) run_mock(api);
  if (!sram_guest_report_values(log_position, verdict, failures, kind, sum)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "guest report verdict=0x%04x failures=0x%04x kind=%u sum=0x%04x absent after eight runs",
                   (unsigned)verdict, (unsigned)failures, (unsigned)kind, (unsigned)sum);
    return 0;
  }
  return sram_signal_observations_since(log_position);
}

static int sram_all_bytes_equal(const uint8_t *bytes, size_t size, uint8_t expected);

static int sram_host_restore_exact(uint8_t *span, size_t span_size,
                                   const uint8_t *save_bytes, size_t save_size) {
  if (span == NULL || save_bytes == NULL || span_size == 0u || save_size != span_size) return 0;
  memcpy(span, save_bytes, span_size);
  return 1;
}

static int sram_matches_written_pattern(const uint8_t *bytes, size_t size) {
  size_t i;
  if (bytes == NULL || size != 2048u) return 0;
  for (i = 0u; i < size; ++i)
    if (bytes[i] != (uint8_t)((i & 0xffu) ^ 0xa5u)) return 0;
  return 1;
}

static int sram_run_to_any_guest_report(mock_api *api) {
  uint32_t run;
  for (run = 0u; run < 8u && strstr(g_mock.logs, " version=1 verdict=0x") == NULL; ++run) run_mock(api);
  if (strstr(g_mock.logs, " version=1 verdict=0x") == NULL) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "guest report was absent after eight runs");
    return 0;
  }
  return sram_signal_observations();
}

static int sram_copy_log_line(char *out, size_t capacity, const char *prefix) {
  const char *start = strstr(g_mock.logs, prefix);
  const char *end;
  size_t length;
  if (start == NULL || capacity == 0u) return 0;
  end = strchr(start, '\n');
  if (end == NULL) return 0;
  length = (size_t)(end - start);
  if (length >= capacity) return 0;
  memcpy(out, start, length);
  out[length] = '\0';
  return 1;
}

static int sram_copy_last_log_line(char *out, size_t capacity, const char *prefix) {
  const char *cursor = g_mock.logs;
  const char *start = NULL;
  const char *found;
  const char *end;
  size_t length;
  if (capacity == 0u) return 0;
  while ((found = strstr(cursor, prefix)) != NULL) {
    start = found;
    cursor = found + 1;
  }
  if (start == NULL || (end = strchr(start, '\n')) == NULL) return 0;
  length = (size_t)(end - start);
  if (length >= capacity) return 0;
  memcpy(out, start, length);
  out[length] = '\0';
  return 1;
}

static int sram_facade_view_contract(const uint8_t *sram_bytes, uint32_t sram_size,
                                     const uint8_t *rom_bytes, uint32_t rom_size) {
  static const char *const no_ram_profiles[] = {"s0-ntsc-lorom", "s0-ntsc-lorom-sram"};
  sram_facade_allocator_state allocator_state = {0u, 0u, 0u};
  superfriendo_allocator allocator = {&allocator_state, sram_facade_alloc, sram_facade_free};
  superfriendo_machine *machine = NULL;
  superfriendo_machine *roundtrip = NULL;
  superfriendo_machine *control = NULL;
  uint8_t *view = (uint8_t *)(uintptr_t)1u;
  uint8_t *roundtrip_view = NULL;
  uint8_t bytes_before[2048];
  uint8_t framed[2100];
  uint8_t invalid[1] = {0u};
  uint32_t extent = UINT32_C(0x12345678);
  uint32_t framed_size = UINT32_C(0x87654321);
  uint32_t attempts_before_view;
  uint32_t frees_before_view;
  uint32_t i;
  superfriendo_progress progress;
  const char *reason = NULL;
  size_t profile_index;
#define SRAM_VIEW_FAIL(message) do { \
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "facade view: %s", message); \
    goto fail; \
  } while (0)
  if (superfriendo_sram_view(NULL, &view, &extent) != SUPERFRIENDO_INVALID_ARGUMENT ||
      view != (uint8_t *)(uintptr_t)1u || extent != UINT32_C(0x12345678))
    SRAM_VIEW_FAIL("null machine did not preserve both outputs");
  if (superfriendo_create("s0-ntsc-lorom-sram", &allocator, &machine, &reason) != SUPERFRIENDO_OK || machine == NULL)
    SRAM_VIEW_FAIL("battery machine creation failed");
  if (superfriendo_sram_view(machine, &view, &extent) != SUPERFRIENDO_BAD_STATE ||
      view != (uint8_t *)(uintptr_t)1u || extent != UINT32_C(0x12345678))
    SRAM_VIEW_FAIL("unloaded battery machine status or outputs incorrect");
  if (superfriendo_sram_view(machine, NULL, &extent) != SUPERFRIENDO_INVALID_ARGUMENT ||
      extent != UINT32_C(0x12345678))
    SRAM_VIEW_FAIL("null bytes output changed its sentinel");
  if (superfriendo_sram_view(machine, &view, NULL) != SUPERFRIENDO_INVALID_ARGUMENT ||
      view != (uint8_t *)(uintptr_t)1u)
    SRAM_VIEW_FAIL("null size output changed its sentinel");
  if (sram_size == 0u || superfriendo_load(machine, sram_bytes, sram_size, MOCK_SEED, &reason) != SUPERFRIENDO_OK)
    SRAM_VIEW_FAIL("battery fixture load failed");
  if (allocator_state.allocations != 2u || allocator_state.frees != 0u || allocator_state.live != 2u)
    SRAM_VIEW_FAIL("unexpected allocator state after machine and content load");
  if (superfriendo_sram_view(machine, &view, &extent) != SUPERFRIENDO_OK || view == NULL || extent != sizeof bytes_before)
    SRAM_VIEW_FAIL("eligible span status, address or size incorrect");
  memset(view, 0, extent);
  view[17u] = 0x6bu;
  memcpy(bytes_before, view, sizeof bytes_before);
  attempts_before_view = allocator_state.allocations;
  frees_before_view = allocator_state.frees;
  if (superfriendo_sram_view(machine, &view, &extent) != SUPERFRIENDO_OK || view == NULL ||
      extent != sizeof bytes_before || allocator_state.allocations != attempts_before_view ||
      allocator_state.frees != frees_before_view)
    SRAM_VIEW_FAIL("eligible view allocated or freed memory");
  memcpy(bytes_before, view, sizeof bytes_before);
  memset(&progress, 0, sizeof progress);
  if (superfriendo_advance(machine, 1u, &progress) != SUPERFRIENDO_OK || progress.ticks == 0u ||
      superfriendo_sram_view(machine, &view, &extent) != SUPERFRIENDO_OK || view == NULL ||
      extent != sizeof bytes_before || memcmp(view, bytes_before, sizeof bytes_before) != 0 ||
      allocator_state.allocations != attempts_before_view || allocator_state.frees != frees_before_view)
    SRAM_VIEW_FAIL("view changed across direct write or normal advance");
  memcpy(bytes_before, view, sizeof bytes_before);
  if (superfriendo_load(machine, invalid, (uint32_t)sizeof invalid, MOCK_SEED, &reason) != SUPERFRIENDO_UNSUPPORTED ||
      reason == NULL || strcmp(reason, "snes.size-too-small") != 0 ||
      superfriendo_sram_view(machine, &view, &extent) != SUPERFRIENDO_OK || view == NULL ||
      extent != sizeof bytes_before || memcmp(view, bytes_before, sizeof bytes_before) != 0)
    SRAM_VIEW_FAIL("shared-validator refusal did not preserve the active span and bytes");
  if (superfriendo_load(machine, sram_bytes, sram_size, MOCK_SEED, &reason) != SUPERFRIENDO_OK)
    SRAM_VIEW_FAIL("successful same-machine reload failed");
  /* A successful load ends the previous borrow; obtain and use only the new view. */
  view = (uint8_t *)(uintptr_t)1u;
  extent = UINT32_C(0x12345678);
  if (superfriendo_sram_view(machine, &view, &extent) != SUPERFRIENDO_OK || view == NULL ||
      extent != sizeof bytes_before || !sram_all_bytes_equal(view, extent, 0u))
    SRAM_VIEW_FAIL("successful reload did not expose a fresh blank span");
  if (allocator_state.allocations != 3u || allocator_state.frees != 1u || allocator_state.live != 2u)
    SRAM_VIEW_FAIL("successful reload allocator accounting was unexpected");
  if (superfriendo_sram_export(machine, NULL, 0u, &framed_size) != SUPERFRIENDO_OK || framed_size != sizeof framed ||
      framed_size != 2100u || framed_size == extent)
    SRAM_VIEW_FAIL("framed export size did not remain 2100 distinct from raw extent");
  for (i = 0u; i < extent; ++i) view[i] = (uint8_t)((i * 17u + 3u) & 0xffu);
  if (superfriendo_sram_export(machine, framed, (uint32_t)sizeof framed, &framed_size) != SUPERFRIENDO_OK ||
      framed_size != sizeof framed ||
      superfriendo_create("s0-ntsc-lorom-sram", &allocator, &roundtrip, &reason) != SUPERFRIENDO_OK || roundtrip == NULL ||
      superfriendo_load(roundtrip, sram_bytes, sram_size, MOCK_SEED, &reason) != SUPERFRIENDO_OK ||
      superfriendo_sram_import(roundtrip, framed, framed_size, &reason) != SUPERFRIENDO_OK ||
      superfriendo_sram_view(roundtrip, &roundtrip_view, &framed_size) != SUPERFRIENDO_OK ||
      roundtrip_view == NULL || framed_size != extent || memcmp(roundtrip_view, view, extent) != 0)
    SRAM_VIEW_FAIL("framed import/export round trip changed its independent contract");
  (void)superfriendo_destroy(&roundtrip);
  for (profile_index = 0u; profile_index < sizeof no_ram_profiles / sizeof no_ram_profiles[0];
       ++profile_index) {
    view = (uint8_t *)(uintptr_t)1u;
    extent = UINT32_C(0x12345678);
    if (superfriendo_create(no_ram_profiles[profile_index], &allocator, &control, &reason) != SUPERFRIENDO_OK ||
        control == NULL || superfriendo_load(control, rom_bytes, rom_size, MOCK_SEED, &reason) != SUPERFRIENDO_OK ||
        superfriendo_sram_view(control, &view, &extent) != SUPERFRIENDO_UNSUPPORTED ||
        view != (uint8_t *)(uintptr_t)1u || extent != UINT32_C(0x12345678))
      SRAM_VIEW_FAIL("loaded no-RAM LoROM eligibility or untouched outputs incorrect");
    (void)superfriendo_destroy(&control);
    control = NULL;
  }
  if (superfriendo_create("diag-l0", &allocator, &control, &reason) != SUPERFRIENDO_OK || control == NULL)
    SRAM_VIEW_FAIL("non-S0 machine creation failed");
  view = (uint8_t *)(uintptr_t)1u;
  extent = UINT32_C(0x12345678);
  if (superfriendo_sram_view(control, &view, &extent) != SUPERFRIENDO_UNSUPPORTED ||
      view != (uint8_t *)(uintptr_t)1u || extent != UINT32_C(0x12345678))
    SRAM_VIEW_FAIL("non-S0 status or outputs incorrect");
  (void)superfriendo_destroy(&control);
  (void)superfriendo_destroy(&machine);
  if (allocator_state.live != 0u || allocator_state.allocations != allocator_state.frees)
    SRAM_VIEW_FAIL("installed facade allocator leaked after teardown");
#undef SRAM_VIEW_FAIL
  return 1;
fail:
  if (control != NULL) (void)superfriendo_destroy(&control);
  if (roundtrip != NULL) (void)superfriendo_destroy(&roundtrip);
  if (machine != NULL) (void)superfriendo_destroy(&machine);
#undef SRAM_VIEW_FAIL
  return 0;
}

static int test_sram_facade_view_contract(const char *sram_path, const char *rom_only_path) {
  size_t sram_size = 0u;
  size_t rom_size = 0u;
  if (!load_bytes(sram_path, g_content, sizeof g_content, &sram_size) ||
      !load_bytes(rom_only_path, g_control_content, sizeof g_control_content, &rom_size) ||
      sram_size > UINT32_MAX || rom_size > UINT32_MAX) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "could not load facade contract fixtures");
    return 0;
  }
  return sram_facade_view_contract(g_content, (uint32_t)sram_size,
                                   g_control_content, (uint32_t)rom_size);
}

static int test_sram_blank_guest_write(mock_api *api, const char *rom_only_path, const char *sram_path) {
  uint8_t *bytes;
  size_t size;
  size_t i;
  (void)rom_only_path;
  if (!sram_begin_session(api, sram_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "battery session admission failed");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != 2048u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "before first run SAVE_RAM data=%s size=%zu expected=non-NULL/2048",
                   bytes == NULL ? "NULL" : "present", size);
    return 0;
  }
  for (i = 0u; i < size; ++i) if (bytes[i] != 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "initial SRAM span was not entirely zero");
    return 0;
  }
  if (!sram_run_to_report(api, 1u)) return 0;
  if (api->get_memory_data(RETRO_MEMORY_SAVE_RAM) != bytes ||
      api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != size) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "SAVE_RAM address or size changed after guest write");
    return 0;
  }
  for (i = 0u; i < size; ++i) {
    if (bytes[i] != (uint8_t)((i & 0xffu) ^ 0xa5u)) {
      (void)snprintf(g_sram_failure, sizeof g_sram_failure, "guest SRAM byte pattern mismatch");
      return 0;
    }
  }
  api->unload_game();
  return 1;
}

static int test_sram_reset_span(mock_api *api, const char *content_path) {
  uint8_t saved[2048];
  uint8_t *bytes;
  uint8_t *after_reset;
  size_t size;
  if (!sram_begin_session(api, content_path)) return 0;
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != sizeof saved) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "before reset SAVE_RAM data=%s size=%zu expected=non-NULL/2048",
                   bytes == NULL ? "NULL" : "present", size);
    return 0;
  }
  if (!sram_run_to_report(api, 1u)) return 0;
  memcpy(saved, bytes, sizeof saved);
  api->reset();
  after_reset = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  if (after_reset != bytes || api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != size ||
      after_reset == NULL || memcmp(after_reset, saved, sizeof saved) != 0) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "reset changed SRAM address, extent, or captured bytes");
    return 0;
  }
  reset_mock_state(MOCK_INPUT_PASS);
  reset_sram_capture();
  if (!sram_run_to_report(api, 2u)) return 0;
  api->unload_game();
  return 1;
}

static int test_sram_host_capture(mock_api *api, const char *content_path) {
  uint8_t *bytes;
  size_t size;
  size_t log_position;
  g_sram_capture_valid = 0u;
  g_sram_captured_size = 0u;
  if (!sram_begin_session(api, content_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "host-capture battery session failed");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != sizeof g_sram_captured_bytes ||
      !sram_all_bytes_equal(bytes, size, 0u)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "host capture did not begin with a blank exact 2048-byte span");
    return 0;
  }
  log_position = g_mock.logs_used;
  if (!sram_run_to_report_values(api, log_position, UINT16_C(0x600d), 0u, 1u, UINT16_C(0xfc00)) ||
      api->get_memory_data(RETRO_MEMORY_SAVE_RAM) != bytes ||
      api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != size ||
      !sram_matches_written_pattern(bytes, size)) {
    if (g_sram_failure[0] == '\0')
      (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                     "blank guest capture did not produce the independently expected full pattern");
    return 0;
  }
  memcpy(g_sram_captured_bytes, bytes, size);
  g_sram_captured_size = size;
  g_sram_capture_valid = 1u;
  api->unload_game();
  return api->get_memory_data(RETRO_MEMORY_SAVE_RAM) == NULL &&
         api->get_memory_size(RETRO_MEMORY_SAVE_RAM) == 0u;
}

static int test_sram_fresh_restore(mock_api *api, const char *content_path) {
  uint8_t *bytes;
  size_t size;
  size_t log_position;
  if (g_sram_capture_valid == 0u || g_sram_captured_size != sizeof g_sram_captured_bytes) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "host capture is unavailable for restore");
    return 0;
  }
  if (!sram_begin_session(api, content_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "fresh-restore battery session failed");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != g_sram_captured_size || !sram_all_bytes_equal(bytes, size, 0u) ||
      !sram_host_restore_exact(bytes, size, g_sram_captured_bytes, g_sram_captured_size) ||
      memcmp(bytes, g_sram_captured_bytes, size) != 0) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "fresh session did not accept the exact host capture before its first run");
    return 0;
  }
  log_position = g_mock.logs_used;
  if (!sram_run_to_report_values(api, log_position, UINT16_C(0x600d), 0u, 2u, UINT16_C(0xfc00)) ||
      api->get_memory_data(RETRO_MEMORY_SAVE_RAM) != bytes ||
      api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != size ||
      memcmp(bytes, g_sram_captured_bytes, size) != 0) {
    if (g_sram_failure[0] == '\0')
      (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                     "restored guest did not report written boot with unchanged bytes");
    return 0;
  }
  api->unload_game();
  return 1;
}

static int test_sram_reset_guest(mock_api *api, const char *content_path) {
  uint8_t saved[2048];
  uint8_t *bytes;
  uint8_t *after_reset;
  size_t size;
  size_t log_position;
  char first_progress[256];
  char reset_progress[256];
  if (g_sram_capture_valid == 0u || g_sram_captured_size != sizeof saved) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "host capture is unavailable for reset");
    return 0;
  }
  if (!sram_begin_session(api, content_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "reset-guest battery session failed");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != sizeof saved || !sram_all_bytes_equal(bytes, size, 0u) ||
      !sram_host_restore_exact(bytes, size, g_sram_captured_bytes, g_sram_captured_size)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "reset guest did not start from exact restored bytes");
    return 0;
  }
  log_position = g_mock.logs_used;
  if (!sram_run_to_report_values(api, log_position, UINT16_C(0x600d), 0u, 2u, UINT16_C(0xfc00)) ||
      !sram_copy_log_line(first_progress, sizeof first_progress, "superfriendo:progress run=")) return 0;
  memcpy(saved, bytes, sizeof saved);
  api->reset();
  after_reset = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  if (after_reset != bytes || api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != size ||
      after_reset == NULL || memcmp(after_reset, saved, sizeof saved) != 0) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "reset changed the live address, extent, or complete saved payload");
    return 0;
  }
  reset_mock_state(MOCK_INPUT_PASS);
  reset_sram_capture();
  log_position = g_mock.logs_used;
  if (!sram_run_to_report_values(api, log_position, UINT16_C(0x600d), 0u, 2u, UINT16_C(0xfc00)) ||
      !sram_copy_log_line(reset_progress, sizeof reset_progress, "superfriendo:progress run=") ||
      strcmp(first_progress, reset_progress) != 0 ||
      api->get_memory_data(RETRO_MEMORY_SAVE_RAM) != bytes ||
      api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != size || memcmp(bytes, saved, sizeof saved) != 0) {
    if (g_sram_failure[0] == '\0')
      (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                     "reset did not restart the same first-run progress and written guest path");
    return 0;
  }
  api->unload_game();
  return 1;
}

static int test_sram_session_isolation(mock_api *api, const char *rom_only_path,
                                       const char *content_path) {
  uint8_t *bytes;
  size_t size;
  size_t rom_size = 0u;
  size_t log_position;
  if (!sram_begin_session(api, content_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "first isolation battery session failed");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != sizeof g_sram_captured_bytes || !sram_all_bytes_equal(bytes, size, 0u)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "first isolation session was not blank");
    return 0;
  }
  log_position = g_mock.logs_used;
  if (!sram_run_to_report_values(api, log_position, UINT16_C(0x600d), 0u, 1u, UINT16_C(0xfc00)) ||
      !sram_matches_written_pattern(bytes, size)) return 0;
  api->unload_game();
  if (api->get_memory_data(RETRO_MEMORY_SAVE_RAM) != NULL ||
      api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "unload left SAVE_RAM available");
    return 0;
  }

  if (!sram_begin_session(api, content_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "fresh isolation battery session failed");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != sizeof g_sram_captured_bytes || !sram_all_bytes_equal(bytes, size, 0u)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "fresh battery session inherited bytes from its prior session");
    return 0;
  }
  log_position = g_mock.logs_used;
  if (!sram_run_to_report_values(api, log_position, UINT16_C(0x600d), 0u, 1u, UINT16_C(0xfc00)) ||
      !sram_matches_written_pattern(bytes, size)) return 0;
  api->unload_game();
  if (api->get_memory_data(RETRO_MEMORY_SAVE_RAM) != NULL ||
      api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "second unload left SAVE_RAM available");
    return 0;
  }

  if (!sram_begin_session(api, content_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "deinit isolation battery session failed");
    return 0;
  }
  api->deinit();
  if (api->get_memory_data(RETRO_MEMORY_SAVE_RAM) != NULL ||
      api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "deinit left SAVE_RAM available");
    return 0;
  }
  if (!load_bytes(rom_only_path, g_control_content, sizeof g_control_content, &rom_size) ||
      !sram_begin_bytes(api, g_control_content, rom_size) ||
      api->get_memory_data(RETRO_MEMORY_SAVE_RAM) != NULL ||
      api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != 0u ||
      strstr(g_mock.logs, "superfriendo:loaded profile=s0-ntsc-lorom region=NTSC source=declared ") == NULL) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "later ROM-only session exposed SRAM or changed its legacy route");
    return 0;
  }
  api->unload_game();
  return 1;
}

static int test_sram_fail_twin(mock_api *api, const char *content_path) {
  uint8_t *bytes;
  size_t size;
  size_t log_position;
  if (!sram_begin_session(api, content_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "fail-twin fixture was refused at load");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != sizeof g_sram_captured_bytes || !sram_all_bytes_equal(bytes, size, 0u) ||
      strstr(g_mock.logs, "superfriendo:loaded profile=s0-ntsc-lorom-sram ") == NULL) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "fail-twin did not load successfully with a blank raw span");
    return 0;
  }
  log_position = g_mock.logs_used;
  if (!sram_run_to_report_values(api, log_position, UINT16_C(0xdead), UINT16_C(0x0002),
                                 1u, UINT16_C(0xfc00)) || !sram_matches_written_pattern(bytes, size)) {
    if (g_sram_failure[0] == '\0')
      (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                     "fail-twin guest did not author its sum-only failure and actual 0xfc00 sum");
    return 0;
  }
  api->unload_game();
  return 1;
}

static int test_sram_wrong_size(mock_api *api, const char *content_path) {
  uint8_t original[2048];
  uint8_t oversized[2100];
  uint8_t *bytes;
  size_t size;
  size_t log_position;
  if (g_sram_capture_valid == 0u || g_sram_captured_size != sizeof original) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "host capture is unavailable for size controls");
    return 0;
  }
  if (!sram_begin_session(api, content_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "wrong-size battery session failed");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != sizeof original || !sram_all_bytes_equal(bytes, size, 0u)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "wrong-size session did not begin blank");
    return 0;
  }
  memcpy(original, bytes, sizeof original);
  memcpy(oversized, g_sram_captured_bytes, g_sram_captured_size);
  memset(&oversized[g_sram_captured_size], 0x5au, sizeof oversized - g_sram_captured_size);
  if (sram_host_restore_exact(bytes, size, g_sram_captured_bytes, g_sram_captured_size - 1u) ||
      memcmp(bytes, original, sizeof original) != 0 ||
      sram_host_restore_exact(bytes, size, oversized, size + 1u) ||
      memcmp(bytes, original, sizeof original) != 0 ||
      sram_host_restore_exact(bytes, size, oversized, sizeof oversized) ||
      memcmp(bytes, original, sizeof original) != 0) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "short, long, or 2100-byte framed host input changed the available span");
    return 0;
  }
  if (!sram_host_restore_exact(bytes, size, g_sram_captured_bytes, g_sram_captured_size) ||
      memcmp(bytes, g_sram_captured_bytes, size) != 0) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "exact-size host input did not copy the complete raw capture");
    return 0;
  }
  log_position = g_mock.logs_used;
  if (!sram_run_to_report_values(api, log_position, UINT16_C(0x600d), 0u, 2u, UINT16_C(0xfc00)) ||
      memcmp(bytes, g_sram_captured_bytes, size) != 0) {
    if (g_sram_failure[0] == '\0')
      (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                     "exact-length restore did not reach written guest outcome");
    return 0;
  }
  api->unload_game();
  return 1;
}

static int sram_expect_refusal_bytes(mock_api *api, const char *case_name, const uint8_t *content,
                                    size_t content_size, const char *expected_reason) {
  struct retro_game_info game = {0};
  char expected[192];
  uint8_t *bytes;
  size_t size;
  int written;
  api->deinit();
  reset_mock_state(MOCK_INPUT_PASS);
  reset_sram_capture();
  api->set_environment(mock_environment);
  api->init();
  game.data = content;
  game.size = content_size;
  if (api->load_game(&game)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "refusal case %s unexpectedly loaded", case_name);
    return 0;
  }
  written = snprintf(expected, sizeof expected,
                     "superfriendo:refused code=content-load status=UNSUPPORTED reason=%s\n", expected_reason);
  if (written <= 0 || (size_t)written >= sizeof expected || strstr(g_mock.logs, expected) == NULL) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "refusal case %s missed shared validator reason %s", case_name, expected_reason);
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes != NULL || size != 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "refusal case %s published memory instead of NULL/0", case_name);
    return 0;
  }
  g_sram_refusal_cases++;
  api->unload_game();
  return 1;
}

static int sram_expect_header_mutation(mock_api *api, const char *case_name, uint32_t offset,
                                       uint8_t value, uint8_t xor_mask, const char *expected_reason) {
  memcpy(g_control_content, g_content, g_content_size);
  if (xor_mask != 0u) g_control_content[offset] ^= xor_mask;
  else g_control_content[offset] = value;
  return sram_expect_refusal_bytes(api, case_name, g_control_content, g_content_size, expected_reason);
}

/* Admission expectation for a mutation that is metadata, not a refusal (Phase 56, HEADER-01): deinit, reset, init,
 * require load_game to succeed and the battery profile to publish SAVE_RAM (non-NULL, non-zero size), then unload.
 * Phase 57 (CLOSE-04): the loaded line must name the admission region source, so expected_source is required and
 * the other region-source token must be absent. */
static int sram_expect_admission_bytes(mock_api *api, const char *case_name, const uint8_t *content,
                                       size_t content_size, const char *expected_source) {
  struct retro_game_info game = {0};
  const char *expected;
  const char *other;
  uint8_t *bytes;
  size_t size;
  api->deinit();
  reset_mock_state(MOCK_INPUT_PASS);
  reset_sram_capture();
  api->set_environment(mock_environment);
  api->init();
  game.data = content;
  game.size = content_size;
  if (!api->load_game(&game)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "admission case %s was refused but the checksum pair is metadata", case_name);
    return 0;
  }
  if (strcmp(expected_source, "declared") == 0) {
    expected = "region=NTSC source=declared ";
    other = "region=NTSC source=inferred-ntsc ";
  } else {
    expected = "region=NTSC source=inferred-ntsc ";
    other = "region=NTSC source=declared ";
  }
  if (strstr(g_mock.logs, expected) == NULL) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "admission case %s did not report region source %s", case_name, expected_source);
    return 0;
  }
  if (strstr(g_mock.logs, other) != NULL) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "admission case %s also reported the other region source", case_name);
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size == 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "admission case %s did not publish battery SAVE_RAM", case_name);
    return 0;
  }
  api->unload_game();
  return 1;
}

static int sram_prepare_ambiguous_header(mock_api *api) {
  size_t length = 65536u;
  memset(g_control_content, 0, length);
  memcpy(g_control_content, g_content, g_content_size);
  /* Make the low header a valid ROM-only LoROM candidate for the ambiguity guard. */
  g_control_content[0x7fd6u] = 0u;
  g_control_content[0x7fd8u] = 0u;
  /* Add a second valid-looking LoROM header at the 64 KiB boundary. */
  g_control_content[0xffd5u] = 0x20u;
  g_control_content[0xffd6u] = 0u;
  g_control_content[0xffd7u] = 6u;
  g_control_content[0xffd8u] = 0u;
  g_control_content[0xffd9u] = 1u;
  g_control_content[0xfffcu] = 0x00u;
  g_control_content[0xfffdu] = 0x80u;
  g_control_content[0xfffcu - 0x20u] = 0xcbu;
  g_control_content[0xfffcu - 0x1fu] = 0xedu;
  g_control_content[0xfffcu - 0x1eu] = 0x34u;
  g_control_content[0xfffcu - 0x1du] = 0x12u;
  return sram_expect_refusal_bytes(api, "ambiguous-header", g_control_content, length,
                                   "snes.header-ambiguous");
}

static int test_sram_admission_refusals(mock_api *api) {
  size_t invalid_size = 128u;
  memcpy(g_control_content, g_content, g_content_size);
  if (!sram_expect_refusal_bytes(api, "short-content", g_control_content, invalid_size, "snes.size-too-small"))
    return 0;

  memcpy(g_control_content, g_content, g_content_size);
  g_control_content[g_content_size] = 0u;
  /* 32769 = 0x8001 is a two-power sum (SIZE-01): it passes the shape gate and refuses the declared size, because the
   * header still declares 32768 and next_pow2(32769) is 65536. */
  if (!sram_expect_refusal_bytes(api, "non-power-of-two", g_control_content, g_content_size + 1u,
                                 "snes.declared-size-mismatch")) return 0;
  if (!sram_expect_header_mutation(api, "unsupported-map-mode", 0x7fd5u, 0x21u, 0u,
                                   "snes.mapping-unsupported")) return 0;
  if (!sram_expect_header_mutation(api, "unsupported-coprocessor-map", 0x7fd5u, 0x25u, 0u,
                                   "snes.mapping-unsupported")) return 0;
  if (!sram_expect_header_mutation(api, "unsupported-cartridge-type", 0x7fd6u, 0x05u, 0u,
                                   "snes.cartridge-unsupported")) return 0;
  if (!sram_expect_header_mutation(api, "missing-header", 0x7fd5u, 0x00u, 0u,
                                   "snes.header-missing")) return 0;
  if (!sram_prepare_ambiguous_header(api)) return 0;
  if (!sram_expect_header_mutation(api, "incompatible-region", 0x7fd9u, 0x02u, 0u,
                                   "snes.region-not-ntsc")) return 0;
  if (!sram_expect_header_mutation(api, "ambiguous-region", 0x7fd9u, 0x12u, 0u,
                                   "snes.region-ambiguous")) return 0;
  if (!sram_expect_header_mutation(api, "zero-sram-declaration", 0x7fd8u, 0x00u, 0u,
                                   "snes.sram-type-mismatch")) return 0;
  if (!sram_expect_header_mutation(api, "oversized-sram-declaration", 0x7fd8u, 0x06u, 0u,
                                   "snes.sram-unsupported")) return 0;
  if (!sram_expect_header_mutation(api, "rom-size-mismatch", 0x7fd7u, 0x04u, 0u,
                                   "snes.declared-size-mismatch")) return 0;
  /* Phase 56, HEADER-01: the checksum pair is metadata, so a flipped complement bit admits (checksum absent) instead of
   * refusing. The missing-header case below stays a refusal: the base image declares type 0x02, so the profile rule
   * selects s0-ntsc-lorom-sram and the battery guard keeps a headerless battery image at snes.header-missing. */
  memcpy(g_control_content, g_content, g_content_size);
  g_control_content[0x7fdcu] ^= 0x01u;
  if (!sram_expect_admission_bytes(api, "invalid-checksum-complement", g_control_content, g_content_size,
                                   "declared")) return 0;
  /* Phase 57, CLOSE-04: an inferred region admits through the battery profile, and the loaded line names the
   * NTSC assumption instead of asserting an unqualified region. */
  memcpy(g_control_content, g_content, g_content_size);
  g_control_content[0x7fd9u] = 0xffu;
  if (!sram_expect_admission_bytes(api, "inferred-region", g_control_content, g_content_size,
                                   "inferred-ntsc")) return 0;
  if (!sram_expect_header_mutation(api, "invalid-reset-vector", 0x7ffdu, 0x00u, 0u,
                                   "snes.reset-vector-invalid")) return 0;
  if (g_sram_refusal_cases != 13u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "shared validator refusal count=%u expected=13", g_sram_refusal_cases);
    return 0;
  }
  return 1;
}

static int sram_memory_id_is_unavailable(mock_api *api, unsigned id) {
  return api->get_memory_data(id) == NULL && api->get_memory_size(id) == 0u;
}

static int sram_all_bytes_equal(const uint8_t *bytes, size_t size, uint8_t expected) {
  size_t i;
  for (i = 0u; i < size; ++i) if (bytes[i] != expected) return 0;
  return 1;
}

static int test_sram_available_memory(mock_api *api, const char *rom_only_path, const char *sram_path) {
  static const unsigned unavailable_ids[] = {
      RETRO_MEMORY_RTC, RETRO_MEMORY_SYSTEM_RAM, RETRO_MEMORY_VIDEO_RAM, 999u};
  uint8_t *bytes;
  size_t size;
  size_t rom_size = 0u;
  size_t i;
  if (!sram_begin_session(api, sram_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "battery available-memory session failed");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != 2048u || !sram_all_bytes_equal(bytes, size, 0u) ||
      strstr(g_mock.logs, "superfriendo:loaded profile=s0-ntsc-lorom-sram ") == NULL) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "eligible SAVE_RAM did not expose its zero-filled 2048-byte cartridge span");
    return 0;
  }
  for (i = 0u; i < sizeof unavailable_ids / sizeof unavailable_ids[0]; ++i) {
    if (!sram_memory_id_is_unavailable(api, unavailable_ids[i])) {
      (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                     "unsupported Libretro memory ID was not paired NULL/0 while SRAM was active");
      return 0;
    }
  }
  api->unload_game();

  if (!load_bytes(rom_only_path, g_control_content, sizeof g_control_content, &rom_size) ||
      !sram_begin_bytes(api, g_control_content, rom_size)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "ROM-only control session failed to load");
    return 0;
  }
  if (!sram_memory_id_is_unavailable(api, RETRO_MEMORY_SAVE_RAM) ||
      strstr(g_mock.logs, "superfriendo:loaded profile=s0-ntsc-lorom region=NTSC source=declared ") == NULL) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "ROM-only control lost its legacy profile or exposed SAVE_RAM");
    return 0;
  }
  for (i = 0u; i < sizeof unavailable_ids / sizeof unavailable_ids[0]; ++i) {
    if (!sram_memory_id_is_unavailable(api, unavailable_ids[i])) {
      (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                     "unsupported Libretro memory ID was not paired NULL/0 for ROM-only content");
      return 0;
    }
  }
  api->unload_game();

  memcpy(g_control_content, g_content, g_content_size);
  g_control_content[0x7fd8u] = 5u;
  if (!sram_begin_bytes(api, g_control_content, g_content_size)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "alternate SRAM declaration failed admission");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != 32768u || !sram_all_bytes_equal(bytes, size, 0u)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "alternate declaration did not expose 32768 zero-filled raw bytes");
    return 0;
  }
  api->unload_game();
  return 1;
}

static int sram_refusal_log_count(const char *needle) {
  const char *cursor = g_mock.logs;
  const char *found;
  int count = 0;
  while ((found = strstr(cursor, needle)) != NULL) {
    count++;
    cursor = found + strlen(needle);
  }
  return count;
}

static int test_sram_active_load_refused(mock_api *api, const char *sram_path, const char *sram_fail_path) {
  uint8_t marked[2048];
  uint8_t challenged_progress[512];
  uint8_t challenged_guest[512];
  uint8_t baseline_progress[512];
  uint8_t baseline_guest[512];
  struct retro_game_info replacement = {0};
  uint8_t *bytes;
  size_t fail_size = 0u;
  size_t size;
  if (!sram_begin_session(api, sram_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "active-load refusal session failed");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api->get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != sizeof marked) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "active-load refusal session lacked SAVE_RAM");
    return 0;
  }
  bytes[1024u] = 0x63u;
  memcpy(marked, bytes, sizeof marked);
  if (!load_bytes(sram_fail_path, g_control_content, sizeof g_control_content, &fail_size) ||
      fail_size != g_content_size) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "valid fail-twin replacement fixture could not be loaded");
    return 0;
  }
  g_content[0x7fd5u] = 0u;
  replacement.data = g_content;
  replacement.size = g_content_size;
  if (api->load_game(&replacement)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "malformed second load replaced the active session");
    return 0;
  }
  if (api->get_memory_data(RETRO_MEMORY_SAVE_RAM) != bytes ||
      api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != size || memcmp(bytes, marked, sizeof marked) != 0) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "malformed second load changed the active SRAM address, size, or bytes");
    return 0;
  }
  replacement.data = g_control_content;
  replacement.size = fail_size;
  if (api->load_game(&replacement)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "valid second load replaced the active session");
    return 0;
  }
  if (api->get_memory_data(RETRO_MEMORY_SAVE_RAM) != bytes ||
      api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != size || memcmp(bytes, marked, sizeof marked) != 0 ||
      sram_refusal_log_count("superfriendo:refused code=session-already-loaded\n") != 2) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "valid second load changed active state or missed the already-loaded refusal");
    return 0;
  }
  if (!sram_run_to_any_guest_report(api) ||
      !sram_copy_log_line((char *)challenged_progress, sizeof challenged_progress, "superfriendo:progress run=") ||
      !sram_copy_last_log_line((char *)challenged_guest, sizeof challenged_guest, "superfriendo:guest run=")) return 0;
  api->unload_game();

  if (!sram_begin_session(api, sram_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "unchallenged comparison session failed");
    return 0;
  }
  bytes = (uint8_t *)api->get_memory_data(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || api->get_memory_size(RETRO_MEMORY_SAVE_RAM) != sizeof marked) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "unchallenged comparison session lacked SAVE_RAM");
    return 0;
  }
  bytes[1024u] = 0x63u;
  if (memcmp(bytes, marked, sizeof marked) != 0 || !sram_run_to_any_guest_report(api) ||
      !sram_copy_log_line((char *)baseline_progress, sizeof baseline_progress, "superfriendo:progress run=") ||
      !sram_copy_last_log_line((char *)baseline_guest, sizeof baseline_guest, "superfriendo:guest run=")) return 0;
  if (strcmp((char *)challenged_progress, (char *)baseline_progress) != 0 ||
      strcmp((char *)challenged_guest, (char *)baseline_guest) != 0) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "second-load refusal changed next guest progress or report versus the unchallenged run");
    return 0;
  }
  api->unload_game();
  return 1;
}

typedef struct sram_fault_allocator_state {
  uint64_t attempts;
  uint64_t allocations;
  uint64_t frees;
  uint64_t live_allocations;
  uint64_t live_bytes;
  uint64_t errors;
} sram_fault_allocator_state;

static void get_sram_fault_allocator_state(mock_fault_api *fault, sram_fault_allocator_state *state) {
  fault->get_allocator(&state->attempts, &state->allocations, &state->frees,
                       &state->live_allocations, &state->live_bytes, &state->errors);
}

static int sram_fault_balance_matches(const sram_fault_allocator_state *actual,
                                      const sram_fault_allocator_state *expected) {
  return actual->allocations == expected->allocations && actual->frees == expected->frees &&
         actual->live_allocations == expected->live_allocations &&
         actual->live_bytes == expected->live_bytes && actual->errors == expected->errors;
}

static int sram_fault_live_state_matches(const sram_fault_allocator_state *actual,
                                         const sram_fault_allocator_state *expected) {
  return actual->live_allocations == expected->live_allocations &&
         actual->live_bytes == expected->live_bytes && actual->errors == expected->errors;
}

static int test_sram_reset_allocation_refused(const char *fault_path, const char *content_path) {
  void *module = NULL;
  mock_api api;
  mock_fault_api fault;
  sram_fault_allocator_state baseline;
  sram_fault_allocator_state observed;
  uint8_t saved[2048];
  uint8_t *bytes = NULL;
  size_t size = 0u;
  size_t log_position;
  int api_ready = 0;
  int session_ready = 0;
  int pass = 0;
  const char *backup_failure =
      "superfriendo:error code=reset status=RESOURCE_EXHAUSTED reason=sram-backup-allocation\n";
  const char *load_failure = "superfriendo:error code=reset status=RESOURCE_EXHAUSTED reason=none\n";
  module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || !load_api(module, &api) || !load_fault_api(module, &fault) ||
      api.api_version() != RETRO_API_VERSION) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "reset fault module or hooks unavailable");
    goto done;
  }
  api_ready = 1;
  fault.reset_allocator();
  if (g_sram_capture_valid == 0u || g_sram_captured_size != sizeof saved ||
      !sram_begin_session(&api, content_path)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "fault-module reset session setup failed");
    goto done;
  }
  session_ready = 1;
  bytes = (uint8_t *)api.get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size = api.get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (bytes == NULL || size != sizeof saved ||
      !sram_host_restore_exact(bytes, size, g_sram_captured_bytes, g_sram_captured_size)) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "fault-module session did not accept the host capture");
    goto done;
  }
  memcpy(saved, bytes, sizeof saved);
  get_sram_fault_allocator_state(&fault, &baseline);
  if (baseline.live_allocations == 0u || baseline.live_bytes == 0u || baseline.errors != 0u) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure, "fault-module session allocator baseline was invalid");
    goto done;
  }

  fault.fail_allocation_at(1u);
  log_position = g_mock.logs_used;
  api.reset();
  get_sram_fault_allocator_state(&fault, &observed);
  if (observed.attempts != 1u || !sram_fault_balance_matches(&observed, &baseline) ||
      strstr(&g_mock.logs[log_position], backup_failure) == NULL ||
      api.get_memory_data(RETRO_MEMORY_SAVE_RAM) != bytes ||
      api.get_memory_size(RETRO_MEMORY_SAVE_RAM) != size || memcmp(bytes, saved, sizeof saved) != 0) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "backup-allocation refusal changed the active SRAM session");
    goto done;
  }

  fault.fail_allocation_at(2u);
  log_position = g_mock.logs_used;
  api.reset();
  get_sram_fault_allocator_state(&fault, &observed);
  if (observed.attempts != 2u || observed.allocations != baseline.allocations + 1u ||
      observed.frees != baseline.frees + 1u ||
      !sram_fault_live_state_matches(&observed, &baseline) ||
      strstr(&g_mock.logs[log_position], load_failure) == NULL ||
      api.get_memory_data(RETRO_MEMORY_SAVE_RAM) != bytes ||
      api.get_memory_size(RETRO_MEMORY_SAVE_RAM) != size || memcmp(bytes, saved, sizeof saved) != 0) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "content-allocation refusal did not free backup and preserve the active session");
    goto done;
  }

  fault.fail_allocation_at(0u);
  reset_mock_state(MOCK_INPUT_PASS);
  reset_sram_capture();
  api.reset();
  get_sram_fault_allocator_state(&fault, &observed);
  if (observed.attempts != 2u || observed.allocations != baseline.allocations + 3u ||
      observed.frees != baseline.frees + 3u || !sram_fault_live_state_matches(&observed, &baseline) ||
      api.get_memory_data(RETRO_MEMORY_SAVE_RAM) != bytes ||
      api.get_memory_size(RETRO_MEMORY_SAVE_RAM) != size || memcmp(bytes, saved, sizeof saved) != 0 ||
      strstr(g_mock.logs, "superfriendo:reset retained-content=1 seed=0123456789abcdef\n") == NULL) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "reset recovery a=%" PRIu64 " A/F=%" PRIu64 "/%" PRIu64
                   " base=%" PRIu64 "/%" PRIu64 " live=%" PRIu64 "/%" PRIu64
                   " baseL=%" PRIu64 "/%" PRIu64 " log=%u span=%u",
                   observed.attempts, observed.allocations, observed.frees,
                   baseline.allocations, baseline.frees, observed.live_allocations,
                   observed.live_bytes, baseline.live_allocations, baseline.live_bytes,
                   strstr(g_mock.logs, "superfriendo:reset retained-content=1 seed=0123456789abcdef\n") != NULL,
                   api.get_memory_data(RETRO_MEMORY_SAVE_RAM) == bytes &&
                       api.get_memory_size(RETRO_MEMORY_SAVE_RAM) == size &&
                       memcmp(bytes, saved, sizeof saved) == 0);
    goto done;
  }
  if (!sram_run_to_report_values(&api, 0u, UINT16_C(0x600d), 0u, 2u, UINT16_C(0xfc00)))
    goto done;
  if (memcmp(bytes, saved, sizeof saved) != 0) {
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "recovered guest changed the restored SRAM payload");
    goto done;
  }
  api.unload_game();
  session_ready = 0;
  api.deinit();
  get_sram_fault_allocator_state(&fault, &observed);
  pass = observed.live_allocations == 0u && observed.live_bytes == 0u && observed.errors == 0u &&
         observed.allocations == observed.frees;
  if (!pass)
    (void)snprintf(g_sram_failure, sizeof g_sram_failure,
                   "fault-module allocator balance was not zero after teardown");
done:
  if (api_ready) {
    fault.fail_allocation_at(0u);
    if (session_ready) api.unload_game();
    api.deinit();
  }
  if (module != NULL) (void)dlclose(module);
  return pass;
}

static int run_sram_case(const char *module_path, const char *fault_path, const char *rom_only_path,
                         const char *sram_pass_path, const char *sram_fail_path) {
  static const char *const names[] = {
      "sram.blank_guest_write",
      "sram.reset_span",
      "sram.admission_refusals",
      "sram.available_memory",
      "sram.active_load_refused",
      "sram.host_capture",
      "sram.fresh_restore",
      "sram.reset_guest",
      "sram.session_isolation",
      "sram.fail_twin",
      "sram.wrong_size",
      "sram.facade_view_contract",
      "sram.reset_allocation_refused"};
  void *module = NULL;
  mock_api api;
  size_t content_size = 0u;
  int results[sizeof names / sizeof names[0]] = {0};
  char failures[sizeof names / sizeof names[0]][sizeof g_sram_failure] = {{0}};
  size_t i;
  int status = 1;
  g_case_mode = 1u;
  g_sram_capture_valid = 0u;
  g_sram_captured_size = 0u;
  reset_mock_state(MOCK_INPUT_PASS);
  if (!load_bytes(sram_pass_path, g_content, sizeof g_content, &content_size) ||
      content_size == 0u || content_size > (size_t)UINT32_MAX) goto output;
  g_content_size = content_size;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || !load_api(module, &api) || api.api_version() != RETRO_API_VERSION) goto output;
  g_sram_failure[0] = '\0';
  results[0] = test_sram_blank_guest_write(&api, rom_only_path, sram_pass_path);
  (void)snprintf(failures[0], sizeof failures[0], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  results[1] = test_sram_reset_span(&api, sram_pass_path);
  (void)snprintf(failures[1], sizeof failures[1], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  g_sram_refusal_cases = 0u;
  results[2] = test_sram_admission_refusals(&api);
  (void)snprintf(failures[2], sizeof failures[2], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  results[3] = test_sram_available_memory(&api, rom_only_path, sram_pass_path);
  (void)snprintf(failures[3], sizeof failures[3], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  results[4] = test_sram_active_load_refused(&api, sram_pass_path, sram_fail_path);
  (void)snprintf(failures[4], sizeof failures[4], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  results[5] = test_sram_host_capture(&api, sram_pass_path);
  (void)snprintf(failures[5], sizeof failures[5], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  results[6] = test_sram_fresh_restore(&api, sram_pass_path);
  (void)snprintf(failures[6], sizeof failures[6], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  results[7] = test_sram_reset_guest(&api, sram_pass_path);
  (void)snprintf(failures[7], sizeof failures[7], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  results[8] = test_sram_session_isolation(&api, rom_only_path, sram_pass_path);
  (void)snprintf(failures[8], sizeof failures[8], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  results[9] = test_sram_fail_twin(&api, sram_fail_path);
  (void)snprintf(failures[9], sizeof failures[9], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  results[10] = test_sram_wrong_size(&api, sram_pass_path);
  (void)snprintf(failures[10], sizeof failures[10], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  api.deinit();
  results[11] = test_sram_facade_view_contract(sram_pass_path, rom_only_path);
  (void)snprintf(failures[11], sizeof failures[11], "%s", g_sram_failure);
  g_sram_failure[0] = '\0';
  results[12] = test_sram_reset_allocation_refused(fault_path, sram_pass_path);
  (void)snprintf(failures[12], sizeof failures[12], "%s", g_sram_failure);
  status = 0;
output:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  printf("TAP version 13\n1..%zu\n", sizeof names / sizeof names[0]);
  for (i = 0u; i < sizeof names / sizeof names[0]; ++i) {
    printf("%s %zu - %s\n", results[i] != 0 ? "ok" : "not ok", i + 1u, names[i]);
    if (results[i] == 0)
      printf("  ---\n  details: %s\n  ...\n",
             failures[i][0] != '\0' ? failures[i] :
             "exact-module SRAM behavior did not satisfy the stated observation");
  }
  if (results[2] != 0)
    printf("# admission-refusals=%" PRIu32 " shared-validator=pass unpublished-memory=NULL/0\n",
           g_sram_refusal_cases);
  if (results[3] != 0)
    printf("# available-memory battery=2048 ROM-only=NULL/0 alternate-declaration=32768 zero-filled=pass\n");
  if (results[4] != 0)
    printf("# active-load-refusals malformed=pass valid-fail-twin=pass span=preserved progress-report=matched\n");
  if (results[5] != 0)
    printf("# host-capture span=2048 blank-kind=1 full-pattern=verified save-bytes=omitted\n");
  if (results[6] != 0)
    printf("# fresh-restore span=2048 restored-before-first-run=pass written-kind=2 full-bytes=verified\n");
  if (results[7] != 0)
    printf("# reset-guest same-span=pass same-first-progress=pass written-kind=2\n");
  if (results[8] != 0)
    printf("# session-isolation unload=unavailable fresh-battery=blank deinit=unavailable ROM-only=unavailable\n");
  if (results[9] != 0)
    printf("# fail-twin load=accepted guest-verdict=0xdead failure-bits=0x0002 actual-sum=0xfc00\n");
  if (results[10] != 0)
    printf("# wrong-size exact-host-policy short=2047 long=2049 framed=2100 rejected=pass exact=restored\n");
  if (results[11] != 0)
    printf("# facade-view null-and-eligibility-refusals=untouched reload=blank no-allocation=pass framed-export=2100 raw-view=2048\n");
  if (results[12] != 0)
    printf("# reset-allocation-refusals fault-module=only backup-and-content=transactional recovery=written-guest allocator-balance=zero\n");
  if (status != 0) return status;
  for (i = 0u; i < sizeof names / sizeof names[0]; ++i) if (results[i] == 0) return 1;
  return 0;
}

static int check_replay_capture(void) {
  uint32_t frame;
  if (!check_report(0u) || g_mock.video_calls != MOCK_FRAMES || g_mock.duplicate_video_calls != 0u ||
      g_mock.input_poll_calls != MOCK_FRAMES || g_mock.input_state_calls != MOCK_FRAMES * 12u ||
      g_mock.invalid_input_queries != 0u || g_mock.audio_batch_calls != MOCK_FRAMES ||
      !check_callback_order(MOCK_FRAMES) ||
      g_mock.audio_accepted_frames != g_expected_audio_frames ||
      g_mock.audio_captured_frames != (size_t)g_expected_audio_frames || g_mock.callback_errors != 0u ||
      memcmp(g_mock.audio, g_expected_audio, (size_t)g_expected_audio_bytes) != 0) return 0;
  for (frame = 0u; frame < MOCK_FRAMES; ++frame) {
    uint32_t y;
    for (y = 0u; y < MOCK_HEIGHT; ++y) {
      const uint8_t *raw_row = &g_expected[frame].video[(size_t)y * MOCK_RAW_STRIDE];
      uint32_t x;
      for (x = 0u; x < MOCK_WIDTH; ++x) {
        uint16_t raw = read_u16le(&raw_row[(size_t)x * 2u]);
        uint32_t converted = to_xrgb(raw);
        if ((raw & UINT16_C(0x8000)) != 0u ||
            g_mock.xrgb[frame][(size_t)y * MOCK_WIDTH + x] != converted) return 0;
      }
    }
  }
  return 1;
}

static int test_reentry(mock_api *api) {
  struct retro_game_info game = {0};
  int pass;
  reset_mock_state(MOCK_INPUT_PASS);
  g_reentry_attempted = 0u;
  api->deinit();
  api->set_environment(mock_environment);
  api->init();
  game.data = g_content;
  game.size = g_content_size;
  if (!api->load_game(&game)) return 0;
  register_mock_callbacks(api);
  g_reentry_unload = api->unload_game;
  g_reentry_set_video = api->set_video_refresh;
  g_reentry_enabled = 1u;
  run_mock(api);
  run_mock(api);
  g_reentry_enabled = 0u;
  pass = g_reentry_attempted == 1u && check_replay_capture();
  api->unload_game();
  run_mock(api);
  pass = pass && g_mock.video_calls == MOCK_FRAMES;
  api->deinit();
  return pass;
}

static int test_reset_reload_reinit(mock_api *api) {
  struct retro_game_info game = {0};
  uint8_t *source;
  int pass = 1;
  reset_mock_state(MOCK_INPUT_PASS);
  api->deinit();
  api->set_environment(mock_environment);
  api->init();
  source = (uint8_t *)malloc(g_content_size);
  if (source == NULL) return 0;
  memcpy(source, g_content, g_content_size);
  game.data = source;
  game.size = g_content_size;
  if (!api->load_game(&game)) pass = 0;
  memset(source, 0xa5, g_content_size);
  free(source);
  if (!pass) goto done;
  register_mock_callbacks(api);
  run_mock(api);
  run_mock(api);
  pass = check_replay_capture();
  if (!pass) goto done;

  api->reset();
  reset_mock_state(MOCK_INPUT_PASS);
  register_mock_callbacks(api);
  run_mock(api);
  run_mock(api);
  pass = check_replay_capture() &&
         strstr(g_mock.logs, "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1\n") != NULL;
  if (!pass) goto done;

  api->unload_game();
  reset_mock_state(MOCK_INPUT_PASS);
  api->reset();
  run_mock(api);
  pass = g_mock.video_calls == 0u && g_mock.input_poll_calls == 0u;
  if (!pass) goto done;

  game.data = g_content;
  game.size = g_content_size;
  if (!api->load_game(&game)) {
    pass = 0;
    goto done;
  }
  register_mock_callbacks(api);
  run_mock(api);
  run_mock(api);
  pass = check_replay_capture();
  if (!pass) goto done;

  /* Deinit unloads the live session; init/load work again on the same dlopen handle. */
  api->deinit();
  api->init();
  api->set_environment(mock_environment);
  if (!api->load_game(&game)) {
    pass = 0;
    goto done;
  }
  reset_mock_state(MOCK_INPUT_PASS);
  register_mock_callbacks(api);
  run_mock(api);
  run_mock(api);
  pass = check_replay_capture();
done:
  api->deinit();
  return pass;
}

static int refusal_reason(mock_api *api, const struct retro_game_info *game, const char *expected) {
  return !api->load_game(game) && strstr(g_mock.logs, expected) != NULL &&
         g_mock.video_calls == 0u && g_mock.input_poll_calls == 0u;
}

static int test_refusals(mock_api *api) {
  struct retro_game_info game = {0};
  struct retro_game_info bad = {0};
  uint32_t pixel_calls_before;
  int pass = 1;
  reset_mock_state(MOCK_INPUT_PASS);
  api->deinit();
  api->set_environment(mock_environment);
  api->init();
  register_mock_callbacks(api);
  game.data = g_content;
  game.size = g_content_size;

  g_mock.reject_pixel_format = 1u;
  pass = refusal_reason(api, &game, "superfriendo:refused code=xrgb8888-negotiation\n");
  g_mock.reject_pixel_format = 0u;
  if (!pass) goto done;
  pass = refusal_reason(api, NULL, "superfriendo:refused code=content-size\n");
  bad = game;
  bad.data = NULL;
  pass = pass && refusal_reason(api, &bad, "superfriendo:refused code=content-size\n");
  bad = game;
  bad.size = 0u;
  pass = pass && refusal_reason(api, &bad, "superfriendo:refused code=content-size\n");
  bad = game;
  bad.size = (size_t)SUPERFRIENDO_S0_MAX_CONTENT_BYTES + 1u;
  pass = pass && refusal_reason(api, &bad, "superfriendo:refused code=content-size\n");
  bad = game;
  bad.size = 128u;
  pass = pass && refusal_reason(api, &bad, "reason=snes.size-too-small\n");

  memcpy(g_control_content, g_content, g_content_size);
  g_control_content[0x7fd5u] = 0x21u;
  bad.data = g_control_content;
  bad.size = g_content_size;
  pass = pass && refusal_reason(api, &bad, "reason=snes.mapping-unsupported\n");
  memcpy(g_control_content, g_content, g_content_size);
  g_control_content[0x7fd8u] = 1u;
  pass = pass && refusal_reason(api, &bad, "reason=snes.sram-unsupported\n");
  memcpy(g_control_content, g_content, g_content_size);
  g_control_content[0x7fd6u] = 1u;
  pass = pass && refusal_reason(api, &bad, "reason=snes.cartridge-unsupported\n");
  if (!pass) goto done;

  api->reset();
  run_mock(api);
  pass = g_mock.video_calls == 0u && g_mock.input_poll_calls == 0u;
  if (!pass || !api->load_game(&game)) {
    pass = 0;
    goto done;
  }
  g_mock.reject_pixel_format = 1u;
  pixel_calls_before = g_mock.pixel_format_calls;
  pass = refusal_reason(api, &game, "superfriendo:refused code=session-already-loaded\n") &&
         g_mock.pixel_format_calls == pixel_calls_before;
  g_mock.reject_pixel_format = 0u;
  if (!pass) goto done;
  register_mock_callbacks(api);
  run_mock(api);
  run_mock(api);
  pass = check_replay_capture();
  if (!pass) goto done;

  api->unload_game();
  reset_mock_state(MOCK_INPUT_PASS);
  register_mock_callbacks(api);
  g_mock.reject_pixel_format = 1u;
  pass = refusal_reason(api, &game, "superfriendo:refused code=xrgb8888-negotiation\n");
  g_mock.reject_pixel_format = 0u;
  if (!pass || !api->load_game(&game)) {
    pass = 0;
    goto done;
  }
  register_mock_callbacks(api);
  run_mock(api);
  run_mock(api);
  pass = check_replay_capture();
done:
  api->deinit();
  return pass;
}

static void get_allocator_state(mock_fault_api *fault, uint64_t *attempts, uint64_t *allocations,
                                uint64_t *frees, uint64_t *live_allocations, uint64_t *live_bytes,
                                uint64_t *errors) {
  fault->get_allocator(attempts, allocations, frees, live_allocations, live_bytes, errors);
}

static int fault_state_clean(mock_fault_api *fault) {
  uint64_t attempts = 0u;
  uint64_t allocations = 0u;
  uint64_t frees = 0u;
  uint64_t live_allocations = 0u;
  uint64_t live_bytes = 0u;
  uint64_t errors = 0u;
  get_allocator_state(fault, &attempts, &allocations, &frees, &live_allocations, &live_bytes, &errors);
  (void)attempts;
  (void)allocations;
  (void)frees;
  return live_allocations == 0u && live_bytes == 0u && errors == 0u;
}

static int test_allocation_failures(void *fault_module) {
  mock_api api;
  mock_fault_api fault;
  struct retro_game_info game = {0};
  uint64_t attempts = 0u;
  uint64_t allocations = 0u;
  uint64_t frees = 0u;
  uint64_t live_allocations = 0u;
  uint64_t live_bytes = 0u;
  uint64_t errors = 0u;
  uint64_t successful_load_allocations;
  uint64_t ordinal;
  int pass = 0;
  if (!load_api(fault_module, &api) || !load_fault_api(fault_module, &fault)) return 0;
  api.deinit();
  api.set_environment(mock_environment);
  api.init();
  game.data = g_content;
  game.size = g_content_size;
  fault.reset_allocator();
  if (!api.load_game(&game)) goto done;
  successful_load_allocations = 0u;
  get_allocator_state(&fault, &attempts, &successful_load_allocations, &frees,
                      &live_allocations, &live_bytes, &errors);
  if (successful_load_allocations == 0u || attempts != successful_load_allocations ||
      live_allocations != successful_load_allocations || live_bytes == 0u || errors != 0u) goto done;
  g_allocation_failure_ordinals = successful_load_allocations;
  api.unload_game();
  if (!fault_state_clean(&fault)) goto done;

  for (ordinal = 1u; ordinal <= successful_load_allocations; ++ordinal) {
    reset_mock_state(MOCK_INPUT_PASS);
    fault.reset_allocator();
    fault.fail_allocation_at(ordinal);
    if (api.load_game(&game)) {
      api.unload_game();
      goto done;
    }
    get_allocator_state(&fault, &attempts, &allocations, &frees, &live_allocations, &live_bytes, &errors);
    if (attempts != ordinal || allocations + 1u != ordinal || frees != allocations ||
        live_allocations != 0u || live_bytes != 0u || errors != 0u) goto done;
    run_mock(&api);
    if (g_mock.video_calls != 0u || g_mock.input_poll_calls != 0u) goto done;
    fault.fail_allocation_at(0u);
    if (!api.load_game(&game)) goto done;
    register_mock_callbacks(&api);
    run_mock(&api);
    run_mock(&api);
    if (!check_replay_capture()) goto done;
    api.unload_game();
    if (!fault_state_clean(&fault)) goto done;
  }

  reset_mock_state(MOCK_INPUT_PASS);
  fault.reset_allocator();
  if (!api.load_game(&game)) goto done;
  register_mock_callbacks(&api);
  run_mock(&api);
  get_allocator_state(&fault, NULL, &allocations, &frees, &live_allocations, &live_bytes, &errors);
  if (live_allocations == 0u || live_bytes == 0u || errors != 0u) goto done;
  {
    uint64_t prior_live_allocations = live_allocations;
    uint64_t prior_live_bytes = live_bytes;
    fault.fail_allocation_at(1u);
    api.reset();
    get_allocator_state(&fault, &attempts, &allocations, &frees, &live_allocations, &live_bytes, &errors);
    if (attempts != 1u || live_allocations != prior_live_allocations || live_bytes != prior_live_bytes || errors != 0u)
      goto done;
    fault.fail_allocation_at(0u);
  }
  run_mock(&api);
  if (!check_replay_capture()) goto done;
  api.unload_game();
  if (!fault_state_clean(&fault)) goto done;

  fault.reset_allocator();
  if (!api.load_game(&game)) goto done;
  api.deinit();
  if (!fault_state_clean(&fault)) goto done;
  api.init();
  api.set_environment(mock_environment);
  reset_mock_state(MOCK_INPUT_PASS);
  if (!api.load_game(&game)) goto done;
  register_mock_callbacks(&api);
  run_mock(&api);
  run_mock(&api);
  if (!check_replay_capture()) goto done;
  api.deinit();
  pass = fault_state_clean(&fault);
done:
  api.deinit();
  if (pass == 0 && !fault_state_clean(&fault)) return 0;
  return pass;
}

static int run_lifecycle_case(const char *module_path, const char *fault_path, const char *content_path) {
  static const char *const names[] = {
      "lifecycle.reentry_keeps_session",
      "lifecycle.reset_reload_reinit",
      "lifecycle.refusals_are_transactional",
      "lifecycle.allocation_failures_recover"};
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  int results[sizeof names / sizeof names[0]] = {0};
  size_t content_size = 0u;
  size_t i;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto output;
  g_content_size = content_size;
  if (!load_expected(MOCK_INPUT_PASS)) goto output;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) || api.api_version() != RETRO_API_VERSION) goto output;
  results[0] = test_reentry(&api);
  results[1] = test_reset_reload_reinit(&api);
  results[2] = test_refusals(&api);
  results[3] = test_allocation_failures(fault_module);
  api.deinit();
output:
  g_reentry_enabled = 0u;
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  printf("TAP version 13\n1..%zu\n", sizeof names / sizeof names[0]);
  for (i = 0u; i < sizeof names / sizeof names[0]; ++i) {
    printf("%s %zu - %s\n", results[i] != 0 ? "ok" : "not ok", i + 1u, names[i]);
    if (results[i] == 0) printf("  ---\n  details: lifecycle control did not satisfy the stated behavior\n  ...\n");
  }
  if (results[2] != 0)
    printf("CONTROL: unsupported-cartridge refusal reason=snes.cartridge-unsupported transactional-recovery=pass\n");
  if (results[3] != 0)
    printf("CONTROL: forced-allocation cleanup ordinals=%" PRIu64 " clean-recovery=pass\n",
           g_allocation_failure_ordinals);
  for (i = 0u; i < sizeof names / sizeof names[0]; ++i) if (results[i] == 0) return 1;
  return 0;
}

/* Boot-envelope delivery case (BOOT-05): the exact module loads the pinned Phase 23 boot ROM through the
 * relocated package and delivers five separate observations — the guest report, machine progress, the video
 * frame, the input mask and the audio stream — each with its own assertion. Expected values come from the
 * direct core (superfriendo_*), except the eleven hand-derived named pixels, which come from
 * fixtures/boot/expected-boot-pixels.expect:22-42 and are never taken from the model output. The refused-load
 * property and the per-signal controls expand in plan 24-05 task 2. */

typedef enum boot_signal {
  BOOT_SIGNAL_NONE = 0,
  BOOT_SIGNAL_GUEST = 1,
  BOOT_SIGNAL_STATUS = 2,
  BOOT_SIGNAL_VIDEO = 3,
  BOOT_SIGNAL_INPUT = 4,
  BOOT_SIGNAL_AUDIO = 5,
  BOOT_SIGNAL_REFUSED_LOAD = 6,
  /* Second refused-load control: keep the correct refusal codes and corrupt one captured observation, so the
   * live-session comparison itself must fail. Reports the libretro.boot-refused-load token. */
  BOOT_SIGNAL_REFUSED_LOAD_SESSION = 7
} boot_signal;

static const char *boot_signal_name(boot_signal signal) {
  switch (signal) {
    case BOOT_SIGNAL_GUEST: return "libretro.boot-guest";
    case BOOT_SIGNAL_STATUS: return "libretro.boot-status";
    case BOOT_SIGNAL_VIDEO: return "libretro.boot-video";
    case BOOT_SIGNAL_INPUT: return "libretro.boot-input";
    case BOOT_SIGNAL_AUDIO: return "libretro.boot-audio";
    case BOOT_SIGNAL_REFUSED_LOAD: return "libretro.boot-refused-load";
    case BOOT_SIGNAL_REFUSED_LOAD_SESSION: return "libretro.boot-refused-load";
    default: return "libretro.boot-none";
  }
}

/* Which positive boot variant a case runs. The base scene is unchanged; tile16/mosaic/live select their
 * own hand-derived named-pixel table while the whole-frame comparison stays the direct-core oracle built
 * from the loaded content (load_boot_expected). The live guest (W-1) runs BOOT_LIVE_FRAMES frames. */
typedef enum boot_variant {
  BOOT_VARIANT_BASE = 0,
  BOOT_VARIANT_TILE16 = 1,
  BOOT_VARIANT_MOSAIC = 2,
  BOOT_VARIANT_LIVE = 3,
  /* The static/muted control for the live guest: same 121-frame session, no motion, no colour step, silence. */
  BOOT_VARIANT_LIVE_CONTROL = 4
} boot_variant;

static uint32_t boot_variant_frames(boot_variant variant) {
  return (variant == BOOT_VARIANT_LIVE || variant == BOOT_VARIANT_LIVE_CONTROL) ? BOOT_LIVE_FRAMES
                                                                                : BOOT_FRAMES;
}

/* Live-specific expectation flips for the boot-control case (W-1): each flips exactly one live expectation
 * so the exact module's live run must fail for its own named reason. */
typedef enum boot_live_mutation {
  BOOT_LIVE_NONE = 0,
  BOOT_LIVE_COLOUR, /* flip the f17 colour-after pixel */
  BOOT_LIVE_MOTION, /* flip the f120 motion-right-arrives pixel */
  BOOT_LIVE_TONE    /* invert the non-silent-audio threshold */
} boot_live_mutation;

static int boot_last_log_line(char *out, size_t capacity, const char *prefix) {
  const char *cursor = g_mock.logs;
  const char *start = NULL;
  const char *found;
  const char *end;
  size_t length;
  if (capacity == 0u) return 0;
  while ((found = strstr(cursor, prefix)) != NULL) {
    start = found;
    cursor = found + 1;
  }
  if (start == NULL || (end = strchr(start, '\n')) == NULL) return 0;
  length = (size_t)(end - start);
  if (length >= capacity) return 0;
  memcpy(out, start, length);
  out[length] = '\0';
  return 1;
}

/* Concatenate every log line that begins with prefix (each line including its newline). Used to capture the
 * nine superfriendo:input lines for the refused-load comparison without copying the refusal lines. */
static int boot_collect_lines(char *out, size_t capacity, const char *prefix) {
  const char *cursor = g_mock.logs;
  const char *found;
  size_t used = 0u;
  if (capacity == 0u) return 0;
  out[0] = '\0';
  while ((found = strstr(cursor, prefix)) != NULL) {
    const char *end = strchr(found, '\n');
    size_t length;
    if (end == NULL) return 0;
    length = (size_t)(end - found) + 1u;
    if (length > capacity - used - 1u) return 0;
    memcpy(out + used, found, length);
    used += length;
    out[used] = '\0';
    cursor = end + 1;
  }
  return used > 0u;
}

static size_t boot_count_lines(const char *text) {
  size_t count = 0u;
  for (; *text != '\0'; ++text)
    if (*text == '\n') count++;
  return count;
}

/* Capture the five observations of a completed boot session (frames + the two refused-load runs). */
static int boot_capture_observation(boot_observation *obs, boot_variant variant) {
  uint32_t last_frame;
  uint32_t expected_frames = boot_variant_frames(variant) + 2u;
  if (g_mock.log_overflow != 0u || g_boot.callback_errors != 0u ||
      g_mock.video_calls != expected_frames) return 0;
  last_frame = g_mock.video_calls - 1u;
  if (!boot_last_log_line(obs->progress, sizeof obs->progress, "superfriendo:progress run=") ||
      !boot_last_log_line(obs->guest, sizeof obs->guest, "superfriendo:guest run=") ||
      !boot_collect_lines(obs->input_lines, sizeof obs->input_lines, "superfriendo:input at=")) return 0;
  memcpy(obs->frame, g_boot.xrgb[last_frame], sizeof obs->frame);
  obs->audio_frames = g_boot.audio_accepted_frames;
  obs->audio_captured = g_boot.audio_captured_frames;
  if (obs->audio_captured > BOOT_AUDIO_MAX_FRAMES) return 0;
  memcpy(obs->audio, g_boot.audio, obs->audio_captured * 2u * sizeof(int16_t));
  return 1;
}

static int boot_compare_observations(const boot_observation *a, const boot_observation *b) {
  if (strcmp(a->progress, b->progress) != 0 || strcmp(a->guest, b->guest) != 0) return 0;
  if (memcmp(a->frame, b->frame, sizeof a->frame) != 0) return 0;
  if (strcmp(a->input_lines, b->input_lines) != 0) return 0;
  if (a->audio_frames != b->audio_frames || a->audio_captured != b->audio_captured) return 0;
  return memcmp(a->audio, b->audio, a->audio_captured * 2u * sizeof(int16_t)) == 0;
}

static int load_boot_expected(uint32_t mask, boot_variant variant) {
  superfriendo_allocator allocator = {NULL, oracle_alloc, oracle_free};
  superfriendo_machine *machine = NULL;
  const char *reason = NULL;
  superfriendo_status status = SUPERFRIENDO_OK;
  uint32_t frame = 0u;
  uint32_t frames = boot_variant_frames(variant);
  status = superfriendo_create("s0-ntsc-lorom", &allocator, &machine, &reason);
  if (status != SUPERFRIENDO_OK || machine == NULL) goto oracle_fail;
  status = superfriendo_load(machine, g_content, (uint32_t)g_content_size, MOCK_SEED, &reason);
  if (status != SUPERFRIENDO_OK) goto oracle_fail;
  for (frame = 0u; frame < frames; ++frame) {
    uint32_t video_needed = 0u;
    uint32_t audio_needed = 0u;
    uint32_t report_needed = 0u;
    superfriendo_progress next = {0};
    status = superfriendo_set_input(machine, 0u, mask, frame == 0u ? 0u : g_boot_expected[frame - 1u].progress.ticks);
    if (status != SUPERFRIENDO_OK) goto oracle_fail;
    status = superfriendo_advance(machine, MOCK_RUN_CLOCKS, &next);
    if (status != SUPERFRIENDO_OK || next.frames != (uint64_t)frame + 1u) goto oracle_fail;
    g_boot_expected[frame].progress = next;
    status = superfriendo_read_video(machine, &g_boot_expected[frame].video_desc, NULL, 0u, &video_needed);
    if (status != SUPERFRIENDO_OK || video_needed != MOCK_RAW_BYTES ||
        g_boot_expected[frame].video_desc.width != MOCK_WIDTH ||
        g_boot_expected[frame].video_desc.height != MOCK_HEIGHT ||
        g_boot_expected[frame].video_desc.stride != MOCK_RAW_STRIDE ||
        g_boot_expected[frame].video_desc.format != SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE ||
        g_boot_expected[frame].video_desc.time_consumed !=
            (frame == 0u ? UINT64_C(98801) : MOCK_RUN_CLOCKS)) goto oracle_fail;
    status = superfriendo_read_video(machine, &g_boot_expected[frame].video_desc, g_boot_expected[frame].video,
                            sizeof g_boot_expected[frame].video, &g_boot_expected[frame].video_bytes);
    if (status != SUPERFRIENDO_OK || g_boot_expected[frame].video_bytes != MOCK_RAW_BYTES) goto oracle_fail;
    status = superfriendo_read_audio(machine, &g_boot_expected[frame].audio_desc, NULL, 0u, &audio_needed);
    if (status != SUPERFRIENDO_OK || g_boot_expected[frame].audio_desc.format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO ||
        g_boot_expected[frame].audio_desc.channels != 2u ||
        g_boot_expected[frame].audio_desc.rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ ||
        audio_needed != g_boot_expected[frame].audio_desc.samples * 4u ||
        audio_needed > sizeof g_boot_expected[frame].audio) goto oracle_fail;
    status = superfriendo_read_audio(machine, &g_boot_expected[frame].audio_desc, g_boot_expected[frame].audio,
                            sizeof g_boot_expected[frame].audio, &g_boot_expected[frame].audio_bytes);
    if (status != SUPERFRIENDO_OK || g_boot_expected[frame].audio_bytes != audio_needed) goto oracle_fail;
    status = superfriendo_read_report(machine, g_boot_expected[frame].report, sizeof g_boot_expected[frame].report,
                             &report_needed);
    if (status != SUPERFRIENDO_OK || report_needed != MOCK_REPORT_BYTES) goto oracle_fail;
  }
  {
    uint8_t shadow[2];
    if (superfriendo_read_wram(machine, 0x1F4Au, shadow, 2u) != SUPERFRIENDO_OK) goto oracle_fail;
    g_boot_shadow_raw = read_u16le(shadow);
  }
  (void)superfriendo_destroy(&machine);
  return 1;
oracle_fail:
  fprintf(stderr, "FAIL-REASON: libretro.boot-oracle frame=%" PRIu32 " status=%s reason=%s\n",
          frame, superfriendo_status_name(status), reason != NULL ? reason : "none");
  if (machine != NULL) (void)superfriendo_destroy(&machine);
  return 0;
}

/* Guest report: the last superfriendo:guest line after the variant's runs must equal the direct-core report
 * bytes built by load_boot_expected for the loaded content (fixtures/boot/expected-<variant>.expect:
 * report-version 1, verdict 0x600d, failures 0, ppu_tile 1). The expected line is derived field-by-field
 * from g_boot_expected[last].report[] rather than hardcoded, so a drift in the module's field order or
 * source shows up here. The guest mutation flips one derived field (verdict) so the control fails for its
 * own reason. */
static int check_boot_guest(boot_signal mutation, boot_variant variant) {
  char expected[512];
  char observed[512];
  uint32_t frames = boot_variant_frames(variant);
  const uint8_t *r = g_boot_expected[frames - 1u].report;
  unsigned verdict = (unsigned)(r[1] | ((unsigned)r[2] << 8));
  int written;
  if (g_mock.log_overflow != 0u ||
      !boot_last_log_line(observed, sizeof observed, "superfriendo:guest run=")) return 0;
  if (mutation == BOOT_SIGNAL_GUEST) verdict ^= 1u; /* one derived field, for its own reason */
  written = snprintf(expected, sizeof expected,
                     "superfriendo:guest run=%u version=%u verdict=0x%04x failures=0x%04x manual=0x%04x"
                     " auto=0x%04x flags=0x%04x nmi=%u irq=%u ppu_tile=%u",
                     frames, (unsigned)r[0], verdict,
                     (unsigned)(r[3] | ((unsigned)r[4] << 8)),
                     (unsigned)(r[5] | ((unsigned)r[6] << 8)),
                     (unsigned)(r[7] | ((unsigned)r[8] << 8)),
                     (unsigned)(r[9] | ((unsigned)r[10] << 8)),
                     (unsigned)(r[11] | ((unsigned)r[12] << 8)),
                     (unsigned)(r[13] | ((unsigned)r[14] << 8)),
                     (unsigned)(r[15] & 1u));
  if (written < 0 || (size_t)written >= sizeof expected) return 0;
  return strcmp(observed, expected) == 0;
}

/* Status: every superfriendo:progress run=1..frames line (ticks, delta, reported, frames, frame-delta=1,
 * requested=MOCK_RUN_CLOCKS, events) equals the direct-core expected. The status mutation expects the
 * last run's ticks plus one. */
static int check_boot_status(boot_signal mutation, boot_variant variant) {
  char expected[512];
  uint32_t frame;
  uint32_t frames = boot_variant_frames(variant);
  if (g_mock.log_overflow != 0u) return 0;
  for (frame = 0u; frame < frames; ++frame) {
    uint64_t prior_ticks = frame == 0u ? 0u : g_boot_expected[frame - 1u].progress.ticks;
    uint64_t ticks = g_boot_expected[frame].progress.ticks;
    uint64_t delta = ticks - prior_ticks;
    int written;
    if (mutation == BOOT_SIGNAL_STATUS && frame == frames - 1u) ticks += 1u;
    written = snprintf(expected, sizeof expected,
      "superfriendo:progress run=%" PRIu32 " ticks=%" PRIu64 " delta=%" PRIu64 " reported=%" PRIu64
      " frames=%" PRIu64 " frame-delta=1 requested=%" PRIu64 " events=%" PRIu64 "\n",
      frame + 1u, ticks, delta, g_boot_expected[frame].progress.time_consumed,
      g_boot_expected[frame].progress.frames, MOCK_RUN_CLOCKS,
      g_boot_expected[frame].progress.events_applied);
    if (written < 0 || (size_t)written >= sizeof expected || strstr(g_mock.logs, expected) == NULL)
      return 0;
  }
  return 1;
}

typedef struct boot_named_pixel {
  uint32_t frame; /* the 0-based video frame index (video.fN) the pixel is asserted on */
  uint32_t x;
  uint32_t y;
  uint32_t pixel;
} boot_named_pixel;

/* Video: the variant's callbacks; each named pixel is read from its own frame, and the last frame equals the
 * direct-core raw frame under to_xrgb. The generic video mutation flips the first named pixel (base:
 * (80,40) = 0x168b instead of 0x168a); the live-colour and live-motion mutations flip exactly one live
 * expectation. The live table is fixtures/boot/expected-boot-live-pixels.expect verbatim (hand-derived). */
static int check_boot_video(boot_signal mutation, boot_variant variant, boot_live_mutation live) {
  static const boot_named_pixel base_named[] = {
    {6u, 80u, 40u, UINT32_C(0x168a)},   /* boot-bg1 */
    {6u, 128u, 112u, UINT32_C(0x20c4)}, /* boot-bg2 */
    {6u, 192u, 112u, UINT32_C(0x03ff)}, /* boot-bg3 */
    {6u, 232u, 72u, UINT32_C(0x7c1f)},  /* boot-obj */
    {6u, 248u, 112u, UINT32_C(0x6208)}, /* boot-backdrop */
    {6u, 32u, 0u, UINT32_C(0x168a)},    /* boot-hdma-start */
    {6u, 32u, 112u, UINT32_C(0x328a)},  /* boot-hdma-mid */
    {6u, 32u, 207u, UINT32_C(0x468a)},  /* boot-hdma-end */
    {6u, 32u, 223u, UINT32_C(0x468a)},  /* boot-hdma-held */
    {6u, 16u, 48u, UINT32_C(0x228a)},   /* boot-math-inside */
    {6u, 80u, 48u, UINT32_C(0x168a)}    /* boot-math-outside */
  };
  /* fixtures/boot/expected-boot-tile16-pixels.expect: 12 quadrants on video.f6 (BG1/BG2/BG3 top-left + +1/+16/+17). */
  static const boot_named_pixel tile16_named[] = {
    {6u, 0u, 0u, UINT32_C(0x001f)},     /* tile16-bg1-tl */
    {6u, 8u, 0u, UINT32_C(0x03e0)},     /* tile16-bg1-tr */
    {6u, 0u, 8u, UINT32_C(0x7c00)},     /* tile16-bg1-bl */
    {6u, 8u, 8u, UINT32_C(0x03ff)},     /* tile16-bg1-br */
    {6u, 32u, 0u, UINT32_C(0x0110)},    /* tile16-bg2-tl */
    {6u, 40u, 0u, UINT32_C(0x2200)},    /* tile16-bg2-tr */
    {6u, 32u, 8u, UINT32_C(0x4008)},    /* tile16-bg2-bl */
    {6u, 40u, 8u, UINT32_C(0x4210)},    /* tile16-bg2-br */
    {6u, 64u, 0u, UINT32_C(0x0018)},    /* tile16-bg3-tl */
    {6u, 72u, 0u, UINT32_C(0x0300)},    /* tile16-bg3-tr */
    {6u, 64u, 8u, UINT32_C(0x6000)},    /* tile16-bg3-bl */
    {6u, 72u, 8u, UINT32_C(0x6208)}     /* tile16-bg3-br (transparent +17 -> backdrop) */
  };
  /* fixtures/boot/expected-boot-mosaic-pixels.expect: origin, actual-pixel window in/out, OBJ, asymmetric enable. */
  static const boot_named_pixel mosaic_named[] = {
    {6u, 7u, 0u, UINT32_C(0x20c4)},     /* mosaic-origin */
    {6u, 63u, 112u, UINT32_C(0x3cc4)},  /* mosaic-window-inside */
    {6u, 64u, 112u, UINT32_C(0x20c4)},  /* mosaic-window-outside */
    {6u, 63u, 100u, UINT32_C(0x7c1f)},  /* mosaic-obj */
    {6u, 160u, 112u, UINT32_C(0x03ff)}  /* mosaic-asym-bg3 */
  };
  /* fixtures/boot/expected-boot-live-pixels.expect verbatim: colour step at f16/f17, motion at f119/f120,
   * and unchanged BG3/backdrop pixels. Index 1 is the colour-after pixel; index 5 the motion-right-arrives. */
  static const boot_named_pixel live_named[] = {
    {16u, 72u, 72u, UINT32_C(0x7c1f)},   /* live-colour-before */
    {17u, 72u, 72u, UINT32_C(0x7fe0)},   /* live-colour-after */
    {119u, 218u, 72u, UINT32_C(0x001f)}, /* live-motion-left-leaves */
    {120u, 218u, 72u, UINT32_C(0x03ff)}, /* live-motion-left-gone */
    {119u, 234u, 72u, UINT32_C(0x6208)}, /* live-motion-right-before */
    {120u, 234u, 72u, UINT32_C(0x001f)}, /* live-motion-right-arrives */
    {120u, 228u, 72u, UINT32_C(0x001f)}, /* live-final-colour */
    {119u, 192u, 112u, UINT32_C(0x03ff)},/* live-bg3-unchanged-start */
    {120u, 192u, 112u, UINT32_C(0x03ff)},/* live-bg3-unchanged-end */
    {120u, 248u, 112u, UINT32_C(0x6208)} /* live-backdrop-unchanged */
  };
  const boot_named_pixel *named;
  uint32_t named_count;
  const uint32_t last = boot_variant_frames(variant) - 1u;
  uint32_t i;
  switch (variant) {
    case BOOT_VARIANT_TILE16:
      named = tile16_named; named_count = (uint32_t)(sizeof tile16_named / sizeof tile16_named[0]); break;
    case BOOT_VARIANT_MOSAIC:
      named = mosaic_named; named_count = (uint32_t)(sizeof mosaic_named / sizeof mosaic_named[0]); break;
    case BOOT_VARIANT_LIVE:
      named = live_named; named_count = (uint32_t)(sizeof live_named / sizeof live_named[0]); break;
    case BOOT_VARIANT_LIVE_CONTROL:
      named = NULL; named_count = 0u; break; /* static: only the whole-frame oracle, no motion pixels */
    default:
      named = base_named; named_count = (uint32_t)(sizeof base_named / sizeof base_named[0]); break;
  }
  if (g_mock.video_calls != boot_variant_frames(variant) || g_boot.callback_errors != 0u ||
      g_mock.duplicate_video_calls != 0u) return 0;
  for (i = 0u; i < named_count; ++i) {
    uint32_t pixel = named[i].pixel;
    uint32_t at = named[i].y * MOCK_WIDTH + named[i].x;
    if ((mutation == BOOT_SIGNAL_VIDEO && i == 0u) ||
        (live == BOOT_LIVE_COLOUR && i == 1u) ||
        (live == BOOT_LIVE_MOTION && i == 5u))
      pixel ^= 1u;
    if (g_boot.xrgb[named[i].frame][at] != to_xrgb((uint16_t)pixel)) return 0;
  }
  for (i = 0u; i < MOCK_PIXELS; ++i) {
    uint16_t raw = read_u16le(&g_boot_expected[last].video[(size_t)i * 2u]);
    if ((raw & UINT16_C(0x8000)) != 0u || g_boot.xrgb[last][i] != to_xrgb(raw)) return 0;
  }
  return 1;
}

/* Input: frames polls and frames*12 state reads, with the exact superfriendo:input at=<prior ticks>
 * mask=0x0a52 line per run. The input control supplies MOCK_INPUT_WRONG through g_mock.input_mask while
 * this assertion keeps expecting MOCK_INPUT_PASS, so the delivered mask changes without the
 * report/frame/audio changing. */
static int check_boot_input(boot_signal mutation, boot_variant variant) {
  char expected[256];
  uint32_t frame;
  uint32_t frames = boot_variant_frames(variant);
  (void)mutation;
  if (g_mock.input_poll_calls != frames ||
      g_mock.input_state_calls != frames * 12u ||
      g_mock.invalid_input_queries != 0u) return 0;
  for (frame = 0u; frame < frames; ++frame) {
    uint64_t prior_ticks = frame == 0u ? 0u : g_boot_expected[frame - 1u].progress.ticks;
    int written = snprintf(expected, sizeof expected,
      "superfriendo:input at=%" PRIu64 " mask=0x%04" PRIx32 "\n", prior_ticks, MOCK_INPUT_PASS);
    if (written < 0 || (size_t)written >= sizeof expected || strstr(g_mock.logs, expected) == NULL)
      return 0;
  }
  return 1;
}

/* Count the stereo frames with a nonzero channel in a direct-core audio byte buffer. */
static uint32_t boot_audio_nonzero(const uint8_t *bytes, uint32_t samples) {
  uint32_t nonzero = 0u;
  uint32_t frame;
  for (frame = 0u; frame < samples; ++frame) {
    if (read_u16le(&bytes[(size_t)frame * 4u]) != 0u ||
        read_u16le(&bytes[(size_t)frame * 4u + 2u]) != 0u)
      nonzero++;
  }
  return nonzero;
}

/* Audio: one batch callback per run. The exact module owns an audio ring buffer (BOOT_AUDIO_QUEUE_FRAMES);
 * it appends the run's samples, offers the contiguous span and the mock accepts all of it, so offered,
 * accepted and pending depend on the ring position and the per-run samples, not just the descriptor. This
 * models that ring exactly and derives the per-run nonzero= field from the direct-core audio, so the base
 * and static/muted variants stay all-zero (nonzero=0) and the live guest's tone is asserted without a
 * live-specific branch. The audio mutation expects one extra accepted frame on the last run; the live-tone
 * mutation inverts the non-silent-audio threshold. */
static int check_boot_audio(boot_signal mutation, boot_variant variant, boot_live_mutation live) {
  char expected[512];
  uint32_t frame;
  size_t i;
  uint32_t frames = boot_variant_frames(variant);
  uint32_t head = 0u;
  uint32_t pending = 0u;
  uint64_t total = 0u;
  uint64_t captured_nonzero_total = 0u;
  if (g_boot.audio_batch_calls != frames || g_boot.callback_errors != 0u) return 0;
  for (frame = 0u; frame < frames; ++frame) {
    uint32_t samples = g_boot_expected[frame].audio_desc.samples;
    uint32_t nonzero = boot_audio_nonzero(g_boot_expected[frame].audio, samples);
    uint32_t offered;
    uint32_t accepted;
    int written;
    /* The module refuses a run whose samples exceed the free queue space. */
    if (samples > BOOT_AUDIO_QUEUE_FRAMES - pending) return 0;
    pending += samples;
    offered = BOOT_AUDIO_QUEUE_FRAMES - head;
    if (offered > pending) offered = pending;
    accepted = offered; /* the mock accepts every offered frame */
    head = (head + accepted) % BOOT_AUDIO_QUEUE_FRAMES;
    pending -= accepted;
    if (mutation == BOOT_SIGNAL_AUDIO && frame == frames - 1u) accepted += 1u;
    written = snprintf(expected, sizeof expected,
      "superfriendo:audio run=%" PRIu32 " format=1 channels=2 rate=%u samples=%" PRIu32
      " bytes=%" PRIu32 " offered=%" PRIu32 " accepted=%" PRIu32 " pending=%" PRIu32
      " nonzero=%" PRIu32 "\n",
      frame + 1u, SUPERFRIENDO_S0_AUDIO_RATE_HZ, samples,
      g_boot_expected[frame].audio_bytes, offered, accepted, pending, nonzero);
    if (written < 0 || (size_t)written >= sizeof expected || strstr(g_mock.logs, expected) == NULL)
      return 0;
    total += samples;
  }
  if (g_boot.audio_accepted_frames != total || g_boot.audio_captured_frames != (size_t)total) return 0;
  for (i = 0u; i < g_boot.audio_captured_frames; ++i)
    if (g_boot.audio[i * 2u] != 0 || g_boot.audio[i * 2u + 1u] != 0) captured_nonzero_total++;
  if (variant == BOOT_VARIANT_LIVE) {
    /* The authored live-audio-nonzero threshold (expected-boot-live.expect); live-tone inverts it. */
    if (live == BOOT_LIVE_TONE) return captured_nonzero_total == 0u;
    return captured_nonzero_total >= 60000u;
  }
  return captured_nonzero_total == 0u; /* base/tile16/mosaic/static control: silence */
}

/* Run the positive checks in a fixed order, printing one TAP line per signal. Returns the first failed
 * signal (and prints its FAIL-REASON) or BOOT_SIGNAL_NONE. */
static boot_signal run_boot_checks(boot_signal mutation, boot_variant variant) {
  boot_signal signal;
  for (signal = BOOT_SIGNAL_GUEST; signal <= BOOT_SIGNAL_AUDIO; signal = (boot_signal)(signal + 1)) {
    int ok = 0;
    switch (signal) {
      case BOOT_SIGNAL_GUEST: ok = check_boot_guest(mutation, variant); break;
      case BOOT_SIGNAL_STATUS: ok = check_boot_status(mutation, variant); break;
      case BOOT_SIGNAL_VIDEO: ok = check_boot_video(mutation, variant, BOOT_LIVE_NONE); break;
      case BOOT_SIGNAL_INPUT: ok = check_boot_input(mutation, variant); break;
      case BOOT_SIGNAL_AUDIO: ok = check_boot_audio(mutation, variant, BOOT_LIVE_NONE); break;
      default: break;
    }
    if (ok == 0) {
      printf("not ok %d - %s\n", (int)signal, boot_signal_name(signal));
      fprintf(stderr, "FAIL-REASON: %s\n", boot_signal_name(signal));
      return signal;
    }
    printf("ok %d - %s\n", (int)signal, boot_signal_name(signal));
  }
  return BOOT_SIGNAL_NONE;
}

/* Begin a fresh boot session: deinit the prior session, reset capture, set the environment, init, load the
 * boot ROM and register the boot callbacks. */
static int boot_begin_session(mock_api *api, struct retro_game_info *game, uint32_t mask) {
  api->deinit();
  reset_mock_state(mask);
  reset_boot_capture();
  api->set_environment(mock_environment);
  api->init();
  game->data = g_content;
  game->size = g_content_size;
  if (!api->load_game(game)) return 0;
  register_boot_callbacks(api);
  return 1;
}

/* Refused-load live-session property (T-24-09): while the boot session is live, a NULL, zero-size and valid
 * second load must all be refused (content-size before the session guard; session-already-loaded for a valid
 * second load) and the live session must then deliver five observations identical to a fresh unchallenged
 * session over the same (frames + 2)-run window. Two controls prove the two halves are not vacuous: the
 * `refused-load` mutation flips only the expected refusal codes, and the `refused-load-session` mutation
 * keeps the correct codes but corrupts one captured observation so boot_compare_observations must fail. */
static boot_signal run_boot_refused_load(mock_api *api, boot_signal mutation,
                                         struct retro_game_info *game, boot_variant variant) {
  struct retro_game_info zero = {0};
  uint32_t run;
  uint32_t frames = boot_variant_frames(variant);
  int expect_content_size = mutation == BOOT_SIGNAL_REFUSED_LOAD ? 1 : 2;
  int expect_already_loaded = mutation == BOOT_SIGNAL_REFUSED_LOAD ? 2 : 1;
  if (api->load_game(NULL)) goto fail;
  zero.data = g_content;
  zero.size = 0u;
  if (api->load_game(&zero)) goto fail;
  if (api->load_game(game)) goto fail;
  if (sram_refusal_log_count("superfriendo:refused code=content-size\n") != expect_content_size ||
      sram_refusal_log_count("superfriendo:refused code=session-already-loaded\n") != expect_already_loaded)
    goto fail;
  for (run = 0u; run < 2u; ++run) run_mock(api);
  if (!boot_capture_observation(&g_boot_obs_a, variant)) goto fail;
  api->unload_game();
  if (!boot_begin_session(api, game, MOCK_INPUT_PASS)) goto fail;
  for (run = 0u; run < frames + 2u; ++run) run_mock(api);
  if (!boot_capture_observation(&g_boot_obs_b, variant)) goto fail;
  /* Keep the refusal codes correct but break the session comparison: a vacuous boot_compare_observations
   * (for example comparing a buffer with itself) would let this control pass undetected. */
  if (mutation == BOOT_SIGNAL_REFUSED_LOAD_SESSION) g_boot_obs_b.progress[0] ^= 1;
  if (!boot_compare_observations(&g_boot_obs_a, &g_boot_obs_b) ||
      boot_count_lines(g_boot_obs_a.input_lines) != frames + 2u ||
      boot_count_lines(g_boot_obs_b.input_lines) != frames + 2u) goto fail;
  printf("ok %d - %s\n", (int)BOOT_SIGNAL_REFUSED_LOAD, boot_signal_name(BOOT_SIGNAL_REFUSED_LOAD));
  return BOOT_SIGNAL_NONE;
fail:
  printf("not ok %d - %s\n", (int)BOOT_SIGNAL_REFUSED_LOAD, boot_signal_name(BOOT_SIGNAL_REFUSED_LOAD));
  fprintf(stderr, "FAIL-REASON: %s\n", boot_signal_name(BOOT_SIGNAL_REFUSED_LOAD));
  /* Report the mutation so --case boot-control detects it, but always print the refused-load signal token. */
  return mutation == BOOT_SIGNAL_REFUSED_LOAD || mutation == BOOT_SIGNAL_REFUSED_LOAD_SESSION
             ? mutation
             : BOOT_SIGNAL_REFUSED_LOAD;
}

static int run_boot_case_impl(const char *module_path, const char *fault_path,
                              const char *content_path, boot_variant variant, boot_signal mutation,
                              boot_signal *failed_out, int *checks_ran_out) {
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  size_t content_size = 0u;
  uint32_t run;
  uint32_t frames = boot_variant_frames(variant);
  uint32_t module_mask = mutation == BOOT_SIGNAL_INPUT ? MOCK_INPUT_WRONG : MOCK_INPUT_PASS;
  boot_signal failed = BOOT_SIGNAL_NONE;
  int checks_ran = 0;
  *failed_out = BOOT_SIGNAL_NONE;
  *checks_ran_out = 0;
  g_case_mode = 1u;
  reset_mock_state(module_mask);
  reset_boot_capture();
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto output;
  g_content_size = content_size;
  if (!load_boot_expected(MOCK_INPUT_PASS, variant)) goto output;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) ||
      api.api_version() != RETRO_API_VERSION) goto output;
  if (!boot_begin_session(&api, &game, module_mask)) goto output;
  for (run = 0u; run < frames; ++run) run_mock(&api);
  checks_ran = 1;
  failed = run_boot_checks(mutation, variant);
  if (failed == BOOT_SIGNAL_NONE)
    failed = run_boot_refused_load(&api, mutation, &game, variant);
output:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  *failed_out = failed;
  *checks_ran_out = checks_ran;
  if (failed != BOOT_SIGNAL_NONE) return 1;
  if (checks_ran == 0) {
    /* Setup failed after the module loaded but before any check ran (for example a missing fault module, a
     * load_api or API-version failure, or a refused boot load). A direct invocation must not exit 0 with no
     * TAP output, so report the guest signal as the earliest missing observation. */
    fprintf(stderr, "FAIL-REASON: libretro.boot-guest\n");
    printf("not ok 1 - libretro.boot-guest\n");
    *failed_out = BOOT_SIGNAL_GUEST;
    return 1;
  }
  return 0;
}

static int run_boot_case(const char *module_path, const char *fault_path, const char *content_path,
                         boot_variant variant) {
  boot_signal failed = BOOT_SIGNAL_NONE;
  int checks_ran = 0;
  return run_boot_case_impl(module_path, fault_path, content_path, variant, BOOT_SIGNAL_NONE, &failed,
                            &checks_ran);
}

/* --case boot-export: the exact module writes the model-rendered frame 6 as a 32-byte header plus
 * 256x224 little-endian RGB565 into task-owned scratch. The case validates the file, the header, the
 * seven hand-derived pixels, the distinct-value floor and both independent conversion paths. */
static int boot_export_prepare_repo_path(const char *refused_path) {
  /* Create the target's parent plus a .git child so the adapter's git-work-tree refusal is exercised
   * without touching the repository. The path is task-owned scratch. */
  char parent[4096];
  char dotgit[4096 + 5u];
  size_t length = strlen(refused_path);
  size_t slash = length;
  int written;
  while (slash > 0u && refused_path[slash - 1u] != '/') slash--;
  if (slash == 0u || slash > sizeof parent - 1u) return 0;
  memcpy(parent, refused_path, slash - 1u);
  parent[slash - 1u] = '\0';
  if (parent[0] == '\0') return 0;
  if (mkdir(parent, (mode_t)0700) != 0 && errno != EEXIST) return 0;
  written = snprintf(dotgit, sizeof dotgit, "%s/.git", parent);
  if (written < 0 || (size_t)written >= sizeof dotgit) return 0;
  if (mkdir(dotgit, (mode_t)0700) != 0 && errno != EEXIST) return 0;
  return 1;
}

/* --case boot-export-control: failed-assertion bits returned by check_boot_export. The positive case
 * requires zero; each control requires its own intended bit, so a mutation that fails to set that bit is a
 * missed control rather than a pass. */
enum {
  BOOT_EXPORT_CHECK_PRESENCE = 1u << 0,
  BOOT_EXPORT_CHECK_SIZE = 1u << 1,
  BOOT_EXPORT_CHECK_HEADER = 1u << 2,
  BOOT_EXPORT_CHECK_NAMED = 1u << 3,
  BOOT_EXPORT_CHECK_PIXELS = 1u << 4,
  BOOT_EXPORT_CHECK_DISTINCT = 1u << 5,
  BOOT_EXPORT_CHECK_DELIVERY = 1u << 6
};

typedef enum boot_export_control {
  BOOT_EXPORT_CONTROL_MISSING = 0,
  BOOT_EXPORT_CONTROL_SHORT = 1,
  BOOT_EXPORT_CONTROL_FORMAT = 2,
  BOOT_EXPORT_CONTROL_VACUOUS = 3,
  BOOT_EXPORT_CONTROL_REFUSED = 4
} boot_export_control;

/* The seven hand-derived RGB565 values, converted from the authored 15-bit pixels by rgb565_from_raw:
 * BG1 raw 0x168a -> 0x5525, BG2 raw 0x20c4 -> 0x2188, BG3 raw 0x03ff -> 0xFFE0, OBJ raw 0x7c1f -> 0xF81F,
 * backdrop raw 0x6208 -> 0x4438, gradient mid raw 0x328a -> 0x552C, gradient end raw 0x468a -> 0x5531. */
static const boot_named_pixel boot_export_named[] = {
  {0u, 80u, 40u, UINT32_C(0x5525)},
  {0u, 128u, 112u, UINT32_C(0x2188)},
  {0u, 192u, 112u, UINT32_C(0xFFE0)},
  {0u, 232u, 72u, UINT32_C(0xF81F)},
  {0u, 248u, 112u, UINT32_C(0x4438)},
  {0u, 32u, 112u, UINT32_C(0x552C)},
  {0u, 32u, 207u, UINT32_C(0x5531)}
};

/* Validate the sidecar at presence_path and the seven-frame delivery. Returns the set of failed assertion
 * bits (zero means every assertion passed). The presence assertion is the lstat: when no file exists the
 * content assertions are skipped, so the missing and refused controls fail for the presence reason alone.
 * frame_index selects which real frame's bytes and delivered XRGB the file must match: ordinal N is the
 * run where video_real_count == N, so its bytes are g_boot_expected[N - 1]. */
static uint32_t check_boot_export_frame(const char *presence_path, uint32_t frame_index,
                                        int *assertions_ran) {
  uint32_t bits = 0u;
  struct stat info;
  FILE *file = NULL;
  uint8_t header[32];
  static uint8_t seen[65536];
  uint32_t i;
  uint32_t distinct = 0u;
  *assertions_ran = 1;
  if (frame_index >= BOOT_FRAMES) {
    bits |= BOOT_EXPORT_CHECK_PRESENCE;
    goto delivery;
  }
  if (lstat(presence_path, &info) != 0) {
    bits |= BOOT_EXPORT_CHECK_PRESENCE;
    goto delivery;
  }
  if (!S_ISREG(info.st_mode) || S_ISLNK(info.st_mode) || info.st_uid != getuid() ||
      info.st_nlink != 1 || (info.st_mode & (mode_t)0777) != (mode_t)0600) {
    bits |= BOOT_EXPORT_CHECK_PRESENCE;
    goto delivery;
  }
  if (info.st_size != (off_t)(32 + MOCK_RAW_BYTES)) bits |= BOOT_EXPORT_CHECK_SIZE;
  file = fopen(presence_path, "rb");
  if (file == NULL) {
    bits |= BOOT_EXPORT_CHECK_SIZE;
    goto delivery;
  }
  if (fread(header, 1u, sizeof header, file) != sizeof header ||
      fread(g_boot_export_payload, 1u, sizeof g_boot_export_payload, file) !=
          sizeof g_boot_export_payload) {
    bits |= BOOT_EXPORT_CHECK_SIZE;
    goto close_delivery;
  }
  if (fgetc(file) != EOF) bits |= BOOT_EXPORT_CHECK_SIZE;
  if (memcmp(header, "XKQFRM1", 7u) != 0 || header[7] != 0u ||
      read_u32le(&header[8]) != 1u || read_u32le(&header[12]) != MOCK_WIDTH ||
      read_u32le(&header[16]) != MOCK_HEIGHT || read_u32le(&header[20]) != MOCK_RAW_STRIDE ||
      read_u32le(&header[24]) != 1u ||
      read_u32le(&header[28]) != (uint32_t)rgb565_from_raw(g_boot_shadow_raw) ||
      read_u32le(&header[28]) != UINT32_C(0x4438))
    bits |= BOOT_EXPORT_CHECK_HEADER;
  for (i = 0u; i < (uint32_t)(sizeof boot_export_named / sizeof boot_export_named[0]); ++i) {
    uint32_t at = boot_export_named[i].y * MOCK_WIDTH + boot_export_named[i].x;
    if (read_u16le(&g_boot_export_payload[(size_t)at * 2u]) != (uint16_t)boot_export_named[i].pixel)
      bits |= BOOT_EXPORT_CHECK_NAMED;
  }
  memset(seen, 0, sizeof seen);
  for (i = 0u; i < MOCK_PIXELS; ++i) {
    uint16_t exported = read_u16le(&g_boot_export_payload[(size_t)i * 2u]);
    uint16_t raw = read_u16le(&g_boot_expected[frame_index].video[(size_t)i * 2u]);
    if (exported != rgb565_from_xrgb(g_boot.xrgb[frame_index][i]) || exported != rgb565_from_raw(raw))
      bits |= BOOT_EXPORT_CHECK_PIXELS;
    if ((raw & UINT16_C(0x8000)) != 0u || g_boot.xrgb[frame_index][i] != to_xrgb(raw))
      bits |= BOOT_EXPORT_CHECK_PIXELS;
    if (exported != (uint16_t)0x4438 && seen[exported] == 0u) {
      seen[exported] = 1u;
      distinct++;
    }
  }
  if (distinct < 8u) bits |= BOOT_EXPORT_CHECK_DISTINCT;
close_delivery:
  if (file != NULL && fclose(file) != 0) bits |= BOOT_EXPORT_CHECK_SIZE;
delivery:
  if (g_mock.video_calls != BOOT_FRAMES || g_boot.callback_errors != 0u ||
      g_mock.duplicate_video_calls != 0u)
    bits |= BOOT_EXPORT_CHECK_DELIVERY;
  return bits;
}

/* The legacy frame-7 export validates frame index BOOT_FRAMES - 1 (real-frame ordinal 7). */
static uint32_t check_boot_export(const char *presence_path, int *assertions_ran) {
  return check_boot_export_frame(presence_path, BOOT_FRAMES - 1u, assertions_ran);
}

/* Create the per-control parent directory (0700) if needed and unconditionally unlink the target, so no
 * file left by the positive case or an earlier control can satisfy the presence assertion. */
static int boot_export_prepare_path(const char *export_path) {
  char parent[4096];
  size_t length = strlen(export_path);
  size_t slash = length;
  while (slash > 0u && export_path[slash - 1u] != '/') slash--;
  if (slash == 0u || slash > sizeof parent - 1u) return 0;
  memcpy(parent, export_path, slash - 1u);
  parent[slash - 1u] = '\0';
  if (parent[0] == '\0') return 0;
  if (mkdir(parent, (mode_t)0700) != 0 && errno != EEXIST) return 0;
  if (unlink(export_path) != 0 && errno != ENOENT) return 0;
  return 1;
}

/* Derive the refused control's repo target: <export_path parent>/repo/frame.rgb565. */
static int boot_export_repo_target(const char *export_path, char *out, size_t capacity) {
  char parent[4096];
  size_t length = strlen(export_path);
  size_t slash = length;
  int written;
  while (slash > 0u && export_path[slash - 1u] != '/') slash--;
  if (slash == 0u || slash > sizeof parent - 1u) return 0;
  memcpy(parent, export_path, slash - 1u);
  parent[slash - 1u] = '\0';
  if (parent[0] == '\0') return 0;
  written = snprintf(out, capacity, "%s/repo/frame.rgb565", parent);
  return written >= 0 && (size_t)written < capacity;
}

/* Swap the two bytes of pixel 0 in the payload: a byte-order defect the pixel-equality assertion must catch. */
static int boot_export_swap_pixel0(const char *path) {
  uint8_t pixel[2];
  uint8_t swap;
  FILE *file = fopen(path, "r+b");
  if (file == NULL) return 0;
  if (fseek(file, 32L, SEEK_SET) != 0 || fread(pixel, 1u, 2u, file) != 2u ||
      fseek(file, 32L, SEEK_SET) != 0) {
    (void)fclose(file);
    return 0;
  }
  swap = pixel[0];
  pixel[0] = pixel[1];
  pixel[1] = swap;
  if (fwrite(pixel, 1u, 2u, file) != 2u) {
    (void)fclose(file);
    return 0;
  }
  return fclose(file) == 0;
}

/* Overwrite the payload with the backdrop value repeated: a vacuous frame the distinct-count assertion must
 * catch. 0x4438 is stored little-endian as 0x38, 0x44. */
static int boot_export_fill_backdrop(const char *path) {
  uint8_t row[MOCK_RAW_STRIDE];
  FILE *file;
  uint32_t i;
  size_t written = 0u;
  for (i = 0u; i < MOCK_RAW_STRIDE; i += 2u) {
    row[i] = 0x38u;
    row[i + 1u] = 0x44u;
  }
  file = fopen(path, "r+b");
  if (file == NULL) return 0;
  if (fseek(file, 32L, SEEK_SET) != 0) {
    (void)fclose(file);
    return 0;
  }
  while (written < (size_t)MOCK_RAW_BYTES) {
    size_t chunk = sizeof row;
    if ((size_t)MOCK_RAW_BYTES - written < chunk) chunk = (size_t)MOCK_RAW_BYTES - written;
    if (fwrite(row, 1u, chunk, file) != chunk) {
      (void)fclose(file);
      return 0;
    }
    written += chunk;
  }
  return fclose(file) == 0;
}

static int parse_boot_export_control(const char *name, boot_export_control *out) {
  if (strcmp(name, "missing") == 0) *out = BOOT_EXPORT_CONTROL_MISSING;
  else if (strcmp(name, "short") == 0) *out = BOOT_EXPORT_CONTROL_SHORT;
  else if (strcmp(name, "format") == 0) *out = BOOT_EXPORT_CONTROL_FORMAT;
  else if (strcmp(name, "vacuous") == 0) *out = BOOT_EXPORT_CONTROL_VACUOUS;
  else if (strcmp(name, "refused") == 0) *out = BOOT_EXPORT_CONTROL_REFUSED;
  else return 0;
  return 1;
}

/* --case boot-export-control: run the same seven-frame session, apply exactly one mutation, then require the
 * factored assertion to fail for that mutation's own bit. A detected mutation prints
 * FAIL-REASON: libretro.boot-frame-export-<control> and exits 1; a missed mutation prints
 * libretro.boot-frame-export-control-missed <control> and exits 2; a setup failure exits 2 with its own
 * setup token. The refused control only touches a task-scratch fake .git, never the real repository. */
static int run_boot_export_control(const char *module_path, const char *fault_path,
                                   const char *content_path, const char *export_path,
                                   const char *control_name) {
  boot_export_control control;
  uint32_t intended;
  uint32_t bits = 0u;
  const char *presence = export_path;
  const char *export_value = export_path;
  char repo_path[4096];
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  size_t content_size = 0u;
  uint32_t run;
  int assertions_ran = 0;
  int session_ran = 0;
  int result;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  if (!parse_boot_export_control(control_name, &control)) {
    fprintf(stderr, "FAIL-REASON: libretro.boot-frame-export-control-mode %s\n", control_name);
    return 2;
  }
  if (!boot_export_prepare_path(export_path)) goto setup;
  if (control == BOOT_EXPORT_CONTROL_REFUSED) {
    if (!boot_export_repo_target(export_path, repo_path, sizeof repo_path)) goto setup;
    if (!boot_export_prepare_repo_path(repo_path)) goto setup;
    if (unlink(repo_path) != 0 && errno != ENOENT) goto setup;
    presence = repo_path;
    export_value = repo_path;
  }
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  if (!load_boot_expected(MOCK_INPUT_PASS, BOOT_VARIANT_BASE)) goto setup;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) ||
      api.api_version() != RETRO_API_VERSION) goto setup;
  if (control != BOOT_EXPORT_CONTROL_MISSING) {
    if (setenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565", export_value, 1) != 0) goto setup;
  }
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) {
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
    goto setup;
  }
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
  session_ran = 1;
  switch (control) {
    case BOOT_EXPORT_CONTROL_MISSING:
      break; /* the env var was unset, so no file was written */
    case BOOT_EXPORT_CONTROL_SHORT:
      if (truncate(export_path, (off_t)(32 + MOCK_RAW_BYTES - 1u)) != 0) goto setup;
      break;
    case BOOT_EXPORT_CONTROL_FORMAT:
      if (!boot_export_swap_pixel0(export_path)) goto setup;
      break;
    case BOOT_EXPORT_CONTROL_VACUOUS:
      if (!boot_export_fill_backdrop(export_path)) goto setup;
      break;
    case BOOT_EXPORT_CONTROL_REFUSED:
      if (sram_refusal_log_count("superfriendo:error code=frame-export reason=repo-path\n") != 1) goto missed;
      break;
    default:
      goto setup;
  }
  switch (control) {
    case BOOT_EXPORT_CONTROL_MISSING:
    case BOOT_EXPORT_CONTROL_REFUSED:
      intended = BOOT_EXPORT_CHECK_PRESENCE;
      break;
    case BOOT_EXPORT_CONTROL_SHORT:
      intended = BOOT_EXPORT_CHECK_SIZE;
      break;
    case BOOT_EXPORT_CONTROL_FORMAT:
      intended = BOOT_EXPORT_CHECK_PIXELS;
      break;
    case BOOT_EXPORT_CONTROL_VACUOUS:
      intended = BOOT_EXPORT_CHECK_DISTINCT;
      break;
    default:
      intended = 0u;
      break;
  }
  bits = check_boot_export(presence, &assertions_ran);
  if (session_ran != 0 && assertions_ran != 0 && (bits & intended) != 0u) {
    fprintf(stderr, "FAIL-REASON: libretro.boot-frame-export-%s\n", control_name);
    result = 1;
    goto cleanup;
  }
missed:
  fprintf(stderr, "FAIL-REASON: libretro.boot-frame-export-control-missed %s\n", control_name);
  result = 2;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-frame-export-control-setup %s\n", control_name);
  result = 2;
cleanup:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

static int run_boot_export_case(const char *module_path, const char *fault_path, const char *content_path,
                                const char *export_path, const char *refused_path) {
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  size_t content_size = 0u;
  uint32_t run;
  uint32_t i;
  struct stat info;
  int assertions_ran = 0;
  uint32_t bits;
  int result = 1;
  const uint32_t last = BOOT_FRAMES - 1u;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  if (!load_boot_expected(MOCK_INPUT_PASS, BOOT_VARIANT_BASE)) goto setup;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) ||
      api.api_version() != RETRO_API_VERSION) goto setup;
  if (setenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565", export_path, 1) != 0) goto setup;
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) {
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
    goto setup;
  }
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
  bits = check_boot_export(export_path, &assertions_ran);
  if (bits != 0u || assertions_ran == 0) goto evidence;
  /* Second seven-frame session: the export path sits under a directory with a .git child, so the
   * adapter must refuse before creating anything and still deliver every frame. */
  if (!boot_export_prepare_repo_path(refused_path)) goto setup;
  if (setenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565", refused_path, 1) != 0) goto setup;
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) {
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
    goto setup;
  }
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
  if (lstat(refused_path, &info) == 0 || errno != ENOENT) goto evidence;
  if (sram_refusal_log_count("superfriendo:error code=frame-export reason=repo-path\n") != 1) goto evidence;
  if (g_mock.video_calls != BOOT_FRAMES || g_boot.callback_errors != 0u ||
      g_mock.duplicate_video_calls != 0u) goto evidence;
  for (i = 0u; i < MOCK_PIXELS; ++i) {
    uint16_t raw = read_u16le(&g_boot_expected[last].video[(size_t)i * 2u]);
    if ((raw & UINT16_C(0x8000)) != 0u || g_boot.xrgb[last][i] != to_xrgb(raw)) goto evidence;
  }
  printf("ok 1 - libretro.boot-frame-export\n");
  result = 0;
  goto cleanup;
evidence:
  fprintf(stderr, "FAIL-REASON: libretro.boot-frame-export-evidence\n");
  result = 1;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-frame-export-evidence\n");
  result = 2;
cleanup:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

/* List the "<prefix>.<ordinal>.rgb565" files present in the prefix's parent directory. Returns 1 on a
 * completed scan (ordinals and count filled) and 0 on a scan failure or more than 16 matches. */
static int boot_export_at_scan(const char *prefix, uint32_t *ordinals, uint32_t *count) {
  char dir[4096];
  const char *base;
  size_t base_length;
  size_t length = strlen(prefix);
  size_t slash = length;
  DIR *stream;
  struct dirent *entry;
  while (slash > 0u && prefix[slash - 1u] != '/') slash--;
  if (slash == 0u || slash >= sizeof dir) return 0;
  memcpy(dir, prefix, slash - 1u);
  dir[slash - 1u] = '\0';
  if (dir[0] == '\0') return 0;
  base = prefix + slash;
  base_length = length - slash;
  stream = opendir(dir);
  if (stream == NULL) return 0;
  *count = 0u;
  while ((entry = readdir(stream)) != NULL) {
    const char *rest;
    char *end = NULL;
    unsigned long value;
    if (strncmp(entry->d_name, base, base_length) != 0) continue;
    if (entry->d_name[base_length] != '.') continue;
    rest = entry->d_name + base_length + 1u;
    if (rest[0] < '0' || rest[0] > '9') continue;
    errno = 0;
    value = strtoul(rest, &end, 10);
    if (errno != 0 || end == rest || strcmp(end, ".rgb565") != 0) continue;
    if (*count >= 16u) {
      (void)closedir(stream);
      return 0;
    }
    ordinals[(*count)++] = (uint32_t)value;
  }
  (void)closedir(stream);
  return 1;
}

/* Strict full-consumption parse of a comma-separated ordinal list (1..16 elements, each 1..1000000).
 * Mirrors the module's grammar so a control that feeds a malformed value is rejected here too. */
static int parse_ordinal_list(const char *text, uint32_t *ordinals, uint32_t *count) {
  const char *cursor = text;
  uint32_t used = 0u;
  for (;;) {
    const char *comma = strchr(cursor, ',');
    size_t length = comma != NULL ? (size_t)(comma - cursor) : strlen(cursor);
    char digits[16];
    char *end = NULL;
    unsigned long value;
    if (length == 0u || length >= sizeof digits || used >= 16u) return 0;
    memcpy(digits, cursor, length);
    digits[length] = '\0';
    if (digits[0] < '0' || digits[0] > '9') return 0;
    errno = 0;
    value = strtoul(digits, &end, 10);
    if (errno != 0 || end == digits || *end != '\0') return 0;
    if (value == 0ul || value > 1000000ul) return 0;
    ordinals[used++] = (uint32_t)value;
    if (comma == NULL) break;
    cursor = comma + 1;
  }
  *count = used;
  return used > 0u;
}

static int boot_export_at_set_matches(const uint32_t *found, uint32_t found_count,
                                      const uint32_t *expected, uint32_t expected_count) {
  uint32_t i;
  if (found_count != expected_count) return 0;
  for (i = 0u; i < found_count; ++i) {
    uint32_t j;
    int hit = 0;
    for (j = 0u; j < expected_count; ++j) {
      if (found[i] == expected[j]) {
        hit = 1;
        break;
      }
    }
    if (hit == 0) return 0;
  }
  return 1;
}

/* --case boot-export-at: set SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT=<prefix>@<ordinals>, run the seven-frame
 * session, and require exactly one <prefix>.<ordinal>.rgb565 per listed ordinal, each with its frame's
 * bytes (ordinal N -> g_boot_expected[N - 1]), no file for any unlisted ordinal, and unchanged
 * delivery. */
static int run_boot_export_at_case(const char *module_path, const char *fault_path,
                                   const char *content_path, const char *export_prefix,
                                   const char *ordinals_text) {
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  size_t content_size = 0u;
  uint32_t expected[16];
  uint32_t expected_count = 0u;
  char file_path[4096];
  char env_value[4096];
  uint32_t found[16];
  uint32_t found_count = 0u;
  uint32_t run;
  uint32_t i;
  int assertions_ran = 0;
  int written;
  uint32_t bits;
  int result = 1;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  if (!parse_ordinal_list(ordinals_text, expected, &expected_count)) goto setup;
  written = snprintf(env_value, sizeof env_value, "%s@%s", export_prefix, ordinals_text);
  if (written < 0 || (size_t)written >= sizeof env_value) goto setup;
  written = snprintf(file_path, sizeof file_path, "%s.%u.rgb565", export_prefix, expected[0]);
  if (written < 0 || (size_t)written >= sizeof file_path) goto setup;
  if (!boot_export_prepare_path(file_path)) goto setup;
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  if (!load_boot_expected(MOCK_INPUT_PASS, BOOT_VARIANT_BASE)) goto setup;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) ||
      api.api_version() != RETRO_API_VERSION) goto setup;
  if (setenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT", env_value, 1) != 0) goto setup;
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) {
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT");
    goto setup;
  }
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT");
  if (!boot_export_at_scan(export_prefix, found, &found_count)) goto evidence;
  if (!boot_export_at_set_matches(found, found_count, expected, expected_count)) goto evidence;
  for (i = 0u; i < expected_count; ++i) {
    written = snprintf(file_path, sizeof file_path, "%s.%u.rgb565", export_prefix, expected[i]);
    if (written < 0 || (size_t)written >= sizeof file_path) goto evidence;
    bits = check_boot_export_frame(file_path, expected[i] - 1u, &assertions_ran);
    if (bits != 0u || assertions_ran == 0) goto evidence;
  }
  printf("ok 1 - libretro.boot-export-at\n");
  result = 0;
  goto cleanup;
evidence:
  fprintf(stderr, "FAIL-REASON: libretro.boot-export-at\n");
  result = 1;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-export-at-setup\n");
  result = 2;
cleanup:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

typedef enum boot_export_at_control {
  BOOT_EXPORT_AT_MISSING = 0,
  BOOT_EXPORT_AT_UNREACHED = 1,
  BOOT_EXPORT_AT_MALFORMED = 2,
  BOOT_EXPORT_AT_REFUSED_RELATIVE = 3,
  BOOT_EXPORT_AT_REFUSED_REPO = 4,
  BOOT_EXPORT_AT_REFUSED_SYMLINK = 5,
  BOOT_EXPORT_AT_SHORT = 6,
  BOOT_EXPORT_AT_FORMAT = 7
} boot_export_at_control;

static int parse_boot_export_at_control(const char *name, boot_export_at_control *out) {
  if (strcmp(name, "missing") == 0) *out = BOOT_EXPORT_AT_MISSING;
  else if (strcmp(name, "unreached") == 0) *out = BOOT_EXPORT_AT_UNREACHED;
  else if (strcmp(name, "malformed") == 0) *out = BOOT_EXPORT_AT_MALFORMED;
  else if (strcmp(name, "refused-relative") == 0) *out = BOOT_EXPORT_AT_REFUSED_RELATIVE;
  else if (strcmp(name, "refused-repo") == 0) *out = BOOT_EXPORT_AT_REFUSED_REPO;
  else if (strcmp(name, "refused-symlink") == 0) *out = BOOT_EXPORT_AT_REFUSED_SYMLINK;
  else if (strcmp(name, "short") == 0) *out = BOOT_EXPORT_AT_SHORT;
  else if (strcmp(name, "format") == 0) *out = BOOT_EXPORT_AT_FORMAT;
  else return 0;
  return 1;
}

/* --case boot-export-at-control: run the same seven-frame session with one deliberately bad request.
 * missing/unreached/malformed require no file (malformed also requires no capture log line); the three
 * refused-* controls require one fixed refusal line, no created file and unchanged delivery; short and
 * format require the size and pixel assertions to fail. A detected control prints
 * FAIL-REASON: libretro.boot-export-at-<control> and exits 1; a missed control prints
 * libretro.boot-export-at-control-missed <control> and exits 2; a setup failure exits 2 with its own
 * setup token. The refused controls only touch task-owned scratch, never the repository. */
static int run_boot_export_at_control(const char *module_path, const char *fault_path,
                                      const char *content_path, const char *export_prefix,
                                      const char *control_name) {
  boot_export_at_control control;
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  struct stat info;
  size_t content_size = 0u;
  char file_path[4096];
  char env_value[4096];
  char relative_prefix[256];
  char relative_target[300];
  const char *env_prefix;
  uint32_t found[16];
  uint32_t found_count = 0u;
  uint32_t run;
  int assertions_ran = 0;
  int written;
  uint32_t bits;
  int result;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  if (!parse_boot_export_at_control(control_name, &control)) {
    fprintf(stderr, "FAIL-REASON: libretro.boot-export-at-control-mode %s\n", control_name);
    return 2;
  }
  written = snprintf(file_path, sizeof file_path, "%s.7.rgb565", export_prefix);
  if (written < 0 || (size_t)written >= sizeof file_path) goto setup;
  env_prefix = export_prefix;
  if (control == BOOT_EXPORT_AT_REFUSED_RELATIVE) {
    /* A relative prefix must be refused before any create. Never prepare its parent: that would make a
     * directory in the working tree. A stale target would mask the refusal, so refuse to run. */
    written = snprintf(relative_prefix, sizeof relative_prefix, "superfriendo-relative-frame-at-%ld/frame",
                       (long)getpid());
    if (written < 0 || (size_t)written >= sizeof relative_prefix) goto setup;
    written = snprintf(relative_target, sizeof relative_target, "%s.7.rgb565", relative_prefix);
    if (written < 0 || (size_t)written >= sizeof relative_target) goto setup;
    if (lstat(relative_target, &info) == 0 || errno != ENOENT) goto setup;
    env_prefix = relative_prefix;
  } else {
    if (!boot_export_prepare_path(file_path)) goto setup;
    if (control == BOOT_EXPORT_AT_REFUSED_REPO) {
      if (!boot_export_prepare_repo_path(file_path)) goto setup;
    } else if (control == BOOT_EXPORT_AT_REFUSED_SYMLINK) {
      if (symlink("/dev/null", file_path) != 0) goto setup;
    }
  }
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  if (!load_boot_expected(MOCK_INPUT_PASS, BOOT_VARIANT_BASE)) goto setup;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) ||
      api.api_version() != RETRO_API_VERSION) goto setup;
  switch (control) {
    case BOOT_EXPORT_AT_MISSING:
      break;
    case BOOT_EXPORT_AT_UNREACHED:
      written = snprintf(env_value, sizeof env_value, "%s@8", env_prefix);
      if (written < 0 || (size_t)written >= sizeof env_value) goto setup;
      if (setenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT", env_value, 1) != 0) goto setup;
      break;
    case BOOT_EXPORT_AT_MALFORMED:
      written = snprintf(env_value, sizeof env_value, "%s@0", env_prefix);
      if (written < 0 || (size_t)written >= sizeof env_value) goto setup;
      if (setenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT", env_value, 1) != 0) goto setup;
      break;
    case BOOT_EXPORT_AT_REFUSED_RELATIVE:
    case BOOT_EXPORT_AT_REFUSED_REPO:
    case BOOT_EXPORT_AT_REFUSED_SYMLINK:
    case BOOT_EXPORT_AT_SHORT:
    case BOOT_EXPORT_AT_FORMAT:
      written = snprintf(env_value, sizeof env_value, "%s@7", env_prefix);
      if (written < 0 || (size_t)written >= sizeof env_value) goto setup;
      if (setenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT", env_value, 1) != 0) goto setup;
      break;
    default:
      goto setup;
  }
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) {
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT");
    goto setup;
  }
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT");
  switch (control) {
    case BOOT_EXPORT_AT_MISSING:
    case BOOT_EXPORT_AT_UNREACHED:
      if (!boot_export_at_scan(export_prefix, found, &found_count)) goto missed;
      if (found_count != 0u) goto missed;
      break;
    case BOOT_EXPORT_AT_MALFORMED:
      if (!boot_export_at_scan(export_prefix, found, &found_count)) goto missed;
      if (found_count != 0u) goto missed;
      if (sram_refusal_log_count("superfriendo:error code=frame-export") != 0) goto missed;
      break;
    case BOOT_EXPORT_AT_REFUSED_RELATIVE:
      if (sram_refusal_log_count("superfriendo:error code=frame-export reason=not-absolute\n") != 1) goto missed;
      if (lstat(relative_target, &info) == 0 || errno != ENOENT) goto missed;
      break;
    case BOOT_EXPORT_AT_REFUSED_REPO:
      if (sram_refusal_log_count("superfriendo:error code=frame-export reason=repo-path\n") != 1) goto missed;
      if (lstat(file_path, &info) == 0 || errno != ENOENT) goto missed;
      break;
    case BOOT_EXPORT_AT_REFUSED_SYMLINK:
      if (sram_refusal_log_count("superfriendo:error code=frame-export reason=target-symlink\n") != 1) goto missed;
      if (lstat(file_path, &info) != 0 || !S_ISLNK(info.st_mode)) goto missed;
      break;
    case BOOT_EXPORT_AT_SHORT:
      if (lstat(file_path, &info) != 0) goto missed;
      if (truncate(file_path, (off_t)(32 + MOCK_RAW_BYTES - 1u)) != 0) goto setup;
      bits = check_boot_export_frame(file_path, BOOT_FRAMES - 1u, &assertions_ran);
      if ((bits & BOOT_EXPORT_CHECK_SIZE) == 0u || (bits & BOOT_EXPORT_CHECK_DELIVERY) != 0u ||
          assertions_ran == 0)
        goto missed;
      break;
    case BOOT_EXPORT_AT_FORMAT:
      if (lstat(file_path, &info) != 0) goto missed;
      if (!boot_export_swap_pixel0(file_path)) goto setup;
      bits = check_boot_export_frame(file_path, BOOT_FRAMES - 1u, &assertions_ran);
      if ((bits & BOOT_EXPORT_CHECK_PIXELS) == 0u || (bits & BOOT_EXPORT_CHECK_DELIVERY) != 0u ||
          assertions_ran == 0)
        goto missed;
      break;
    default:
      goto setup;
  }
  if (g_mock.video_calls != BOOT_FRAMES || g_mock.duplicate_video_calls != 0u) goto missed;
  fprintf(stderr, "FAIL-REASON: libretro.boot-export-at-%s\n", control_name);
  result = 1;
  goto cleanup;
missed:
  fprintf(stderr, "FAIL-REASON: libretro.boot-export-at-control-missed %s\n", control_name);
  result = 2;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-export-at-control-setup %s\n", control_name);
  result = 2;
cleanup:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

/* --case boot-audio-export / boot-audio-export-control: failed-assertion bits returned by
 * check_boot_audio_export. The positive case requires zero; each control requires its own intended bit,
 * so a mutation that fails to set that bit is a missed control rather than a pass. */
enum {
  BOOT_AUDIO_EXPORT_CHECK_PRESENCE = 1u << 0,
  BOOT_AUDIO_EXPORT_CHECK_SHAPE = 1u << 1,
  BOOT_AUDIO_EXPORT_CHECK_SIZE = 1u << 2,
  BOOT_AUDIO_EXPORT_CHECK_BYTES = 1u << 3,
  BOOT_AUDIO_EXPORT_CHECK_TEMP = 1u << 4,
  BOOT_AUDIO_EXPORT_CHECK_DELIVERY = 1u << 5
};

static size_t boot_audio_export_expected_bytes(uint32_t runs) {
  size_t total = 0u;
  uint32_t i;
  for (i = 0u; i < runs && i < BOOT_FRAMES; ++i) total += g_boot_expected[i].audio_bytes;
  return total;
}

/* Validate the bounded raw S16LE sidecar at path: present as a regular 0600 non-symlink file, sized and
 * byte-equal to the concatenation of the first `runs` boot frames' raw audio, no <path>.tmp.<pid> left
 * behind, and seven audio callbacks delivered. A short file reports SIZE but still compares its valid
 * prefix, so a truncation control fails for the size reason alone. */
static uint32_t check_boot_audio_export(const char *path, uint32_t runs, int *assertions_ran) {
  uint32_t bits = 0u;
  struct stat info;
  size_t expected = boot_audio_export_expected_bytes(runs);
  uint8_t buffer[MOCK_AUDIO_MAX_FRAMES * 4u];
  char temp_path[4096];
  FILE *file = NULL;
  uint32_t i;
  int written;
  *assertions_ran = 1;
  if (lstat(path, &info) != 0) {
    bits |= BOOT_AUDIO_EXPORT_CHECK_PRESENCE;
    goto delivery;
  }
  if (!S_ISREG(info.st_mode) || S_ISLNK(info.st_mode) || info.st_uid != getuid() ||
      info.st_nlink != 1 || (info.st_mode & (mode_t)0777) != (mode_t)0600)
    bits |= BOOT_AUDIO_EXPORT_CHECK_SHAPE;
  if (info.st_size < 0 || (size_t)info.st_size != expected) bits |= BOOT_AUDIO_EXPORT_CHECK_SIZE;
  file = fopen(path, "rb");
  if (file == NULL) {
    bits |= BOOT_AUDIO_EXPORT_CHECK_SIZE;
    goto delivery;
  }
  {
    size_t compare = expected;
    size_t at = 0u;
    if (info.st_size >= 0 && (size_t)info.st_size < compare) compare = (size_t)info.st_size;
    if (fread(buffer, 1u, compare, file) != compare) bits |= BOOT_AUDIO_EXPORT_CHECK_SIZE;
    for (i = 0u; i < runs && i < BOOT_FRAMES; ++i) {
      size_t span = g_boot_expected[i].audio_bytes;
      size_t take = span;
      if (at >= compare) break;
      if (span > compare - at) take = compare - at;
      if (memcmp(&buffer[at], g_boot_expected[i].audio, take) != 0)
        bits |= BOOT_AUDIO_EXPORT_CHECK_BYTES;
      at += take;
      if (take != span) break;
    }
  }
  if (fclose(file) != 0) bits |= BOOT_AUDIO_EXPORT_CHECK_SIZE;
  written = snprintf(temp_path, sizeof temp_path, "%s.tmp.%ld", path, (long)getpid());
  if (written < 0 || (size_t)written >= sizeof temp_path) bits |= BOOT_AUDIO_EXPORT_CHECK_TEMP;
  else if (lstat(temp_path, &info) == 0) bits |= BOOT_AUDIO_EXPORT_CHECK_TEMP;
delivery:
  if (g_boot.audio_batch_calls != BOOT_FRAMES || g_boot.callback_errors != 0u)
    bits |= BOOT_AUDIO_EXPORT_CHECK_DELIVERY;
  return bits;
}

/* --case boot-audio-export: set SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE=<path> and
 * SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS=7, run the seven-frame boot session, unload to finalise, and require one
 * bounded raw S16LE stereo file equal to the concatenation of the seven frames' raw audio, no leftover
 * temp file, one cap line, and unchanged delivery. */
static int run_boot_audio_export_case(const char *module_path, const char *fault_path,
                                      const char *content_path, const char *audio_path) {
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  size_t content_size = 0u;
  uint32_t run;
  int assertions_ran = 0;
  uint32_t bits;
  int result = 1;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  if (!boot_export_prepare_path(audio_path)) goto setup;
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  if (!load_boot_expected(MOCK_INPUT_PASS, BOOT_VARIANT_BASE)) goto setup;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) ||
      api.api_version() != RETRO_API_VERSION) goto setup;
  if (setenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE", audio_path, 1) != 0 ||
      setenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS", "7", 1) != 0) goto setup;
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) {
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
    goto setup;
  }
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
  api.unload_game();
  bits = check_boot_audio_export(audio_path, BOOT_FRAMES, &assertions_ran);
  if (bits != 0u || assertions_ran == 0) goto evidence;
  if (!check_boot_audio(BOOT_SIGNAL_NONE, BOOT_VARIANT_BASE, BOOT_LIVE_NONE)) goto evidence;
  if (sram_refusal_log_count("superfriendo:audio-export capped runs=7\n") != 1) goto evidence;
  if (sram_refusal_log_count("superfriendo:error code=audio-export") != 0) goto evidence;
  printf("ok 1 - libretro.boot-audio-export\n");
  result = 0;
  goto cleanup;
evidence:
  fprintf(stderr, "FAIL-REASON: libretro.boot-audio-export\n");
  result = 1;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-audio-export-setup\n");
  result = 2;
cleanup:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

/* Strict full-consumption decimal parse: digits only, no sign, no trailing garbage, bounded by
 * [minimum, maximum]. Mirrors the module's audio-run grammar so a malformed control is rejected here. */
static int parse_decimal_u32(const char *text, unsigned long minimum, unsigned long maximum, uint32_t *out) {
  char *end = NULL;
  unsigned long value;
  if (text == NULL || text[0] < '0' || text[0] > '9') return 0;
  errno = 0;
  value = strtoul(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0') return 0;
  if (value < minimum || value > maximum) return 0;
  *out = (uint32_t)value;
  return 1;
}

/* Validate the audio-isolation export at path: a regular 0600 non-symlink file owned by this process with
 * one link, sized exactly EXPECTED_SAMPLES*4 bytes, no <path>.tmp.<pid> remnant, the module offered exactly
 * EXPECTED_SAMPLES stereo frames, and zero callback errors or log overflow. A wrong size reports SIZE; the
 * delivery bit is set for any counter mismatch. */
static uint32_t check_audio_isolation_export(const char *path, uint32_t expected_samples, int *assertions_ran) {
  uint32_t bits = 0u;
  struct stat info;
  size_t expected = (size_t)expected_samples * 4u;
  char temp_path[4096];
  int written;
  *assertions_ran = 1;
  if (lstat(path, &info) != 0) {
    bits |= BOOT_AUDIO_EXPORT_CHECK_PRESENCE;
  } else {
    if (!S_ISREG(info.st_mode) || S_ISLNK(info.st_mode) || info.st_uid != getuid() ||
        info.st_nlink != 1 || (info.st_mode & (mode_t)0777) != (mode_t)0600)
      bits |= BOOT_AUDIO_EXPORT_CHECK_SHAPE;
    if (info.st_size < 0 || (size_t)info.st_size != expected) bits |= BOOT_AUDIO_EXPORT_CHECK_SIZE;
  }
  written = snprintf(temp_path, sizeof temp_path, "%s.tmp.%ld", path, (long)getpid());
  if (written < 0 || (size_t)written >= sizeof temp_path) bits |= BOOT_AUDIO_EXPORT_CHECK_TEMP;
  else if (lstat(temp_path, &info) == 0) bits |= BOOT_AUDIO_EXPORT_CHECK_TEMP;
  if (g_boot.audio_offered_frames != (uint64_t)expected_samples || g_boot.callback_errors != 0u ||
      g_mock.callback_errors != 0u || g_mock.log_overflow != 0u)
    bits |= BOOT_AUDIO_EXPORT_CHECK_DELIVERY;
  return bits;
}

/* --case audio-isolation MODULE FAULT_MODULE CONTENT AUDIO_PATH RUNS EXPECTED_SAMPLES: the parameterized
 * 32 kHz isolation case (AUD-04). It sets SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE/_RUNS, runs exactly RUNS
 * retro_run calls with input mask 0 through a no-capture video callback, and asserts the raw S16LE export's
 * shape, exact size, delivery and descriptor without loading any boot expectation, so the dense 241-run
 * isolation and the 7-run boot validity call share one code path.
 *
 * Frame-boundary model: whole retro_run calls stop at 98,801 + k*357,368 clocks, so 240 calls yield 127,405
 * samples (385 short of the runner's locked 127,790-sample prefix). The dense isolation therefore passes 241
 * runs (85,867,121 clocks -> 127,937 samples, 511,748 bytes) and the evidence plan compares the runner's
 * 511,160-byte prefix. The runner itself stays N=240 / 127,790. */
static int run_audio_isolation_case(const char *module_path, const char *fault_path,
                                    const char *content_path, const char *audio_path,
                                    const char *runs_text, const char *samples_text) {
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  struct retro_system_av_info av = {0};
  size_t content_size = 0u;
  uint32_t runs = 0u;
  uint32_t expected_samples = 0u;
  uint32_t run;
  uint32_t bits;
  char line[96];
  int assertions_ran = 0;
  int written;
  int result = 1;
  g_case_mode = 1u;
  if (!parse_decimal_u32(runs_text, 1ul, 600ul, &runs) ||
      !parse_decimal_u32(samples_text, 1ul, (unsigned long)BOOT_AUDIO_MAX_FRAMES, &expected_samples))
    goto setup;
  reset_mock_state(0u);
  reset_boot_capture();
  if (!boot_export_prepare_path(audio_path)) goto setup;
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) ||
      api.api_version() != RETRO_API_VERSION) goto setup;
  if (setenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE", audio_path, 1) != 0 ||
      setenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS", runs_text, 1) != 0) goto setup;
  if (!boot_begin_session(&api, &game, 0u)) {
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
    goto setup;
  }
  api.set_video_refresh(mock_isolation_video);
  for (run = 0u; run < runs; ++run) run_mock(&api);
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
  api.unload_game();
  bits = check_audio_isolation_export(audio_path, expected_samples, &assertions_ran);
  if (bits != 0u || assertions_ran == 0) goto evidence;
  api.get_system_av_info(&av);
  if (av.timing.sample_rate != (double)SUPERFRIENDO_S0_AUDIO_RATE_HZ) goto evidence;
  written = snprintf(line, sizeof line, "superfriendo:audio-export capped runs=%" PRIu32 "\n", runs);
  if (written < 0 || (size_t)written >= sizeof line || sram_refusal_log_count(line) != 1) goto evidence;
  if (sram_refusal_log_count("superfriendo:error code=audio-export") != 0) goto evidence;
  written = snprintf(line, sizeof line, "superfriendo:audio run=1 format=1 channels=2 rate=%u ",
                     SUPERFRIENDO_S0_AUDIO_RATE_HZ);
  if (written < 0 || (size_t)written >= sizeof line || strstr(g_mock.logs, line) == NULL) goto evidence;
  written = snprintf(line, sizeof line, "superfriendo:audio run=%" PRIu32 " format=1 channels=2 rate=%u ",
                     runs, SUPERFRIENDO_S0_AUDIO_RATE_HZ);
  if (written < 0 || (size_t)written >= sizeof line || strstr(g_mock.logs, line) == NULL) goto evidence;
  printf("ok 1 - libretro.audio-isolation\n");
  result = 0;
  goto cleanup;
evidence:
  fprintf(stderr, "FAIL-REASON: libretro.audio-isolation\n");
  result = 1;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.audio-isolation-setup\n");
  result = 2;
cleanup:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

typedef enum boot_audio_export_control {
  BOOT_AUDIO_EXPORT_MISSING = 0,
  BOOT_AUDIO_EXPORT_SHORT = 1,
  BOOT_AUDIO_EXPORT_FORMAT = 2,
  BOOT_AUDIO_EXPORT_REFUSED = 3,
  BOOT_AUDIO_EXPORT_CAP = 4,
  BOOT_AUDIO_EXPORT_REJECT = 5
} boot_audio_export_control;

static int parse_boot_audio_export_control(const char *name, boot_audio_export_control *out) {
  if (strcmp(name, "missing") == 0) *out = BOOT_AUDIO_EXPORT_MISSING;
  else if (strcmp(name, "short") == 0) *out = BOOT_AUDIO_EXPORT_SHORT;
  else if (strcmp(name, "format") == 0) *out = BOOT_AUDIO_EXPORT_FORMAT;
  else if (strcmp(name, "refused") == 0) *out = BOOT_AUDIO_EXPORT_REFUSED;
  else if (strcmp(name, "cap") == 0) *out = BOOT_AUDIO_EXPORT_CAP;
  else if (strcmp(name, "reject") == 0) *out = BOOT_AUDIO_EXPORT_REJECT;
  else return 0;
  return 1;
}

/* Derive the refused control's repo target: <audio_path parent>/repo/audio.s16le. */
static int boot_audio_export_repo_target(const char *audio_path, char *out, size_t capacity) {
  char parent[4096];
  size_t length = strlen(audio_path);
  size_t slash = length;
  int written;
  while (slash > 0u && audio_path[slash - 1u] != '/') slash--;
  if (slash == 0u || slash > sizeof parent - 1u) return 0;
  memcpy(parent, audio_path, slash - 1u);
  parent[slash - 1u] = '\0';
  if (parent[0] == '\0') return 0;
  written = snprintf(out, capacity, "%s/repo/audio.s16le", parent);
  return written >= 0 && (size_t)written < capacity;
}

/* Flip the first payload byte. The boot audio stream is all zero, so a two-byte swap would be a no-op;
 * a single nonzero byte is a byte-format defect the byte-equality assertion must catch. */
static int boot_audio_export_perturb_first_byte(const char *path) {
  uint8_t byte;
  FILE *file = fopen(path, "r+b");
  if (file == NULL) return 0;
  if (fseek(file, 0L, SEEK_SET) != 0 || fread(&byte, 1u, 1u, file) != 1u ||
      fseek(file, 0L, SEEK_SET) != 0) {
    (void)fclose(file);
    return 0;
  }
  byte ^= 0x01u;
  if (fwrite(&byte, 1u, 1u, file) != 1u) {
    (void)fclose(file);
    return 0;
  }
  return fclose(file) == 0;
}

/* --case boot-audio-export-control: run the same seven-frame session with one deliberately bad request or
 * mutation. missing leaves the variables unset (no file, no audio-export log line); short truncates the
 * finalised file by four bytes; format flips one payload byte; refused targets a task-scratch .git parent;
 * cap sets RUNS=2 and requires exactly the first two runs' bytes and one cap line; reject installs a
 * rejecting audio batch and requires the raw bytes despite zero acceptance. A detected control prints
 * FAIL-REASON: libretro.boot-audio-export-<control> and exits 1; a missed control prints
 * libretro.boot-audio-export-control-missed <control> and exits 2; a setup failure exits 2 with its own
 * setup token. Only task-owned scratch is touched, never the repository. */
static int run_boot_audio_export_control(const char *module_path, const char *fault_path,
                                         const char *content_path, const char *audio_path,
                                         const char *control_name) {
  boot_audio_export_control control;
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  struct stat info;
  size_t content_size = 0u;
  char repo_path[4096];
  const char *target = audio_path;
  const char *runs_value = "7";
  uint32_t expected_runs = BOOT_FRAMES;
  uint32_t run;
  uint32_t bits = 0u;
  int assertions_ran = 0;
  int result;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  if (!parse_boot_audio_export_control(control_name, &control)) {
    fprintf(stderr, "FAIL-REASON: libretro.boot-audio-export-control-mode %s\n", control_name);
    return 2;
  }
  if (!boot_export_prepare_path(audio_path)) goto setup;
  if (control == BOOT_AUDIO_EXPORT_REFUSED) {
    if (!boot_audio_export_repo_target(audio_path, repo_path, sizeof repo_path)) goto setup;
    if (!boot_export_prepare_repo_path(repo_path)) goto setup;
    if (unlink(repo_path) != 0 && errno != ENOENT) goto setup;
    target = repo_path;
  } else if (control == BOOT_AUDIO_EXPORT_CAP) {
    runs_value = "2";
    expected_runs = 2u;
  }
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  if (!load_boot_expected(MOCK_INPUT_PASS, BOOT_VARIANT_BASE)) goto setup;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) ||
      api.api_version() != RETRO_API_VERSION) goto setup;
  if (control != BOOT_AUDIO_EXPORT_MISSING) {
    if (setenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE", target, 1) != 0 ||
        setenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS", runs_value, 1) != 0) goto setup;
  }
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) {
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
    (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
    goto setup;
  }
  if (control == BOOT_AUDIO_EXPORT_REJECT) api.set_audio_sample_batch(mock_boot_audio_reject);
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
  api.unload_game();
  switch (control) {
    case BOOT_AUDIO_EXPORT_MISSING:
      if (lstat(audio_path, &info) == 0 || errno != ENOENT) goto missed;
      if (sram_refusal_log_count("superfriendo:error code=audio-export") != 0) goto missed;
      if (sram_refusal_log_count("superfriendo:audio-export") != 0) goto missed;
      if (!check_boot_audio(BOOT_SIGNAL_NONE, BOOT_VARIANT_BASE, BOOT_LIVE_NONE)) goto missed;
      break;
    case BOOT_AUDIO_EXPORT_SHORT:
      if (lstat(audio_path, &info) != 0) goto missed;
      {
        size_t expected = boot_audio_export_expected_bytes(BOOT_FRAMES);
        if (expected < 4u || truncate(audio_path, (off_t)(expected - 4u)) != 0) goto setup;
      }
      bits = check_boot_audio_export(audio_path, BOOT_FRAMES, &assertions_ran);
      if ((bits & BOOT_AUDIO_EXPORT_CHECK_SIZE) == 0u ||
          (bits & BOOT_AUDIO_EXPORT_CHECK_DELIVERY) != 0u || assertions_ran == 0)
        goto missed;
      if (!check_boot_audio(BOOT_SIGNAL_NONE, BOOT_VARIANT_BASE, BOOT_LIVE_NONE)) goto missed;
      break;
    case BOOT_AUDIO_EXPORT_FORMAT:
      if (lstat(audio_path, &info) != 0) goto missed;
      if (!boot_audio_export_perturb_first_byte(audio_path)) goto setup;
      bits = check_boot_audio_export(audio_path, BOOT_FRAMES, &assertions_ran);
      if ((bits & BOOT_AUDIO_EXPORT_CHECK_BYTES) == 0u ||
          (bits & BOOT_AUDIO_EXPORT_CHECK_DELIVERY) != 0u || assertions_ran == 0)
        goto missed;
      if (!check_boot_audio(BOOT_SIGNAL_NONE, BOOT_VARIANT_BASE, BOOT_LIVE_NONE)) goto missed;
      break;
    case BOOT_AUDIO_EXPORT_REFUSED:
      if (sram_refusal_log_count("superfriendo:error code=audio-export reason=repo-path\n") != 1) goto missed;
      if (lstat(repo_path, &info) == 0 || errno != ENOENT) goto missed;
      if (!check_boot_audio(BOOT_SIGNAL_NONE, BOOT_VARIANT_BASE, BOOT_LIVE_NONE)) goto missed;
      break;
    case BOOT_AUDIO_EXPORT_CAP:
      if (lstat(audio_path, &info) != 0) goto missed;
      bits = check_boot_audio_export(audio_path, expected_runs, &assertions_ran);
      if (bits != 0u || assertions_ran == 0) goto missed;
      if (sram_refusal_log_count("superfriendo:audio-export capped runs=2\n") != 1) goto missed;
      if (!check_boot_audio(BOOT_SIGNAL_NONE, BOOT_VARIANT_BASE, BOOT_LIVE_NONE)) goto missed;
      break;
    case BOOT_AUDIO_EXPORT_REJECT:
      bits = check_boot_audio_export(audio_path, BOOT_FRAMES, &assertions_ran);
      if (bits != 0u || assertions_ran == 0) goto missed;
      if (g_boot.audio_accepted_frames != 0u || g_boot.audio_batch_calls != BOOT_FRAMES) goto missed;
      break;
    default:
      goto setup;
  }
  fprintf(stderr, "FAIL-REASON: libretro.boot-audio-export-%s\n", control_name);
  result = 1;
  goto cleanup;
missed:
  fprintf(stderr, "FAIL-REASON: libretro.boot-audio-export-control-missed %s\n", control_name);
  result = 2;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-audio-export-control-setup %s\n", control_name);
  result = 2;
cleanup:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

/* --case boot-control: run the positive machinery with one deliberate mutation. A detected mutation prints
 * its own FAIL-REASON: libretro.boot-<signal> and exits 1; a missed mutation prints
 * FAIL-REASON: libretro.boot-control-missed SIGNAL and exits 2. A setup failure reports the guest signal but
 * must not satisfy a control: detection also requires that at least one check actually ran. */
static void boot_close_modules(void *module, void *fault_module) {
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
}

/* Open a live/static-control session: read the content, build the direct-core expectation for the 121-frame
 * variant, load the exact module and fault module, and run the positive session to completion. The caller
 * then evaluates the checks against g_mock/g_boot and finally calls boot_close_modules. Returns 1 on a
 * completed session, 0 on any setup failure. */
static int boot_live_open(const char *module_path, const char *fault_path, const char *content_path,
                          boot_variant variant, mock_api *api, struct retro_game_info *game,
                          void **module_out, void **fault_module_out) {
  size_t content_size = 0u;
  void *module = NULL;
  void *fault_module = NULL;
  uint32_t run;
  uint32_t frames = boot_variant_frames(variant);
  *module_out = NULL;
  *fault_module_out = NULL;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto fail;
  g_content_size = content_size;
  if (!load_boot_expected(MOCK_INPUT_PASS, variant)) goto fail;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, api) ||
      api->api_version() != RETRO_API_VERSION) goto fail;
  if (!boot_begin_session(api, game, MOCK_INPUT_PASS)) goto fail;
  for (run = 0u; run < frames; ++run) run_mock(api);
  *module_out = module;
  *fault_module_out = fault_module;
  return 1;
fail:
  boot_close_modules(module, fault_module);
  return 0;
}

/* --case boot-live-control: the static/muted control ROM runs the same 121-frame session through the exact
 * module. It must reproduce the direct-core report/progress/input/audio-count and whole last frame, deliver
 * silence, and show no colour step or motion: the static 16x16 OBJ pixel at (8,72) is unchanged across the
 * f16/f17 and f119/f120 pairs. `inverted` flips one equality so the case must fail; --case
 * boot-live-control-control proves the control is not vacuous. */
static int run_boot_live_control_case(const char *module_path, const char *fault_path,
                                      const char *content_path, int inverted) {
  mock_api api;
  struct retro_game_info game = {0};
  void *module = NULL;
  void *fault_module = NULL;
  uint32_t at = 72u * MOCK_WIDTH + 8u; /* inside the static OBJ at x 0, lines 64..79 */
  uint32_t c16, c17, c119, c120;
  int ok = 0;
  if (!boot_live_open(module_path, fault_path, content_path, BOOT_VARIANT_LIVE_CONTROL, &api, &game,
                      &module, &fault_module))
    return 2;
  if (check_boot_guest(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE_CONTROL) &&
      check_boot_status(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE_CONTROL) &&
      check_boot_video(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE_CONTROL, BOOT_LIVE_NONE) &&
      check_boot_input(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE_CONTROL) &&
      check_boot_audio(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE_CONTROL, BOOT_LIVE_NONE)) {
    c16 = g_boot.xrgb[16u][at];
    c17 = g_boot.xrgb[17u][at];
    c119 = g_boot.xrgb[119u][at];
    c120 = g_boot.xrgb[120u][at];
    if (inverted)
      ok = c16 != c17; /* one equality inverted: the static pixel does not step, so this must fail */
    else
      ok = c16 == c17 && c119 == c120 && c16 == to_xrgb(UINT16_C(0x7c1f));
  }
  boot_close_modules(module, fault_module);
  if (ok) {
    printf("ok 1 - libretro.boot-live-control\n");
    return 0;
  }
  printf("not ok 1 - libretro.boot-live-control\n");
  fprintf(stderr, "FAIL-REASON: libretro.boot-live-control\n");
  return 1;
}

/* --case boot-control live-colour|live-motion|live-tone: run the positive live ROM, confirm every live
 * signal holds, then flip exactly one live expectation. The case must fail for its own named reason; a
 * mutation that is not detected prints boot-control-missed and exits 2. */
static int run_boot_live_mutation_control(const char *module_path, const char *fault_path,
                                          const char *content_path, const char *name,
                                          boot_live_mutation live) {
  mock_api api;
  struct retro_game_info game = {0};
  void *module = NULL;
  void *fault_module = NULL;
  int detected = 0;
  if (!boot_live_open(module_path, fault_path, content_path, BOOT_VARIANT_LIVE, &api, &game,
                      &module, &fault_module))
    return 2;
  if (check_boot_guest(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE) &&
      check_boot_status(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE) &&
      check_boot_video(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE, BOOT_LIVE_NONE) &&
      check_boot_input(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE) &&
      check_boot_audio(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE, BOOT_LIVE_NONE)) {
    if (live == BOOT_LIVE_TONE)
      detected = !check_boot_audio(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE, BOOT_LIVE_TONE);
    else
      detected = !check_boot_video(BOOT_SIGNAL_NONE, BOOT_VARIANT_LIVE, live);
  }
  boot_close_modules(module, fault_module);
  if (detected) {
    printf("not ok 1 - libretro.boot-%s\n", name);
    fprintf(stderr, "FAIL-REASON: libretro.boot-%s\n", name);
    return 1;
  }
  fprintf(stderr, "FAIL-REASON: libretro.boot-control-missed %s\n", name);
  return 2;
}

static int run_boot_control(const char *module_path, const char *fault_path,
                            const char *content_path, const char *signal_name) {
  boot_signal mutation;
  boot_signal failed = BOOT_SIGNAL_NONE;
  int checks_ran = 0;
  if (strcmp(signal_name, "live-colour") == 0)
    return run_boot_live_mutation_control(module_path, fault_path, content_path, signal_name,
                                          BOOT_LIVE_COLOUR);
  if (strcmp(signal_name, "live-motion") == 0)
    return run_boot_live_mutation_control(module_path, fault_path, content_path, signal_name,
                                          BOOT_LIVE_MOTION);
  if (strcmp(signal_name, "live-tone") == 0)
    return run_boot_live_mutation_control(module_path, fault_path, content_path, signal_name,
                                          BOOT_LIVE_TONE);
  if (strcmp(signal_name, "guest") == 0) mutation = BOOT_SIGNAL_GUEST;
  else if (strcmp(signal_name, "status") == 0) mutation = BOOT_SIGNAL_STATUS;
  else if (strcmp(signal_name, "video") == 0) mutation = BOOT_SIGNAL_VIDEO;
  else if (strcmp(signal_name, "input") == 0) mutation = BOOT_SIGNAL_INPUT;
  else if (strcmp(signal_name, "audio") == 0) mutation = BOOT_SIGNAL_AUDIO;
  else if (strcmp(signal_name, "refused-load") == 0) mutation = BOOT_SIGNAL_REFUSED_LOAD;
  else if (strcmp(signal_name, "refused-load-session") == 0)
    mutation = BOOT_SIGNAL_REFUSED_LOAD_SESSION;
  else {
    fprintf(stderr, "FAIL-REASON: libretro.boot-control-mode\n");
    return 2;
  }
  (void)run_boot_case_impl(module_path, fault_path, content_path, BOOT_VARIANT_BASE, mutation, &failed,
                           &checks_ran);
  if (checks_ran != 0 && failed == mutation) return 1;
  fprintf(stderr, "FAIL-REASON: libretro.boot-control-missed %s\n", signal_name);
  return 2;
}

static void synthetic_reset(void) {
  g_synthetic_audio_expected_frames = 0u;
  g_synthetic_audio_retired_frames = 0u;
  g_synthetic_audio_offered_frames = 0u;
  g_synthetic_audio_accepted_frames = 0u;
  g_synthetic_audio_calls = 0u;
  g_synthetic_audio_errors = 0u;
  g_synthetic_audio_accept_script_length = 0u;
  g_synthetic_audio_accept_script_position = 0u;
  g_synthetic_audio_overaccept = 0u;
}

static int16_t synthetic_sample(size_t frame, uint32_t channel) {
  if (frame == 0u) return channel == 0u ? INT16_MIN : INT16_MAX;
  if (frame == 1u) return channel == 0u ? INT16_MAX : INT16_MIN;
  if (frame == 2u) return channel == 0u ? (int16_t)-1 : (int16_t)1;
  return channel == 0u ? (int16_t)((int32_t)(frame % 30001u) - 15000) :
                         (int16_t)(15000 - (int32_t)(frame % 30001u));
}

static int synthetic_append(size_t frames) {
  size_t frame;
  size_t begin = g_synthetic_audio_expected_frames;
  if (frames > MOCK_AUDIO_MAX_FRAMES || begin > MOCK_SYNTH_AUDIO_FRAMES - frames) return 0;
  for (frame = 0u; frame < frames; ++frame) {
    size_t at = begin + frame;
    int16_t left = synthetic_sample(at, 0u);
    int16_t right = synthetic_sample(at, 1u);
    uint16_t left_bits = (uint16_t)left;
    uint16_t right_bits = (uint16_t)right;
    g_synthetic_audio_expected[at * 2u] = left;
    g_synthetic_audio_expected[at * 2u + 1u] = right;
    g_synthetic_audio_bytes[frame * 4u] = (uint8_t)(left_bits & UINT16_C(0xff));
    g_synthetic_audio_bytes[frame * 4u + 1u] = (uint8_t)(left_bits >> 8u);
    g_synthetic_audio_bytes[frame * 4u + 2u] = (uint8_t)(right_bits & UINT16_C(0xff));
    g_synthetic_audio_bytes[frame * 4u + 3u] = (uint8_t)(right_bits >> 8u);
  }
  g_synthetic_audio_expected_frames += frames;
  return 1;
}

static size_t mock_synthetic_audio_batch(const int16_t *data, size_t frames) {
  size_t i;
  size_t accepted;
  if ((frames != 0u && data == NULL) || g_synthetic_audio_retired_frames > g_synthetic_audio_expected_frames ||
      frames > g_synthetic_audio_expected_frames - g_synthetic_audio_retired_frames) {
    g_synthetic_audio_errors++;
    return 0u;
  }
  for (i = 0u; i < frames; ++i) {
    size_t expected_at = (g_synthetic_audio_retired_frames + i) * 2u;
    if (data[i * 2u] != g_synthetic_audio_expected[expected_at] ||
        data[i * 2u + 1u] != g_synthetic_audio_expected[expected_at + 1u]) {
      g_synthetic_audio_errors++;
      break;
    }
  }
  g_synthetic_audio_calls++;
  g_synthetic_audio_offered_frames += (uint64_t)frames;
  if (g_synthetic_audio_overaccept != 0u) return frames + 1u;
  if (g_synthetic_audio_accept_script_position < g_synthetic_audio_accept_script_length) {
    accepted = g_synthetic_audio_accept_script[g_synthetic_audio_accept_script_position++];
  } else {
    accepted = frames;
  }
  if (accepted > frames) return accepted;
  g_synthetic_audio_retired_frames += accepted;
  g_synthetic_audio_accepted_frames += (uint64_t)accepted;
  return accepted;
}

static superfriendo_audio_desc synthetic_audio_desc(uint32_t samples) {
  superfriendo_audio_desc desc = {0};
  desc.rate = SUPERFRIENDO_S0_AUDIO_RATE_HZ;
  desc.channels = 2u;
  desc.format = SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO;
  desc.samples = samples;
  return desc;
}

static void synthetic_video_fill_sentinel(void) {
  uint32_t i;
  for (i = 0u; i < MOCK_PIXELS; ++i) g_synthetic_video_xrgb[i] = UINT32_C(0xdeadbeef);
}

static int synthetic_video_is_sentinel(void) {
  uint32_t i;
  for (i = 0u; i < MOCK_PIXELS; ++i) {
    if (g_synthetic_video_xrgb[i] != UINT32_C(0xdeadbeef)) return 0;
  }
  return 1;
}

static int synthetic_video_vectors(mock_output_api *api) {
  superfriendo_video_desc desc = {0};
  uint32_t result;
  desc.width = MOCK_WIDTH;
  desc.height = MOCK_HEIGHT;
  desc.format = SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE;
  desc.stride = MOCK_RAW_STRIDE;
  memset(g_synthetic_video_raw, 0, sizeof g_synthetic_video_raw);
  memset(g_synthetic_video_xrgb, 0xa5, sizeof g_synthetic_video_xrgb);
  g_synthetic_video_raw[0] = 0x1fu;
  g_synthetic_video_raw[2] = 0xe0u;
  g_synthetic_video_raw[3] = 0x03u;
  g_synthetic_video_raw[4] = 0x00u;
  g_synthetic_video_raw[5] = 0x7cu;
  g_synthetic_video_raw[6] = 0x91u;
  g_synthetic_video_raw[7] = 0x2au;
  result = api->convert_video(&desc, g_synthetic_video_raw, MOCK_RAW_BYTES,
                              g_synthetic_video_xrgb, MOCK_PIXELS);
  if (result != 0u || g_synthetic_video_xrgb[0] != UINT32_C(0x00ff0000) ||
      g_synthetic_video_xrgb[1] != UINT32_C(0x0000ff00) ||
      g_synthetic_video_xrgb[2] != UINT32_C(0x000000ff) ||
      g_synthetic_video_xrgb[3] != UINT32_C(0x008ca552)) return 0;
  synthetic_video_fill_sentinel();
  desc.stride -= 2u;
  if (api->convert_video(&desc, g_synthetic_video_raw, MOCK_RAW_BYTES,
                         g_synthetic_video_xrgb, MOCK_PIXELS) != 1u || !synthetic_video_is_sentinel()) return 0;
  desc.stride = MOCK_RAW_STRIDE;
  desc.format = 99u;
  synthetic_video_fill_sentinel();
  if (api->convert_video(&desc, g_synthetic_video_raw, MOCK_RAW_BYTES,
                         g_synthetic_video_xrgb, MOCK_PIXELS) != 1u || !synthetic_video_is_sentinel()) return 0;
  desc.format = SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE;
  synthetic_video_fill_sentinel();
  if (api->convert_video(&desc, g_synthetic_video_raw, MOCK_RAW_BYTES - 1u,
                         g_synthetic_video_xrgb, MOCK_PIXELS) != 2u || !synthetic_video_is_sentinel()) return 0;
  synthetic_video_fill_sentinel();
  if (api->convert_video(&desc, g_synthetic_video_raw, MOCK_RAW_BYTES,
                         g_synthetic_video_xrgb, MOCK_PIXELS - 1u) != 3u || !synthetic_video_is_sentinel()) return 0;
  g_synthetic_video_raw[8] = 0u;
  g_synthetic_video_raw[9] = 0x80u;
  synthetic_video_fill_sentinel();
  if (api->convert_video(&desc, g_synthetic_video_raw, MOCK_RAW_BYTES,
                         g_synthetic_video_xrgb, MOCK_PIXELS) != 4u || !synthetic_video_is_sentinel()) return 0;
  return 1;
}

static void synthetic_accept_script(const size_t *accepted, uint32_t count) {
  uint32_t i;
  g_synthetic_audio_accept_script_length = count;
  g_synthetic_audio_accept_script_position = 0u;
  for (i = 0u; i < count; ++i) g_synthetic_audio_accept_script[i] = accepted[i];
}

static int synthetic_submit(mock_output_api *output, uint32_t frames) {
  superfriendo_audio_desc desc = synthetic_audio_desc(frames);
  if (!synthetic_append(frames)) return 0;
  return output->submit_audio(&desc, g_synthetic_audio_bytes, frames * 4u) != 0u;
}

static int synthetic_audio_variable_chunks(mock_output_api *output, mock_api *api) {
  static const size_t accepted[] = {1u, 0u, 2u, 1u, 3u};
  const uint32_t chunks[] = {3u, 2u, 0u, 2u, 0u};
  uint32_t head = 0u;
  uint32_t pending = 0u;
  uint32_t failed = 0u;
  uint32_t i;
  synthetic_reset();
  output->reset_audio();
  api->set_audio_sample_batch(mock_synthetic_audio_batch);
  synthetic_accept_script(accepted, (uint32_t)(sizeof accepted / sizeof accepted[0]));
  for (i = 0u; i < sizeof chunks / sizeof chunks[0]; ++i) {
    if (!synthetic_submit(output, chunks[i])) return 0;
  }
  output->get_audio_state(&head, &pending, &failed);
  g_variable_audio_offered_frames = g_synthetic_audio_offered_frames;
  g_variable_audio_accepted_frames = g_synthetic_audio_accepted_frames;
  g_variable_audio_calls = g_synthetic_audio_calls;
  return g_synthetic_audio_errors == 0u && g_synthetic_audio_calls == 5u &&
         g_synthetic_audio_offered_frames == 18u && g_synthetic_audio_accepted_frames == 7u &&
         g_synthetic_audio_retired_frames == 7u && pending == 0u && failed == 0u && head == 7u;
}

static int synthetic_audio_wrap_and_exhaustion(mock_output_api *output, mock_api *api) {
  static const size_t accepted[] = {8192u, 8188u, 4u, 10u};
  static const size_t none[] = {0u, 0u};
  uint32_t head = 0u;
  uint32_t pending = 0u;
  uint32_t failed = 0u;
  uint32_t capacity = output->audio_capacity();
  synthetic_reset();
  output->reset_audio();
  api->set_audio_sample_batch(mock_synthetic_audio_batch);
  synthetic_accept_script(accepted, (uint32_t)(sizeof accepted / sizeof accepted[0]));
  if (!synthetic_submit(output, 8192u) || !synthetic_submit(output, 8192u) ||
      !synthetic_submit(output, 10u) || !synthetic_submit(output, 0u)) return 0;
  output->get_audio_state(&head, &pending, &failed);
  if (capacity != 16384u || g_synthetic_audio_errors != 0u || g_synthetic_audio_calls != 4u ||
      g_synthetic_audio_offered_frames != UINT64_C(16398) ||
      g_synthetic_audio_accepted_frames != UINT64_C(16394) ||
      g_synthetic_audio_retired_frames != 16394u || pending != 0u || failed != 0u || head != 10u)
    return 0;

  synthetic_reset();
  output->reset_audio();
  synthetic_accept_script(none, (uint32_t)(sizeof none / sizeof none[0]));
  if (!synthetic_submit(output, 8192u) || !synthetic_submit(output, 8192u) || !synthetic_append(1u)) return 0;
  {
    superfriendo_audio_desc desc = synthetic_audio_desc(1u);
    if (output->submit_audio(&desc, g_synthetic_audio_bytes, 4u) != 0u) return 0;
  }
  output->get_audio_state(&head, &pending, &failed);
  return g_synthetic_audio_errors == 0u && g_synthetic_audio_calls == 2u &&
         g_synthetic_audio_offered_frames == UINT64_C(24576) &&
         g_synthetic_audio_accepted_frames == 0u && pending == capacity && failed == 1u && head == 0u;
}

static int synthetic_audio_malformed_and_overaccept(mock_output_api *output, mock_api *api) {
  superfriendo_audio_desc desc;
  uint32_t head = 0u;
  uint32_t pending = 0u;
  uint32_t failed = 0u;
  synthetic_reset();
  output->reset_audio();
  api->set_audio_sample_batch(mock_synthetic_audio_batch);
  if (!synthetic_append(3u)) return 0;
  desc = synthetic_audio_desc(3u);
  desc.rate = 44100u;
  if (output->submit_audio(&desc, g_synthetic_audio_bytes, 12u) != 0u) return 0;
  output->get_audio_state(&head, &pending, &failed);
  if (pending != 0u || failed != 1u || head != 0u || g_synthetic_audio_calls != 0u) return 0;

  synthetic_reset();
  output->reset_audio();
  g_synthetic_audio_overaccept = 1u;
  if (!synthetic_append(4u)) return 0;
  desc = synthetic_audio_desc(4u);
  if (output->submit_audio(&desc, g_synthetic_audio_bytes, 16u) != 0u) return 0;
  output->get_audio_state(&head, &pending, &failed);
  return pending == 4u && failed == 1u && head == 0u && g_synthetic_audio_calls == 1u &&
         g_synthetic_audio_offered_frames == 4u && g_synthetic_audio_accepted_frames == 0u;
}

static int run_synthetic_outputs(const char *fault_path, int *video_ok, int *variable_ok,
                                 int *wrap_ok, int *malformed_ok) {
  void *module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  mock_api api;
  mock_output_api output;
  int ok = 0;
  *video_ok = 0;
  *variable_ok = 0;
  *wrap_ok = 0;
  *malformed_ok = 0;
  if (module == NULL || !load_api(module, &api) || !load_output_api(module, &output)) goto done;
  *video_ok = synthetic_video_vectors(&output);
  *variable_ok = synthetic_audio_variable_chunks(&output, &api);
  *wrap_ok = synthetic_audio_wrap_and_exhaustion(&output, &api);
  *malformed_ok = synthetic_audio_malformed_and_overaccept(&output, &api);
  if (*video_ok) printf("CONTROL: invalid-video refusals output-unchanged=pass\n");
  ok = *video_ok && *variable_ok && *wrap_ok && *malformed_ok;
  api.set_audio_sample_batch(NULL);
done:
  if (module != NULL) (void)dlclose(module);
  return ok;
}

static int run_outputs_backlog_case(const char *module_path, const char *fault_path, const char *content_path) {
  void *module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  size_t content_size = 0u;
  uint32_t run;
  int pass = 0;
  int video_ok = 0;
  int variable_ok = 0;
  int wrap_ok = 0;
  int malformed_ok = 0;
  int synthetic_ok;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  g_backpressure_offered_frames = 0u;
  g_backpressure_calls = 0u;
  g_backpressure_pending = 0u;
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto done;
  g_content_size = content_size;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || !load_api(module, &api) || api.api_version() != RETRO_API_VERSION) goto done;
  api.set_environment(mock_environment);
  api.init();
  game.data = g_content;
  game.size = g_content_size;
  if (!api.load_game(&game)) goto done;
  api.set_audio_sample_batch(mock_audio_zero_accept);
  api.set_input_poll(mock_input_poll);
  api.set_input_state(mock_input_state);
  api.set_controller_port_device(0u, RETRO_DEVICE_JOYPAD);
  for (run = 0u; run < 17u; ++run) run_mock(&api);
  {
    const char *cursor = g_mock.logs;
    const char *pending_text;
    while ((pending_text = strstr(cursor, "pending=")) != NULL) {
      unsigned parsed = 0u;
      if (sscanf(pending_text, "pending=%u", &parsed) == 1) g_backpressure_pending = (uint32_t)parsed;
      cursor = pending_text + 8;
    }
  }
  pass = g_backpressure_calls == 17u && g_backpressure_offered_frames > UINT64_C(8192) &&
         g_backpressure_offered_frames == UINT64_C(74909) &&
         strstr(g_mock.logs, "code=audio-queue-full") == NULL &&
         g_backpressure_pending > 8192u && g_backpressure_pending <= 16384u && g_mock.callback_errors == 0u &&
         g_mock.log_overflow == 0u;
done:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) {
      cleanup_api.unload_game();
      cleanup_api.deinit();
    }
    (void)dlclose(module);
  }
  synthetic_ok = run_synthetic_outputs(fault_path, &video_ok, &variable_ok, &wrap_ok, &malformed_ok);
  printf("TAP version 13\n1..5\n");
  if (pass) {
    printf("ok 1 - outputs.backlog_additional_allowance\n");
    printf("# backlog callbacks=%" PRIu32 " offered=%" PRIu64 " accepted=0 pending=%" PRIu32 " capacity=16384\n",
           g_backpressure_calls, g_backpressure_offered_frames, g_backpressure_pending);
  } else {
    printf("not ok 1 - outputs.backlog_additional_allowance\n");
    printf("  ---\n  expected: 17 zero-acceptance runs retain an exact backlog above 8192 without overflow\n");
    printf("  actual: offers=%" PRIu64 " calls=%" PRIu32 " queue-full=%u pending-observed=%u log-overflow=%" PRIu32 "\n",
           g_backpressure_offered_frames, g_backpressure_calls,
           strstr(g_mock.logs, "code=audio-queue-full") != NULL ? 1u : 0u,
           g_backpressure_pending, g_mock.log_overflow);
    printf("  ...\n");
  }
  printf("%s 2 - outputs.synthetic_video_vectors_and_refusals\n", video_ok ? "ok" : "not ok");
  printf("%s 3 - outputs.variable_signed_audio_and_zero_flush\n", variable_ok ? "ok" : "not ok");
  printf("# variable audio offered=%" PRIu64 " accepted=%" PRIu64 " calls=%" PRIu32 " pending=0\n",
         g_variable_audio_offered_frames, g_variable_audio_accepted_frames, g_variable_audio_calls);
  printf("%s 4 - outputs.audio_wrap_and_capacity_exhaustion\n", wrap_ok ? "ok" : "not ok");
  printf("%s 5 - outputs.audio_descriptor_and_overaccept_guards\n", malformed_ok ? "ok" : "not ok");
  if (video_ok && variable_ok && wrap_ok && malformed_ok && synthetic_ok && pass) return 0;
  return 1;
}

static int run_output_control(const char *mode, const char *module_path) {
  void *module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  mock_output_api output;
  superfriendo_video_desc desc = {0};
  uint32_t result;
  int detected = 0;
  if (module == NULL || !load_output_api(module, &output)) {
    fprintf(stderr, "FAIL-REASON: libretro.control-setup\n");
    if (module != NULL) (void)dlclose(module);
    return 2;
  }
  desc.width = MOCK_WIDTH;
  desc.height = MOCK_HEIGHT;
  desc.format = SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE;
  desc.stride = MOCK_RAW_STRIDE;
  memset(g_synthetic_video_raw, 0, sizeof g_synthetic_video_raw);
  g_synthetic_video_raw[0] = 0x1fu;
  if (strcmp(mode, "swapped-color") == 0) {
    output.set_swap_channels(1u);
    result = output.convert_video(&desc, g_synthetic_video_raw, MOCK_RAW_BYTES,
                                  g_synthetic_video_xrgb, MOCK_PIXELS);
    detected = result == 0u && g_synthetic_video_xrgb[0] != UINT32_C(0x00ff0000);
    if (detected)
      printf("CONTROL: swapped-color expected=0x00ff0000 actual=0x%08" PRIx32 " named-red-assertion=failed\n",
             g_synthetic_video_xrgb[0]);
  } else if (strcmp(mode, "wrong-format") == 0) {
    desc.format = 99u;
    result = output.convert_video(&desc, g_synthetic_video_raw, MOCK_RAW_BYTES,
                                  g_synthetic_video_xrgb, MOCK_PIXELS);
    detected = result == 1u;
    if (detected) printf("CONTROL: wrong-format-refusal result=descriptor\n");
  } else {
    fprintf(stderr, "FAIL-REASON: libretro.control-mode\n");
    (void)dlclose(module);
    return 2;
  }
  (void)dlclose(module);
  if (!detected) {
    fprintf(stderr, "FAIL-REASON: libretro.control-not-detected mode=%s\n", mode);
    return 0;
  }
  printf("FAIL-REASON: libretro.contract-control-detected\n");
  return 1;
}

/* --case boot-fault-line MODULE FAULT_MODULE CONTENT: drive the session through the fault module so the
 * test-only formatter/record hooks and the session share one g_retro instance. Proves the two exact strings,
 * the too-small-capacity return, the shared record guard (emits once, silent for SUPERFRIENDO_FAULT_NONE), and the
 * reset-vs-load re-arm boundary. The real retro_run fault branch is not reachable without a guest fault, so
 * it stays not_tested; this hook exercises the same guard/format/emit helper it calls. */
static int run_boot_fault_line_case(const char *module_path, const char *fault_path,
                                    const char *content_path) {
  static const char expected_first[] =
      "superfriendo:fault code=1 stage=2 pc=008123 pbr=00 opcode=169 clock=123456789\n";
  static const char expected_second[] =
      "superfriendo:fault code=2 stage=4 pc=000000 pbr=7e opcode=0 clock=0\n";
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  mock_fault_api fault;
  struct retro_game_info game = {0};
  superfriendo_fault_info info;
  superfriendo_fault_info none;
  size_t content_size = 0u;
  size_t logs_before;
  char out[256];
  char small[8];
  uint32_t run;
  int result = 1;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL) goto setup;
  /* Drive the session through the fault module so the hooks and g_retro share one instance. */
  if (!load_api(fault_module, &api) || !load_fault_api(fault_module, &fault) ||
      api.api_version() != RETRO_API_VERSION) goto setup;
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) goto setup;

  /* Pure formatter: two exact strings, zero-padded, newline-terminated. */
  memset(&info, 0, sizeof info);
  info.code = SUPERFRIENDO_FAULT_UNIMPLEMENTED;
  info.stage = SUPERFRIENDO_FAULT_STAGE_CPU_UNIMPLEMENTED;
  info.pc = 0x008123u;
  info.pbr = 0x00u;
  info.opcode = 0xa9u;
  info.clock = UINT64_C(123456789);
  memset(out, 0xAA, sizeof out);
  if (fault.format_fault(&info, out, (uint32_t)sizeof out) != 1u) goto evidence;
  if (strcmp(out, expected_first) != 0) goto evidence;
  memset(&info, 0, sizeof info);
  info.code = SUPERFRIENDO_FAULT_INVARIANT;
  info.stage = SUPERFRIENDO_FAULT_STAGE_SCHED;
  info.pc = 0u;
  info.pbr = 0x7eu;
  info.opcode = 0u;
  info.clock = 0u;
  memset(out, 0xAA, sizeof out);
  if (fault.format_fault(&info, out, (uint32_t)sizeof out) != 1u) goto evidence;
  if (strcmp(out, expected_second) != 0) goto evidence;
  /* Too small for the line plus its NUL: returns 0 and leaves the buffer empty. */
  memset(&info, 0, sizeof info);
  info.code = SUPERFRIENDO_FAULT_UNIMPLEMENTED;
  info.stage = SUPERFRIENDO_FAULT_STAGE_CPU_UNIMPLEMENTED;
  info.pc = 0x008123u;
  info.opcode = 0xa9u;
  info.clock = UINT64_C(123456789);
  memset(small, 0xAA, sizeof small);
  if (fault.format_fault(&info, small, (uint32_t)sizeof small) != 0u) goto evidence;
  if (small[0] != '\0') goto evidence;

  /* Shared record guard: one emit, then silent; silent for SUPERFRIENDO_FAULT_NONE. */
  logs_before = g_mock.logs_used;
  if (fault.log_fault_record(&info) != 1u) goto evidence;
  if (strstr(&g_mock.logs[logs_before], expected_first) == NULL) goto evidence;
  logs_before = g_mock.logs_used;
  if (fault.log_fault_record(&info) != 0u) goto evidence;
  if (g_mock.logs_used != logs_before) goto evidence;
  memset(&none, 0, sizeof none);
  none.code = SUPERFRIENDO_FAULT_NONE;
  logs_before = g_mock.logs_used;
  if (fault.log_fault_record(&none) != 0u) goto evidence;
  if (g_mock.logs_used != logs_before) goto evidence;

  /* Reset-vs-load boundary: a new load re-arms the guard, a retro_reset inside the session does not. */
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) goto setup;
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  memset(&info, 0, sizeof info);
  info.code = SUPERFRIENDO_FAULT_INVARIANT;
  info.stage = SUPERFRIENDO_FAULT_STAGE_SCHED;
  if (fault.log_fault_record(&info) != 1u) goto evidence;
  api.reset();
  logs_before = g_mock.logs_used;
  if (fault.log_fault_record(&info) != 0u) goto evidence;
  if (g_mock.logs_used != logs_before) goto evidence;
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) goto setup;
  if (fault.log_fault_record(&info) != 1u) goto evidence;

  printf("ok 1 - libretro.boot-fault-line\n");
  result = 0;
  goto cleanup;
evidence:
  fprintf(stderr, "FAIL-REASON: libretro.boot-fault-line\n");
  result = 1;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-fault-line-setup\n");
  result = 2;
cleanup:
  if (fault_module != NULL) {
    mock_api cleanup_api;
    if (load_api(fault_module, &cleanup_api)) cleanup_api.deinit();
  }
  if (module != NULL) (void)dlclose(module);
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

/* --case boot-fault-absence MODULE FAULT_MODULE CONTENT: a clean run with every capture variable unset must
 * emit no superfriendo:fault line. This is the negative assertion beside the positive boot-fault-line case. */
static int run_boot_fault_absence_case(const char *module_path, const char *fault_path,
                                       const char *content_path) {
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  size_t content_size = 0u;
  uint32_t run;
  int result = 1;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) ||
      api.api_version() != RETRO_API_VERSION) goto setup;
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) goto setup;
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  api.unload_game();
  if (strstr(g_mock.logs, "superfriendo:fault ") != NULL) goto evidence;
  printf("ok 1 - libretro.boot-fault-absence\n");
  result = 0;
  goto cleanup;
evidence:
  fprintf(stderr, "FAIL-REASON: libretro.boot-fault-absence\n");
  result = 1;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-fault-absence-setup\n");
  result = 2;
cleanup:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
    (void)dlclose(module);
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

/* Scan `dir` for a regular file whose name begins with `prefix` ("" matches any). Returns 1 when one is
 * found, 0 when none is, and -1 when the directory cannot be read (a setup failure, never a silent pass). */
static int dir_has_regular_file(const char *dir, const char *prefix) {
  DIR *handle;
  struct dirent *entry;
  size_t prefix_length = strlen(prefix);
  int found = 0;
  handle = opendir(dir);
  if (handle == NULL) return -1;
  while ((entry = readdir(handle)) != NULL) {
    char path[4096];
    struct stat info;
    int written;
    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
    if (prefix_length != 0u && strncmp(entry->d_name, prefix, prefix_length) != 0) continue;
    written = snprintf(path, sizeof path, "%s/%s", dir, entry->d_name);
    if (written < 0 || (size_t)written >= sizeof path) continue;
    if (stat(path, &info) == 0 && S_ISREG(info.st_mode)) {
      found = 1;
      break;
    }
  }
  (void)closedir(handle);
  return found;
}

/* --case boot-unset-identity MODULE FAULT_MODULE CONTENT SCRATCH_DIR: with every capture variable unset a
 * boot session writes no file, emits no capture or fault line, and delivers the standard video/audio/log
 * sequence; a second session whose frame-at target is refused by the git-work-tree rule makes the same
 * nonzero number of allocation attempts. Both sessions run through the fault module so the allocator hooks
 * measure the instance that executed them. Identity is behavioural: no .dylib hash is compared. */
static int run_boot_unset_identity_case(const char *module_path, const char *fault_path,
                                        const char *content_path, const char *scratch_dir) {
  void *fault_module = NULL;
  mock_api api;
  mock_fault_api fault;
  struct retro_game_info game = {0};
  size_t content_size = 0u;
  uint32_t run;
  uint64_t attempts_a = 0u;
  uint64_t attempts_b = 0u;
  uint64_t expected_audio_frames = 0u;
  uint64_t allocations = 0u;
  uint64_t frees = 0u;
  uint64_t live_allocations = 0u;
  uint64_t live_bytes = 0u;
  uint64_t errors = 0u;
  char refused_target[4096];
  char refused_env[4096 + 8u];
  int written;
  int result = 1;
  (void)module_path;
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_LOG_STDERR");
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  if (!load_boot_expected(MOCK_INPUT_PASS, BOOT_VARIANT_BASE)) goto setup;
  /* The standard boot audio total is the sum of the direct-core per-run sample counts; the boot capture
   * keeps its counters in g_boot, so derive the expected total from the same g_boot_expected table. */
  for (run = 0u; run < BOOT_FRAMES; ++run) expected_audio_frames += g_boot_expected[run].audio_desc.samples;
  /* The product module exports no allocator hooks, so a product-module session would compare 0 == 0.
   * Both sessions run through the fault module (the test_sram_reset_allocation_refused precedent). */
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (fault_module == NULL || !load_api(fault_module, &api) || !load_fault_api(fault_module, &fault) ||
      api.api_version() != RETRO_API_VERSION) goto setup;

  /* Session A: every capture variable unset. */
  fault.reset_allocator();
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) goto setup;
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  api.unload_game();
  get_allocator_state(&fault, &attempts_a, &allocations, &frees, &live_allocations, &live_bytes, &errors);
  if (attempts_a == 0u || live_allocations != 0u || live_bytes != 0u || errors != 0u) goto evidence;
  if (dir_has_regular_file(scratch_dir, "") != 0) goto evidence;
  if (strstr(g_mock.logs, "superfriendo:fault ") != NULL) goto evidence;
  if (strstr(g_mock.logs, "superfriendo:audio-export") != NULL) goto evidence;
  if (strstr(g_mock.logs, "superfriendo:error code=frame-export") != NULL) goto evidence;
  if (strstr(g_mock.logs, "superfriendo:error code=audio-export") != NULL) goto evidence;
  if (g_mock.video_calls != BOOT_FRAMES || g_mock.duplicate_video_calls != 0u) goto evidence;
  if (g_boot.audio_offered_frames != expected_audio_frames ||
      g_boot.audio_accepted_frames != expected_audio_frames) goto evidence;
  if (!check_boot_audio(BOOT_SIGNAL_NONE, BOOT_VARIANT_BASE, BOOT_LIVE_NONE)) goto evidence;
  if (run_boot_checks(BOOT_SIGNAL_NONE, BOOT_VARIANT_BASE) != BOOT_SIGNAL_NONE) goto evidence;

  /* Session B: the same session with a frame-at target refused by the git-work-tree rule. The .git must
   * live in the target's parent (SCRATCH_DIR), an ancestor of the target; a .git under the prefix
   * directory is not an ancestor and would not trigger repo-path. */
  written = snprintf(refused_target, sizeof refused_target, "%s/refused.3.rgb565", scratch_dir);
  if (written < 0 || (size_t)written >= sizeof refused_target) goto setup;
  if (!boot_export_prepare_repo_path(refused_target)) goto setup;
  written = snprintf(refused_env, sizeof refused_env, "%s/refused@3", scratch_dir);
  if (written < 0 || (size_t)written >= sizeof refused_env) goto setup;
  if (setenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT", refused_env, 1) != 0) goto setup;
  fault.reset_allocator();
  if (!boot_begin_session(&api, &game, MOCK_INPUT_PASS)) goto setup;
  for (run = 0u; run < BOOT_FRAMES; ++run) run_mock(&api);
  api.unload_game();
  get_allocator_state(&fault, &attempts_b, &allocations, &frees, &live_allocations, &live_bytes, &errors);
  if (attempts_a != attempts_b || errors != 0u) goto evidence;
  if (sram_refusal_log_count("superfriendo:error code=frame-export reason=repo-path\n") != 1) goto evidence;
  if (dir_has_regular_file(scratch_dir, "refused") != 0) goto evidence;
  if (g_mock.video_calls != BOOT_FRAMES || g_mock.duplicate_video_calls != 0u) goto evidence;

  printf("ok 1 - libretro.boot-unset-identity\n");
  result = 0;
  goto cleanup;
evidence:
  fprintf(stderr, "FAIL-REASON: libretro.boot-unset-identity\n");
  result = 1;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-unset-identity-setup\n");
  result = 2;
cleanup:
  if (fault_module != NULL) {
    mock_api cleanup_api;
    if (load_api(fault_module, &cleanup_api)) cleanup_api.deinit();
  }
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

/* --case boot-save-state MODULE FAULT_MODULE CONTENT: the exact module returns 528476 for a loaded
 * ROM-only LoROM machine, serializes the superfriendo-save-v1 header, refuses every reachable bad save state
 * without changing the machine, and a serialize/unserialize round trip at an advance boundary
 * reproduces the following four frames' XRGB and audio digests exactly. --case
 * boot-save-state-control MODULE FAULT_MODULE CONTENT MODE runs the same case with exactly one expected
 * value flipped so it fails for its own reason (size|roundtrip|battery|refusal|no-session). */
typedef struct save_state_capture {
  uint32_t run;
  uint32_t errors;
  uint64_t nonzero; /* nonzero int16 samples delivered, so the tone case proves its reference audio is sounding */
  uint64_t video[SAVE_STATE_CONTINUATION];
  uint64_t audio[SAVE_STATE_CONTINUATION];
} save_state_capture;

static save_state_capture g_save_state;
static uint8_t g_save_state_snapshot[SAVE_STATE_BYTES];
static uint8_t g_save_state_corrupt[SAVE_STATE_BYTES];
static uint8_t g_save_state_tail[SAVE_STATE_BYTES + SAVE_STATE_TAIL_BYTES];
static uint64_t g_save_state_reference_video[SAVE_STATE_CONTINUATION];
static uint64_t g_save_state_reference_audio[SAVE_STATE_CONTINUATION];
/* Tone case: the first three fresh-load frames, compared after retro_reset. */
#define SAVE_STATE_TONE_FRAMES 3u
static uint64_t g_save_state_tone_video[SAVE_STATE_TONE_FRAMES];
static uint64_t g_save_state_tone_audio[SAVE_STATE_TONE_FRAMES];

static uint64_t save_state_fnv1a(const void *data, size_t bytes, uint64_t hash) {
  const uint8_t *cursor = (const uint8_t *)data;
  size_t i;
  for (i = 0u; i < bytes; ++i) {
    hash ^= (uint64_t)cursor[i];
    hash *= SAVE_STATE_FNV_PRIME;
  }
  return hash;
}

static void reset_save_state_capture(void) {
  uint32_t i;
  memset(&g_save_state, 0, sizeof g_save_state);
  for (i = 0u; i < SAVE_STATE_CONTINUATION; ++i) {
    g_save_state.video[i] = SAVE_STATE_FNV_OFFSET;
    g_save_state.audio[i] = SAVE_STATE_FNV_OFFSET;
  }
}

static void save_state_run(mock_api *api) {
  api->run();
  g_save_state.run++;
}

static void mock_save_state_video(const void *data, unsigned width, unsigned height, size_t pitch) {
  uint32_t run = g_save_state.run;
  if (data == NULL || width != MOCK_WIDTH || height != MOCK_HEIGHT || pitch != MOCK_XRGB_STRIDE ||
      run >= SAVE_STATE_CONTINUATION) {
    g_save_state.errors++;
    return;
  }
  g_save_state.video[run] = save_state_fnv1a(data, (size_t)MOCK_HEIGHT * pitch, SAVE_STATE_FNV_OFFSET);
}

static size_t mock_save_state_audio_batch(const int16_t *data, size_t frames) {
  uint32_t run = g_save_state.run;
  size_t i;
  if ((frames > 0u && data == NULL) || run >= SAVE_STATE_CONTINUATION) {
    g_save_state.errors++;
    return 0u;
  }
  g_save_state.audio[run] =
      save_state_fnv1a(data, frames * 2u * sizeof(int16_t), g_save_state.audio[run]);
  for (i = 0u; i < frames * 2u; ++i) {
    if (data[i] != 0) g_save_state.nonzero++;
  }
  return frames;
}

/* Header fields asserted from c/core/snap.inc: magic "XKQS", version 1, three zero bytes, header length
 * 64, the NUL-padded profile id, the loaded content size, and the payload length. */
static int save_state_header_ok(const uint8_t *bytes) {
  static const uint8_t magic[4] = {0x58u, 0x4Bu, 0x51u, 0x53u};
  static const char profile[] = "s0-ntsc-lorom";
  uint32_t i;
  if (memcmp(bytes, magic, sizeof magic) != 0) return 0;
  if (bytes[4] != 1u || bytes[5] != 0u || bytes[6] != 0u || bytes[7] != 0u) return 0;
  if (read_u32le(&bytes[8]) != SAVE_STATE_HEADER_BYTES) return 0;
  for (i = 0u; i < SAVE_STATE_PROFILE_BYTES; ++i) {
    uint8_t want = i < (uint32_t)(sizeof profile - 1u) ? (uint8_t)profile[i] : 0u;
    if (bytes[12u + i] != want) return 0;
  }
  if (read_u32le(&bytes[36]) != (uint32_t)g_content_size) return 0;
  if (read_u32le(&bytes[60]) != SAVE_STATE_PAYLOAD_BYTES) return 0;
  return 1;
}

static void save_state_report_failure(const char *mode) {
  if (mode != NULL)
    fprintf(stderr, "FAIL-REASON: libretro.boot-save-state-%s\n", mode);
  else
    fprintf(stderr, "FAIL-REASON: libretro.boot-save-state\n");
}

static int run_boot_save_state_case(const char *module_path, const char *fault_path,
                                    const char *content_path, const char *mode) {
  void *module = NULL;
  void *fault_module = NULL;
  mock_api api;
  mock_api fault_api;
  mock_fault_api fault;
  struct retro_game_info game = {0};
  size_t content_size = 0u;
  size_t log_position;
  uint32_t run;
  uint32_t i;
  uint64_t attempts_before = 0u;
  uint64_t attempts_after = 0u;
  uint64_t allocations = 0u;
  uint64_t frees = 0u;
  uint64_t live_allocations = 0u;
  uint64_t live_bytes = 0u;
  uint64_t errors = 0u;
  int control_size = mode != NULL && strcmp(mode, "size") == 0;
  int control_roundtrip = mode != NULL && strcmp(mode, "roundtrip") == 0;
  int control_battery = mode != NULL && strcmp(mode, "battery") == 0;
  int control_refusal = mode != NULL && strcmp(mode, "refusal") == 0;
  int control_no_session = mode != NULL && strcmp(mode, "no-session") == 0;
  int result = 1;
  if (mode != NULL && !control_size && !control_roundtrip && !control_battery && !control_refusal &&
      !control_no_session) {
    fprintf(stderr, "FAIL-REASON: libretro.boot-save-state-mode\n");
    return 2;
  }
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  reset_save_state_capture();
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_LOG_STDERR");
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  fault_module = dlopen(fault_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || fault_module == NULL || !load_api(module, &api) ||
      api.api_version() != RETRO_API_VERSION) goto setup;

  /* (a) Before load every save-state entry point reports unavailable and changes nothing. */
  api.set_environment(mock_environment);
  api.init();
  if (api.serialize_size() != 0u) goto evidence;
  {
    bool pre_serialize = api.serialize(g_save_state_snapshot, SAVE_STATE_BYTES);
    bool expect_pre_serialize = control_no_session ? true : false;
    if (pre_serialize != expect_pre_serialize) goto evidence;
  }
  if (api.unserialize(g_save_state_snapshot, SAVE_STATE_BYTES) != false) goto evidence;

  /* (b) Load the base boot ROM and run three frames. */
  game.data = g_content;
  game.size = g_content_size;
  if (!api.load_game(&game)) goto setup;
  api.set_video_refresh(mock_save_state_video);
  api.set_audio_sample_batch(mock_save_state_audio_batch);
  api.set_input_poll(mock_input_poll);
  api.set_input_state(mock_input_state);
  api.set_controller_port_device(0u, RETRO_DEVICE_JOYPAD);
  for (run = 0u; run < 3u; ++run) save_state_run(&api);
  if (g_save_state.errors != 0u) goto evidence;

  /* (c) The size query is exactly SUPERFRIENDO_S0_SNAPSHOT_BYTES for a loaded ROM-only LoROM machine. */
  {
    size_t size = api.serialize_size();
    size_t expect_size = control_size ? 0u : (size_t)SAVE_STATE_BYTES;
    if (size != expect_size) goto evidence;
  }

  /* (d) Serialize the snapshot and pin the superfriendo-save-v1 header fields. */
  if (!api.serialize(g_save_state_snapshot, SAVE_STATE_BYTES)) goto evidence;
  if (!save_state_header_ok(g_save_state_snapshot)) goto evidence;

  /* Task 2 refusals, all before the successful restore so the reference digests prove a refused call
   * left the machine at the snapshot boundary. Accept a larger buffer and leave its tail untouched. */
  memset(g_save_state_tail, 0xA5, sizeof g_save_state_tail);
  if (!api.serialize(g_save_state_tail, (size_t)sizeof g_save_state_tail)) goto evidence;
  for (i = 0u; i < SAVE_STATE_TAIL_BYTES; ++i)
    if (g_save_state_tail[SAVE_STATE_BYTES + i] != 0xA5u) goto evidence;
  if (api.unserialize(g_save_state_snapshot, SAVE_STATE_BYTES - 1u) != false) goto evidence;
  if (api.unserialize(g_save_state_tail, SAVE_STATE_BYTES + 1u) != false) goto evidence;
  memcpy(g_save_state_corrupt, g_save_state_snapshot, SAVE_STATE_BYTES);
  g_save_state_corrupt[SAVE_STATE_BYTES - 1u] ^= 0xFFu; /* trailer CRC byte */
  {
    bool corrupt_restore = api.unserialize(g_save_state_corrupt, SAVE_STATE_BYTES);
    bool expect_corrupt_restore = control_refusal ? true : false;
    if (corrupt_restore != expect_corrupt_restore) goto evidence;
  }

  /* (e) Record four post-snapshot runs as the reference continuation. */
  reset_save_state_capture();
  for (run = 0u; run < SAVE_STATE_CONTINUATION; ++run) save_state_run(&api);
  if (g_save_state.errors != 0u) goto evidence;
  for (i = 0u; i < SAVE_STATE_CONTINUATION; ++i) {
    g_save_state_reference_video[i] = g_save_state.video[i];
    g_save_state_reference_audio[i] = g_save_state.audio[i];
  }
  if (control_roundtrip) g_save_state_reference_video[0] ^= 1u;

  /* (f) Restore the snapshot, run the same four frames, and require exact per-run digests. */
  if (!api.unserialize(g_save_state_snapshot, SAVE_STATE_BYTES)) goto evidence;
  reset_save_state_capture();
  for (run = 0u; run < SAVE_STATE_CONTINUATION; ++run) save_state_run(&api);
  if (g_save_state.errors != 0u) goto evidence;
  for (i = 0u; i < SAVE_STATE_CONTINUATION; ++i) {
    if (g_save_state.video[i] != g_save_state_reference_video[i] ||
        g_save_state.audio[i] != g_save_state_reference_audio[i]) goto evidence;
  }
  api.unload_game();

  /* Different content: the original snapshot must be refused as snapshot.content. */
  memcpy(g_control_content, g_content, g_content_size);
  g_control_content[0x200u] ^= 0x5Au;
  game.data = g_control_content;
  game.size = g_content_size;
  log_position = g_mock.logs_used;
  if (!api.load_game(&game)) goto setup;
  if (api.unserialize(g_save_state_snapshot, SAVE_STATE_BYTES) != false) goto evidence;
  if (strstr(&g_mock.logs[log_position],
             "superfriendo:error code=unserialize status=UNSUPPORTED reason=snapshot.content\n") == NULL)
    goto evidence;
  api.unload_game();

  /* Battery profile: the raw SAVE_RAM boundary stays its persistence route and a snapshot is refused. */
  memcpy(g_control_content, g_content, g_content_size);
  g_control_content[0x7fd6u] = 0x02u;
  g_control_content[0x7fd8u] = 0x01u;
  game.data = g_control_content;
  game.size = g_content_size;
  log_position = g_mock.logs_used;
  if (!api.load_game(&game)) goto setup;
  if (api.get_memory_size(RETRO_MEMORY_SAVE_RAM) != 2048u) goto evidence;
  {
    size_t size = api.serialize_size();
    size_t expect_size = control_battery ? (size_t)SAVE_STATE_BYTES : 0u;
    if (size != expect_size) goto evidence;
  }
  if (api.serialize(g_save_state_tail, SAVE_STATE_BYTES) != false) goto evidence;
  if (api.unserialize(g_save_state_snapshot, SAVE_STATE_BYTES) != false) goto evidence;
  if (strstr(&g_mock.logs[log_position],
             "superfriendo:error code=unserialize status=UNSUPPORTED reason=snapshot.sram-unsupported\n") == NULL)
    goto evidence;
  api.unload_game();

  /* (g) After unload every save-state entry point reports unavailable again. */
  if (api.serialize_size() != 0u) goto evidence;
  if (api.serialize(g_save_state_snapshot, SAVE_STATE_BYTES) != false) goto evidence;
  if (api.unserialize(g_save_state_snapshot, SAVE_STATE_BYTES) != false) goto evidence;

  /* Allocation-free assertion through the fault module (the only module exporting the hooks): the
   * size query, serialize and unserialize cycle must add no allocation attempt. Never reset the
   * allocator while a session is loaded; capture the cumulative attempt count around the cycle. */
  if (!load_api(fault_module, &fault_api) || !load_fault_api(fault_module, &fault)) goto setup;
  fault.reset_allocator();
  fault_api.set_environment(mock_environment);
  fault_api.init();
  game.data = g_content;
  game.size = g_content_size;
  if (!fault_api.load_game(&game)) goto setup;
  fault_api.set_input_poll(mock_input_poll);
  fault_api.set_input_state(mock_input_state);
  fault_api.set_controller_port_device(0u, RETRO_DEVICE_JOYPAD);
  reset_save_state_capture();
  save_state_run(&fault_api);
  get_allocator_state(&fault, &attempts_before, &allocations, &frees, &live_allocations, &live_bytes,
                      &errors);
  if (errors != 0u) goto evidence;
  if (fault_api.serialize_size() != (size_t)SAVE_STATE_BYTES) goto evidence;
  if (!fault_api.serialize(g_save_state_corrupt, SAVE_STATE_BYTES)) goto evidence;
  if (!fault_api.unserialize(g_save_state_snapshot, SAVE_STATE_BYTES)) goto evidence;
  get_allocator_state(&fault, &attempts_after, &allocations, &frees, &live_allocations, &live_bytes,
                      &errors);
  if (errors != 0u || attempts_after != attempts_before) goto evidence;
  fault_api.unload_game();

  printf("ok 1 - libretro.boot-save-state\n");
  result = 0;
  goto cleanup;
evidence:
  save_state_report_failure(mode);
  result = 1;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-save-state-setup\n");
  result = 2;
cleanup:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
  }
  if (fault_module != NULL) {
    mock_api cleanup_fault_api;
    if (load_api(fault_module, &cleanup_fault_api)) cleanup_fault_api.deinit();
  }
  if (module != NULL) (void)dlclose(module);
  if (fault_module != NULL) (void)dlclose(fault_module);
  return result;
}

/* --case boot-save-state-tone MODULE FAULT_MODULE CONTENT: the original non-silent APU guest through the exact
 * module. Three fresh-load frames must deliver nonzero reference audio and are saved as the post-reset parity
 * reference. The snapshot serializes; four continuation frames are recorded; restore is followed immediately by a
 * full re-serialize that must equal the snapshot byte for byte (the serialized-state backstop), and the same four
 * frames must reproduce their digests exactly. retro_reset must leave the serialized audio_ring section all zero,
 * and the next three frames' video and audio digests must equal the fresh load's first three. --case
 * boot-save-state-tone-control MODULE FAULT_MODULE CONTENT MODE flips exactly one expected value
 * (state|audio|reload) so the case fails for its own reason; a control that breaks setup exits 2. */
static int run_boot_save_state_tone_case(const char *module_path, const char *fault_path,
                                         const char *content_path, const char *mode) {
  void *module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  size_t content_size = 0u;
  uint32_t run;
  uint32_t i;
  int control_state = mode != NULL && strcmp(mode, "state") == 0;
  int control_audio = mode != NULL && strcmp(mode, "audio") == 0;
  int control_reload = mode != NULL && strcmp(mode, "reload") == 0;
  int result = 1;
  (void)fault_path; /* the tone case needs no allocator hook; the fault module is not opened */
  if (mode != NULL && !control_state && !control_audio && !control_reload) {
    fprintf(stderr, "FAIL-REASON: libretro.boot-save-state-tone-mode\n");
    return 2;
  }
  g_case_mode = 1u;
  reset_mock_state(MOCK_INPUT_PASS);
  reset_boot_capture();
  reset_save_state_capture();
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS");
  (void)unsetenv("SUPERFRIENDO_LIBRETRO_LOG_STDERR");
  if (!load_bytes(content_path, g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) goto setup;
  g_content_size = content_size;
  module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  if (module == NULL || !load_api(module, &api) || api.api_version() != RETRO_API_VERSION) goto setup;
  api.set_environment(mock_environment);
  api.init();
  game.data = g_content;
  game.size = g_content_size;
  if (!api.load_game(&game)) goto setup;
  api.set_video_refresh(mock_save_state_video);
  api.set_audio_sample_batch(mock_save_state_audio_batch);
  api.set_input_poll(mock_input_poll);
  api.set_input_state(mock_input_state);
  api.set_controller_port_device(0u, RETRO_DEVICE_JOYPAD);

  /* (a) three fresh-load frames: the reference audio must be sounding, and these are the parity reference. */
  reset_save_state_capture();
  for (run = 0u; run < SAVE_STATE_TONE_FRAMES; ++run) save_state_run(&api);
  if (g_save_state.errors != 0u) goto evidence;
  if ((g_save_state.nonzero > 0u) == (control_audio != 0)) goto evidence;
  for (i = 0u; i < SAVE_STATE_TONE_FRAMES; ++i) {
    g_save_state_tone_video[i] = g_save_state.video[i];
    g_save_state_tone_audio[i] = g_save_state.audio[i];
  }
  if (!api.serialize(g_save_state_snapshot, SAVE_STATE_BYTES)) goto evidence;
  if (!save_state_header_ok(g_save_state_snapshot)) goto evidence;

  /* (b) four continuation frames as the reference; restore, re-serialize byte-identically, and replay exactly. */
  reset_save_state_capture();
  for (run = 0u; run < SAVE_STATE_CONTINUATION; ++run) save_state_run(&api);
  if (g_save_state.errors != 0u) goto evidence;
  for (i = 0u; i < SAVE_STATE_CONTINUATION; ++i) {
    g_save_state_reference_video[i] = g_save_state.video[i];
    g_save_state_reference_audio[i] = g_save_state.audio[i];
  }
  if (!api.unserialize(g_save_state_snapshot, SAVE_STATE_BYTES)) goto evidence;
  if (!api.serialize(g_save_state_corrupt, SAVE_STATE_BYTES)) goto evidence;
  if (control_state) g_save_state_corrupt[SAVE_STATE_BYTES - 1u] ^= 0xFFu;
  if (memcmp(g_save_state_corrupt, g_save_state_snapshot, SAVE_STATE_BYTES) != 0) goto evidence;
  reset_save_state_capture();
  for (run = 0u; run < SAVE_STATE_CONTINUATION; ++run) save_state_run(&api);
  if (g_save_state.errors != 0u) goto evidence;
  for (i = 0u; i < SAVE_STATE_CONTINUATION; ++i) {
    if (g_save_state.video[i] != g_save_state_reference_video[i] ||
        g_save_state.audio[i] != g_save_state_reference_audio[i]) goto evidence;
  }

  /* (c) retro_reset: the serialized ring is zero, then three frames equal a fresh load's first three. */
  api.reset();
  if (!api.serialize(g_save_state_corrupt, SAVE_STATE_BYTES)) goto evidence;
  for (i = 0u; i < SAVE_STATE_AUDIO_RING_BYTES; ++i) {
    if (g_save_state_corrupt[SAVE_STATE_HEADER_BYTES + SAVE_STATE_AUDIO_RING_AT + i] != 0u) goto evidence;
  }
  reset_save_state_capture();
  for (run = 0u; run < SAVE_STATE_TONE_FRAMES; ++run) save_state_run(&api);
  if (g_save_state.errors != 0u) goto evidence;
  {
    int equal = 1;
    for (i = 0u; i < SAVE_STATE_TONE_FRAMES; ++i) {
      if (g_save_state.video[i] != g_save_state_tone_video[i] ||
          g_save_state.audio[i] != g_save_state_tone_audio[i]) equal = 0;
    }
    if ((equal != 0) == (control_reload != 0)) goto evidence;
  }
  api.unload_game();
  printf("ok 1 - libretro.boot-save-state-tone\n");
  result = 0;
  goto cleanup;
evidence:
  if (mode != NULL)
    fprintf(stderr, "FAIL-REASON: libretro.boot-save-state-tone-%s\n", mode);
  else
    fprintf(stderr, "FAIL-REASON: libretro.boot-save-state-tone\n");
  result = 1;
  goto cleanup;
setup:
  fprintf(stderr, "FAIL-REASON: libretro.boot-save-state-tone-setup\n");
  result = 2;
cleanup:
  if (module != NULL) {
    mock_api cleanup_api;
    if (load_api(module, &cleanup_api)) cleanup_api.deinit();
  }
  if (module != NULL) (void)dlclose(module);
  return result;
}

int main(int argc, char **argv) {
  void *module = NULL;
  mock_api api;
  struct retro_game_info game = {0};
  struct retro_system_info system = {0};
  uint32_t wrong_mask = 0u;
  uint32_t frame;
  size_t content_size = 0u;
  uint32_t expected_mask;
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "lifecycle") == 0)
    return run_lifecycle_case(argv[3], argv[4], argv[5]);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "outputs") == 0)
    return run_outputs_backlog_case(argv[3], argv[4], argv[5]);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot") == 0)
    return run_boot_case(argv[3], argv[4], argv[5], BOOT_VARIANT_BASE);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-tile16") == 0)
    return run_boot_case(argv[3], argv[4], argv[5], BOOT_VARIANT_TILE16);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-mosaic") == 0)
    return run_boot_case(argv[3], argv[4], argv[5], BOOT_VARIANT_MOSAIC);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-live") == 0)
    return run_boot_case(argv[3], argv[4], argv[5], BOOT_VARIANT_LIVE);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-live-control") == 0)
    return run_boot_live_control_case(argv[3], argv[4], argv[5], 0);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-live-control-control") == 0)
    return run_boot_live_control_case(argv[3], argv[4], argv[5], 1);
  if (argc == 7 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-control") == 0)
    return run_boot_control(argv[3], argv[4], argv[5], argv[6]);
  if (argc == 8 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-export") == 0)
    return run_boot_export_case(argv[3], argv[4], argv[5], argv[6], argv[7]);
  if (argc == 8 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-export-control") == 0)
    return run_boot_export_control(argv[3], argv[4], argv[5], argv[6], argv[7]);
  if (argc == 8 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-export-at") == 0)
    return run_boot_export_at_case(argv[3], argv[4], argv[5], argv[6], argv[7]);
  if (argc == 8 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-export-at-control") == 0)
    return run_boot_export_at_control(argv[3], argv[4], argv[5], argv[6], argv[7]);
  if (argc == 7 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-audio-export") == 0)
    return run_boot_audio_export_case(argv[3], argv[4], argv[5], argv[6]);
  if (argc == 8 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-audio-export-control") == 0)
    return run_boot_audio_export_control(argv[3], argv[4], argv[5], argv[6], argv[7]);
  if (argc == 9 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "audio-isolation") == 0)
    return run_audio_isolation_case(argv[3], argv[4], argv[5], argv[6], argv[7], argv[8]);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-fault-line") == 0)
    return run_boot_fault_line_case(argv[3], argv[4], argv[5]);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-fault-absence") == 0)
    return run_boot_fault_absence_case(argv[3], argv[4], argv[5]);
  if (argc == 7 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-unset-identity") == 0)
    return run_boot_unset_identity_case(argv[3], argv[4], argv[5], argv[6]);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-save-state") == 0)
    return run_boot_save_state_case(argv[3], argv[4], argv[5], NULL);
  if (argc == 7 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-save-state-control") == 0)
    return run_boot_save_state_case(argv[3], argv[4], argv[5], argv[6]);
  if (argc == 6 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-save-state-tone") == 0)
    return run_boot_save_state_tone_case(argv[3], argv[4], argv[5], NULL);
  if (argc == 7 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "boot-save-state-tone-control") == 0)
    return run_boot_save_state_tone_case(argv[3], argv[4], argv[5], argv[6]);
  if (argc == 8 && strcmp(argv[1], "--case") == 0 && strcmp(argv[2], "sram") == 0)
    return run_sram_case(argv[3], argv[4], argv[5], argv[6], argv[7]);
  if (argc == 4 && strcmp(argv[1], "--control") == 0)
    return run_output_control(argv[2], argv[3]);
  if (argc == 6 && strcmp(argv[5], "--wrong-mask") == 0) wrong_mask = 1u;
  else if (argc != 5) {
    fprintf(stderr, "usage: superfriendo_libretro_mock MODULE CONTENT HEADLESS_DIR OUTPUT_DIR [--wrong-mask] | --case lifecycle|outputs|boot|boot-tile16|boot-mosaic|boot-live|boot-live-control|boot-live-control-control MODULE FAULT_MODULE CONTENT | --case boot-control MODULE FAULT_MODULE CONTENT guest|status|video|input|audio|refused-load|refused-load-session|live-colour|live-motion|live-tone | --case boot-export MODULE FAULT_MODULE CONTENT EXPORT_PATH REFUSED_PATH | --case boot-export-at MODULE FAULT_MODULE CONTENT EXPORT_PREFIX ORDINALS | --case boot-export-at-control MODULE FAULT_MODULE CONTENT EXPORT_PREFIX missing|unreached|malformed|refused-relative|refused-repo|refused-symlink|short|format | --case boot-audio-export MODULE FAULT_MODULE CONTENT AUDIO_PATH | --case boot-audio-export-control MODULE FAULT_MODULE CONTENT AUDIO_PATH missing|short|format|refused|cap|reject | --case audio-isolation MODULE FAULT_MODULE CONTENT AUDIO_PATH RUNS EXPECTED_SAMPLES | --case boot-fault-line MODULE FAULT_MODULE CONTENT | --case boot-fault-absence MODULE FAULT_MODULE CONTENT | --case boot-unset-identity MODULE FAULT_MODULE CONTENT SCRATCH_DIR | --case boot-save-state MODULE FAULT_MODULE CONTENT | --case boot-save-state-control MODULE FAULT_MODULE CONTENT size|roundtrip|battery|refusal|no-session | --case boot-save-state-tone MODULE FAULT_MODULE CONTENT | --case boot-save-state-tone-control MODULE FAULT_MODULE CONTENT state|audio|reload | --case boot-export-control MODULE FAULT_MODULE CONTENT EXPORT_PATH missing|short|format|vacuous|refused | --case sram MODULE FAULT_MODULE ROM_ONLY SRAM_PASS SRAM_FAIL | --control swapped-color|wrong-format MODULE\n");
    return 2;
  }
  expected_mask = wrong_mask != 0u ? MOCK_INPUT_WRONG : MOCK_INPUT_PASS;
  if (!load_bytes(argv[2], g_content, sizeof g_content, &content_size) || content_size == 0u ||
      content_size > (size_t)UINT32_MAX) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-content-read\n");
    return 2;
  }
  g_content_size = content_size;
  reset_mock_state(expected_mask);
  if (!load_expected(expected_mask)) return 1;
  if (!check_report(wrong_mask)) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-oracle-guest-report\n");
    return 1;
  }
  module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (module == NULL) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-module-load %s\n", dlerror());
    return 1;
  }
  if (!load_api(module, &api)) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-module-symbol\n");
    (void)dlclose(module);
    return 1;
  }
  if (api.api_version() != RETRO_API_VERSION) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-api-version\n");
    (void)dlclose(module);
    return 1;
  }
  api.get_system_info(&system);
  if (system.library_name == NULL || strcmp(system.library_name, "Superfriendo") != 0 ||
      system.library_version == NULL || strcmp(system.library_version, "experimental local core") != 0 ||
      system.valid_extensions == NULL || strcmp(system.valid_extensions, "sfc|smc") != 0 ||
      system.need_fullpath || system.block_extract) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-system-info\n");
    (void)dlclose(module);
    return 1;
  }
  api.set_environment(mock_environment);
  api.init();
  game.path = NULL;
  game.data = g_content;
  game.size = g_content_size;
  game.meta = NULL;
  if (!api.load_game(&game) || g_mock.pixel_format_calls != 1u || g_mock.pixel_format_ok != 1u ||
      api.get_region() != RETRO_REGION_NTSC || !check_api_info(&api)) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-load-or-av-info\n");
    api.deinit();
    (void)dlclose(module);
    return 1;
  }
  /* Deliberately register callbacks after a successful load, before the first retro_run. */
  api.set_video_refresh(mock_video);
  api.set_audio_sample(NULL);
  api.set_audio_sample_batch(mock_audio_batch);
  api.set_input_poll(mock_input_poll);
  api.set_input_state(mock_input_state);
  api.set_controller_port_device(0u, RETRO_DEVICE_JOYPAD);
  for (frame = 0u; frame < MOCK_FRAMES; ++frame) run_mock(&api);
  if (g_mock.video_calls != MOCK_FRAMES || g_mock.duplicate_video_calls != 0u ||
      g_mock.input_poll_calls != MOCK_FRAMES || g_mock.input_state_calls != MOCK_FRAMES * 12u ||
      g_mock.invalid_input_queries != 0u || g_mock.audio_batch_calls != MOCK_FRAMES ||
      !check_callback_order(MOCK_FRAMES) ||
      g_mock.audio_offered_frames != g_expected_audio_frames ||
      g_mock.audio_accepted_frames != g_expected_audio_frames ||
      g_mock.audio_captured_frames != (size_t)g_expected_audio_frames || g_mock.callback_errors != 0u ||
      memcmp(g_mock.audio, g_expected_audio, (size_t)g_expected_audio_bytes) != 0 ||
      !check_logs(expected_mask)) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-callback-or-log callbacks=%" PRIu32
                    " poll=%" PRIu32 " state=%" PRIu32 " audio=%" PRIu64 "/%" PRIu64 "\n",
            g_mock.video_calls, g_mock.input_poll_calls, g_mock.input_state_calls,
            g_mock.audio_accepted_frames, g_expected_audio_frames);
    api.deinit();
    (void)dlclose(module);
    return 1;
  }
  for (frame = 0u; frame < MOCK_FRAMES; ++frame) {
    uint32_t y;
    for (y = 0u; y < MOCK_HEIGHT; ++y) {
      const uint8_t *raw_row = &g_expected[frame].video[(size_t)y * MOCK_RAW_STRIDE];
      uint32_t x;
      for (x = 0u; x < MOCK_WIDTH; ++x) {
        uint16_t raw = read_u16le(&raw_row[(size_t)x * 2u]);
        uint32_t expected_xrgb = to_xrgb(raw);
        if ((raw & UINT16_C(0x8000)) != 0u ||
            g_mock.xrgb[frame][(size_t)y * MOCK_WIDTH + x] != expected_xrgb) {
          fprintf(stderr, "FAIL-REASON: libretro.contract-xrgb frame=%" PRIu32 " x=%" PRIu32 " y=%" PRIu32 "\n",
                  frame, x, y);
          api.deinit();
          (void)dlclose(module);
          return 1;
        }
      }
    }
  }
  if (wrong_mask == 0u && !compare_headless(argv[3])) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-headless-streams\n");
    api.deinit();
    (void)dlclose(module);
    return 1;
  }
  if (!write_capture_files(argv[4])) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-capture-write\n");
    api.deinit();
    (void)dlclose(module);
    return 1;
  }
  printf("MOCK-RESULT guest-version=%u guest-verdict=0x%04x guest-failures=0x%04x manual=0x%04x auto=0x%04x"
         " frames=%" PRIu32 " video-callbacks=%" PRIu32 " audio-offered=%" PRIu64
         " audio-accepted=%" PRIu64 " input-mask=0x%04" PRIx32 "\n",
         (unsigned)g_expected[1].report[0], (unsigned)read_u16le(&g_expected[1].report[1]),
         (unsigned)read_u16le(&g_expected[1].report[3]), (unsigned)read_u16le(&g_expected[1].report[5]),
         (unsigned)read_u16le(&g_expected[1].report[7]), MOCK_FRAMES, g_mock.video_calls,
         g_mock.audio_offered_frames, g_mock.audio_accepted_frames, expected_mask);
  if (wrong_mask != 0u) {
    printf("CONTROL: wrong-mask reached guest input assertion and callbacks continued\n");
    printf("FAIL-REASON: libretro.contract-control-detected\n");
    api.deinit();
    (void)dlclose(module);
    return 1;
  }
  if (!check_report(0u)) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-guest-verdict\n");
    api.deinit();
    (void)dlclose(module);
    return 1;
  }
  printf("PASS: exact module matched the public facade and moved headless output\n");
  api.deinit();
  if (dlclose(module) != 0) {
    fprintf(stderr, "FAIL-REASON: libretro.contract-module-close\n");
    return 1;
  }
  return 0;
}
