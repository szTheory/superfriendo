/* consumer/trace_diff.c - xkq-trace-diff, the first-divergence tool for xkq-trace-v0 files (plan 11-07, DBG-01).
 *
 * Tracer slice: two traces, SAME or the first differing step and column. No dependency beyond libc, no allocation. */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TD_LINE_LIMIT 8192u
#define TD_COLUMNS 11u

static const char *const k_columns[TD_COLUMNS] = {"step", "clock", "kind", "ticks", "events", "frames",
                                                  "records", "ovf", "chunk", "state_sha256", "rec"};

/* Read one LF-terminated line into buf (without the LF). 1 = line, 0 = end of file, -1 = too long or no LF. */
static int td_read_line(FILE *fp, char *buf) {
  size_t n = 0u;
  int c;
  while ((c = getc(fp)) != EOF) {
    if (c == '\n') {
      buf[n] = '\0';
      return 1;
    }
    if (n >= TD_LINE_LIMIT) return -1;
    buf[n++] = (char)c;
  }
  return n == 0u ? 0 : -1;
}

static size_t td_split(char *line, char **f, size_t max) {
  size_t n = 0u;
  f[n++] = line;
  for (; *line != '\0'; line++) {
    if (*line == '\t') {
      *line = '\0';
      if (n >= max) return max + 1u;
      f[n++] = line + 1;
    }
  }
  return n;
}

int main(int argc, char **argv) {
  static char la[TD_LINE_LIMIT + 1u];
  static char lb[TD_LINE_LIMIT + 1u];
  char *fa[TD_COLUMNS + 1u];
  char *fb[TD_COLUMNS + 1u];
  FILE *a;
  FILE *b;
  uint64_t idx = 0u;
  unsigned i;
  if (argc != 3) {
    fprintf(stderr, "usage: xkq-trace-diff A.trace B.trace\n");
    return 2;
  }
  a = fopen(argv[1], "rb");
  b = fopen(argv[2], "rb");
  if (a == NULL || b == NULL) return 2;
  for (i = 0u; i < 3u; i++) {
    if (td_read_line(a, la) != 1 || td_read_line(b, lb) != 1) return 2;
  }
  for (;;) {
    int ra = td_read_line(a, la);
    int rb = td_read_line(b, lb);
    if (ra != 1 || rb != 1) break;
    if (strncmp(la, "end\t", 4) == 0) break;
    if (td_split(la, fa, TD_COLUMNS) != TD_COLUMNS || td_split(lb, fb, TD_COLUMNS) != TD_COLUMNS) return 2;
    for (i = 0u; i < 10u; i++) {
      if (strcmp(fa[i], fb[i]) != 0) {
        printf("DIVERGE step=%" PRIu64 " clock=%s field=%s a=%s b=%s\n", idx, fa[1], k_columns[i], fa[i], fb[i]);
        return 1;
      }
    }
    idx += 1u;
  }
  printf("SAME lines=%" PRIu64 "\n", idx);
  return 0;
}
