/*
 * Original, synthetic audio-observer controls. These exercise the same expectation
 * seam used by superfriendo-replay; they do not model or claim machine audio production.
 */
#include "expect.h"
#include "audio_stats.h"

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

static superfriendo_audio_desc audio_desc(uint32_t samples) {
  superfriendo_audio_desc d = {44100u, 2u, SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO, samples, 0u};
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
      printf("# %s", line);
      continue;
    }
    if (i >= count) {
      pass = 0;
      continue;
    }
    (void)snprintf(expected, sizeof expected, "%s %s\n", lines[i].pass ? "ASSERT-OK" : "ASSERT-FAIL",
                   lines[i].id);
    if (strcmp(line, expected) != 0) pass = 0;
    printf("# %s", line);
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
  superfriendo_audio_desc d = audio_desc(4u);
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
  superfriendo_audio_desc d = audio_desc(4u);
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
  superfriendo_audio_desc d = audio_desc(4u);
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
  superfriendo_audio_desc d = audio_desc(4u);
  int pass = load_expectations(&e, assertions) &&
             expect_audio_chunk(&e, 0u, &d, changing_signal, sizeof changing_signal) == NULL;
  if (pass) pass = evaluate_exact(&e, expected, sizeof expected / sizeof expected[0]);
  report_test("missing-chunk", pass);
  return pass;
}

static int test_refusal_case(const char *name, const superfriendo_audio_desc *d, const uint8_t *data, uint32_t len,
                             const char *expected_reason) {
  expect e;
  const char *reason;
  expect_init(&e);
  reason = expect_audio_chunk(&e, 0u, d, data, len);
  if (reason == NULL || strcmp(reason, expected_reason) != 0) {
    printf("# refusal %s expected=%s got=%s\n", name, expected_reason, reason == NULL ? "none" : reason);
    report_test(name, 0);
    return 0;
  }
  report_test(name, 1);
  return 1;
}

static int test_null_descriptor(void) {
  return test_refusal_case("null-descriptor-refused", NULL, NULL, 0u, "audio-descriptor");
}

static int test_null_nonzero_payload(void) {
  superfriendo_audio_desc d = audio_desc(1u);
  return test_refusal_case("null-nonzero-payload-refused", &d, NULL, 4u, "audio-payload");
}

static int test_malformed_format(void) {
  superfriendo_audio_desc d = audio_desc(4u);
  d.format = 99u;
  return test_refusal_case("malformed-format-refused", &d, changing_signal, sizeof changing_signal,
                           "audio-format");
}

static int test_malformed_channels(void) {
  superfriendo_audio_desc d = audio_desc(4u);
  d.channels = 1u;
  return test_refusal_case("malformed-channels-refused", &d, changing_signal, sizeof changing_signal,
                           "audio-channels");
}

static int test_misaligned_payload(void) {
  static const uint8_t bytes[3] = {0xe8, 0x03, 0x18};
  superfriendo_audio_desc d = audio_desc(0u);
  return test_refusal_case("misaligned-payload-refused", &d, bytes, sizeof bytes, "audio-payload");
}

static int test_truncated_payload(void) {
  superfriendo_audio_desc d = audio_desc(4u);
  return test_refusal_case("truncated-payload-refused", &d, changing_signal, sizeof changing_signal - 4u,
                           "audio-truncated");
}

static int test_wrong_descriptor_count(void) {
  superfriendo_audio_desc d = audio_desc(3u);
  return test_refusal_case("wrong-descriptor-count-refused", &d, changing_signal, sizeof changing_signal,
                           "audio-count");
}

static int test_zero_null_is_not_signal(void) {
  static const char assertions[] =
      "assert zero-samples audio.f0.samples == 0\n"
      "assert signal-nonzero audio.f0.nonzero >= 1\n";
  static const expected_line expected[] = {{"zero-samples", 1}, {"signal-nonzero", 0}};
  expect e;
  superfriendo_audio_desc d = audio_desc(0u);
  int pass = load_expectations(&e, assertions) && expect_audio_chunk(&e, 0u, &d, NULL, 0u) == NULL;
  if (pass) pass = evaluate_exact(&e, expected, sizeof expected / sizeof expected[0]);
  report_test("zero-null-valid-but-not-signal", pass);
  return pass;
}

static int test_sample_total_overflow(void) {
  expect e;
  superfriendo_audio_desc d = audio_desc(1u);
  const char *reason;
  expect_init(&e);
  e.audio_samples_total = UINT64_MAX;
  reason = expect_audio_chunk(&e, 0u, &d, changing_signal, 4u);
  if (reason == NULL || strcmp(reason, "audio-range") != 0) {
    printf("# overflow sample-total expected=audio-range got=%s\n", reason == NULL ? "none" : reason);
    report_test("sample-total-overflow-refused", 0);
    return 0;
  }
  report_test("sample-total-overflow-refused", 1);
  return 1;
}

static int test_nonzero_total_overflow(void) {
  expect e;
  superfriendo_audio_desc d = audio_desc(1u);
  const char *reason;
  expect_init(&e);
  e.audio_nonzero_total = UINT64_MAX;
  reason = expect_audio_chunk(&e, 0u, &d, changing_signal, 4u);
  if (reason == NULL || strcmp(reason, "audio-range") != 0) {
    printf("# overflow nonzero-total expected=audio-range got=%s\n", reason == NULL ? "none" : reason);
    report_test("nonzero-total-overflow-refused", 0);
    return 0;
  }
  report_test("nonzero-total-overflow-refused", 1);
  return 1;
}

static int test_chunk_total_overflow(void) {
  expect e;
  superfriendo_audio_desc d = audio_desc(0u);
  const char *reason;
  expect_init(&e);
  e.audio_chunks = UINT64_MAX;
  reason = expect_audio_chunk(&e, UINT64_MAX, &d, NULL, 0u);
  if (reason == NULL || strcmp(reason, "audio-range") != 0) {
    printf("# overflow chunk-total expected=audio-range got=%s\n", reason == NULL ? "none" : reason);
    report_test("chunk-total-overflow-refused", 0);
    return 0;
  }
  report_test("chunk-total-overflow-refused", 1);
  return 1;
}

static int test_repeated_index_refused(void) {
  expect e;
  superfriendo_audio_desc d = audio_desc(4u);
  const char *repeat_reason;
  const char *next_reason;
  int pass;
  expect_init(&e);
  pass = expect_audio_chunk(&e, 0u, &d, changing_signal, sizeof changing_signal) == NULL;
  repeat_reason = expect_audio_chunk(&e, 0u, &d, changing_signal, sizeof changing_signal);
  next_reason = expect_audio_chunk(&e, 1u, &d, changing_signal, sizeof changing_signal);
  pass = pass && repeat_reason != NULL && strcmp(repeat_reason, "audio-index") == 0 &&
         next_reason == NULL && e.audio_chunks == 2u && e.audio_samples_total == 8u;
  if (!pass) {
    printf("# repeated-index expected=audio-index got=%s next=%s chunks=%llu samples=%llu\n",
           repeat_reason == NULL ? "none" : repeat_reason, next_reason == NULL ? "none" : next_reason,
           (unsigned long long)e.audio_chunks, (unsigned long long)e.audio_samples_total);
  }
  report_test("repeated-index-refused", pass);
  return pass;
}

int main(int argc, char **argv) {
  int i;
  for (i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--bypass-evaluator") == 0) bypass_evaluator = 1;
    else if (strcmp(argv[i], "--selftest") != 0) {
      fprintf(stderr, "usage: superfriendo-audio-observer [--selftest|--bypass-evaluator]\n");
      return 2;
    }
  }

  printf("TAP version 13\n");
  (void)test_clean_signal();
  (void)test_equal_count_silence();
  (void)test_constant_nonzero_stuck();
  (void)test_missing_chunk();
  (void)test_null_descriptor();
  (void)test_null_nonzero_payload();
  (void)test_malformed_format();
  (void)test_malformed_channels();
  (void)test_misaligned_payload();
  (void)test_truncated_payload();
  (void)test_wrong_descriptor_count();
  (void)test_zero_null_is_not_signal();
  (void)test_sample_total_overflow();
  (void)test_nonzero_total_overflow();
  (void)test_chunk_total_overflow();
  (void)test_repeated_index_refused();
  (void)audio_stats_selftest(report_test);
  printf("1..%u\n", test_number);
  return failed_tests == 0u ? 0 : 1;
}

