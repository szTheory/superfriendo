// SPDX-License-Identifier: Apache-2.0
/*
 * web/native_ref.c - the native reference run for web/check.mjs: one run through the public facade only. It shares no
 * code with web/adapter.c, so that the two can disagree. web/check.sh builds it into its work directory, from the
 * repository root, with
 *
 *   clang -std=c17 -O2 -fwrapv -Wall -Wextra -Werror -Iinclude c/core/l0_core.c c/core/sys.c c/facade/facade.c \
 *     web/native_ref.c -o <work>/native_ref
 *
 * Usage: native_ref PROFILE ROM FRAMES FIRST LAST MASK SAVE_IN VIDEO AUDIO COUNTS SAVE_OUT
 *   PROFILE          facade profile id
 *   ROM              content bytes
 *   FRAMES           completed video frames to run
 *   FIRST LAST MASK  port 0 holds MASK on frames FIRST..LAST (counted from 0) and nothing on the others
 *   SAVE_IN          battery RAM copied in before the first advance, or `-`
 *   VIDEO            out: one 256x224 RGBA picture per frame
 *   AUDIO            out: the S16LE stereo bytes at 32000 Hz, as the facade returns them
 *   COUNTS           out: one line per frame, its count of sample frames
 *   SAVE_OUT         out: the battery RAM after the last frame, or `-`
 * Exit 0; 1 with one line on stderr when the facade or a file fails; 2 usage.
 */
#include <superfriendo/superfriendo.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The power-on seed: the same as the web module's, or the two runs would differ. */
#define SEED UINT64_C(0x0123456789abcdef)

enum {
  PIXELS = 256 * 224,
  /* One NTSC frame in master clocks (262 lines of 1364). */
  FRAME_CLOCKS = 357368,
  /* Advance calls allowed before a frame must have completed. */
  CALL_LIMIT = 8,
  ROM_CAPACITY = SUPERFRIENDO_S0_MAX_CONTENT_BYTES + 1024,
  SAVE_CAPACITY = 131072,
  AUDIO_CAPACITY = 4096 * 4
};

static uint8_t g_rom[ROM_CAPACITY];
static uint8_t g_save[SAVE_CAPACITY];
static uint8_t g_video[PIXELS * 2];
static uint8_t g_rgba[PIXELS * 4];
static uint8_t g_audio[AUDIO_CAPACITY];

static void die(const char *what) {
  fprintf(stderr, "native_ref: %s\n", what);
  exit(1);
}

static void *take(void *context, uint32_t bytes) {
  (void)context;
  return aligned_alloc(16u, ((size_t)bytes + 15u) & ~(size_t)15u);
}

static void give(void *context, void *ptr, uint32_t bytes) {
  (void)context;
  (void)bytes;
  free(ptr);
}

static size_t read_file(const char *path, uint8_t *out, size_t capacity) {
  FILE *file = fopen(path, "rb");
  size_t size;
  if (file == NULL) die("cannot open an input file");
  size = fread(out, 1u, capacity, file);
  if (ferror(file) != 0 || fgetc(file) != EOF || fclose(file) != 0) die("cannot read an input file");
  return size;
}

static FILE *open_output(const char *path) {
  FILE *file = fopen(path, "wb");
  if (file == NULL) die("cannot open an output file");
  return file;
}

static void put(FILE *file, const void *bytes, size_t size) {
  if (size != 0u && fwrite(bytes, 1u, size, file) != size) die("cannot write an output file");
}

static void close_output(FILE *file) {
  if (fclose(file) != 0) die("cannot write an output file");
}

static uint32_t number(const char *text) {
  char *end = NULL;
  const unsigned long value = strtoul(text, &end, 0);
  if (end == text || *end != '\0' || value > UINT32_MAX) {
    fprintf(stderr, "native_ref: not a number: %s\n", text);
    exit(2);
  }
  return (uint32_t)value;
}

/* 15-bit little-endian r | g << 5 | b << 10 to RGBA, each component (v << 3) | (v >> 2), alpha 255. */
static void to_rgba(void) {
  size_t i;
  for (i = 0u; i < PIXELS; i++) {
    const unsigned value = (unsigned)g_video[2u * i] | ((unsigned)g_video[2u * i + 1u] << 8);
    unsigned channel;
    for (channel = 0u; channel < 3u; channel++) {
      const unsigned v = (value >> (5u * channel)) & 31u;
      g_rgba[4u * i + channel] = (uint8_t)((v << 3) | (v >> 2));
    }
    g_rgba[4u * i + 3u] = 255u;
  }
}

int main(int argc, char **argv) {
  const superfriendo_allocator allocator = {NULL, take, give};
  superfriendo_machine *machine = NULL;
  superfriendo_progress progress;
  FILE *video_file;
  FILE *audio_file;
  FILE *counts_file;
  uint8_t *ram = NULL;
  uint32_t ram_bytes = 0u;
  uint32_t frames;
  uint32_t first;
  uint32_t last;
  uint32_t mask;
  uint32_t frame;
  uint64_t completed = 0u;
  size_t rom_bytes;

  if (argc != 12) {
    fprintf(stderr,
            "usage: native_ref PROFILE ROM FRAMES FIRST LAST MASK SAVE_IN VIDEO AUDIO COUNTS SAVE_OUT\n");
    return 2;
  }
  frames = number(argv[3]);
  first = number(argv[4]);
  last = number(argv[5]);
  mask = number(argv[6]);
  rom_bytes = read_file(argv[2], g_rom, sizeof(g_rom));

  memset(&progress, 0, sizeof(progress));
  if (superfriendo_create(argv[1], &allocator, &machine, NULL) != SUPERFRIENDO_OK) die("create refused");
  if (superfriendo_load(machine, g_rom, (uint32_t)rom_bytes, SEED, NULL) != SUPERFRIENDO_OK) die("load refused");
  if (strcmp(argv[7], "-") != 0) {
    const size_t save_bytes = read_file(argv[7], g_save, sizeof(g_save));
    if (superfriendo_sram_view(machine, &ram, &ram_bytes) != SUPERFRIENDO_OK) die("no battery RAM");
    if (save_bytes != ram_bytes) die("the save has the wrong length");
    memcpy(ram, g_save, ram_bytes);
  }

  video_file = open_output(argv[8]);
  audio_file = open_output(argv[9]);
  counts_file = open_output(argv[10]);
  for (frame = 0u; frame < frames; frame++) {
    const uint32_t held = frame >= first && frame <= last ? mask : 0u;
    superfriendo_video_desc video;
    uint32_t needed = 0u;
    uint32_t samples = 0u;
    int calls = 0;
    if (superfriendo_set_input(machine, 0u, held, progress.ticks) != SUPERFRIENDO_OK) die("input refused");
    do {
      superfriendo_audio_desc audio;
      if (calls++ == CALL_LIMIT) die("no completed frame");
      if (superfriendo_advance(machine, FRAME_CLOCKS, &progress) != SUPERFRIENDO_OK) die("advance failed");
      /* The read covers only the last advance, so it follows every call. */
      if (superfriendo_read_audio(machine, &audio, g_audio, sizeof(g_audio), &needed) != SUPERFRIENDO_OK) {
        die("read_audio failed");
      }
      put(audio_file, g_audio, needed);
      samples += audio.samples;
    } while (progress.frames <= completed);
    completed = progress.frames;
    if (superfriendo_read_video(machine, &video, g_video, sizeof(g_video), &needed) != SUPERFRIENDO_OK ||
        video.width != 256u || video.height != 224u || needed != sizeof(g_video)) {
      die("read_video failed");
    }
    to_rgba();
    put(video_file, g_rgba, sizeof(g_rgba));
    if (fprintf(counts_file, "%u\n", (unsigned)samples) < 0) die("cannot write an output file");
  }
  close_output(video_file);
  close_output(audio_file);
  close_output(counts_file);

  if (strcmp(argv[11], "-") != 0) {
    FILE *save_file;
    if (superfriendo_sram_view(machine, &ram, &ram_bytes) != SUPERFRIENDO_OK) die("no battery RAM");
    save_file = open_output(argv[11]);
    put(save_file, ram, ram_bytes);
    close_output(save_file);
  }
  if (superfriendo_destroy(&machine) != SUPERFRIENDO_OK) die("destroy failed");
  return 0;
}
