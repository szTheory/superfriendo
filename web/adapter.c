// SPDX-License-Identifier: Apache-2.0
/*
 * web/adapter.c - the lf_* adapter over the public superfriendo facade. web/build.sh compiles it with libfuturo's
 * browser bridge into libfuturo-snes.wasm. One lf_advance is one completed frame. Single instance, host serialized.
 * This is an owner-local test module: no accuracy, compatibility or timing claim.
 */
#include <libfuturo/libfuturo.h>
#include <superfriendo/superfriendo.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if !defined(LF_BUILD_ID)
#define LF_BUILD_ID "unversioned"
#endif

/* The bridge copies ids into 48-byte buffers. */
#define PROFILE_ID "superfriendo-snes-ntsc-v1"
#define CONFIGURATION_ID "superfriendo-snes-default"
#define CORE_ID "superfriendo"
/* The save of a battery cartridge: its raw RAM, not the facade's framed file. */
#define MEDIA_IDENTITY "superfriendo-snes-sram-v1"
/* The save state envelope, little-endian: the magic; the version at 8; the resampler position at 12 and its previous
   left and right samples at 16 and 18; zero from 20; the facade snapshot from 32. */
#define STATE_MAGIC "SFWSNAP1"
#define STATE_VERSION 1u
/* The power-on seed of the speed probe: results repeat from run to run. */
#define SEED UINT64_C(0x0123456789abcdef)
/* The largest clock, frame count and applied-input count a restored state may hold. No run of this module comes near it
   (the core's run targets end at 2^62 master clocks); a counter closer to overflow would pass one trial frame and fail
   later. The core itself keeps the audio sample count at or below the clock. */
#define MAX_RESTORED_COUNT (UINT64_C(1) << 61)

enum {
  WIDTH = 256,
  HEIGHT = 224,
  STRIDE = WIDTH * 3,
  INPUT_MASK = 0x0FFF,
  /* One NTSC frame in master clocks (262 lines of 1364). 236250000 / 11 / 357368 gives the declared frame rate. */
  FRAME_CLOCKS = 357368,
  /* Advance calls allowed for one frame: one completes it, a second covers a target that falls just short. */
  MAX_CALLS_PER_FRAME = 4,
  /* 32 kHz sample frames staged for one video frame (about 534). */
  IN_FRAMES = 1024,
  /* Scalar output bound: ceil(IN_FRAMES * 3 / 2) stereo frames. */
  MAX_OUT_SAMPLES = 3072,
  /* A copier prefix, and the content cap: a full-size image with one. */
  COPIER_BYTES = 512,
  MAX_CONTENT_BYTES = SUPERFRIENDO_S0_MAX_CONTENT_BYTES + COPIER_BYTES,
  /* The largest cartridge RAM the battery profile loads. */
  MAX_MEDIA_BYTES = 32768,
  STATE_HEADER_BYTES = 32,
  STATE_BYTES = STATE_HEADER_BYTES + SUPERFRIENDO_S0_SNAPSHOT_BYTES
};

struct lf_instance {
  superfriendo_machine *machine; /* NULL until a successful load */
  /* A second machine with the same content, for content that has save states, else NULL. A restore goes to it and
     runs a frame there first, so `machine` is never given a state the adapter cannot run. */
  superfriendo_machine *scratch;
  uint64_t ticks;                /* master clocks at the last advance: the next input timestamp */
  uint64_t frames;               /* completed frames */
  uint32_t buttons;              /* pending logical input */
  int halted;                    /* the core recorded a fault; it is not called again */
  int advanced;                  /* guest time has passed: a save is no longer imported */
  uint64_t media_generation;     /* counts the copies that found the guest had changed the RAM */
  /* 32000 -> 48000 resampler: the next output position after prev in thirds of an input sample, and prev. */
  uint32_t pos;
  int32_t prev_left;
  int32_t prev_right;
  uint32_t in_frames;                 /* sample frames in `in` from the last completed advance */
  uint8_t in[IN_FRAMES * 4];          /* one frame of S16LE stereo at 32 kHz */
  uint8_t scratch_in[IN_FRAMES * 4];  /* the same for the trial frame of a restore */
  uint8_t video[WIDTH * HEIGHT * 2]; /* one frame of 15-bit little-endian pixels */
  uint8_t media_shadow[MAX_MEDIA_BYTES]; /* the cartridge RAM as of the load, import or last copy */
};

/* The instance of the last completed advance, for the two read-only exports web/check.mjs compares with the native
   reference. The host serializes a single instance. */
static const lf_instance *g_staged;

/* The 32 kHz S16LE stereo bytes the last completed advance resampled from, and their count in sample frames. */
EMSCRIPTEN_KEEPALIVE const uint8_t *superfriendo_web_native_audio(void) {
  return g_staged != NULL ? g_staged->in : NULL;
}

EMSCRIPTEN_KEEPALIVE uint32_t superfriendo_web_native_audio_frames(void) {
  return g_staged != NULL ? g_staged->in_frames : 0u;
}

/* Facade allocator hooks: the machine needs 16-byte aligned memory, which malloc does not give under emcc. */
static void *hook_alloc(void *context, uint32_t bytes) {
  (void)context;
  return aligned_alloc(16u, ((size_t)bytes + 15u) & ~(size_t)15u);
}

static void hook_free(void *context, void *ptr, uint32_t bytes) {
  (void)context;
  (void)bytes;
  free(ptr);
}

static lf_status map_status(superfriendo_status status) {
  switch (status) {
    case SUPERFRIENDO_OK: return LF_OK;
    case SUPERFRIENDO_UNSUPPORTED: return LF_UNSUPPORTED;
    case SUPERFRIENDO_BUFFER_TOO_SMALL: return LF_BUFFER_TOO_SMALL;
    case SUPERFRIENDO_RESOURCE_EXHAUSTED: return LF_RESOURCE_EXHAUSTED;
    default: return LF_INVALID_ARGUMENT;
  }
}

/* The loaded cartridge RAM. LF_INVALID_ARGUMENT before a load, LF_UNSUPPORTED without battery RAM. */
static lf_status cartridge_ram(lf_instance *instance, uint8_t **bytes, uint32_t *size) {
  superfriendo_status status;
  if (instance == NULL || instance->machine == NULL) return LF_INVALID_ARGUMENT;
  status = superfriendo_sram_view(instance->machine, bytes, size);
  if (status != SUPERFRIENDO_OK) return map_status(status);
  return *size <= MAX_MEDIA_BYTES ? LF_OK : LF_UNSUPPORTED;
}

lf_status lf_get_profile(const char *profile_id, const char *configuration_id, lf_profile *out) {
  if (profile_id == NULL || out == NULL || out->struct_size != sizeof(*out)) return LF_INVALID_ARGUMENT;
  if (strcmp(profile_id, PROFILE_ID) != 0 ||
      (configuration_id != NULL && strcmp(configuration_id, CONFIGURATION_ID) != 0)) {
    return LF_UNSUPPORTED;
  }
  *out = (lf_profile){
      .struct_size = sizeof(*out),
      .profile_id = PROFILE_ID,
      .core_id = CORE_ID,
      .build_id = LF_BUILD_ID,
      .api_revision = 1u,
      .behavior_revision = 1u,
      .input_mask = INPUT_MASK,
      .max_work_units = 1u,
      .max_guest_units = 1u,
      .atomic_quantum_units = 1u,
      .time_unit = LF_TIME_FRAME,
      .input_sampling = LF_INPUT_AT_ADVANCE_START,
      .video_format = LF_VIDEO_RGB24,
      .audio_encoding = LF_AUDIO_S16_NATIVE,
      .audio_layout = LF_AUDIO_INTERLEAVED,
      .video_width = WIDTH,
      .video_height = HEIGHT,
      .video_bytes_per_pixel = 3u,
      .audio_rate_numerator = 48000u,
      .audio_rate_denominator = 1u,
      .audio_channels = 2u,
      .min_video_stride_bytes = STRIDE,
      .max_audio_samples_per_call = MAX_OUT_SAMPLES,
      .max_content_bytes = MAX_CONTENT_BYTES,
      .effective_configuration_id = CONFIGURATION_ID,
      .frame_rate_numerator = 236250000u,
      .frame_rate_denominator = 3931048u,
      .pixel_aspect_numerator = 8u,
      .pixel_aspect_denominator = 7u,
  };
  return LF_OK;
}

lf_status lf_create(const char *profile_id, const lf_create_options *options, lf_instance **out) {
  if (profile_id == NULL || out == NULL) return LF_INVALID_ARGUMENT;
  *out = NULL;
  if (options != NULL || strcmp(profile_id, PROFILE_ID) != 0) return LF_UNSUPPORTED;
  *out = calloc(1u, sizeof(**out));
  return *out != NULL ? LF_OK : LF_RESOURCE_EXHAUSTED;
}

lf_status lf_destroy(lf_instance **owned) {
  if (owned == NULL) return LF_INVALID_ARGUMENT;
  if (*owned == NULL) return LF_OK;
  if (g_staged == *owned) g_staged = NULL;
  (void)superfriendo_destroy(&(*owned)->machine);
  (void)superfriendo_destroy(&(*owned)->scratch);
  free(*owned);
  *owned = NULL;
  return LF_OK;
}

/* A machine of `profile` with the content loaded. On failure nothing is left allocated and *out stays NULL. */
static superfriendo_status open_machine(const char *profile, const uint8_t *content, uint32_t size,
                                        superfriendo_machine **out) {
  const superfriendo_allocator allocator = {NULL, hook_alloc, hook_free};
  superfriendo_status status = superfriendo_create(profile, &allocator, out, NULL);
  if (status != SUPERFRIENDO_OK) return status;
  status = superfriendo_load(*out, content, size, SEED, NULL);
  if (status != SUPERFRIENDO_OK) (void)superfriendo_destroy(out);
  return status;
}

lf_status lf_load(lf_instance *instance, const lf_load_request *request, lf_load_result *out) {
  /* This order is required: the battery profile also accepts a cartridge without RAM, and a machine of that
     profile has no save state. */
  static const char *const profiles[] = {"s0-ntsc-lorom", "s0-ntsc-lorom-sram"};
  const uint8_t *content;
  size_t size;
  size_t k;
  superfriendo_machine *machine = NULL;
  superfriendo_status status = SUPERFRIENDO_UNSUPPORTED;
  uint8_t *ram;
  uint32_t ram_bytes;
  if (instance == NULL || request == NULL || out == NULL || request->struct_size != sizeof(*request) ||
      out->struct_size != sizeof(*out) || request->content_data == NULL || request->content_size_bytes == 0u) {
    return LF_INVALID_ARGUMENT;
  }
  *out = (lf_load_result){.struct_size = sizeof(*out)};
  if (request->configuration_id != NULL && strcmp(request->configuration_id, CONFIGURATION_ID) != 0) {
    return LF_UNSUPPORTED;
  }
  if (request->content_size_bytes > MAX_CONTENT_BYTES) return LF_LIMIT_EXCEEDED;
  if (instance->machine != NULL) return LF_INVALID_ARGUMENT;
  /* The core applies its 4 MiB cap before it strips a copier prefix, so a full-size image with one is stripped here.
     Smaller prefixed files go through unchanged. The result reports the original size. */
  content = request->content_data;
  size = request->content_size_bytes;
  if (size > SUPERFRIENDO_S0_MAX_CONTENT_BYTES && (size & 0x7FFFu) == COPIER_BYTES) {
    content += COPIER_BYTES;
    size -= COPIER_BYTES;
  }
  for (k = 0u; k < sizeof(profiles) / sizeof(profiles[0]); k++) {
    status = open_machine(profiles[k], content, (uint32_t)size, &machine);
    if (status != SUPERFRIENDO_UNSUPPORTED) break;
  }
  if (status != SUPERFRIENDO_OK) return map_status(status);
  /* Only the first profile has save states, so only its restore needs the scratch machine. */
  if (k == 0u) {
    status = open_machine(profiles[0], content, (uint32_t)size, &instance->scratch);
    if (status != SUPERFRIENDO_OK) {
      (void)superfriendo_destroy(&machine);
      return map_status(status);
    }
  }
  instance->machine = machine;
  if (cartridge_ram(instance, &ram, &ram_bytes) == LF_OK) memcpy(instance->media_shadow, ram, ram_bytes);
  out->loaded = 1u;
  out->content_size_bytes = request->content_size_bytes;
  out->effective_configuration_id = CONFIGURATION_ID;
  return LF_OK;
}

lf_status lf_set_input(lf_instance *instance, const lf_input *input) {
  if (instance == NULL || input == NULL || input->struct_size != sizeof(*input) ||
      (input->buttons & ~(uint32_t)INPUT_MASK) != 0u) {
    return LF_INVALID_ARGUMENT;
  }
  instance->buttons = input->buttons;
  return LF_OK;
}

static int32_t sample_le(const uint8_t *bytes) {
  const uint32_t value = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8);
  return value >= 0x8000u ? (int32_t)value - 0x10000 : (int32_t)value;
}

/* Integer linear interpolation 32000 -> 48000 over the staged input. Returns the scalar count written. */
static size_t resample(lf_instance *instance, uint32_t in_frames, int16_t *out) {
  size_t count = 0u;
  uint32_t k;
  for (k = 0u; k < in_frames; k++) {
    const int32_t left = sample_le(instance->in + 4u * k);
    const int32_t right = sample_le(instance->in + 4u * k + 2u);
    while (instance->pos < 3u) {
      out[count++] = (int16_t)(instance->prev_left + (left - instance->prev_left) * (int32_t)instance->pos / 3);
      out[count++] = (int16_t)(instance->prev_right + (right - instance->prev_right) * (int32_t)instance->pos / 3);
      instance->pos += 2u;
    }
    instance->pos -= 3u;
    instance->prev_left = left;
    instance->prev_right = right;
  }
  return count;
}

/* 15-bit r | g << 5 | b << 10 to RGB24, each component (v << 3) | (v >> 2). */
static void expand_video(const uint8_t *in, uint8_t *out, size_t stride) {
  uint32_t x;
  uint32_t y;
  for (y = 0u; y < HEIGHT; y++) {
    uint8_t *row = out + y * stride;
    for (x = 0u; x < WIDTH; x++) {
      const uint8_t *pixel = in + 2u * (y * WIDTH + x);
      const uint32_t value = (uint32_t)pixel[0] | ((uint32_t)pixel[1] << 8);
      const uint32_t r = value & 31u;
      const uint32_t g = (value >> 5) & 31u;
      const uint32_t b = (value >> 10) & 31u;
      row[3u * x] = (uint8_t)((r << 3) | (r >> 2));
      row[3u * x + 1u] = (uint8_t)((g << 3) | (g >> 2));
      row[3u * x + 2u] = (uint8_t)((b << 3) | (b >> 2));
    }
  }
}

/* Advances `machine` until it has completed one frame more than *frames: the frame step of lf_advance and of the trial
   run of a restore. The 32 kHz bytes of every call go to `staged` (IN_FRAMES sample frames) and *ticks follows every
   call; *frames and *staged_frames are written when the frame is complete. A core fault sets *halted and is LF_OK:
   BAD_STATE alone is not a halt, only a recorded fault code is. */
static lf_status run_frame(superfriendo_machine *machine, uint8_t *staged, uint64_t *ticks, uint64_t *frames,
                           uint32_t *staged_frames, int *halted) {
  const uint64_t target_frames = *frames + 1u;
  superfriendo_progress progress;
  uint32_t count = 0u;
  uint32_t needed = 0u;
  int calls = 0;
  do {
    superfriendo_audio_desc audio;
    superfriendo_status status;
    if (calls++ == MAX_CALLS_PER_FRAME) return LF_LIMIT_EXCEEDED;
    status = superfriendo_advance(machine, FRAME_CLOCKS, &progress);
    if (status != SUPERFRIENDO_OK) {
      superfriendo_fault_info fault;
      if (status == SUPERFRIENDO_BAD_STATE && superfriendo_read_fault(machine, &fault) == SUPERFRIENDO_OK &&
          fault.code != SUPERFRIENDO_FAULT_NONE) {
        *halted = 1;
        return LF_OK;
      }
      return map_status(status);
    }
    *ticks = progress.ticks;
    /* The audio read covers only the last advance, so it follows every call. A full staging buffer fails. */
    status = superfriendo_read_audio(machine, &audio, staged + 4u * count, (IN_FRAMES - count) * 4u, &needed);
    if (status == SUPERFRIENDO_BUFFER_TOO_SMALL) return LF_LIMIT_EXCEEDED;
    if (status != SUPERFRIENDO_OK) return map_status(status);
    count += audio.samples;
  } while (progress.frames < target_frames);
  *frames = progress.frames;
  *staged_frames = count;
  return LF_OK;
}

lf_status lf_advance(lf_instance *instance, const lf_run_request *request, lf_run_result *out) {
  superfriendo_video_desc video;
  superfriendo_status status;
  lf_status step;
  uint32_t in_frames = 0u;
  uint32_t needed = 0u;
  if (out == NULL || out->struct_size != sizeof(*out)) return LF_INVALID_ARGUMENT;
  *out = (lf_run_result){
      .struct_size = sizeof(*out),
      .stop_reason = LF_STOP_REJECTED,
      .time_unit = LF_TIME_FRAME,
      .core_tick_time_unit = LF_TIME_FRAME,
      .video_format = LF_VIDEO_RGB24,
      .audio_encoding = LF_AUDIO_S16_NATIVE,
      .audio_layout = LF_AUDIO_INTERLEAVED,
      .video_width = WIDTH,
      .video_height = HEIGHT,
      .audio_rate_numerator = 48000u,
      .audio_rate_denominator = 1u,
      .audio_channels = 2u,
  };
  if (instance == NULL || request == NULL || request->struct_size != sizeof(*request) || instance->machine == NULL) {
    return LF_INVALID_ARGUMENT;
  }
  out->requested_units = request->work_units;
  out->video_stride_bytes = request->video_stride_bytes;
  out->cumulative_units = instance->frames;
  if (request->work_units == 0u) {
    out->stop_reason = instance->halted ? LF_STOP_CORE_HALTED : LF_STOP_BUDGET_REACHED;
    return LF_OK;
  }
  if (instance->halted) {
    out->stop_reason = LF_STOP_CORE_HALTED;
    return LF_OK;
  }
  if (request->work_units > 1u) return LF_LIMIT_EXCEEDED;
  if (request->video_data == NULL || request->audio_data == NULL || request->video_stride_bytes < STRIDE) {
    return LF_INVALID_ARGUMENT;
  }
  if (request->video_capacity_bytes / HEIGHT < request->video_stride_bytes ||
      request->audio_capacity_samples < MAX_OUT_SAMPLES) {
    return LF_BUFFER_TOO_SMALL;
  }

  status = superfriendo_set_input(instance->machine, 0u, instance->buttons, instance->ticks);
  if (status != SUPERFRIENDO_OK) return map_status(status);
  instance->advanced = 1;
  instance->in_frames = 0u; /* the staging buffer is being overwritten */
  step = run_frame(instance->machine, instance->in, &instance->ticks, &instance->frames, &in_frames, &instance->halted);
  if (step != LF_OK) return step;
  if (instance->halted) {
    out->stop_reason = LF_STOP_CORE_HALTED;
    return LF_OK;
  }
  instance->in_frames = in_frames;
  g_staged = instance;

  status = superfriendo_read_video(instance->machine, &video, instance->video, sizeof(instance->video), &needed);
  if (status != SUPERFRIENDO_OK) return map_status(status);
  expand_video(instance->video, request->video_data, request->video_stride_bytes);

  out->actual_units = 1u;
  out->sampled_buttons = instance->buttons;
  out->video_valid = 1u;
  out->audio_valid = 1u;
  out->cumulative_units = instance->frames;
  out->stop_reason = LF_STOP_BUDGET_REACHED;
  out->video_extent_bytes = request->video_stride_bytes * HEIGHT;
  out->audio_produced_samples = resample(instance, in_frames, request->audio_data);
  return LF_OK;
}

/* The player saves when the generation moves, so a copy compares the RAM with what it last saw. A core halt does not
   take the save away: the copy still returns the RAM (LC-HOST-01, the current persistent media span). */
lf_status lf_copy_media(lf_instance *instance, uint8_t *destination, size_t capacity_bytes, lf_media_info *out) {
  uint8_t *ram;
  uint32_t size;
  lf_status status;
  if (destination == NULL || out == NULL || out->struct_size != sizeof(*out)) return LF_INVALID_ARGUMENT;
  status = cartridge_ram(instance, &ram, &size);
  if (status != LF_OK) return status;
  if (capacity_bytes < size) return LF_BUFFER_TOO_SMALL;
  if (memcmp(instance->media_shadow, ram, size) != 0) {
    memcpy(instance->media_shadow, ram, size);
    instance->media_generation++;
  }
  memcpy(destination, ram, size);
  *out = (lf_media_info){.struct_size = sizeof(*out),
                         .identity = MEDIA_IDENTITY,
                         .extent_bytes = size,
                         .guest_generation = instance->media_generation};
  return LF_OK;
}

/* A save is taken only before the first advance: the RAM view itself has no time gate. An advance that halted counts.
   An import is not a guest write, so the generation stays. Every refusal leaves the RAM unchanged. */
lf_status lf_import_media(lf_instance *instance, const char *identity, const uint8_t *source, size_t extent_bytes) {
  uint8_t *ram;
  uint32_t size;
  lf_status status;
  if (instance == NULL || identity == NULL || source == NULL || instance->advanced) return LF_INVALID_ARGUMENT;
  status = cartridge_ram(instance, &ram, &size);
  if (status != LF_OK) return status;
  if (strcmp(identity, MEDIA_IDENTITY) != 0) return LF_UNSUPPORTED;
  if (extent_bytes != size) return LF_INVALID_ARGUMENT;
  memcpy(ram, source, size);
  memcpy(instance->media_shadow, source, size);
  return LF_OK;
}

static uint32_t read_le(const uint8_t *bytes, uint32_t count) {
  uint32_t value = 0u;
  while (count > 0u) value = (value << 8) | bytes[--count];
  return value;
}

static void write_le(uint8_t *bytes, uint32_t value, uint32_t count) {
  uint32_t k;
  for (k = 0u; k < count; k++) bytes[k] = (uint8_t)(value >> (8u * k));
}

/* The facade is asked first: a battery-profile machine has no snapshot. A halted machine has no state either. */
lf_status lf_get_snapshot_size(lf_instance *instance, size_t *required_bytes) {
  superfriendo_status status;
  uint32_t needed = 0u;
  if (instance == NULL || required_bytes == NULL || instance->machine == NULL) return LF_INVALID_ARGUMENT;
  if (instance->halted) return LF_UNSUPPORTED;
  status = superfriendo_snapshot(instance->machine, NULL, 0u, &needed);
  if (status != SUPERFRIENDO_OK) return map_status(status);
  *required_bytes = STATE_BYTES;
  return LF_OK;
}

lf_status lf_capture_snapshot(lf_instance *instance, uint8_t *destination, size_t capacity_bytes) {
  superfriendo_status status;
  size_t required = 0u;
  uint32_t needed = 0u;
  const lf_status eligible = lf_get_snapshot_size(instance, &required);
  if (eligible != LF_OK) return eligible;
  if (destination == NULL) return LF_INVALID_ARGUMENT;
  if (capacity_bytes < required) return LF_BUFFER_TOO_SMALL;
  status = superfriendo_snapshot(instance->machine, destination + STATE_HEADER_BYTES, SUPERFRIENDO_S0_SNAPSHOT_BYTES,
                                 &needed);
  if (status != SUPERFRIENDO_OK) return map_status(status);
  memset(destination, 0, STATE_HEADER_BYTES);
  memcpy(destination, STATE_MAGIC, 8u);
  write_le(destination + 8, STATE_VERSION, 4u);
  write_le(destination + 12, instance->pos, 4u);
  write_le(destination + 16, (uint32_t)instance->prev_left, 2u);
  write_le(destination + 18, (uint32_t)instance->prev_right, 2u);
  return LF_OK;
}

/* Whether the adapter can run from the state the scratch machine now holds: one frame, by the calls lf_advance
   makes. Nothing of the instance that a caller can observe is touched. */
static int runs_a_frame(lf_instance *instance, const superfriendo_progress *restored) {
  superfriendo_video_desc video;
  uint64_t ticks = restored->ticks;
  uint64_t frames = restored->frames;
  uint32_t staged_frames = 0u;
  uint32_t needed = 0u;
  int halted = 0;
  if (superfriendo_set_input(instance->scratch, 0u, 0u, ticks) != SUPERFRIENDO_OK) return 0;
  if (run_frame(instance->scratch, instance->scratch_in, &ticks, &frames, &staged_frames, &halted) != LF_OK || halted) {
    return 0;
  }
  return superfriendo_read_video(instance->scratch, &video, instance->video, sizeof(instance->video), &needed) ==
         SUPERFRIENDO_OK;
}

/* The facade's CRC is forgeable and its range checks accept states this adapter cannot run: input queued for the
   future, a full input queue, a counter about to overflow, a frame that never ends. So after the envelope checks the
   state goes to the scratch machine and is run there, and only a state that passed reaches the machine. The adapter's
   own state is committed last. So every refusal leaves the machine and the resampler as they were. */
lf_status lf_restore_snapshot(lf_instance *instance, const uint8_t *source, size_t extent_bytes) {
  static const uint8_t zero[STATE_HEADER_BYTES - 20];
  superfriendo_progress progress;
  size_t required = 0u;
  uint32_t pos;
  const lf_status eligible = lf_get_snapshot_size(instance, &required);
  if (eligible != LF_OK) return eligible;
  if (source == NULL || extent_bytes != required || memcmp(source, STATE_MAGIC, 8u) != 0 ||
      read_le(source + 8, 4u) != STATE_VERSION || memcmp(source + 20, zero, sizeof(zero)) != 0) {
    return LF_INVALID_ARGUMENT;
  }
  pos = read_le(source + 12, 4u);
  if (pos > 1u) return LF_INVALID_ARGUMENT;
  if (superfriendo_restore(instance->scratch, source + STATE_HEADER_BYTES, SUPERFRIENDO_S0_SNAPSHOT_BYTES, NULL,
                           &progress) != SUPERFRIENDO_OK ||
      progress.ticks > MAX_RESTORED_COUNT || progress.frames > MAX_RESTORED_COUNT ||
      progress.events_applied > MAX_RESTORED_COUNT ||
      !runs_a_frame(instance, &progress) ||
      superfriendo_restore(instance->machine, source + STATE_HEADER_BYTES, SUPERFRIENDO_S0_SNAPSHOT_BYTES, NULL,
                           &progress) != SUPERFRIENDO_OK) {
    return LF_INVALID_ARGUMENT;
  }
#if defined(SUPERFRIENDO_WEB_TEST_DROP_RESAMPLER_STATE)
  /* Test builds only (build.sh --test-drop-resampler-state): the resampler stays at its load state, so the state
     check has something that must fail. */
  instance->pos = 0u;
  instance->prev_left = 0;
  instance->prev_right = 0;
#else
  instance->pos = pos;
  instance->prev_left = sample_le(source + 16);
  instance->prev_right = sample_le(source + 18);
#endif
  instance->ticks = progress.ticks;
  instance->frames = progress.frames;
  instance->advanced = 1;
  return LF_OK;
}
