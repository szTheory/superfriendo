// SPDX-License-Identifier: Apache-2.0
/*
 * web/test_adapter.c - native contract test of web/adapter.c.
 * Usage: test_adapter IMAGE_DIR [--control]
 * IMAGE_DIR holds the generated images of web/check.sh (the recipes are stated there). Prints TAP, one line per case,
 * and exits non-zero at the first failed assertion; the plan line follows the last result. --control asserts one
 * deliberately wrong profile value and therefore must exit non-zero.
 *
 * web/adapter.c is compiled for this test with superfriendo_advance and superfriendo_read_fault renamed to the test
 * doubles below. No guest content can raise a core fault, so this seam is what proves the fault mapping. calloc,
 * aligned_alloc and free are renamed the same way, so that an allocation can be made to fail and what is still held can
 * be counted.
 */
#include <libfuturo/libfuturo.h>
#include <superfriendo/superfriendo.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PROFILE "superfriendo-snes-ntsc-v1"
#define CONFIGURATION "superfriendo-snes-default"
#define MEDIA_IDENTITY "superfriendo-snes-sram-v1"

enum {
  WIDTH = 256,
  HEIGHT = 224,
  STRIDE = WIDTH * 3,
  VIDEO_BYTES = STRIDE * HEIGHT,
  AUDIO_SAMPLES = 3072,
  /* The cartridge RAM of diag-sram-pass. */
  SRAM_BYTES = 2048,
  /* A save state: a 32-byte header, then the facade snapshot. */
  STATE_HEADER = 32,
  STATE_BYTES = STATE_HEADER + SUPERFRIENDO_S0_SNAPSHOT_BYTES
};

/* The adapter's read-only exports: the 32 kHz S16LE stereo bytes of the last completed advance. */
const uint8_t *superfriendo_web_native_audio(void);
uint32_t superfriendo_web_native_audio_frames(void);

/* ---------------------------------------------------------------- the test doubles */
static struct {
  int armed;                   /* the advance fails with BAD_STATE and read_fault reports fault_code */
  uint32_t fault_code;
  unsigned long advance_calls; /* every call the adapter makes, armed or not */
} g_double;

superfriendo_status superfriendo_web_test_advance(superfriendo_machine *m, uint64_t units, superfriendo_progress *out);
superfriendo_status superfriendo_web_test_read_fault(const superfriendo_machine *m, superfriendo_fault_info *out);

superfriendo_status superfriendo_web_test_advance(superfriendo_machine *m, uint64_t units, superfriendo_progress *out) {
  g_double.advance_calls++;
  if (g_double.armed) return SUPERFRIENDO_BAD_STATE;
  return superfriendo_advance(m, units, out);
}

superfriendo_status superfriendo_web_test_read_fault(const superfriendo_machine *m, superfriendo_fault_info *out) {
  if (g_double.armed) {
    memset(out, 0, sizeof(*out));
    out->code = g_double.fault_code;
    return SUPERFRIENDO_OK;
  }
  return superfriendo_read_fault(m, out);
}

static struct {
  unsigned long fail_in; /* the fail_in-th next allocation of the adapter returns NULL; 0 means none */
  unsigned long live;    /* allocations the adapter has not freed */
} g_alloc;

void *superfriendo_web_test_calloc(size_t count, size_t size);
void *superfriendo_web_test_aligned_alloc(size_t alignment, size_t size);
void superfriendo_web_test_free(void *ptr);

static void *counted(void *ptr) {
  if (ptr != NULL) g_alloc.live++;
  return ptr;
}

static int allocation_fails(void) {
  return g_alloc.fail_in != 0u && --g_alloc.fail_in == 0u;
}

void *superfriendo_web_test_calloc(size_t count, size_t size) {
  return allocation_fails() ? NULL : counted(calloc(count, size));
}

void *superfriendo_web_test_aligned_alloc(size_t alignment, size_t size) {
  return allocation_fails() ? NULL : counted(aligned_alloc(alignment, size));
}

void superfriendo_web_test_free(void *ptr) {
  if (ptr != NULL) g_alloc.live--;
  free(ptr);
}

/* ---------------------------------------------------------------- reporting */
static int g_case;
static const char *g_name = "setup";
static const char *g_directory;

static void fail_at(int line, const char *what) {
  printf("not ok %d - %s\n# line %d: %s\n1..%d\n", g_case, g_name, line, what, g_case);
  exit(1);
}

#define CHECK(condition) \
  do { \
    if (!(condition)) fail_at(__LINE__, #condition); \
  } while (0)

static void begin(const char *name) {
  g_case++;
  g_name = name;
}

static void passed(void) {
  printf("ok %d - %s\n", g_case, g_name);
}

/* ---------------------------------------------------------------- helpers */
static uint8_t *read_image(const char *name, size_t *size) {
  char path[4096];
  FILE *file;
  long length;
  uint8_t *bytes;
  CHECK(snprintf(path, sizeof(path), "%s/%s", g_directory, name) < (int)sizeof(path));
  file = fopen(path, "rb");
  CHECK(file != NULL);
  CHECK(fseek(file, 0L, SEEK_END) == 0);
  length = ftell(file);
  CHECK(length > 0L);
  CHECK(fseek(file, 0L, SEEK_SET) == 0);
  bytes = malloc((size_t)length);
  CHECK(bytes != NULL);
  CHECK(fread(bytes, 1u, (size_t)length, file) == (size_t)length);
  CHECK(fclose(file) == 0);
  *size = (size_t)length;
  return bytes;
}

static lf_instance *create(void) {
  lf_instance *instance = NULL;
  CHECK(lf_create(PROFILE, NULL, &instance) == LF_OK);
  CHECK(instance != NULL);
  return instance;
}

static void destroy(lf_instance **instance) {
  CHECK(lf_destroy(instance) == LF_OK);
  CHECK(*instance == NULL);
}

static lf_status load_bytes(lf_instance *instance, const uint8_t *bytes, size_t size, const char *configuration) {
  lf_load_request request = {
      .struct_size = sizeof(request), .content_data = bytes, .content_size_bytes = size,
      .configuration_id = configuration};
  lf_load_result result = {.struct_size = sizeof(result)};
  const lf_status status = lf_load(instance, &request, &result);
  CHECK(result.loaded == (status == LF_OK ? 1u : 0u));
  if (status == LF_OK) {
    CHECK(result.content_size_bytes == size);
    CHECK(strcmp(result.effective_configuration_id, CONFIGURATION) == 0);
  }
  return status;
}

/* One image on a fresh instance: the load status. */
static lf_status load_image(const char *name) {
  size_t size = 0u;
  uint8_t *bytes = read_image(name, &size);
  lf_instance *instance = create();
  const lf_status status = load_bytes(instance, bytes, size, NULL);
  destroy(&instance);
  free(bytes);
  return status;
}

static lf_instance *loaded(const char *name) {
  size_t size = 0u;
  uint8_t *bytes = read_image(name, &size);
  lf_instance *instance = create();
  CHECK(load_bytes(instance, bytes, size, NULL) == LF_OK);
  free(bytes);
  return instance;
}

static uint8_t g_video[VIDEO_BYTES];
static int16_t g_audio[AUDIO_SAMPLES];

static lf_run_request frame_request(void) {
  lf_run_request request = {
      .struct_size = sizeof(request), .work_units = 1u, .video_data = g_video, .video_capacity_bytes = sizeof(g_video),
      .video_stride_bytes = STRIDE, .audio_data = g_audio, .audio_capacity_samples = AUDIO_SAMPLES};
  return request;
}

static lf_status advance(lf_instance *instance, const lf_run_request *request, lf_run_result *result) {
  memset(result, 0, sizeof(*result));
  result->struct_size = sizeof(*result);
  return lf_advance(instance, request, result);
}

static void paint(void) {
  memset(g_video, 0xA5, sizeof(g_video));
  memset(g_audio, 0xA5, sizeof(g_audio));
}

static int untouched(void) {
  size_t k;
  const uint8_t *audio = (const uint8_t *)g_audio;
  for (k = 0u; k < sizeof(g_video); k++) {
    if (g_video[k] != 0xA5u) return 0;
  }
  for (k = 0u; k < sizeof(g_audio); k++) {
    if (audio[k] != 0xA5u) return 0;
  }
  return 1;
}

/* ---------------------------------------------------------------- cases */
static void run_frames(lf_instance *instance, uint32_t frames);

static void case_profile(int control) {
  lf_profile p = {.struct_size = sizeof(p)};
  begin("profile");
  CHECK(lf_get_profile(PROFILE, CONFIGURATION, &p) == LF_OK);
  CHECK(strcmp(p.profile_id, PROFILE) == 0);
  CHECK(strcmp(p.core_id, "superfriendo") == 0);
  CHECK(p.build_id != NULL && strlen(p.build_id) < 48u);
  CHECK(strcmp(p.effective_configuration_id, CONFIGURATION) == 0);
  CHECK(p.api_revision == 1u && p.behavior_revision == 1u);
  CHECK(p.input_mask == 0xFFFu);
  CHECK(p.max_work_units == 1u && p.max_guest_units == 1u && p.atomic_quantum_units == 1u);
  CHECK(p.max_overshoot_units == 0u);
  CHECK(p.time_unit == LF_TIME_FRAME && p.input_sampling == LF_INPUT_AT_ADVANCE_START);
  CHECK(p.video_format == LF_VIDEO_RGB24 && p.video_bytes_per_pixel == 3u);
  CHECK(p.video_width == 256u);
  CHECK(p.video_height == (control ? 225u : 224u)); /* the control asks for a wrong value */
  CHECK(p.min_video_stride_bytes == 768u);
  CHECK(p.audio_encoding == LF_AUDIO_S16_NATIVE && p.audio_layout == LF_AUDIO_INTERLEAVED);
  CHECK(p.audio_channels == 2u && p.audio_rate_numerator == 48000u && p.audio_rate_denominator == 1u);
  CHECK(p.max_audio_samples_per_call == 3072u);
  CHECK(p.media_extent_bytes == 0u);
  CHECK(p.max_content_bytes == 4194816u);
  CHECK(p.frame_rate_numerator == 236250000u && p.frame_rate_denominator == 3931048u);
  CHECK(p.pixel_aspect_numerator == 8u && p.pixel_aspect_denominator == 7u);
  CHECK(lf_get_profile(PROFILE, NULL, &p) == LF_OK);
  CHECK(lf_get_profile("superfriendo-snes-pal-v1", NULL, &p) == LF_UNSUPPORTED);
  CHECK(lf_get_profile(PROFILE, "other-configuration", &p) == LF_UNSUPPORTED);
  CHECK(lf_get_profile(NULL, NULL, &p) == LF_INVALID_ARGUMENT);
  CHECK(lf_get_profile(PROFILE, NULL, NULL) == LF_INVALID_ARGUMENT);
  p.struct_size = 1u;
  CHECK(lf_get_profile(PROFILE, NULL, &p) == LF_INVALID_ARGUMENT);
  passed();
}

static void case_create_destroy(void) {
  const lf_create_options options = {.struct_size = sizeof(options)};
  lf_instance *instance = NULL;
  lf_instance *none = NULL;
  begin("create-destroy");
  CHECK(lf_create(PROFILE, &options, &instance) == LF_UNSUPPORTED && instance == NULL);
  CHECK(lf_create("superfriendo-snes-pal-v1", NULL, &instance) == LF_UNSUPPORTED && instance == NULL);
  CHECK(lf_create(NULL, NULL, &instance) == LF_INVALID_ARGUMENT);
  CHECK(lf_create(PROFILE, NULL, NULL) == LF_INVALID_ARGUMENT);
  instance = create();
  destroy(&instance);
  CHECK(lf_destroy(NULL) == LF_INVALID_ARGUMENT);
  CHECK(lf_destroy(&none) == LF_OK); /* libfuturo's convention for a null owner handle */
  passed();
}

static void case_load(void) {
  static const char *const eligible[] = {"diag-s0-pass.sfc", "diag-s0-copier.sfc", "diag-sram-pass.sfc"};
  static const char *const refused[] = {
      "diag-hirom-pass.sfc", "diag-s0-region-ambiguous.sfc", "diag-s0-nonpow2.sfc", "short.sfc", "chip-sa1.sfc"};
  lf_instance *instance;
  uint8_t *bytes;
  uint8_t *hirom;
  size_t size = 0u;
  size_t hirom_size = 0u;
  size_t k;
  begin("load");
  for (k = 0u; k < sizeof(eligible) / sizeof(eligible[0]); k++) CHECK(load_image(eligible[k]) == LF_OK);
  for (k = 0u; k < sizeof(refused) / sizeof(refused[0]); k++) CHECK(load_image(refused[k]) == LF_UNSUPPORTED);
  CHECK(load_image("over.sfc") == LF_LIMIT_EXCEEDED);

  /* A refusal leaves the instance unloaded; a second successful load is refused. */
  bytes = read_image("diag-s0-pass.sfc", &size);
  hirom = read_image("diag-hirom-pass.sfc", &hirom_size);
  instance = create();
  CHECK(load_bytes(instance, hirom, hirom_size, NULL) == LF_UNSUPPORTED);
  CHECK(load_bytes(instance, bytes, size, "other-configuration") == LF_UNSUPPORTED);
  CHECK(load_bytes(instance, bytes, 0u, NULL) == LF_INVALID_ARGUMENT);
  CHECK(load_bytes(instance, NULL, size, NULL) == LF_INVALID_ARGUMENT);
  CHECK(load_bytes(instance, bytes, size, CONFIGURATION) == LF_OK);
  CHECK(load_bytes(instance, bytes, size, NULL) == LF_INVALID_ARGUMENT);
  destroy(&instance);
  free(hirom);
  free(bytes);
  passed();
}

/* Every allocation of a create and of a load is made to fail in turn: the status is LF_RESOURCE_EXHAUSTED, nothing
   of the failed call is kept, and the instance stays unloaded and usable. */
static void case_alloc_failure(void) {
  /* One image with save states and one with a battery: they take different allocations. */
  static const char *const images[] = {"diag-s0-pass.sfc", "diag-sram-pass.sfc"};
  const unsigned long held = g_alloc.live;
  lf_instance *instance = NULL;
  size_t k;
  begin("alloc-failure");
  g_alloc.fail_in = 1u;
  CHECK(lf_create(PROFILE, NULL, &instance) == LF_RESOURCE_EXHAUSTED && instance == NULL);
  CHECK(g_alloc.live == held);
  for (k = 0u; k < sizeof(images) / sizeof(images[0]); k++) {
    size_t size = 0u;
    uint8_t *bytes = read_image(images[k], &size);
    unsigned long nth;
    instance = create();
    for (nth = 1u;; nth++) {
      lf_run_request request = frame_request();
      lf_run_result result;
      lf_status status;
      g_alloc.fail_in = nth;
      status = load_bytes(instance, bytes, size, NULL);
      if (status == LF_OK) break;
      CHECK(status == LF_RESOURCE_EXHAUSTED);
      CHECK(g_alloc.live == held + 1u); /* the instance alone */
      CHECK(advance(instance, &request, &result) == LF_INVALID_ARGUMENT);
    }
    g_alloc.fail_in = 0u;
    CHECK(nth > 3u); /* at least a machine, its content copy and one more were failed */
    run_frames(instance, 1u);
    destroy(&instance);
    CHECK(g_alloc.live == held);
    free(bytes);
  }
  passed();
}

static void case_copier(void) {
  begin("copier");
  CHECK(load_image("big-4m.sfc") == LF_OK);
  CHECK(load_image("big-4m-copier.sfc") == LF_OK); /* 4 MiB + 512: the prefix does not count against the cap */
  CHECK(load_image("big-4m-1024.sfc") == LF_LIMIT_EXCEEDED);
  passed();
}

static void case_set_input(void) {
  lf_instance *instance;
  lf_input input = {.struct_size = sizeof(input)};
  begin("set-input");
  instance = loaded("diag-s0-pass.sfc");
  input.buttons = 0xFFFu;
  CHECK(lf_set_input(instance, &input) == LF_OK);
  input.buttons = 0x1000u;
  CHECK(lf_set_input(instance, &input) == LF_INVALID_ARGUMENT);
  input.buttons = 0x80000000u;
  CHECK(lf_set_input(instance, &input) == LF_INVALID_ARGUMENT);
  input.buttons = 0u;
  CHECK(lf_set_input(NULL, &input) == LF_INVALID_ARGUMENT);
  CHECK(lf_set_input(instance, NULL) == LF_INVALID_ARGUMENT);
  input.struct_size = 1u;
  CHECK(lf_set_input(instance, &input) == LF_INVALID_ARGUMENT);
  destroy(&instance);
  passed();
}

static void case_advance(void) {
  lf_instance *instance;
  lf_instance *empty;
  lf_run_request request;
  lf_run_result result;
  unsigned long calls;
  uint32_t frame;
  begin("advance");
  empty = create();
  request = frame_request();
  CHECK(advance(empty, &request, &result) == LF_INVALID_ARGUMENT);
  destroy(&empty);

  instance = loaded("diag-s0-pass.sfc");
  for (frame = 1u; frame <= 4u; frame++) {
    request = frame_request();
    CHECK(advance(instance, &request, &result) == LF_OK);
    CHECK(result.stop_reason == LF_STOP_BUDGET_REACHED);
    CHECK(result.requested_units == 1u && result.actual_units == 1u && result.cumulative_units == frame);
    CHECK(result.video_valid == 1u && result.audio_valid == 1u);
    CHECK(result.video_width == 256u && result.video_height == 224u && result.video_stride_bytes == 768u);
    CHECK(result.video_extent_bytes == VIDEO_BYTES);
    CHECK(result.audio_produced_samples > 0u && result.audio_produced_samples <= AUDIO_SAMPLES);
    CHECK(result.audio_produced_samples % 2u == 0u);
    /* After the partial first frame: about 532 input pairs at 32 kHz, about 1597 scalars at 48 kHz. */
    if (frame > 1u) CHECK(result.audio_produced_samples >= 1590u && result.audio_produced_samples <= 1610u);
  }

  /* Refused requests make no progress, do not reach the core and write nothing. */
  calls = g_double.advance_calls;
  paint();
  request = frame_request();
  request.work_units = 2u;
  CHECK(advance(instance, &request, &result) == LF_LIMIT_EXCEEDED);
  request = frame_request();
  request.audio_capacity_samples = AUDIO_SAMPLES - 1u;
  CHECK(advance(instance, &request, &result) == LF_BUFFER_TOO_SMALL);
  request = frame_request();
  request.video_capacity_bytes = VIDEO_BYTES - 1u;
  CHECK(advance(instance, &request, &result) == LF_BUFFER_TOO_SMALL);
  request = frame_request();
  request.video_stride_bytes = STRIDE - 1u;
  CHECK(advance(instance, &request, &result) == LF_INVALID_ARGUMENT);
  request = frame_request();
  request.audio_data = NULL;
  CHECK(advance(instance, &request, &result) == LF_INVALID_ARGUMENT);
  CHECK(result.stop_reason == LF_STOP_REJECTED);
  CHECK(g_double.advance_calls == calls);
  CHECK(untouched());
  /* A zero-work advance is accepted, makes no progress, does not reach the core and writes nothing. */
  request = frame_request();
  request.work_units = 0u;
  CHECK(advance(instance, &request, &result) == LF_OK);
  CHECK(result.stop_reason == LF_STOP_BUDGET_REACHED);
  CHECK(result.requested_units == 0u && result.actual_units == 0u && result.cumulative_units == 4u);
  CHECK(result.video_valid == 0u && result.audio_valid == 0u);
  CHECK(g_double.advance_calls == calls);
  CHECK(untouched());
  request = frame_request();
  CHECK(advance(instance, &request, &result) == LF_OK);
  CHECK(result.cumulative_units == 5u);
  destroy(&instance);
  passed();
}

/* The reference 32000 -> 48000 Hz resampler, written apart from the adapter's: no carried position. Output pair n lies
   at input time (2n - 3) / 3, with silence before the first input, and is linear between its neighbours, truncating
   toward zero. After K input pairs there are ceil(3K / 2) output pairs. The input is the adapter's own staged bytes,
   which web/check.mjs compares with the native core; this case checks what the adapter makes of them, per channel. */
static void case_stereo(void) {
  enum { FRAMES = 8, MAX_PAIRS = FRAMES * 1024 };
  static int16_t history[MAX_PAIRS][2];
  lf_instance *instance;
  lf_run_request request;
  lf_run_result result;
  size_t pairs = 0u;
  size_t n = 0u;
  int differs = 0;
  uint32_t frame;
  begin("stereo");
  instance = loaded("diag-s0-tone.sfc");
  for (frame = 0u; frame < FRAMES; frame++) {
    const uint8_t *in;
    uint32_t staged;
    uint32_t k;
    size_t at;
    request = frame_request();
    CHECK(advance(instance, &request, &result) == LF_OK);
    in = superfriendo_web_native_audio();
    staged = superfriendo_web_native_audio_frames();
    CHECK(in != NULL && staged > 0u && pairs + staged <= MAX_PAIRS);
    for (k = 0u; k < staged; k++, pairs++) {
      history[pairs][0] = (int16_t)(in[4u * k] | in[4u * k + 1u] << 8);
      history[pairs][1] = (int16_t)(in[4u * k + 2u] | in[4u * k + 3u] << 8);
      differs |= history[pairs][0] != history[pairs][1];
    }
    for (at = 0u; n < (3u * pairs + 1u) / 2u; n++, at += 2u) {
      const long thirds = 2L * (long)n - 3L;
      const long i = thirds < 0L ? -1L : thirds / 3L;
      const long rest = thirds - 3L * i;
      int c;
      CHECK(at + 1u < result.audio_produced_samples);
      for (c = 0; c < 2; c++) {
        const long low = i < 0L ? 0L : history[i][c];
        const long high = history[i + 1L][c];
        CHECK(g_audio[at + (size_t)c] == low + (high - low) * rest / 3L);
      }
    }
    CHECK(at == result.audio_produced_samples);
  }
  CHECK(differs); /* a mono source would show neither a dropped nor a swapped channel */
  destroy(&instance);
  passed();
}

static void case_fault(void) {
  lf_instance *instance;
  lf_run_request request;
  lf_run_result result;
  uint8_t byte = 0u;
  size_t size = 0u;
  unsigned long calls;
  begin("fault");
  instance = loaded("diag-s0-pass.sfc");
  request = frame_request();
  CHECK(advance(instance, &request, &result) == LF_OK);
  g_double.armed = 1;
  g_double.fault_code = SUPERFRIENDO_FAULT_INVARIANT;
  paint();
  CHECK(advance(instance, &request, &result) == LF_OK);
  CHECK(result.stop_reason == LF_STOP_CORE_HALTED);
  CHECK(result.actual_units == 0u && result.video_valid == 0u && result.audio_valid == 0u);
  CHECK(untouched());
  /* Halted stays halted, and the core is not called again even though it would now succeed. */
  g_double.armed = 0;
  calls = g_double.advance_calls;
  CHECK(advance(instance, &request, &result) == LF_OK);
  CHECK(result.stop_reason == LF_STOP_CORE_HALTED && result.cumulative_units == 1u);
  request.work_units = 0u;
  CHECK(advance(instance, &request, &result) == LF_OK);
  CHECK(result.stop_reason == LF_STOP_CORE_HALTED);
  CHECK(g_double.advance_calls == calls);
  CHECK(lf_get_snapshot_size(instance, &size) == LF_UNSUPPORTED);
  CHECK(lf_capture_snapshot(instance, &byte, 1u) == LF_UNSUPPORTED);
  CHECK(lf_restore_snapshot(instance, &byte, 1u) == LF_UNSUPPORTED);
  destroy(&instance);
  passed();
}

static void case_fault_control(void) {
  lf_instance *instance;
  lf_run_request request;
  lf_run_result result;
  begin("fault-control");
  instance = loaded("diag-s0-pass.sfc");
  request = frame_request();
  CHECK(advance(instance, &request, &result) == LF_OK);
  /* BAD_STATE without a fault code is an error status, not a halt. */
  g_double.armed = 1;
  g_double.fault_code = SUPERFRIENDO_FAULT_NONE;
  CHECK(advance(instance, &request, &result) == LF_INVALID_ARGUMENT);
  CHECK(result.stop_reason != LF_STOP_CORE_HALTED);
  g_double.armed = 0;
  CHECK(advance(instance, &request, &result) == LF_OK);
  CHECK(result.stop_reason == LF_STOP_BUDGET_REACHED);
  destroy(&instance);
  passed();
}

static int all_bytes(const uint8_t *bytes, size_t count, uint8_t value) {
  size_t k;
  for (k = 0u; k < count; k++) {
    if (bytes[k] != value) return 0;
  }
  return 1;
}

/* What diag-sram-pass writes into its RAM (fixtures/s0/diag-cart.spec): cell i holds (i & 0xFF) ^ 0xA5. */
static int holds_pattern(const uint8_t *bytes) {
  size_t k;
  for (k = 0u; k < SRAM_BYTES; k++) {
    if (bytes[k] != (uint8_t)((k & 0xFFu) ^ 0xA5u)) return 0;
  }
  return 1;
}

static lf_media_info copy_media(lf_instance *instance, uint8_t *destination) {
  lf_media_info info = {.struct_size = sizeof(info)};
  CHECK(lf_copy_media(instance, destination, SRAM_BYTES, &info) == LF_OK);
  CHECK(info.struct_size == sizeof(info));
  CHECK(strcmp(info.identity, MEDIA_IDENTITY) == 0);
  CHECK(info.extent_bytes == SRAM_BYTES);
  return info;
}

/* No battery RAM: both calls are unsupported. Before a load both are invalid. */
static void case_media_absent(void) {
  lf_instance *instance;
  lf_media_info info = {.struct_size = sizeof(info)};
  uint8_t media[SRAM_BYTES];
  begin("media-absent");
  memset(media, 0x3C, sizeof(media));
  instance = create();
  CHECK(lf_copy_media(instance, media, sizeof(media), &info) == LF_INVALID_ARGUMENT);
  CHECK(lf_import_media(instance, MEDIA_IDENTITY, media, sizeof(media)) == LF_INVALID_ARGUMENT);
  destroy(&instance);
  instance = loaded("diag-s0-pass.sfc");
  CHECK(lf_copy_media(instance, media, sizeof(media), &info) == LF_UNSUPPORTED);
  CHECK(lf_import_media(instance, MEDIA_IDENTITY, media, sizeof(media)) == LF_UNSUPPORTED);
  CHECK(all_bytes(media, sizeof(media), 0x3C));
  destroy(&instance);
  passed();
}

static void case_media(void) {
  lf_instance *instance;
  lf_run_request request;
  lf_run_result result;
  lf_media_info info = {.struct_size = sizeof(info)};
  uint8_t media[SRAM_BYTES];
  uint8_t save[SRAM_BYTES + 1];
  uint64_t generation;
  uint32_t frame;
  uint32_t k;
  begin("media");
  instance = loaded("diag-sram-pass.sfc");

  /* Refused copies write nothing. */
  memset(media, 0x3C, sizeof(media));
  CHECK(lf_copy_media(instance, media, SRAM_BYTES - 1u, &info) == LF_BUFFER_TOO_SMALL);
  CHECK(lf_copy_media(instance, NULL, sizeof(media), &info) == LF_INVALID_ARGUMENT);
  CHECK(lf_copy_media(instance, media, sizeof(media), NULL) == LF_INVALID_ARGUMENT);
  CHECK(lf_copy_media(NULL, media, sizeof(media), &info) == LF_INVALID_ARGUMENT);
  info.struct_size = 1u;
  CHECK(lf_copy_media(instance, media, sizeof(media), &info) == LF_INVALID_ARGUMENT);
  CHECK(all_bytes(media, sizeof(media), 0x3C));

  /* Refused imports, before the first advance, leave the blank RAM as it was. */
  memset(save, 0x3C, sizeof(save));
  CHECK(lf_import_media(NULL, MEDIA_IDENTITY, save, SRAM_BYTES) == LF_INVALID_ARGUMENT);
  CHECK(lf_import_media(instance, NULL, save, SRAM_BYTES) == LF_INVALID_ARGUMENT);
  CHECK(lf_import_media(instance, MEDIA_IDENTITY, NULL, SRAM_BYTES) == LF_INVALID_ARGUMENT);
  CHECK(lf_import_media(instance, "superfriendo-snes-sram-v2", save, SRAM_BYTES) == LF_UNSUPPORTED);
  CHECK(lf_import_media(instance, MEDIA_IDENTITY, save, SRAM_BYTES - 1u) == LF_INVALID_ARGUMENT);
  CHECK(lf_import_media(instance, MEDIA_IDENTITY, save, SRAM_BYTES + 1u) == LF_INVALID_ARGUMENT);
  CHECK(copy_media(instance, media).guest_generation == 0u);
  CHECK(all_bytes(media, sizeof(media), 0u));

  /* The generation moves when the guest writes, and only then. */
  generation = 0u;
  for (frame = 0u; frame < 30u && generation == 0u; frame++) {
    request = frame_request();
    CHECK(advance(instance, &request, &result) == LF_OK);
    generation = copy_media(instance, media).guest_generation;
  }
  CHECK(generation > 0u);
  for (frame = 0u; frame < 3u; frame++) {
    request = frame_request();
    CHECK(advance(instance, &request, &result) == LF_OK);
  }
  generation = copy_media(instance, media).guest_generation;
  CHECK(holds_pattern(media));
  CHECK(copy_media(instance, media).guest_generation == generation);

  /* Time has passed: no import, and the RAM stays. */
  CHECK(lf_import_media(instance, MEDIA_IDENTITY, save, SRAM_BYTES) == LF_INVALID_ARGUMENT);
  CHECK(copy_media(instance, media).guest_generation == generation);
  CHECK(holds_pattern(media));
  destroy(&instance);

  /* An accepted save is what the next copy returns, and it is not a guest write. */
  for (k = 0u; k < SRAM_BYTES; k++) save[k] = (uint8_t)(k * 7u + 1u);
  instance = loaded("diag-sram-pass.sfc");
  CHECK(lf_import_media(instance, MEDIA_IDENTITY, save, SRAM_BYTES) == LF_OK);
  CHECK(copy_media(instance, media).guest_generation == 0u);
  CHECK(memcmp(media, save, SRAM_BYTES) == 0);
  destroy(&instance);
  passed();
}

/* A core halt does not take the save away (LC-HOST-01: a copy is the current persistent media span), and the advance
   that halted counts as started, so no save is imported after it (libfuturo.h, lf_import_media). */
static void case_media_halted(void) {
  lf_instance *instance;
  lf_run_request request;
  lf_run_result result;
  uint8_t media[SRAM_BYTES];
  uint8_t save[SRAM_BYTES];
  uint32_t first_advance;
  begin("media-halted");
  memset(save, 0x3C, sizeof(save));
  /* The halt comes after the guest wrote its RAM and before anything was copied, then on the very first advance. */
  for (first_advance = 0u; first_advance < 2u; first_advance++) {
    instance = loaded("diag-sram-pass.sfc");
    if (first_advance == 0u) run_frames(instance, 60u);
    g_double.armed = 1;
    g_double.fault_code = SUPERFRIENDO_FAULT_INVARIANT;
    request = frame_request();
    CHECK(advance(instance, &request, &result) == LF_OK);
    CHECK(result.stop_reason == LF_STOP_CORE_HALTED);
    g_double.armed = 0;
    CHECK(lf_import_media(instance, MEDIA_IDENTITY, save, SRAM_BYTES) == LF_INVALID_ARGUMENT);
    memset(media, 0x3C, sizeof(media));
    CHECK(copy_media(instance, media).guest_generation == (first_advance == 0u ? 1u : 0u));
    CHECK(first_advance == 0u ? holds_pattern(media) : all_bytes(media, sizeof(media), 0u));
    destroy(&instance);
  }
  passed();
}

/* ---------------------------------------------------------------- save states */
static uint8_t g_state[STATE_BYTES + 1];
static uint8_t g_damaged[STATE_BYTES + 1];

static void run_frames(lf_instance *instance, uint32_t frames) {
  lf_run_request request = frame_request();
  lf_run_result result;
  uint32_t k;
  for (k = 0u; k < frames; k++) CHECK(advance(instance, &request, &result) == LF_OK);
}

/* Both instances advance and must produce the same frame count, picture and sound, and some of the sound is not
   silent. */
static void same_frames(lf_instance *left, lf_instance *right, uint32_t frames) {
  static uint8_t video[VIDEO_BYTES];
  static int16_t audio[AUDIO_SAMPLES];
  lf_run_request request = frame_request();
  lf_run_result one;
  lf_run_result two;
  int heard = 0;
  uint32_t k;
  size_t i;
  for (k = 0u; k < frames; k++) {
    CHECK(advance(left, &request, &one) == LF_OK);
    CHECK(one.audio_produced_samples <= AUDIO_SAMPLES);
    memcpy(video, g_video, sizeof(video));
    memcpy(audio, g_audio, one.audio_produced_samples * sizeof(audio[0]));
    CHECK(advance(right, &request, &two) == LF_OK);
    CHECK(two.cumulative_units == one.cumulative_units);
    CHECK(two.audio_produced_samples == one.audio_produced_samples);
    CHECK(memcmp(g_audio, audio, one.audio_produced_samples * sizeof(audio[0])) == 0);
    CHECK(memcmp(g_video, video, sizeof(video)) == 0);
    for (i = 0u; i < one.audio_produced_samples; i++) heard |= audio[i] != 0;
  }
  CHECK(heard);
}

static void case_state_size(void) {
  lf_instance *instance;
  size_t size = 0u;
  begin("state-size");
  instance = loaded("diag-s0-pass.sfc");
  CHECK(lf_get_snapshot_size(instance, &size) == LF_OK);
  CHECK(size == 528508u && size == STATE_BYTES);
  CHECK(lf_get_snapshot_size(instance, NULL) == LF_INVALID_ARGUMENT);
  CHECK(lf_get_snapshot_size(NULL, &size) == LF_INVALID_ARGUMENT);
  /* A refused capture writes nothing, and an accepted one writes only its extent. */
  memset(g_state, 0x3C, sizeof(g_state));
  CHECK(lf_capture_snapshot(instance, g_state, STATE_BYTES - 1u) == LF_BUFFER_TOO_SMALL);
  CHECK(lf_capture_snapshot(instance, NULL, STATE_BYTES) == LF_INVALID_ARGUMENT);
  CHECK(all_bytes(g_state, sizeof(g_state), 0x3C));
  CHECK(lf_capture_snapshot(instance, g_state, sizeof(g_state)) == LF_OK);
  CHECK(memcmp(g_state, "SFWSNAP1", 8u) == 0);
  CHECK(g_state[8] == 1u && all_bytes(g_state + 9, 3u, 0u) && all_bytes(g_state + 20, 12u, 0u));
  CHECK(g_state[STATE_BYTES] == 0x3C);
  destroy(&instance);

  /* Before a load there is no state. */
  instance = create();
  CHECK(lf_get_snapshot_size(instance, &size) == LF_INVALID_ARGUMENT);
  CHECK(lf_capture_snapshot(instance, g_state, STATE_BYTES) == LF_INVALID_ARGUMENT);
  CHECK(lf_restore_snapshot(instance, g_state, STATE_BYTES) == LF_INVALID_ARGUMENT);
  destroy(&instance);
  passed();
}

/* The battery profile has no save state, even for a state that is valid elsewhere. */
static void case_state_battery(void) {
  lf_instance *instance;
  size_t size = 1u;
  begin("state-battery");
  instance = loaded("diag-s0-pass.sfc");
  CHECK(lf_capture_snapshot(instance, g_state, STATE_BYTES) == LF_OK);
  destroy(&instance);
  instance = loaded("diag-sram-pass.sfc");
  run_frames(instance, 1u);
  CHECK(lf_get_snapshot_size(instance, &size) == LF_UNSUPPORTED && size == 1u);
  CHECK(lf_capture_snapshot(instance, g_damaged, STATE_BYTES) == LF_UNSUPPORTED);
  CHECK(lf_capture_snapshot(instance, g_damaged, 1u) == LF_UNSUPPORTED);
  CHECK(lf_restore_snapshot(instance, g_state, STATE_BYTES) == LF_UNSUPPORTED);
  CHECK(lf_restore_snapshot(instance, g_state, 1u) == LF_UNSUPPORTED);
  destroy(&instance);
  passed();
}

/* A restore of g_state with one byte changed is refused. */
static void refused_byte(lf_instance *instance, size_t at, uint8_t value) {
  memcpy(g_damaged, g_state, STATE_BYTES);
  CHECK(g_damaged[at] != value);
  g_damaged[at] = value;
  CHECK(lf_restore_snapshot(instance, g_damaged, STATE_BYTES) == LF_INVALID_ARGUMENT);
}

/* Every refused restore leaves the machine and the resampler as they were: the target then produces the same frames
   as an untouched twin. */
static void case_state_refused(void) {
  lf_instance *source;
  lf_instance *target;
  lf_instance *twin;
  lf_instance *other;
  begin("state-refused");
  source = loaded("diag-s0-tone.sfc");
  run_frames(source, 7u);
  CHECK(lf_capture_snapshot(source, g_state, STATE_BYTES) == LF_OK);
  target = loaded("diag-s0-tone.sfc");
  twin = loaded("diag-s0-tone.sfc");
  run_frames(target, 2u);
  run_frames(twin, 2u);

  /* The captured state is given resampler values that the target does not hold, so a refused restore that committed
     any of the three would change the target's sound. Without this the two can hold the same values and a partial
     commit goes unseen. The values are in range: a fresh instance accepts the state. */
  g_state[12] ^= 1u;
  g_state[16] = 0x34u;
  g_state[17] = 0x12u;
  g_state[18] = 0xCDu;
  g_state[19] = 0xABu;
  CHECK(lf_capture_snapshot(target, g_damaged, STATE_BYTES) == LF_OK);
  CHECK(g_state[12] != g_damaged[12]);
  CHECK(memcmp(g_state + 16, g_damaged + 16, 2u) != 0);
  CHECK(memcmp(g_state + 18, g_damaged + 18, 2u) != 0);
  other = loaded("diag-s0-tone.sfc");
  CHECK(lf_restore_snapshot(other, g_state, STATE_BYTES) == LF_OK);
  destroy(&other);

  CHECK(lf_restore_snapshot(target, NULL, STATE_BYTES) == LF_INVALID_ARGUMENT);
  CHECK(lf_restore_snapshot(target, g_state, 0u) == LF_INVALID_ARGUMENT);
  CHECK(lf_restore_snapshot(target, g_state, STATE_BYTES - 1u) == LF_INVALID_ARGUMENT);
  g_state[STATE_BYTES] = 0u;
  CHECK(lf_restore_snapshot(target, g_state, STATE_BYTES + 1u) == LF_INVALID_ARGUMENT);
  refused_byte(target, 0u, 's');                  /* magic */
  refused_byte(target, 7u, '2');                  /* magic */
  refused_byte(target, 8u, 2u);                   /* version */
  refused_byte(target, 11u, 1u);                  /* version */
  refused_byte(target, 12u, 2u);                  /* resampler position */
  refused_byte(target, 13u, 1u);                  /* resampler position */
  refused_byte(target, 20u, 1u);                  /* reserved */
  refused_byte(target, STATE_HEADER - 1u, 1u);    /* reserved */
  refused_byte(target, STATE_HEADER, (uint8_t)(g_state[STATE_HEADER] ^ 1u));       /* facade magic */
  refused_byte(target, STATE_HEADER + 1000u, (uint8_t)(g_state[STATE_HEADER + 1000u] ^ 1u)); /* payload */
  refused_byte(target, STATE_BYTES - 1u, (uint8_t)(g_state[STATE_BYTES - 1u] ^ 1u));         /* trailer */

  /* A state of other content is refused too. */
  other = loaded("diag-s0-pass.sfc");
  CHECK(lf_restore_snapshot(other, g_state, STATE_BYTES) == LF_INVALID_ARGUMENT);
  destroy(&other);

  same_frames(target, twin, 4u);
  destroy(&twin);
  destroy(&target);
  destroy(&source);
  passed();
}

/* A state restored into another instance continues with the same picture and sound, resampler included. The capture
   frame is chosen so that the resampler holds both a position and a sample that a load does not give. */
static void case_state_continuation(void) {
  lf_instance *source;
  lf_instance *restored;
  lf_instance *reference;
  uint32_t frames = 0u;
  begin("state-continuation");
  source = loaded("diag-s0-tone.sfc");
  do {
    run_frames(source, 1u);
    frames++;
    CHECK(lf_capture_snapshot(source, g_state, STATE_BYTES) == LF_OK);
  } while (frames < 60u && (g_state[12] == 0u || (g_state[16] == 0u && g_state[17] == 0u)));
  CHECK(g_state[12] == 1u);
  CHECK(g_state[16] != 0u || g_state[17] != 0u);

  restored = loaded("diag-s0-tone.sfc");
  CHECK(lf_restore_snapshot(restored, g_state, STATE_BYTES) == LF_OK);
  same_frames(source, restored, 4u);

  /* Against an instance that never captured, restoring into one that has run on. */
  reference = loaded("diag-s0-tone.sfc");
  run_frames(reference, frames);
  CHECK(lf_restore_snapshot(restored, g_state, STATE_BYTES) == LF_OK);
  same_frames(reference, restored, 4u);
  destroy(&reference);
  destroy(&restored);
  destroy(&source);
  passed();
}

/* ---------------------------------------------------------------- states the adapter cannot run */
enum {
  FRAME_CLOCKS = 357368,
  QUEUE_CAP = 16,
  /* Offsets of 64-bit fields in a save state: the adapter header, the facade snapshot's 64-byte header, then the
     payload offsets of c/core/snap.inc (SNAP_O_*). Test-only knowledge; each is checked against the value it must hold
     before it is changed. */
  AT_PAYLOAD = STATE_HEADER + 64,
  AT_CLOCK = AT_PAYLOAD,
  AT_EVENT_CURSOR = AT_PAYLOAD + 131348,
  AT_INPUT_APPLIED = AT_PAYLOAD + 131408,
  AT_AUTO_START = AT_PAYLOAD + 131416,
  AT_AUTO_END = AT_PAYLOAD + 131424,
  AT_NEXT_LINE = AT_PAYLOAD + 131644,
  AT_FRAME_ID = AT_PAYLOAD + 131676,
  AT_AUDIO_CLOCK = AT_PAYLOAD + 312908
};

static uint8_t g_good[STATE_BYTES];
static uint8_t g_before[STATE_BYTES];
static uint8_t g_after[STATE_BYTES];

static uint32_t crc32c(const uint8_t *bytes, size_t count) {
  uint32_t crc = 0xFFFFFFFFu;
  size_t k;
  int bit;
  for (k = 0u; k < count; k++) {
    crc ^= bytes[k];
    for (bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0x82F63B78u & (0u - (crc & 1u)));
  }
  return ~crc;
}

static uint64_t get_le(const uint8_t *bytes, int count) {
  uint64_t value = 0u;
  while (count > 0) value = (value << 8) | bytes[--count];
  return value;
}

/* Recomputes the facade trailer of the state in g_damaged. */
static void reseal(void) {
  uint8_t *trailer = g_damaged + STATE_BYTES - 4;
  const uint32_t crc = crc32c(g_damaged + STATE_HEADER, SUPERFRIENDO_S0_SNAPSHOT_BYTES - 4u);
  int k;
  for (k = 0; k < 4; k++) trailer[k] = (uint8_t)(crc >> (8 * k));
}

/* Replaces the 64-bit field of g_damaged at `at`, which must hold `old`. */
static void forge(size_t at, uint64_t old, uint64_t value) {
  int k;
  CHECK(get_le(g_damaged + at, 8) == old);
  for (k = 0; k < 8; k++) g_damaged[at + (size_t)k] = (uint8_t)(value >> (8 * k));
}

static void *test_alloc(void *context, uint32_t bytes) {
  (void)context;
  return aligned_alloc(16u, ((size_t)bytes + 15u) & ~(size_t)15u);
}

static void test_free(void *context, void *ptr, uint32_t bytes) {
  (void)context;
  (void)bytes;
  free(ptr);
}

/* The facade alone, with the adapter's profile and the same content, holding the snapshot inside `state`. */
static superfriendo_machine *facade_at(const uint8_t *state, superfriendo_progress *progress) {
  const superfriendo_allocator allocator = {NULL, test_alloc, test_free};
  superfriendo_machine *machine = NULL;
  size_t size = 0u;
  uint8_t *bytes = read_image("diag-s0-tone.sfc", &size);
  CHECK(superfriendo_create("s0-ntsc-lorom", &allocator, &machine, NULL) == SUPERFRIENDO_OK);
  CHECK(superfriendo_load(machine, bytes, (uint32_t)size, UINT64_C(0x0123456789abcdef), NULL) == SUPERFRIENDO_OK);
  CHECK(superfriendo_restore(machine, state + STATE_HEADER, SUPERFRIENDO_S0_SNAPSHOT_BYTES, NULL, progress) ==
        SUPERFRIENDO_OK);
  free(bytes);
  return machine;
}

/* g_damaged becomes g_state with the facade snapshot of `machine`, which is destroyed. */
static void take(superfriendo_machine *machine) {
  uint32_t needed = 0u;
  memcpy(g_damaged, g_state, STATE_BYTES);
  CHECK(superfriendo_snapshot(machine, g_damaged + STATE_HEADER, SUPERFRIENDO_S0_SNAPSHOT_BYTES, &needed) ==
        SUPERFRIENDO_OK);
  CHECK(superfriendo_destroy(&machine) == SUPERFRIENDO_OK);
}

/* The facade accepts the state in g_damaged, so the refusal asserted here is the adapter's own. */
static void refused_state(lf_instance *instance) {
  superfriendo_progress progress;
  superfriendo_machine *machine;
  reseal();
  machine = facade_at(g_damaged, &progress);
  CHECK(superfriendo_destroy(&machine) == SUPERFRIENDO_OK);
  CHECK(lf_restore_snapshot(instance, g_damaged, STATE_BYTES) == LF_INVALID_ARGUMENT);
}

/* A state the core accepts but the adapter could not run is refused, and the target stays exactly as it was. */
static void case_state_unrunnable(void) {
  lf_instance *source;
  lf_instance *target;
  lf_instance *twin;
  superfriendo_machine *facade;
  superfriendo_progress at;
  uint64_t next_line;
  uint64_t shift;
  uint32_t k;
  begin("state-unrunnable");
  source = loaded("diag-s0-tone.sfc");
  run_frames(source, 7u);
  CHECK(lf_capture_snapshot(source, g_good, STATE_BYTES) == LF_OK);
  /* As in state-refused: resampler values the target does not hold. */
  memcpy(g_state, g_good, STATE_BYTES);
  g_state[12] ^= 1u;
  g_state[16] = 0x34u;
  g_state[17] = 0x12u;
  g_state[18] = 0xCDu;
  g_state[19] = 0xABu;
  target = loaded("diag-s0-tone.sfc");
  twin = loaded("diag-s0-tone.sfc");
  run_frames(target, 2u);
  run_frames(twin, 2u);
  CHECK(lf_capture_snapshot(target, g_before, STATE_BYTES) == LF_OK);

  /* The offsets and the trailer are what this case takes them to be. */
  facade = facade_at(g_state, &at);
  CHECK(superfriendo_destroy(&facade) == SUPERFRIENDO_OK);
  CHECK(crc32c(g_state + STATE_HEADER, SUPERFRIENDO_S0_SNAPSHOT_BYTES - 4u) == get_le(g_state + STATE_BYTES - 4, 4));
  next_line = get_le(g_state + AT_NEXT_LINE, 8);
  CHECK(next_line > at.ticks && next_line - at.ticks <= 1364u);

  /* Input queued for the future, which no later input may precede. */
  facade = facade_at(g_state, &at);
  CHECK(superfriendo_set_input(facade, 0u, 0u, at.ticks + 100u * (uint64_t)FRAME_CLOCKS) == SUPERFRIENDO_OK);
  take(facade);
  refused_state(target);

  /* A full input queue. */
  facade = facade_at(g_state, &at);
  for (k = 0u; k < QUEUE_CAP; k++) CHECK(superfriendo_set_input(facade, 0u, 0u, at.ticks) == SUPERFRIENDO_OK);
  CHECK(superfriendo_set_input(facade, 0u, 0u, at.ticks) == SUPERFRIENDO_RESOURCE_EXHAUSTED);
  take(facade);
  refused_state(target);

  /* Counters near overflow. All but the first would still run one frame and fail later. The audio sample counter needs
     no case of its own: the core refuses a total above the clock. */
  memcpy(g_damaged, g_state, STATE_BYTES);
  forge(AT_FRAME_ID, at.frames, UINT64_MAX);
  refused_state(target);
  memcpy(g_damaged, g_state, STATE_BYTES);
  forge(AT_FRAME_ID, at.frames, UINT64_MAX - 100u);
  refused_state(target);
  memcpy(g_damaged, g_state, STATE_BYTES);
  forge(AT_INPUT_APPLIED, at.events_applied, UINT64_MAX - 100u);
  refused_state(target);
  /* The clock 100 frames short of the core's last run target, 2^62: the whole state is moved later in time. */
  shift = (((UINT64_C(1) << 62) - at.ticks) / FRAME_CLOCKS - 100u) * FRAME_CLOCKS;
  memcpy(g_damaged, g_state, STATE_BYTES);
  forge(AT_CLOCK, at.ticks, at.ticks + shift);
  forge(AT_EVENT_CURSOR, at.ticks, at.ticks + shift);
  forge(AT_AUDIO_CLOCK, at.ticks, at.ticks + shift);
  forge(AT_NEXT_LINE, next_line, next_line + shift);
  if (get_le(g_damaged + AT_AUTO_START, 8) != 0u) {
    forge(AT_AUTO_START, get_le(g_damaged + AT_AUTO_START, 8), get_le(g_damaged + AT_AUTO_START, 8) + shift);
  }
  if (get_le(g_damaged + AT_AUTO_END, 8) != 0u) {
    forge(AT_AUTO_END, get_le(g_damaged + AT_AUTO_END, 8), get_le(g_damaged + AT_AUTO_END, 8) + shift);
  }
  refused_state(target);

  /* A frame that never ends: the next beam line is 100 frames away. Only running it shows this. */
  memcpy(g_damaged, g_state, STATE_BYTES);
  forge(AT_NEXT_LINE, next_line, next_line + 100u * (uint64_t)FRAME_CLOCKS);
  refused_state(target);

  /* A core fault in the trial run (the test double) refuses the state and does not halt the instance. */
  g_double.armed = 1;
  g_double.fault_code = SUPERFRIENDO_FAULT_INVARIANT;
  CHECK(lf_restore_snapshot(target, g_state, STATE_BYTES) == LF_INVALID_ARGUMENT);
  g_double.armed = 0;

  CHECK(lf_capture_snapshot(target, g_after, STATE_BYTES) == LF_OK);
  CHECK(memcmp(g_after, g_before, STATE_BYTES) == 0);
  same_frames(target, twin, 4u);

  /* Control: queued input that leaves room for the adapter's own is accepted, and the state runs. */
  facade = facade_at(g_state, &at);
  for (k = 0u; k < QUEUE_CAP - 1u; k++) CHECK(superfriendo_set_input(facade, 0u, 0u, at.ticks) == SUPERFRIENDO_OK);
  take(facade);
  CHECK(lf_restore_snapshot(target, g_damaged, STATE_BYTES) == LF_OK);
  run_frames(target, 3u);
  /* A good state still restores after all of the above. */
  CHECK(lf_restore_snapshot(target, g_good, STATE_BYTES) == LF_OK);
  same_frames(source, target, 4u);
  destroy(&twin);
  destroy(&target);
  destroy(&source);
  passed();
}

int main(int argc, char **argv) {
  int control = 0;
  if (argc == 3 && strcmp(argv[2], "--control") == 0) control = 1;
  if (argc < 2 || argc > 3 || (argc == 3 && control == 0)) {
    fprintf(stderr, "usage: test_adapter IMAGE_DIR [--control]\n");
    return 2;
  }
  g_directory = argv[1];
  case_profile(control);
  case_create_destroy();
  case_load();
  case_alloc_failure();
  case_copier();
  case_set_input();
  case_advance();
  case_stereo();
  case_fault();
  case_fault_control();
  case_media_absent();
  case_media();
  case_media_halted();
  case_state_size();
  case_state_battery();
  case_state_refused();
  case_state_continuation();
  case_state_unrunnable();
  printf("1..%d\n", g_case);
  return 0;
}
