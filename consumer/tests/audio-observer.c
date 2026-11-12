/*
 * Original, synthetic audio-observer controls. These exercise the same expectation
 * seam used by xkq-replay; they do not model or claim machine audio production.
 */
#include "expect.h"

#include <stdio.h>
#include <string.h>

static const uint8_t changing_signal[] = {
    0xe8, 0x03, 0x18, 0xfc, /* L=+1000, R=-1000 */
    0x30, 0xf8, 0xd0, 0x07, /* L=-2000, R=+2000 */
    0xb8, 0x0b, 0x48, 0xf4, /* L=+3000, R=-3000 */
    0x60, 0xf0, 0xa0, 0x0f  /* L=-4000, R=+4000 */
};

static const uint8_t silent_signal[sizeof changing_signal] = {0};

static const uint8_t stuck_signal[] = {
    0xe8, 0x03, 0x18, 0xfc,
    0xe8, 0x03, 0x18, 0xfc,
    0xe8, 0x03, 0x18, 0xfc,
    0xe8, 0x03, 0x18, 0xfc
};

typedef struct expected_line {
  const char *id;
  int pass;
} expected_line;

static unsigned test_number;
static unsigned failed_tests;
static int bypass_evaluator;

static void report_test(const char *name, int pass) {
  test_number += 1u;
  printf("%s %u - audio-observer.%s\n", pass ? "ok" : "not ok", test_number, name);
  if (!pass) failed_tests += 1u;
}

static int load_expectations(expect *e, const char *text) {
  expect_init(e);
  return expect_parse(e, text, strlen(text)) == NULL;
}

static xkq_audio_desc audio_desc(uint32_t samples) {
  xkq_audio_desc d = {44100u, 2u, XKQ_AUDIO_FORMAT_S16LE_STEREO, samples, 0u};
  return d;
}

static int evaluate_exact(const expect *e, const expected_line *lines, size_t count) {
  FILE *out;
  char line[160];
  size_t i = 0u;
  unsigned actual_failed;
  unsigned expected_failed = 0u;
  int pass = 1;

  if (bypass_evaluator) return 0;
  out = tmpfile();
  if (out == NULL) return 0;
  actual_failed = expect_evaluate(e, out);
  for (i = 0u; i < count; i++) {
    if (!lines[i].pass) expected_failed += 1u;
  }
  i = 0u;
  if (fflush(out) != 0 || fseek(out, 0L, SEEK_SET) != 0) pass = 0;
  while (fgets(line, sizeof line, out) != NULL) {
    char expected[160];
    if (strncmp(line, "assert-detail ", 14u) == 0) {
      fputs(line, stdout);
      continue;
    }
    if (i >= count) {
      pass = 0;
      continue;
    }
    (void)snprintf(expected, sizeof expected, "%s %s\n", lines[i].pass ? "ASSERT-OK" : "ASSERT-FAIL",
                   lines[i].id);
    if (strcmp(line, expected) != 0) pass = 0;
    fputs(line, stdout);
    i += 1u;
  }
  if (i != count || actual_failed != expected_failed) pass = 0;
  (void)fclose(out);
  return pass;
}

static int test_clean_signal(void) {
  static const char assertions[] =
      "assert signal-samples audio.f0.samples == 4\n"
      "assert signal-nonzero audio.f0.nonzero == 4\n"
      "assert signal-sign-change audio.f0.first_sign_change == 1\n"
      "assert signal-distinct audio.distinct_values == 8\n";
  static const expected_line expected[] = {
      {"signal-samples", 1}, {"signal-nonzero", 1}, {"signal-sign-change", 1}, {"signal-distinct", 1}};
  expect e;
  xkq_audio_desc d = audio_desc(4u);
  int pass = load_expectations(&e, assertions) &&
             expect_audio_chunk(&e, 0u, &d, changing_signal, sizeof changing_signal) == NULL;
  if (pass) pass = evaluate_exact(&e, expected, sizeof expected / sizeof expected[0]);
  report_test("clean-signal", pass);
  return pass;
}

static int test_equal_count_silence(void) {
  static const char assertions[] =
      "assert signal-samples audio.f0.samples == 4\n"
      "assert signal-nonzero audio.f0.nonzero >= 1\n"
      "assert signal-sign-change audio.f0.first_sign_change == 1\n"
      "assert signal-distinct audio.distinct_values >= 2\n";
  static const expected_line expected[] = {
      {"signal-samples", 1}, {"signal-nonzero", 0}, {"signal-sign-change", 0}, {"signal-distinct", 0}};
  expect e;
  xkq_audio_desc d = audio_desc(4u);
  int pass = load_expectations(&e, assertions) &&
             expect_audio_chunk(&e, 0u, &d, silent_signal, sizeof silent_signal) == NULL;
  if (pass) pass = evaluate_exact(&e, expected, sizeof expected / sizeof expected[0]);
  report_test("equal-count-silence", pass);
  return pass;
}

static int test_constant_nonzero_stuck(void) {
  static const char assertions[] =
      "assert signal-samples audio.f0.samples == 4\n"
      "assert signal-nonzero audio.f0.nonzero == 4\n"
      "assert signal-sign-change audio.f0.first_sign_change == 1\n"
      "assert signal-distinct audio.distinct_values >= 3\n";
  static const expected_line expected[] = {
      {"signal-samples", 1}, {"signal-nonzero", 1}, {"signal-sign-change", 0}, {"signal-distinct", 0}};
  expect e;
  xkq_audio_desc d = audio_desc(4u);
  int pass = load_expectations(&e, assertions) &&
             expect_audio_chunk(&e, 0u, &d, stuck_signal, sizeof stuck_signal) == NULL;
  if (pass) pass = evaluate_exact(&e, expected, sizeof expected / sizeof expected[0]);
  report_test("constant-nonzero-stuck", pass);
  return pass;
}

static int test_missing_chunk(void) {
  static const char assertions[] =
      "assert signal-chunks audio.chunks == 2\n"
      "assert first-chunk audio.f0.samples == 4\n"
      "assert second-chunk audio.f1.samples == 4\n"
      "assert signal-total audio.samples_total == 8\n";
  static const expected_line expected[] = {
      {"signal-chunks", 0}, {"first-chunk", 1}, {"second-chunk", 0}, {"signal-total", 0}};
  expect e;
  xkq_audio_desc d = audio_desc(4u);
  int pass = load_expectations(&e, assertions) &&
             expect_audio_chunk(&e, 0u, &d, changing_signal, sizeof changing_signal) == NULL;
  if (pass) pass = evaluate_exact(&e, expected, sizeof expected / sizeof expected[0]);
  report_test("missing-chunk", pass);
  return pass;
}

int main(int argc, char **argv) {
  int i;
  for (i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--bypass-evaluator") == 0) bypass_evaluator = 1;
    else if (strcmp(argv[i], "--selftest") != 0) {
      fprintf(stderr, "usage: xkq-audio-observer [--selftest|--bypass-evaluator]\n");
      return 2;
    }
  }

  printf("TAP version 13\n");
  (void)test_clean_signal();
  (void)test_equal_count_silence();
  (void)test_constant_nonzero_stuck();
  (void)test_missing_chunk();
  printf("1..%u\n", test_number);
  return failed_tests == 0u ? 0 : 1;
}

