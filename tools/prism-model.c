/*
 * tools/prism-model.c - reference model of the "Prism Pad" scenario rules (09-05).
 *
 * Provenance: original to this repository. It restates the AUTHORED rules of the 09-04 contract (NMI order,
 * stages 0..4, the stage-1 wipe, the three mode 7 presets and the WRAM shadows) in plain C from
 * fixtures/prism-pad/consts.inc and fixtures/prism-pad/inputs.spec only. It never reads the game source, the
 * assembler output or an emulator run: every value is computed from the rules and the recording. A
 * disagreement between this model and a run means one side is wrong; re-derive by hand and say which.
 * Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
 *
 * Usage: prism-model CONSTS INPUTS ASSETS_SPEC RUN MODE
 *   RUN   name of a `run` line in INPUTS (short, wm, hd, m7); an unknown RUN exits 2
 *   MODE  end | events | expect | trace
 *     end     the recording's end clock
 *     events  the event lines `at=N port=0 state=HHHH`
 *     expect  assertions in the consumer/expect.h grammar (guest.report fields, progress, guest.wram block)
 *     trace   one line per NMI (nmi stage wipe preset pad) for hand checking
 * Exit codes: 0 ok, 1 malformed input or inconsistency, 2 usage / unreadable file / unknown RUN or constant.
 * ASSETS_SPEC is accepted for interface symmetry with the Frog Hop model and only checked to be readable.
 *
 * Timing model (the Frog Hop one, restated in meaning; master clocks from c/core/sys.h and checks/s0-replay.sh):
 *   vblank m starts at V0 + m*FRAME; the auto-read captures the pad state in force at V_m + CAPTURE; input
 *   events sit at V_m + EVOFF (mid-frame) so an event after vblank m is first seen by NMI m+1; NMIs are
 *   counted from FIRST_NMI.
 * Pad conversion (the same bit mapping as Frog Hop; c/core/sys.c pad report, bit i of the wire state goes to
 * bit 15-i of the $4218 word): wire Start 0x0008 (bit 3) becomes pad word 0x1000 (bit 12); wire A 0x0100
 * (bit 8) becomes pad word 0x0080 (bit 7). Both are asserted in main() below.
 */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXC 160  /* consts.inc holds 117 lines; the plan's 96 was too small */
#define MAXEV 4096

static char cname[MAXC][32];
static long cval[MAXC];
static int ncon;

static long con(const char *n) {
  int i;
  for (i = 0; i < ncon; i++) if (strcmp(cname[i], n) == 0) return cval[i];
  fprintf(stderr, "prism-model: constant %s not found\n", n);
  exit(2);
}

static void load_consts(const char *path) {
  FILE *f = fopen(path, "r");
  char line[256];
  if (f == NULL) { fprintf(stderr, "prism-model: cannot read %s\n", path); exit(2); }
  while (fgets(line, sizeof line, f) != NULL) {
    char name[32], val[32];
    int n = 0, hex;
    const char *p = line;
    while (isupper((unsigned char)*p) || isdigit((unsigned char)*p) || *p == '_') { if (n < 31) name[n++] = *p; p++; }
    name[n] = '\0';
    if (n == 0) continue;
    while (*p == ' ') p++;
    if (*p != '=') continue;
    p++;
    while (*p == ' ') p++;
    hex = *p == '$';
    if (hex) p++;
    n = 0;
    while (isxdigit((unsigned char)*p)) { if (n < 31) val[n++] = *p; p++; }
    val[n] = '\0';
    if (n == 0 || ncon >= MAXC) { fprintf(stderr, "prism-model: bad constant line: %s", line); exit(1); }
    strcpy(cname[ncon], name);
    cval[ncon++] = strtol(val, NULL, hex ? 16 : 10);
  }
  fclose(f);
}

/* ---- input script */
typedef struct { long m; unsigned state; } evspec;
static long V0, FRAME, EVOFF, FIRST_NMI, CAPTURE;
static evspec evs[MAXEV];
static int nev;
static long run_nmis, run_end;
static int run_found;

static void load_inputs(const char *path, const char *run) {
  FILE *f = fopen(path, "r");
  char line[256], nm[32], rn[32];
  long a, b;
  unsigned s;
  if (f == NULL) { fprintf(stderr, "prism-model: cannot read %s\n", path); exit(2); }
  while (fgets(line, sizeof line, f) != NULL) {
    if (line[0] == '#' || line[0] == '\n') continue;
    if (strncmp(line, "set ", 4) == 0 && sscanf(line, "set %31s %ld", nm, &a) == 2) {
      if (!strcmp(nm, "V0")) V0 = a;
      else if (!strcmp(nm, "FRAME")) FRAME = a;
      else if (!strcmp(nm, "EVOFF")) EVOFF = a;
      else if (!strcmp(nm, "FIRST_NMI")) FIRST_NMI = a;
      else if (!strcmp(nm, "CAPTURE")) CAPTURE = a;
      else { fprintf(stderr, "prism-model: unknown set %s\n", nm); exit(1); }
    } else if (strncmp(line, "run ", 4) == 0 && sscanf(line, "run %31s %ld %ld", rn, &a, &b) == 3) {
      if (!strcmp(rn, run)) { run_nmis = a; run_end = b; run_found = 1; }
    } else if (strncmp(line, "ev ", 3) == 0 && sscanf(line, "ev %31s %ld %x", rn, &a, &s) == 3) {
      if (strcmp(rn, run) != 0) continue;
      if (nev >= MAXEV || s > 0xFFFu || a < 0) { fprintf(stderr, "prism-model: event out of bounds\n"); exit(1); }
      if (nev > 0 && evs[nev - 1].m >= a) { fprintf(stderr, "prism-model: events must be strictly increasing in m\n"); exit(1); }
      evs[nev].m = a; evs[nev].state = s; nev++;
    } else {
      fprintf(stderr, "prism-model: unrecognised inputs line: %s", line);
      exit(1);
    }
  }
  fclose(f);
  if (!run_found) { fprintf(stderr, "prism-model: unknown run %s\n", run); exit(2); }
  if (V0 == 0 || FRAME == 0 || EVOFF == 0 || FIRST_NMI == 0 || CAPTURE == 0 || run_nmis < 1 || run_nmis > 279) {
    fprintf(stderr, "prism-model: incomplete or out-of-range inputs for run %s\n", run);
    exit(1);
  }
  if (run_end == 0) run_end = V0 + (FIRST_NMI + run_nmis - 1) * FRAME + EVOFF;
}

static long event_at(long m) { return V0 + m * FRAME + EVOFF; }

/* wire-order 12-bit state (bit0 = B ... bit11 = R) to the $4218 auto-read word (bit i -> bit 15-i) */
static unsigned pad_word(unsigned state) {
  unsigned w = 0, i;
  for (i = 0; i < 12; i++) if ((state >> i) & 1u) w |= 1u << (15u - i);
  return w;
}

/* ---- game state and rules (the authored rules, restated) */
enum { SH_TM, SH_TS, SH_TMW, SH_CGWSEL, SH_CGADSUB, SH_BGMODE, SH_M7SEL, SH_M7A, SH_M7B, SH_M7C, SH_M7D,
       SH_M7X, SH_M7Y, SH_HOFS, SH_VOFS, SH_HDMA, SH_N };
static const char *const sh_const[SH_N] = { "SH_TM", "SH_TS", "SH_TMW", "SH_CGWSEL", "SH_CGADSUB", "SH_BGMODE",
  "SH_M7SEL", "SH_M7A", "SH_M7B", "SH_M7C", "SH_M7D", "SH_M7X", "SH_M7Y", "SH_HOFS", "SH_VOFS", "SH_HDMA" };
static const char *const sh_name[SH_N] = { "tm", "ts", "tmw", "cgwsel", "cgadsub", "bgmode",
  "m7sel", "m7a", "m7b", "m7c", "m7d", "m7x", "m7y", "hofs", "vofs", "hdma" };

typedef struct {
  unsigned frame, stage, wipe, preset, pad, prev;
  unsigned sh[SH_N];
} game;

static void game_init(game *g) { memset(g, 0, sizeof *g); }

static void program_preset(game *g, unsigned p) {
  char k[32];
  static const char *const f[] = { "M7SEL", "A", "B", "C", "D", "CX", "CY", "HOFS", "VOFS" };
  static const int slot[] = { SH_M7SEL, SH_M7A, SH_M7B, SH_M7C, SH_M7D, SH_M7X, SH_M7Y, SH_HOFS, SH_VOFS };
  unsigned i;
  if (p > 3u) { fprintf(stderr, "prism-model: preset out of range\n"); exit(1); }
  for (i = 0; i < 9u; i++) {
    snprintf(k, sizeof k, "P%u_%s", p, f[i]);
    g->sh[slot[i]] = (unsigned)con(k);
  }
}

static void stage_entry(game *g) {
  switch (g->stage) {
    case 1:
      g->sh[SH_BGMODE] = (unsigned)con("S0_BGMODE");
      g->sh[SH_TM] = (unsigned)con("S1_TM");
      g->sh[SH_TMW] = (unsigned)con("S1_TMW");
      g->wipe = 0;
      break;
    case 2:
      g->sh[SH_TMW] = (unsigned)con("S2_TMW");
      g->sh[SH_TM] = (unsigned)con("S2_TM");
      g->sh[SH_TS] = (unsigned)con("S2_TS");
      g->sh[SH_CGWSEL] = (unsigned)con("S2_CGWSEL");
      g->sh[SH_CGADSUB] = (unsigned)con("S2_CGADSUB");
      break;
    case 3:
      g->sh[SH_TM] = (unsigned)con("S3_TM");
      g->sh[SH_TS] = (unsigned)con("S3_TS");
      g->sh[SH_CGWSEL] = (unsigned)con("S3_CGWSEL");
      g->sh[SH_CGADSUB] = (unsigned)con("S3_CGADSUB");
      g->sh[SH_HDMA] = (unsigned)con("S3_HDMAEN");
      break;
    case 4:
      g->sh[SH_BGMODE] = (unsigned)con("S4_BGMODE");
      g->sh[SH_TM] = (unsigned)con("S4_TM");
      g->sh[SH_TS] = (unsigned)con("S4_TS");
      g->sh[SH_TMW] = 0;
      g->sh[SH_CGWSEL] = 0;
      g->sh[SH_CGADSUB] = 0;
      g->sh[SH_HDMA] = 0;
      g->preset = 0;
      program_preset(g, 0);
      break;
    default:
      break;
  }
}

/* one NMI: (1) pad word, (2) rising edges and previous pad, (3) Start edge -> next stage + entry, A edge in
 * stage 4 -> next preset, (4) per-frame update of the current stage, (5) frame counter. */
static void game_step(game *g, unsigned pad) {
  unsigned edges = pad & ~g->prev;
  g->pad = pad;
  g->prev = pad;
  if ((edges & (unsigned)con("PAD_START")) != 0u && g->stage < (unsigned)con("STAGE_MAX")) {
    g->stage++;
    stage_entry(g);
  }
  if ((edges & (unsigned)con("PAD_A")) != 0u && g->stage == (unsigned)con("STAGE_MAX")) {
    g->preset = (g->preset + 1u) & (unsigned)con("PRESET_MASK");
    program_preset(g, g->preset);
  }
  if (g->stage == 1u) {
    g->wipe += (unsigned)con("WIPE_STEP");
    if (g->wipe > (unsigned)con("WIPE_MAX")) g->wipe = (unsigned)con("WIPE_MAX");
  }
  g->frame++;
}

/* the pad state captured at vblank m: the state of the last event with at <= V_m + CAPTURE */
static unsigned state_at_capture(long m) {
  long t = V0 + m * FRAME + CAPTURE;
  unsigned s = 0;
  int i;
  for (i = 0; i < nev; i++) if (event_at(evs[i].m) <= t) s = evs[i].state;
  return s;
}

static int events_applied(void) {
  int i, n = 0;
  for (i = 0; i < nev; i++) if (event_at(evs[i].m) < run_end) n++;
  return n;
}

static void run_game(game *g, int trace) {
  long m;
  game_init(g);
  for (m = FIRST_NMI; m < FIRST_NMI + run_nmis; m++) {
    unsigned st = state_at_capture(m);
    game_step(g, pad_word(st));
    if (trace) printf("nmi=%u stage=%u wipe=%u preset=%u pad=%04x\n", g->frame, g->stage, g->wipe, g->preset, g->pad);
  }
}

int main(int argc, char **argv) {
  game g;
  int i;
  const char *mode;
  if (pad_word(0x0008u) != 0x1000u || pad_word(0x0100u) != 0x0080u) { fprintf(stderr, "prism-model: pad mapping broken\n"); return 1; }
  if (argc != 6) { fprintf(stderr, "usage: prism-model CONSTS INPUTS ASSETS_SPEC RUN end|events|expect|trace\n"); return 2; }
  mode = argv[5];
  if (strcmp(mode, "end") && strcmp(mode, "events") && strcmp(mode, "expect") && strcmp(mode, "trace")) {
    fprintf(stderr, "prism-model: unknown mode %s\n", mode);
    return 2;
  }
  { FILE *a = fopen(argv[3], "r"); if (a == NULL) { fprintf(stderr, "prism-model: cannot read %s\n", argv[3]); return 2; } fclose(a); }
  load_consts(argv[1]);
  load_inputs(argv[2], argv[4]);
  if (!strcmp(mode, "end")) { printf("%ld\n", run_end); return 0; }
  if (!strcmp(mode, "events")) {
    for (i = 0; i < nev; i++) {
      if (event_at(evs[i].m) >= run_end) { fprintf(stderr, "prism-model: event %d is not before the end\n", i); return 1; }
      printf("at=%ld port=0 state=%04x\n", event_at(evs[i].m), evs[i].state);
    }
    return 0;
  }
  run_game(&g, !strcmp(mode, "trace"));
  if (!strcmp(mode, "trace")) return 0;
  printf("# Derived by tools/prism-model.c from consts.inc + inputs.spec rules; never from an emulator run.\n");
  printf("# NMIs counted: %ld (vblanks %ld..%ld). Recording end=%ld; events before end: %d.\n",
         run_nmis, FIRST_NMI, FIRST_NMI + run_nmis - 1, run_end, events_applied());
  printf("assert report-version guest.report.version == 1\n");
  printf("assert nmi-count guest.report.nmi_count == %u\n", g.frame);
  printf("assert input-events progress.events_applied == %d\n", events_applied());
  printf("assert requested-progress progress.ticks >= %ld\n", run_end);
  printf("# Semantic guest assertions (guest.wram.ADDR.WIDTH, WRAM offset in hex, 2-byte little-endian words):\n");
  printf("assert wram-magic guest.wram.%04lx.2 == %u\n", con("ST_MAGIC"), (unsigned)con("STATE_MAGIC"));
  printf("assert wram-frame guest.wram.%04lx.2 == %u\n", con("ST_FRAME"), g.frame);
  printf("assert wram-stage guest.wram.%04lx.2 == %u\n", con("ST_STAGE"), g.stage);
  printf("assert wram-wipe guest.wram.%04lx.2 == %u\n", con("ST_WIPE"), g.wipe);
  printf("assert wram-preset guest.wram.%04lx.2 == %u\n", con("ST_PRESET"), g.preset);
  printf("assert wram-pad guest.wram.%04lx.2 == %u\n", con("ST_PAD"), g.pad);
  printf("assert wram-prev guest.wram.%04lx.2 == %u\n", con("ST_PREV"), g.prev);
  for (i = 0; i < SH_N; i++)
    printf("assert wram-sh-%s guest.wram.%04lx.2 == %u\n", sh_name[i], con(sh_const[i]), g.sh[i]);
  return 0;
}
