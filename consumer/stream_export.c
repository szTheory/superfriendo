/*
 * superfriendo-stream-export: dependency-free PPM/WAV writer for superfriendo-run output.
 * Original, copy-pasteable C17 helper; format provenance is in docs/stream-export.md.
 */
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_stats.h"

#define STREAM_FIELDS 21u
#define LINE_CAP 2048u
#define MAX_DIMENSION 4096u
#define MAX_FRAME_BYTES (64u * 1024u * 1024u)

static const char streams_header[] =
  "stream\tindex\toffset\tbytes\tmaster_clock\twidth\theight\tstride\tformat\tfield\tregion\t"
  "rate\tchannels\tsamples\tprogress_frames\tevents_applied\tlatch_xor\tscratch_lo\tscratch_hi\t"
  "audio_samples_total\ttime_consumed";

typedef struct {
  uint64_t offset;
  uint64_t bytes;
  uint32_t width;
  uint32_t height;
  uint32_t stride;
} frame_desc;

typedef struct {
  uint64_t video_bytes;
  uint64_t audio_bytes;
  uint64_t video_count;
  uint64_t audio_count;
  uint32_t audio_rate;
  int audio_rate_seen;
  int selected_seen;
  frame_desc selected;
} stream_info;

typedef struct {
  char *table;
  char *video;
  char *audio;
} input_paths;

static int refuse(const char *reason) {
  (void)fprintf(stderr, "FAIL-REASON: stream-export.%s\n", reason);
  return 1;
}

static char *join_path(const char *directory, const char *name) {
  size_t d = strlen(directory);
  size_t n = strlen(name);
  int has_separator = d > 0u && (directory[d - 1u] == '/' || directory[d - 1u] == '\\');
  char *joined;
  if (d > SIZE_MAX - n - 2u) return NULL;
  joined = (char *)malloc(d + n + (has_separator ? 1u : 2u));
  if (joined == NULL) return NULL;
  (void)snprintf(joined, d + n + (has_separator ? 1u : 2u), "%s%s%s", directory,
                 has_separator ? "" : "/", name);
  return joined;
}

static void free_paths(input_paths *paths) {
  free(paths->table);
  free(paths->video);
  free(paths->audio);
  paths->table = NULL;
  paths->video = NULL;
  paths->audio = NULL;
}

static int make_paths(const char *directory, input_paths *paths) {
  paths->table = join_path(directory, "streams.tsv");
  paths->video = join_path(directory, "video.raw");
  paths->audio = join_path(directory, "audio.s16le");
  return paths->table != NULL && paths->video != NULL && paths->audio != NULL;
}

static int parse_u64(const char *text, uint64_t *value) {
  char *end = NULL;
  unsigned long long parsed;
  if (text[0] < '0' || text[0] > '9') return 0;
  errno = 0;
  parsed = strtoull(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0' || parsed > (unsigned long long)UINT64_MAX) return 0;
  *value = (uint64_t)parsed;
  return 1;
}

static int split_fields(char *line, char *fields[STREAM_FIELDS]) {
  size_t count = 1u;
  char *p;
  fields[0] = line;
  for (p = line; *p != '\0'; p++) {
    if (*p == '\t') {
      *p = '\0';
      if (count == STREAM_FIELDS) return 0;
      fields[count++] = p + 1;
    }
  }
  return count == STREAM_FIELDS;
}

static int file_size(const char *path, uint64_t *size) {
  FILE *file = fopen(path, "rb");
  long end;
  int ok;
  if (file == NULL) return 0;
  ok = fseek(file, 0L, SEEK_END) == 0;
  end = ok ? ftell(file) : -1L;
  ok = ok && end >= 0L && fseek(file, 0L, SEEK_SET) == 0;
  if (fclose(file) != 0) ok = 0;
  if (!ok) return 0;
  *size = (uint64_t)end;
  return 1;
}

static int checked_add(uint64_t current, uint64_t amount, uint64_t *result) {
  if (amount > UINT64_MAX - current) return 0;
  *result = current + amount;
  return 1;
}

static int read_streams(const input_paths *paths, uint64_t selected_index, int need_video,
                        stream_info *info) {
  FILE *table = fopen(paths->table, "rb");
  char line[LINE_CAP];
  uint64_t video_size;
  uint64_t audio_size;
  int ok = 1;
  memset(info, 0, sizeof *info);
  if (table == NULL) return refuse("table-open");
  if (fgets(line, sizeof line, table) == NULL) { (void)fclose(table); return refuse("header"); }
  {
    size_t length = strlen(line);
    if (length > 0u && line[length - 1u] == '\n') line[--length] = '\0';
    if (strchr(line, '\r') != NULL || strcmp(line, streams_header) != 0) {
      (void)fclose(table);
      return refuse("header");
    }
  }
  while (fgets(line, sizeof line, table) != NULL) {
    size_t length = strlen(line);
    char *fields[STREAM_FIELDS];
    uint64_t index, offset, bytes, next;
    if (length == 0u || line[length - 1u] != '\n') {
      if (!feof(table)) { ok = 0; break; }
    } else {
      line[--length] = '\0';
    }
    if (length == 0u || strchr(line, '\r') != NULL || !split_fields(line, fields)) { ok = 0; break; }
    if (strcmp(fields[0], "progress") == 0) continue;
    if (strcmp(fields[0], "video") == 0) {
      uint64_t width, height, stride, format, field, region;
      uint64_t expected;
      frame_desc frame;
      if (!parse_u64(fields[1], &index) || !parse_u64(fields[2], &offset) ||
          !parse_u64(fields[3], &bytes) || !parse_u64(fields[5], &width) ||
          !parse_u64(fields[6], &height) || !parse_u64(fields[7], &stride) ||
          !parse_u64(fields[8], &format) || !parse_u64(fields[9], &field) ||
          !parse_u64(fields[10], &region) || index != info->video_count ||
          offset != info->video_bytes || format != 1u || field > UINT32_MAX || region > UINT32_MAX ||
          width == 0u || height == 0u || width > MAX_DIMENSION || height > MAX_DIMENSION ||
          stride < width * 2u || stride > UINT32_MAX || height > UINT64_MAX / stride) {
        ok = 0;
        break;
      }
      expected = stride * height;
      if (bytes != expected || bytes > MAX_FRAME_BYTES ||
          !checked_add(info->video_bytes, bytes, &next)) { ok = 0; break; }
      frame.offset = offset;
      frame.bytes = bytes;
      frame.width = (uint32_t)width;
      frame.height = (uint32_t)height;
      frame.stride = (uint32_t)stride;
      if (index == selected_index) { info->selected = frame; info->selected_seen = 1; }
      info->video_bytes = next;
      info->video_count++;
      continue;
    }
    if (strcmp(fields[0], "audio") == 0) {
      uint64_t format, rate, channels, samples;
      if (!parse_u64(fields[1], &index) || !parse_u64(fields[2], &offset) ||
          !parse_u64(fields[3], &bytes) || !parse_u64(fields[8], &format) ||
          !parse_u64(fields[11], &rate) || !parse_u64(fields[12], &channels) ||
          !parse_u64(fields[13], &samples) || index != info->audio_count ||
          offset != info->audio_bytes || format != 1u || channels != 2u || rate == 0u ||
          rate > UINT32_MAX || samples > UINT64_MAX / 4u || bytes != samples * 4u) {
        ok = 0;
        break;
      }
      if (info->audio_rate_seen && rate != info->audio_rate) { ok = 0; break; }
      info->audio_rate = (uint32_t)rate;
      info->audio_rate_seen = 1;
      if (!checked_add(info->audio_bytes, bytes, &next)) { ok = 0; break; }
      info->audio_bytes = next;
      info->audio_count++;
      continue;
    }
    ok = 0;
    break;
  }
  if (ferror(table)) ok = 0;
  if (fclose(table) != 0) ok = 0;
  if (!ok) return refuse("descriptor");
  if ((need_video && (!info->selected_seen || info->video_count == 0u)) ||
      info->audio_count == 0u || !info->audio_rate_seen) return refuse("missing-stream");
  if (!file_size(paths->audio, &audio_size) || audio_size != info->audio_bytes)
    return refuse("file-length");
  if (need_video && (!file_size(paths->video, &video_size) || video_size != info->video_bytes))
    return refuse("file-length");
  if (info->audio_bytes > UINT32_MAX - 36u || info->audio_rate > UINT32_MAX / 4u)
    return refuse("wav-size");
  return 0;
}

static uint8_t expand5(uint32_t value) {
  return (uint8_t)((value * 255u + 15u) / 31u);
}

static int close_output(FILE *output, const char *path, int ok) {
  if (output != NULL) {
    if (fflush(output) != 0) ok = 0;
    if (fclose(output) != 0) ok = 0;
  }
  if (!ok) {
    (void)remove(path);
    return refuse("write");
  }
  return 0;
}

static int export_ppm(const input_paths *paths, const stream_info *info, const char *output_path) {
  FILE *input = fopen(paths->video, "rb");
  FILE *output;
  uint8_t *source = NULL;
  uint8_t *rgb = NULL;
  uint32_t y;
  int ok = 1;
  if (input == NULL) return refuse("video-open");
  if (info->selected.offset > (uint64_t)LONG_MAX || fseek(input, (long)info->selected.offset, SEEK_SET) != 0) {
    (void)fclose(input);
    return refuse("video-seek");
  }
  output = fopen(output_path, "wbx");
  if (output == NULL) { (void)fclose(input); return refuse("output-open"); }
  source = (uint8_t *)malloc(info->selected.stride);
  rgb = (uint8_t *)malloc((size_t)info->selected.width * 3u);
  if (source == NULL || rgb == NULL ||
      fprintf(output, "P6\n%u %u\n255\n", (unsigned)info->selected.width,
              (unsigned)info->selected.height) < 0) ok = 0;
  for (y = 0u; ok && y < info->selected.height; y++) {
    uint32_t x;
    if (fread(source, 1u, info->selected.stride, input) != info->selected.stride) { ok = 0; break; }
    for (x = 0u; x < info->selected.width; x++) {
      uint32_t pixel = (uint32_t)source[x * 2u] | ((uint32_t)source[x * 2u + 1u] << 8);
      rgb[x * 3u] = expand5(pixel & 31u);
      rgb[x * 3u + 1u] = expand5((pixel >> 5) & 31u);
      rgb[x * 3u + 2u] = expand5((pixel >> 10) & 31u);
    }
    if (fwrite(rgb, 1u, (size_t)info->selected.width * 3u, output) != (size_t)info->selected.width * 3u)
      ok = 0;
  }
  free(source);
  free(rgb);
  if (fclose(input) != 0) ok = 0;
  return close_output(output, output_path, ok);
}

static int put_u16le(FILE *file, uint32_t value) {
  return fputc((int)(value & 0xFFu), file) != EOF && fputc((int)((value >> 8) & 0xFFu), file) != EOF;
}

static int put_u32le(FILE *file, uint32_t value) {
  return put_u16le(file, value & 0xFFFFu) && put_u16le(file, value >> 16);
}

static int copy_bytes(FILE *input, FILE *output, uint64_t count) {
  uint8_t buffer[8192];
  while (count > 0u) {
    size_t want = count < sizeof buffer ? (size_t)count : sizeof buffer;
    size_t got = fread(buffer, 1u, want, input);
    if (got != want || fwrite(buffer, 1u, got, output) != got) return 0;
    count -= got;
  }
  return 1;
}

static int export_wav(const input_paths *paths, const stream_info *info, const char *output_path) {
  FILE *input = fopen(paths->audio, "rb");
  FILE *output;
  uint32_t data_size = (uint32_t)info->audio_bytes;
  uint32_t rate = info->audio_rate;
  int ok;
  if (input == NULL) return refuse("audio-open");
  output = fopen(output_path, "wbx");
  if (output == NULL) { (void)fclose(input); return refuse("output-open"); }
  ok = fwrite("RIFF", 1u, 4u, output) == 4u && put_u32le(output, 36u + data_size) &&
       fwrite("WAVEfmt ", 1u, 8u, output) == 8u && put_u32le(output, 16u) &&
       put_u16le(output, 1u) && put_u16le(output, 2u) && put_u32le(output, rate) &&
       put_u32le(output, rate * 4u) && put_u16le(output, 4u) && put_u16le(output, 16u) &&
       fwrite("data", 1u, 4u, output) == 4u && put_u32le(output, data_size) &&
       copy_bytes(input, output, info->audio_bytes);
  if (fclose(input) != 0) ok = 0;
  return close_output(output, output_path, ok);
}

/* stats: feed the validated audio stream through the shared helper and print the one AUDIO-STATS
 * line (Phase 73, AUD-01). read_streams already proved the descriptor, format, rate and lengths. */
static int export_stats(const input_paths *paths, const stream_info *info) {
  FILE *input = fopen(paths->audio, "rb");
  audio_stats_accumulator acc;
  uint8_t buffer[8192];
  uint64_t remaining = info->audio_bytes;
  char line[256];
  int n;
  if (input == NULL) return refuse("audio-open");
  audio_stats_init(&acc);
  while (remaining > 0u) {
    size_t want = remaining < sizeof buffer ? (size_t)remaining : sizeof buffer;
    size_t got = fread(buffer, 1u, want, input);
    const char *reason;
    if (got != want) { (void)fclose(input); return refuse("read"); }
    reason = audio_stats_update(&acc, buffer, got);
    if (reason != NULL) { (void)fclose(input); return refuse("audio-stats.range"); }
    remaining -= (uint64_t)got;
  }
  if (fclose(input) != 0) return refuse("read");
  n = audio_stats_format(&acc, line, sizeof line);
  if (n < 0 || n >= (int)sizeof line) return refuse("audio-stats.range");
  (void)printf("%s\n", line);
  return 0;
}

static int usage(void) {
  (void)fprintf(stderr, "usage: superfriendo-stream-export ppm RUN_DIR FRAME_INDEX OUTPUT.ppm\n"
                        "       superfriendo-stream-export wav RUN_DIR OUTPUT.wav\n"
                        "       superfriendo-stream-export stats RUN_DIR\n");
  return 2;
}

int main(int argc, char **argv) {
  const char *mode;
  const char *directory;
  const char *output_path;
  uint64_t frame_index = 0u;
  int need_video;
  input_paths paths = {NULL, NULL, NULL};
  stream_info info;
  int result;
  if (argc < 2) return usage();
  mode = argv[1];
  if (strcmp(mode, "ppm") == 0) {
    if (argc != 5 || !parse_u64(argv[3], &frame_index)) return usage();
    directory = argv[2];
    output_path = argv[4];
    need_video = 1;
  } else if (strcmp(mode, "wav") == 0) {
    if (argc != 4) return usage();
    directory = argv[2];
    output_path = argv[3];
    need_video = 0;
  } else if (strcmp(mode, "stats") == 0) {
    if (argc != 3) return usage();
    directory = argv[2];
    output_path = NULL;
    need_video = 0;
  } else return usage();
  if (!make_paths(directory, &paths)) { free_paths(&paths); return refuse("allocation"); }
  result = read_streams(&paths, frame_index, need_video, &info);
  if (result == 0) {
    if (strcmp(mode, "stats") == 0) {
      result = export_stats(&paths, &info);
    } else {
      result = need_video ? export_ppm(&paths, &info, output_path) : export_wav(&paths, &info, output_path);
      if (result == 0) {
        (void)printf("stream-export: %s written\n", need_video ? "PPM" : "WAV");
      }
    }
  }
  free_paths(&paths);
  return result;
}
