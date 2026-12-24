/*
 * Original standalone TAP driver for the audio-stats selftest (Phase 73, AUD-01).
 *
 * The mutant sweep (73-03) builds this driver with consumer/audio_stats.c and runs it clean and
 * mutated; the observer target reuses the same audio_stats_selftest function, so this file only
 * owns a main. AUDIO_STATS_SELFTEST must be defined (the sweep's cc line and the observer target do).
 */
#ifndef AUDIO_STATS_SELFTEST
#error "consumer/tests/audio-stats-selftest.c must be compiled with AUDIO_STATS_SELFTEST"
#endif

#include "audio_stats.h"

#include <stdio.h>

static unsigned test_number;
static unsigned failed_tests;

static void report_test(const char *name, int pass) {
  test_number += 1u;
  printf("%s %u - audio-observer.%s\n", pass ? "ok" : "not ok", test_number, name);
  if (!pass) failed_tests += 1u;
}

int main(void) {
  printf("TAP version 13\n");
  (void)audio_stats_selftest(report_test);
  printf("1..%u\n", test_number);
  return failed_tests == 0u ? 0 : 1;
}
