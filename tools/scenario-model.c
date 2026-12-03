/*
 * tools/scenario-model.c - reference model of the "Frog Hop" scenario game rules (06-05c).
 *
 * Provenance: original to this repository. It re-implements the AUTHORED rules of
 * fixtures/scenario/frog-hop.s in plain C from the same constants (fixtures/scenario/consts.inc) and the
 * input script (fixtures/scenario/inputs.spec), and derives (a) the input recording events and (b) the
 * expected semantic values. It never runs, reads or links the emulator: every expected value is computed
 * from the game rules and the recording only, never from emulator output. A disagreement between this
 * model and a run means one of the two is wrong; re-derive by hand and say which side was wrong.
 * Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
 *
 * Usage: scenario-model CONSTS INPUTS ASSETS_SPEC RUN MODE
 *   RUN   name of a `run` line in INPUTS (short, full)
 *   MODE  end | events | expect | wram | trace
 *     end     the recording's `end=` value
 *     events  the event lines `at=N port=0 state=HHHH`
 *     expect  assertions in the consumer/expect.h grammar (guest.report fields, progress.events_applied and
 *             the guest.wram.ADDR.WIDTH state block)
 *     wram    semantic WRAM assertions `wram ID ADDR WIDTH == VALUE` (need an expectation engine that can
 *             read WRAM at an address; see HANDOFF-scenario.md)
 *     trace   one line per frame for hand checking
 *
 * Timing model (master clocks; taken from checks/s0-replay.sh and c/core/sys.h, not from a run):
 *   vblank m starts at V0 + m*FRAME (V0 = 46969 for seed 0123456789abcdef, FRAME = 262*1364 = 357368);
 *   the NMI handler waits for the auto-read, which captures the pad state in force at V_m + CAPTURE (384);
 *   input events sit at V_m + EVOFF (mid-frame), so an event after vblank m is first seen by NMI m+1;
 *   NMIs are counted from FIRST_NMI (the init code is assumed to finish after vblank FIRST_NMI-1).
 */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXC 96
#define MAXEV 4096

static char cname[MAXC][32];
static long cval[MAXC];
static int ncon;

static long con(const char *n) {
  int i;
  for (i = 0; i < ncon; i++) if (strcmp(cname[i], n) == 0) return cval[i];
  fprintf(stderr, "scenario-model: constant %s not found\n", n);
  exit(1);
}

static void load_consts(const char *path) {
  FILE *f = fopen(path, "r");
  char line[256];
  if (f == NULL) { fprintf(stderr, "scenario-model: cannot read %s\n", path); exit(2); }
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
    if (n == 0 || ncon >= MAXC) { fprintf(stderr, "scenario-model: bad constant line: %s", line); exit(1); }
    strcpy(cname[ncon], name);
    cval[ncon++] = strtol(val, NULL, hex ? 16 : 10);
  }
  fclose(f);
}

static uint8_t coin_tab[64];
static void load_coins(const char *path) {
  FILE *f = fopen(path, "r");
  char line[256];
  unsigned a, b;
  if (f == NULL) { fprintf(stderr, "scenario-model: cannot read %s\n", path); exit(2); }
  while (fgets(line, sizeof line, f) != NULL)
    if (strncmp(line, "coin ", 5) == 0 && sscanf(line, "coin %u %u", &a, &b) == 2 && a < 64u) coin_tab[a] = (uint8_t)b;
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
  if (f == NULL) { fprintf(stderr, "scenario-model: cannot read %s\n", path); exit(2); }
  while (fgets(line, sizeof line, f) != NULL) {
    if (line[0] == '#' || line[0] == '\n') continue;
    if (strncmp(line, "set ", 4) == 0 && sscanf(line, "set %31s %ld", nm, &a) == 2) {
      if (!strcmp(nm, "V0")) V0 = a;
      else if (!strcmp(nm, "FRAME")) FRAME = a;
      else if (!strcmp(nm, "EVOFF")) EVOFF = a;
      else if (!strcmp(nm, "FIRST_NMI")) FIRST_NMI = a;
      else if (!strcmp(nm, "CAPTURE")) CAPTURE = a;
      else { fprintf(stderr, "scenario-model: unknown set %s\n", nm); exit(1); }
    } else if (strncmp(line, "run ", 4) == 0 && sscanf(line, "run %31s %ld %ld", rn, &a, &b) == 3) {
      if (!strcmp(rn, run)) { run_nmis = a; run_end = b; run_found = 1; }
    } else if (strncmp(line, "ev ", 3) == 0 && sscanf(line, "ev %31s %ld %x", rn, &a, &s) == 3) {
      if (strcmp(rn, run) != 0) continue;
      if (nev >= MAXEV || s > 0xFFFu || a < 0) exit(1);
      if (nev > 0 && evs[nev - 1].m >= a) { fprintf(stderr, "scenario-model: events must be strictly increasing in m\n"); exit(1); }
      evs[nev].m = a; evs[nev].state = s; nev++;
    } else {
      fprintf(stderr, "scenario-model: unrecognised inputs line: %s", line);
      exit(1);
    }
  }
  fclose(f);
  if (!run_found || V0 == 0 || FRAME == 0 || EVOFF == 0 || FIRST_NMI == 0 || CAPTURE == 0 || run_nmis < 1) {
    fprintf(stderr, "scenario-model: incomplete inputs for run %s\n", run);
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
typedef struct {
  unsigned frame, px, yfix, vy, score, pad, onground, coins, face, scx, column, speed;
  uint8_t collected[64];
} game;

static void game_init(game *g) {
  memset(g, 0, sizeof *g);
  g->px = (unsigned)con("PX_START");
  g->yfix = (unsigned)con("GROUND_FIX");
  g->onground = 1;
}

static void game_step(game *g, unsigned pad) {
  unsigned dirs, mult, ground = (unsigned)con("GROUND_FIX");
  g->frame++;
  g->pad = pad;
  mult = (pad & (unsigned)con("PAD_Y")) ? (unsigned)con("RUN_MULT") : 1u;
  g->speed = (unsigned)con("WALK_BASE") * mult;
  dirs = pad & ((unsigned)con("PAD_LEFT") | (unsigned)con("PAD_RIGHT"));
  if (dirs == (unsigned)con("PAD_RIGHT")) {
    g->face = 0;
    g->px += g->speed;
    if (g->px > (unsigned)con("PX_MAX")) g->px = (unsigned)con("PX_MAX");
  } else if (dirs == (unsigned)con("PAD_LEFT")) {
    g->face = 1;
    g->px = g->px >= g->speed ? g->px - g->speed : 0u;
  }
  if ((pad & (unsigned)con("PAD_B")) && g->onground) {
    g->vy = (unsigned)con("JUMP_VY");
    g->onground = 0;
  }
  if (!g->onground) {
    g->vy = (g->vy + (unsigned)con("GRAVITY")) & 0xFFFFu;
    g->yfix = (g->yfix + g->vy) & 0xFFFFu;
    if (g->yfix >= ground) {
      g->yfix = ground;
      g->vy = 0;
      g->onground = 1;
    }
  }
  g->column = (g->px + 8u) / 8u;
  if (coin_tab[g->column] != 0 && !g->collected[g->column] &&
      (g->yfix >> 8) >= ((ground - (unsigned)con("COIN_REACH_FIX")) >> 8)) {
    g->collected[g->column] = 1;
    g->score += (unsigned)coin_tab[g->column] * (unsigned)con("COIN_BASE_SCORE");
    g->coins++;
  }
  if (g->px < (unsigned)con("SCROLL_BIAS")) g->scx = 0;
  else {
    g->scx = g->px - (unsigned)con("SCROLL_BIAS");
    if (g->scx > (unsigned)con("SCROLL_MAX")) g->scx = (unsigned)con("SCROLL_MAX");
  }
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
    if (trace)
      printf("nmi=%u at=%ld state=%03x pad=%04x px=%u y=%u.%02u vy=%d g=%u score=%u coins=%u col=%u scx=%u face=%u\n",
             g->frame, V0 + m * FRAME, st, g->pad, g->px, g->yfix >> 8, g->yfix & 0xFFu, (int16_t)g->vy,
             g->onground, g->score, g->coins, g->column, g->scx, g->face);
  }
}

int main(int argc, char **argv) {
  game g;
  int i;
  const char *mode;
  if (argc != 6) { fprintf(stderr, "usage: scenario-model CONSTS INPUTS ASSETS_SPEC RUN end|events|expect|wram|trace\n"); return 2; }
  mode = argv[5];
  load_consts(argv[1]);
  load_inputs(argv[2], argv[4]);
  load_coins(argv[3]);
  if (!strcmp(mode, "end")) { printf("%ld\n", run_end); return 0; }
  if (!strcmp(mode, "events")) {
    for (i = 0; i < nev; i++) {
      if (event_at(evs[i].m) >= run_end) { fprintf(stderr, "scenario-model: event %d is not before the end\n", i); return 1; }
      printf("at=%ld port=0 state=%04x\n", event_at(evs[i].m), evs[i].state);
    }
    return 0;
  }
  run_game(&g, !strcmp(mode, "trace"));
  if (!strcmp(mode, "trace")) return 0;
  if (!strcmp(mode, "expect")) {
    printf("# Derived by tools/scenario-model.c from consts.inc + inputs.spec rules; never from an emulator run.\n");
    printf("# NMIs counted: %ld (vblanks %ld..%ld). Recording end=%ld; events before end: %d.\n",
           run_nmis, FIRST_NMI, FIRST_NMI + run_nmis - 1, run_end, events_applied());
    printf("assert report-version guest.report.version == 1\n");
    printf("assert nmi-count guest.report.nmi_count == %u\n", g.frame);
    printf("assert input-events progress.events_applied == %d\n", events_applied());
    printf("assert requested-progress progress.ticks >= %ld\n", run_end);
    printf("# Semantic guest assertions (guest.wram.ADDR.WIDTH, WRAM offset in hex, 2-byte little-endian words):\n");
    printf("assert wram-magic guest.wram.%04lx.2 == %u\n", con("ST_MAGIC"), (unsigned)con("STATE_MAGIC"));
    printf("assert wram-frame guest.wram.%04lx.2 == %u\n", con("ST_FRAME"), g.frame);
    printf("assert wram-px guest.wram.%04lx.2 == %u\n", con("ST_PX"), g.px);
    printf("assert wram-yfix guest.wram.%04lx.2 == %u\n", con("ST_YFIX"), g.yfix);
    printf("assert wram-vy guest.wram.%04lx.2 == %u\n", con("ST_VY"), g.vy);
    printf("assert wram-score guest.wram.%04lx.2 == %u\n", con("ST_SCORE"), g.score);
    printf("assert wram-pad guest.wram.%04lx.2 == %u\n", con("ST_PAD"), g.pad);
    printf("assert wram-onground guest.wram.%04lx.2 == %u\n", con("ST_ONGROUND"), g.onground);
    printf("assert wram-coins guest.wram.%04lx.2 == %u\n", con("ST_COINS"), g.coins);
    printf("assert wram-face guest.wram.%04lx.2 == %u\n", con("ST_FACE"), g.face);
    printf("assert wram-scx guest.wram.%04lx.2 == %u\n", con("ST_SCX"), g.scx);
    printf("assert wram-column guest.wram.%04lx.2 == %u\n", con("ST_COLUMN"), g.column);
    printf("assert wram-speed guest.wram.%04lx.2 == %u\n", con("ST_SPEED"), g.speed);
    return 0;
  }
  if (!strcmp(mode, "wram")) {
    printf("# Derived by tools/scenario-model.c from consts.inc + inputs.spec rules; never from an emulator run.\n");
    printf("# Grammar: wram ID ADDRESS WIDTH == VALUE   (bank $7E address, width in bytes, little-endian)\n");
    printf("wram magic $7E:%04lx 2 == 0x%x\n", con("ST_MAGIC"), (unsigned)con("STATE_MAGIC"));
    printf("wram frame $7E:%04lx 2 == %u\n", con("ST_FRAME"), g.frame);
    printf("wram px $7E:%04lx 2 == %u\n", con("ST_PX"), g.px);
    printf("wram yfix $7E:%04lx 2 == 0x%04x\n", con("ST_YFIX"), g.yfix);
    printf("wram vy $7E:%04lx 2 == 0x%04x\n", con("ST_VY"), g.vy);
    printf("wram score $7E:%04lx 2 == %u\n", con("ST_SCORE"), g.score);
    printf("wram pad $7E:%04lx 2 == 0x%04x\n", con("ST_PAD"), g.pad);
    printf("wram onground $7E:%04lx 2 == %u\n", con("ST_ONGROUND"), g.onground);
    printf("wram coins $7E:%04lx 2 == %u\n", con("ST_COINS"), g.coins);
    printf("wram face $7E:%04lx 2 == %u\n", con("ST_FACE"), g.face);
    printf("wram scx $7E:%04lx 2 == %u\n", con("ST_SCX"), g.scx);
    printf("wram column $7E:%04lx 2 == %u\n", con("ST_COLUMN"), g.column);
    printf("wram speed $7E:%04lx 2 == %u\n", con("ST_SPEED"), g.speed);
    return 0;
  }
  fprintf(stderr, "scenario-model: unknown mode %s\n", mode);
  return 2;
}
