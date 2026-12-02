/*
 * SCRATCH, NON-QUALIFYING, NOT PART OF THE PRODUCT (Superfriendo Phase 5, LFU-01..03). Newly authored; uses only
 * the public libfuturo.h types and the public xkq.h. Carries ONE profile (s0-ntsc-lorom,
 * hardware_accuracy=model-not-qualified, silent-count audio, ipl=not-executed) and ONE content (s0-diag-pass).
 * Every mapping that bends a libfuturo field is a PROFILE RULE listed in docs/libfuturo-proof/GAP-LIST.md.
 *
 *  PR-time    work unit = one requested master clock (1..1364 per call); lf_time_unit has no master-clock value so
 *             LF_TIME_SYNTHETIC_STEP is the profile-defined label. cumulative_units = master-clock ticks.
 *  PR-input   lf_input.buttons = 12-bit active-high standard-pad mask (xkq port 0). A changed mask is forwarded
 *             with timestamp = the master clock at the START of the next advance. Exact timestamps cannot be given.
 *  PR-video   LF_VIDEO_RGB24, 256 x 224. Each xkq 15-bit pixel (red | green<<5 | blue<<10, bit 15 clear) maps to
 *             RGB24 by 5-to-8-bit replication, which is invertible (value>>3), so the mapping is lossless. A pixel
 *             with bit 15 set is refused as an adapter fault. Video is valid only on a frame-completing advance.
 *  PR-audio   S16 interleaved stereo, 32000/1; audio_produced_samples counts scalar values (2 per frame); a call may
 *             produce 0 values with audio_valid = 1.
 *  PR-config  lf_load_request.configuration_id carries the power-on seed: NULL or "xkq-s0-default" = seed 0,
 *             "xkq-s0-seed-<16 lowercase hex>" = that seed (lf_load_request has no seed slot).
 */
#include "xkq_adapter.h"

#include <xkq/xkq.h>

#include <stdint.h>
#include <string.h>

#ifndef LF_XKQ_BUILD_ID
#define LF_XKQ_BUILD_ID "unverified"
#endif

#define XQ_INPUT_MASK UINT32_C(0x00000FFF)
#define XQ_VIDEO_WIDTH 256U
#define XQ_VIDEO_HEIGHT 224U
#define XQ_VIDEO_SRC_ROW 512U /* xkq bytes per row */
#define XQ_VIDEO_ROW_BYTES (XQ_VIDEO_WIDTH * 3U) /* RGB24 row */
#define XQ_VIDEO_BYTES (XQ_VIDEO_SRC_ROW * XQ_VIDEO_HEIGHT)
#define XQ_MAX_WORK_UNITS 1364U /* one candidate scanline of master clocks */
#define XQ_MAX_OVERSHOOT_UNITS 256U
#define XQ_MAX_AUDIO_VALUES 128U /* scalar int16 values per call (64 stereo frames) */
#define XQ_MAX_CONTENT_BYTES XKQ_S0_MAX_CONTENT_BYTES
#define XQ_CONFIG_DEFAULT "xkq-s0-default"
#define XQ_CONFIG_SEED_PREFIX "xkq-s0-seed-"

static const char k_profile_id[] = "xkq-s0-ntsc-lorom-v0";
static const char k_core_id[] = "xkq-scratch";
static const char k_build_id[] = "xkq-scratch-" LF_XKQ_BUILD_ID;
static const char k_default_configuration[] = XQ_CONFIG_DEFAULT;

struct lf_xkq_state {
  lf_allocate_fn allocate;
  lf_deallocate_fn deallocate;
  void *allocator_context;
  xkq_machine *core;
  uint8_t *video_scratch;
  int loaded;
  int positive_advance_started;
  size_t content_size_bytes;
  char effective_configuration[48];
  uint32_t pending_buttons;
  uint32_t forwarded_buttons;
  uint64_t ticks;
  uint64_t frames;
};

static void *core_allocate(void *ctx, uint32_t bytes) {
  lf_xkq_state *state = ctx;
  return state->allocate(state->allocator_context, (size_t)bytes);
}

static void core_deallocate(void *ctx, void *ptr, uint32_t bytes) {
  lf_xkq_state *state = ctx;
  (void)bytes;
  state->deallocate(state->allocator_context, ptr);
}

static lf_status map_core_status(xkq_status status) {
  switch (status) {
    case XKQ_OK: return LF_OK;
    case XKQ_UNSUPPORTED: return LF_UNSUPPORTED;
    case XKQ_BUFFER_TOO_SMALL: return LF_BUFFER_TOO_SMALL;
    case XKQ_RESOURCE_EXHAUSTED: return LF_RESOURCE_EXHAUSTED;
    case XKQ_INVALID_ARGUMENT:
    case XKQ_BAD_STATE:
      return LF_INVALID_ARGUMENT;
  }
  return LF_INVALID_ARGUMENT;
}

static int hex_nibble(char c, uint64_t *value) {
  if (c >= '0' && c <= '9') { *value = (uint64_t)(c - '0'); return 1; }
  if (c >= 'a' && c <= 'f') { *value = (uint64_t)(c - 'a') + 10U; return 1; }
  return 0;
}

/* PR-config. Returns 1 and the seed for an accepted selector, else 0. */
static int parse_configuration(const char *configuration_id, uint64_t *seed) {
  const size_t prefix = sizeof(XQ_CONFIG_SEED_PREFIX) - 1U;
  size_t i = 0U;
  uint64_t value = 0U;
  *seed = 0U;
  if (configuration_id == NULL || strcmp(configuration_id, XQ_CONFIG_DEFAULT) == 0) {
    return 1;
  }
  if (strncmp(configuration_id, XQ_CONFIG_SEED_PREFIX, prefix) != 0 || strlen(configuration_id) != prefix + 16U) {
    return 0;
  }
  for (i = 0U; i < 16U; ++i) {
    uint64_t nibble = 0U;
    if (!hex_nibble(configuration_id[prefix + i], &nibble)) { return 0; }
    value = (value << 4U) | nibble;
  }
  *seed = value;
  return 1;
}

lf_status lf_xkq_validate_configuration(const char *configuration_id) {
  uint64_t seed = 0U;
  return parse_configuration(configuration_id, &seed) ? LF_OK : LF_UNSUPPORTED;
}

static void fill_profile(lf_profile *out) {
  *out = (lf_profile){
      .struct_size = sizeof(*out),
      .profile_id = k_profile_id,
      .core_id = k_core_id,
      .build_id = k_build_id,
      .api_revision = 1U,
      .behavior_revision = 1U,
      .input_mask = XQ_INPUT_MASK,
      .max_work_units = XQ_MAX_WORK_UNITS,
      .max_guest_units = UINT32_MAX,
      .atomic_quantum_units = 1U,
      .max_overshoot_units = XQ_MAX_OVERSHOOT_UNITS,
      .time_unit = LF_TIME_SYNTHETIC_STEP, /* PR-time: profile-defined master clock */
      .input_sampling = LF_INPUT_AT_ADVANCE_START,
      .video_format = LF_VIDEO_RGB24, /* PR-video */
      .audio_encoding = LF_AUDIO_S16_NATIVE,
      .audio_layout = LF_AUDIO_INTERLEAVED,
      .video_width = XQ_VIDEO_WIDTH,
      .video_height = XQ_VIDEO_HEIGHT,
      .video_bytes_per_pixel = 3U,
      .audio_rate_numerator = XKQ_S0_AUDIO_RATE_HZ,
      .audio_rate_denominator = 1U,
      .audio_channels = 2U,
      .min_video_stride_bytes = XQ_VIDEO_ROW_BYTES,
      .max_audio_samples_per_call = XQ_MAX_AUDIO_VALUES,
      .media_extent_bytes = 0U,
      .max_content_bytes = XQ_MAX_CONTENT_BYTES,
      .effective_configuration_id = k_default_configuration,
      .frame_rate_numerator = 0U,
      .frame_rate_denominator = 0U,
  };
}

static void fill_run_metadata(lf_run_result *out) {
  out->time_unit = LF_TIME_SYNTHETIC_STEP;
  out->core_tick_time_unit = LF_TIME_SYNTHETIC_STEP;
  out->video_format = LF_VIDEO_RGB24;
  out->audio_encoding = LF_AUDIO_S16_NATIVE;
  out->audio_layout = LF_AUDIO_INTERLEAVED;
  out->video_width = XQ_VIDEO_WIDTH;
  out->video_height = XQ_VIDEO_HEIGHT;
  out->audio_rate_numerator = XKQ_S0_AUDIO_RATE_HZ;
  out->audio_rate_denominator = 1U;
  out->audio_channels = 2U;
}

static void fill_load_result(const lf_xkq_state *state, lf_load_result *out) {
  out->loaded = state != NULL && state->loaded ? 1U : 0U;
  out->content_size_bytes = out->loaded != 0U ? state->content_size_bytes : 0U;
  out->effective_configuration_id = out->loaded != 0U ? state->effective_configuration : NULL;
}

lf_status lf_xkq_query_profile(const char *configuration_id, lf_profile *out) {
  if (out == NULL || out->struct_size != sizeof(*out)) { return LF_INVALID_ARGUMENT; }
  if (lf_xkq_validate_configuration(configuration_id) != LF_OK) { return LF_UNSUPPORTED; }
  fill_profile(out);
  return LF_OK;
}

void lf_xkq_destroy(lf_xkq_state **owned) {
  lf_xkq_state *state = NULL;
  lf_deallocate_fn deallocate = NULL;
  void *allocator_context = NULL;
  if (owned == NULL || *owned == NULL) { return; }
  state = *owned;
  *owned = NULL;
  deallocate = state->deallocate;
  allocator_context = state->allocator_context;
  if (state->core != NULL) { (void)xkq_destroy(&state->core); }
  if (state->video_scratch != NULL) { deallocate(allocator_context, state->video_scratch); }
  deallocate(allocator_context, state);
}

lf_status lf_xkq_create(lf_allocate_fn allocate, lf_deallocate_fn deallocate, void *allocator_context,
                        lf_xkq_state **out) {
  lf_xkq_state *state = NULL;
  xkq_allocator core_alloc;
  const char *refusal = NULL;
  xkq_status core_status = XKQ_OK;
  if (out == NULL) { return LF_INVALID_ARGUMENT; }
  *out = NULL;
  if (allocate == NULL || deallocate == NULL) { return LF_INVALID_ARGUMENT; }
  state = allocate(allocator_context, sizeof(*state));
  if (state == NULL) { return LF_RESOURCE_EXHAUSTED; }
  memset(state, 0, sizeof(*state));
  state->allocate = allocate;
  state->deallocate = deallocate;
  state->allocator_context = allocator_context;
  state->video_scratch = allocate(allocator_context, XQ_VIDEO_BYTES);
  if (state->video_scratch == NULL) {
    lf_xkq_destroy(&state);
    return LF_RESOURCE_EXHAUSTED;
  }
  core_alloc.ctx = state;
  core_alloc.alloc = core_allocate;
  core_alloc.free = core_deallocate;
  core_status = xkq_create("s0-ntsc-lorom", &core_alloc, &state->core, &refusal);
  if (core_status != XKQ_OK) {
    const lf_status mapped = map_core_status(core_status);
    lf_xkq_destroy(&state);
    return mapped;
  }
  *out = state;
  return LF_OK;
}

lf_status lf_xkq_load(lf_xkq_state *state, const lf_load_request *request, lf_load_result *out) {
  uint64_t seed = 0U;
  const char *refusal = NULL;
  xkq_status core_status = XKQ_OK;
  if (out == NULL || out->struct_size != sizeof(*out)) { return LF_INVALID_ARGUMENT; }
  *out = (lf_load_result){.struct_size = sizeof(*out)};
  fill_load_result(state, out);
  if (state == NULL) { return LF_INVALID_ARGUMENT; }
  if (request == NULL || request->struct_size != sizeof(*request) || request->content_data == NULL ||
      request->content_size_bytes == 0U) {
    return LF_INVALID_ARGUMENT;
  }
  if (!parse_configuration(request->configuration_id, &seed)) { return LF_UNSUPPORTED; }
  if (request->content_size_bytes > XQ_MAX_CONTENT_BYTES) { return LF_LIMIT_EXCEEDED; }
  /* Nothing adapter-side changes before xkq_load succeeds; xkq_load itself preserves the session on refusal. */
  core_status = xkq_load(state->core, (const uint8_t *)request->content_data, (uint32_t)request->content_size_bytes,
                         seed, &refusal);
  if (core_status != XKQ_OK) { return map_core_status(core_status); }
  state->loaded = 1;
  state->positive_advance_started = 0;
  state->content_size_bytes = request->content_size_bytes;
  state->pending_buttons = 0U;
  state->forwarded_buttons = 0U;
  state->ticks = 0U;
  state->frames = 0U;
  {
    static const char hex[] = "0123456789abcdef";
    size_t i = 0U;
    const size_t prefix = sizeof(XQ_CONFIG_SEED_PREFIX) - 1U;
    memcpy(state->effective_configuration, XQ_CONFIG_SEED_PREFIX, prefix);
    for (i = 0U; i < 16U; ++i) {
      state->effective_configuration[prefix + i] = hex[(seed >> (60U - 4U * i)) & 0xFU];
    }
    state->effective_configuration[prefix + 16U] = '\0';
  }
  fill_load_result(state, out);
  return LF_OK;
}

lf_status lf_xkq_set_input(lf_xkq_state *state, const lf_input *input) {
  if (state == NULL || input == NULL || input->struct_size != sizeof(*input) ||
      (input->buttons & ~XQ_INPUT_MASK) != 0U) {
    return LF_INVALID_ARGUMENT;
  }
  state->pending_buttons = input->buttons;
  return LF_OK;
}

lf_status lf_xkq_advance(lf_xkq_state *state, const lf_run_request *request, lf_run_result *out) {
  size_t video_extent = 0U;
  size_t y = 0U;
  uint32_t i = 0U;
  xkq_progress progress;
  xkq_video_desc video_desc;
  xkq_audio_desc audio_desc;
  uint8_t audio_bytes[XQ_MAX_AUDIO_VALUES * 2U];
  uint32_t audio_needed = 0U;
  uint32_t video_needed = 0U;
  xkq_status core_status = XKQ_OK;
  int completed_frame = 0;

  if (out == NULL || out->struct_size != sizeof(*out)) { return LF_INVALID_ARGUMENT; }
  *out = (lf_run_result){.struct_size = sizeof(*out), .stop_reason = LF_STOP_REJECTED};
  fill_run_metadata(out);
  if (state != NULL) { out->cumulative_units = state->ticks; }
  if (state == NULL || request == NULL || request->struct_size != sizeof(*request)) { return LF_INVALID_ARGUMENT; }
  out->requested_units = request->work_units;
  out->video_stride_bytes = request->video_stride_bytes;
  if (!state->loaded) { return LF_INVALID_ARGUMENT; }
  if (request->work_units == 0U) {
    out->stop_reason = LF_STOP_BUDGET_REACHED;
    return LF_OK;
  }
  if (request->work_units > XQ_MAX_WORK_UNITS || state->ticks > (uint64_t)UINT32_MAX ||
      (uint64_t)request->work_units > (uint64_t)UINT32_MAX - state->ticks) {
    return LF_LIMIT_EXCEEDED;
  }
  if (request->video_data == NULL || request->audio_data == NULL ||
      request->video_stride_bytes < XQ_VIDEO_ROW_BYTES) {
    return LF_INVALID_ARGUMENT;
  }
  if (request->video_stride_bytes > SIZE_MAX / (XQ_VIDEO_HEIGHT - 1U) ||
      (XQ_VIDEO_HEIGHT - 1U) * request->video_stride_bytes > SIZE_MAX - XQ_VIDEO_ROW_BYTES) {
    return LF_LIMIT_EXCEEDED;
  }
  video_extent = (size_t)(XQ_VIDEO_HEIGHT - 1U) * request->video_stride_bytes + XQ_VIDEO_ROW_BYTES;
  if (request->video_capacity_bytes < video_extent || request->audio_capacity_samples < XQ_MAX_AUDIO_VALUES) {
    return LF_BUFFER_TOO_SMALL;
  }

  /* PR-input: a changed mask is stamped with the clock at the start of this advance. */
  if (state->pending_buttons != state->forwarded_buttons) {
    core_status = xkq_set_input(state->core, 0U, state->pending_buttons, state->ticks);
    if (core_status != XKQ_OK) { return map_core_status(core_status); }
    state->forwarded_buttons = state->pending_buttons;
  }
  memset(&progress, 0, sizeof(progress));
  state->positive_advance_started = 1;
  core_status = xkq_advance(state->core, (uint64_t)request->work_units, &progress);
  if (core_status != XKQ_OK) { return map_core_status(core_status); }
  if (progress.ticks <= state->ticks || progress.ticks - state->ticks != progress.time_consumed ||
      progress.time_consumed > UINT32_MAX || progress.ticks > UINT32_MAX ||
      progress.frames < state->frames || progress.frames - state->frames > 1U) {
    return LF_INVALID_ARGUMENT; /* adapter fault: core contract violated */
  }
  completed_frame = progress.frames != state->frames;

  if (completed_frame) {
    core_status = xkq_read_video(state->core, &video_desc, state->video_scratch, XQ_VIDEO_BYTES, &video_needed);
    if (core_status != XKQ_OK || video_needed != XQ_VIDEO_BYTES || video_desc.stride != XQ_VIDEO_SRC_ROW || video_desc.width != XQ_VIDEO_WIDTH ||
        video_desc.height != XQ_VIDEO_HEIGHT || video_desc.format != XKQ_VIDEO_FORMAT_15BIT_LE) {
      return LF_INVALID_ARGUMENT; /* geometry outside the fixed profile rule: a contract-level gap, see GAP-LIST */
    }
    for (y = 0U; y < XQ_VIDEO_HEIGHT * XQ_VIDEO_WIDTH; ++y) { /* validate before touching caller bytes */
      if ((state->video_scratch[2U * y + 1U] & 0x80U) != 0U) { return LF_INVALID_ARGUMENT; }
    }
    for (y = 0U; y < XQ_VIDEO_HEIGHT; ++y) {
      uint8_t *dst = request->video_data + y * request->video_stride_bytes;
      const uint8_t *src = state->video_scratch + y * XQ_VIDEO_SRC_ROW;
      for (i = 0U; i < XQ_VIDEO_WIDTH; ++i) {
        const uint32_t v = (uint32_t)src[2U * i] | ((uint32_t)src[2U * i + 1U] << 8U);
        const uint32_t r = v & 31U, g = (v >> 5U) & 31U, b = (v >> 10U) & 31U;
        dst[3U * i] = (uint8_t)((r << 3U) | (r >> 2U));
        dst[3U * i + 1U] = (uint8_t)((g << 3U) | (g >> 2U));
        dst[3U * i + 2U] = (uint8_t)((b << 3U) | (b >> 2U));
      }
    }
  }

  core_status = xkq_read_audio(state->core, &audio_desc, NULL, 0U, &audio_needed);
  if (core_status != XKQ_OK || audio_needed > sizeof(audio_bytes) || (audio_needed % 4U) != 0U ||
      audio_desc.channels != 2U || audio_desc.format != XKQ_AUDIO_FORMAT_S16LE_STEREO ||
      audio_desc.rate != XKQ_S0_AUDIO_RATE_HZ) {
    return LF_INVALID_ARGUMENT;
  }
  if (audio_needed > 0U) {
    core_status = xkq_read_audio(state->core, &audio_desc, audio_bytes, audio_needed, &audio_needed);
    if (core_status != XKQ_OK) { return map_core_status(core_status); }
  }
  for (i = 0U; i < audio_needed / 2U; ++i) { /* explicit little-endian decode to native int16 */
    request->audio_data[i] = (int16_t)(uint16_t)((uint16_t)audio_bytes[2U * i] | ((uint16_t)audio_bytes[2U * i + 1U] << 8U));
  }

  state->ticks = progress.ticks;
  state->frames = progress.frames;

  out->actual_units = (uint32_t)progress.time_consumed;
  out->overshoot_units = out->actual_units > request->work_units ? out->actual_units - request->work_units : 0U;
  out->sampled_buttons = state->forwarded_buttons;
  out->video_valid = completed_frame ? 1U : 0U;
  out->audio_valid = 1U;
  out->cumulative_units = progress.ticks;
  out->core_ticks_valid = 0U;
  out->stop_reason = LF_STOP_BUDGET_REACHED;
  out->video_extent_bytes = completed_frame ? video_extent : 0U;
  out->audio_produced_samples = audio_needed / 2U;
  return LF_OK;
}
