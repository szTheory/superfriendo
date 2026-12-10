/*
 * tools/boot-model.c - reference model of the original boot-envelope guest (23-01).
 *
 * Provenance: original to this repository. It re-implements the AUTHORED behaviour of
 * fixtures/boot/boot-guest.s in plain C from the same constants (fixtures/boot/consts.inc), the recording
 * parameters (fixtures/boot/inputs.spec) and the authored palette (fixtures/boot/assets.spec), and derives
 * the expected semantic values: the upload handshake echoes, the program ack (parsed from the authored
 * payload bytes), the report fields, the extended-block values, the recording end and the frame count. It
 * never runs, reads or links the emulator or the generated ROM: every expected value is computed from the
 * authored files only, never from emulator or assembler output. A disagreement between this model and a run
 * means one of the two is wrong; re-derive by hand and say which side was wrong.
 * Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
 *
 * Usage: boot-model CONSTS INPUTS ASSETS_SPEC VARIANT MODE
 *   VARIANT  boot | boot-wrong-handshake | boot-wrong-upload | boot-wrong-register | boot-tile16 | boot-mosaic
 *            | boot-live | boot-live-control
 *   MODE     end | expect | trace
 *     end       the recording's `end=` value for the boot run
 *     expect    assertions in the consumer/expect.h grammar
 *     trace     hand-checkable summary lines (variant, echoes, report, end, frames)
 *     selftest  hand-derived probes over the trace (exit 1 on any mismatch)
 *
 * Timing model (master clocks; taken from checks/s0-replay.sh and c/core/sys.h, not from a run):
 *   vblank m starts at V0 + m*FRAME (V0 = 46969, FRAME = 262*1364 = 357368); a `run` line with END 0 ends at
 *   V_(FIRST_NMI+NMIS-1) + EVOFF. The first frame boundary after power-on is FRAME - phase0 = 98801 for seed
 *   0123456789abcdef (phase0 = 258567); frame k >= 0 publishes at 98801 + k*FRAME, so the replay reads
 *   frames = 0 if end < 98801 else 1 + (end - 98801)/FRAME. The recording's seed= line is pinned to this seed
 *   by scripts/boot-expected.sh --check (check_recording), so a seed change fails the scheduled row rather than
 *   silently invalidating this transcribed phase0.
 */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXC 512
#define MAXPAY 160
#define PHASE0 258567L /* seed 0123456789abcdef first-boundary phase, checks/s0-replay.sh:125 */

static char cname[MAXC][32];
static long cval[MAXC];
static int ncon;

static long con(const char *n) {
  int i;
  for (i = 0; i < ncon; i++)
    if (strcmp(cname[i], n) == 0) return cval[i];
  fprintf(stderr, "boot-model: constant %s not found\n", n);
  exit(1);
}

static void load_consts(const char *path) {
  FILE *f = fopen(path, "r");
  char line[256];
  if (f == NULL) {
    fprintf(stderr, "boot-model: cannot read %s\n", path);
    exit(2);
  }
  while (fgets(line, sizeof line, f) != NULL) {
    char name[32], val[32];
    int n = 0, hex;
    const char *p = line;
    while (isupper((unsigned char)*p) || isdigit((unsigned char)*p) || *p == '_') {
      if (n < 31) name[n++] = *p;
      p++;
    }
    name[n] = '\0';
    if (n == 0) continue;
    while (*p == ' ') p++;
    if (*p != '=') continue;
    p++;
    while (*p == ' ') p++;
    hex = *p == '$';
    if (hex) p++;
    n = 0;
    while (isxdigit((unsigned char)*p)) {
      if (n < 31) val[n++] = *p;
      p++;
    }
    val[n] = '\0';
    if (n == 0 || ncon >= MAXC) {
      fprintf(stderr, "boot-model: bad constant line: %s", line);
      exit(1);
    }
    strcpy(cname[ncon], name);
    cval[ncon++] = strtol(val, NULL, hex ? 16 : 10);
  }
  fclose(f);
}

/* ---- inputs.spec: the shared `set`/`run` grammar; the boot run has no events ---- */
static long V0, FRAME, EVOFF, FIRST_NMI, CAPTURE;
static long live_first_video_frame;
static long run_nmis, run_end;
static int run_found;

/* The run line a variant records: boot-live and boot-live-control are their own runs; every existing
 * variant keeps the base `boot` run, so the base trace and expect output are unchanged. */
static const char *run_for_variant(const char *variant) {
  if (strcmp(variant, "boot-live") == 0) return "boot-live";
  if (strcmp(variant, "boot-live-control") == 0) return "boot-live-control";
  return "boot";
}

static void load_inputs(const char *path, const char *run) {
  FILE *f = fopen(path, "r");
  char line[256], nm[32], rn[32];
  long a, b;
  if (f == NULL) {
    fprintf(stderr, "boot-model: cannot read %s\n", path);
    exit(2);
  }
  while (fgets(line, sizeof line, f) != NULL) {
    if (line[0] == '#' || line[0] == '\n') continue;
    if (strncmp(line, "set ", 4) == 0 && sscanf(line, "set %31s %ld", nm, &a) == 2) {
      if (!strcmp(nm, "V0")) V0 = a;
      else if (!strcmp(nm, "FRAME")) FRAME = a;
      else if (!strcmp(nm, "EVOFF")) EVOFF = a;
      else if (!strcmp(nm, "FIRST_NMI")) FIRST_NMI = a;
      else if (!strcmp(nm, "CAPTURE")) CAPTURE = a;
      else if (!strcmp(nm, "LIVE_FIRST_VIDEO_FRAME")) live_first_video_frame = a;
      else { fprintf(stderr, "boot-model: unknown set %s\n", nm); exit(1); }
    } else if (strncmp(line, "run ", 4) == 0 && sscanf(line, "run %31s %ld %ld", rn, &a, &b) == 3) {
      if (!strcmp(rn, run)) { run_nmis = a; run_end = b; run_found = 1; }
    } else if (strncmp(line, "ev ", 3) == 0) {
      /* the boot recording has no input events; a stray event is an authored error */
      fprintf(stderr, "boot-model: the boot run has no events; found: %s", line);
      exit(1);
    } else {
      fprintf(stderr, "boot-model: unrecognised inputs line: %s", line);
      exit(1);
    }
  }
  fclose(f);
  if (!run_found || V0 == 0 || FRAME == 0 || EVOFF == 0 || FIRST_NMI == 0 || CAPTURE == 0 || run_nmis < 1) {
    fprintf(stderr, "boot-model: incomplete inputs for run %s\n", run);
    exit(1);
  }
  if (run_end == 0) run_end = V0 + (FIRST_NMI + run_nmis - 1) * FRAME + EVOFF;
}

/* ---- assets.spec: the authored backdrop palette entry 0 -> 15-bit BGR word ---- */
static unsigned load_backdrop(const char *path) {
  FILE *f = fopen(path, "r");
  char line[256];
  unsigned r, g, b, idx, word = 0;
  int found = 0;
  if (f == NULL) {
    fprintf(stderr, "boot-model: cannot read %s\n", path);
    exit(2);
  }
  while (fgets(line, sizeof line, f) != NULL) {
    char which[16];
    if (line[0] == '#') continue;
    if (sscanf(line, "pal %15s %u %u %u %u", which, &idx, &r, &g, &b) == 5 && !strcmp(which, "bg") && idx == 0) {
      if (r > 31u || g > 31u || b > 31u) {
        fprintf(stderr, "boot-model: palette component out of range: %s", line);
        exit(1);
      }
      word = r | (g << 5) | (b << 10);
      found = 1;
    }
  }
  fclose(f);
  if (!found) {
    fprintf(stderr, "boot-model: backdrop palette entry 0 is missing from %s\n", path);
    exit(1);
  }
  return word;
}

/* ---- assets.spec: the authored HDMA COLDATA gradient (LINES BANDS BASE) ---- */
static long hdma_lines, hdma_bands, hdma_base;
static int hdma_seen;

static void load_hdma(const char *path) {
  FILE *f = fopen(path, "r");
  char line[256];
  long a, b, c;
  if (f == NULL) {
    fprintf(stderr, "boot-model: cannot read %s\n", path);
    exit(2);
  }
  while (fgets(line, sizeof line, f) != NULL) {
    if (line[0] == '#') continue;
    if (sscanf(line, "hdma %ld %ld %ld", &a, &b, &c) == 3) {
      if (hdma_seen || a < 1 || a > 127 || b < 1 || b > 112 || a * b > 224 || c < 0 || c > 255) {
        fprintf(stderr, "boot-model: bad hdma line: %s", line);
        exit(1);
      }
      hdma_lines = a;
      hdma_bands = b;
      hdma_base = c;
      hdma_seen = 1;
    }
  }
  fclose(f);
  if (!hdma_seen) {
    fprintf(stderr, "boot-model: the hdma line is missing from %s\n", path);
    exit(1);
  }
}

/* The COLDATA blue value on visible line y: band = y / LINES, held at the last band after the table ends. */
static long hdma_blue(long y) {
  long band = y / hdma_lines;
  if (band >= hdma_bands) band = hdma_bands - 1;
  return (hdma_base + band) & 0x1F;
}

/* ---- the payload bytes as declared: <prefix>0 .. <prefix>(len-1) (the live driver uses SPC_PAYLOAD_LIVE_) ---- */
static void load_payload(uint8_t *dst, int len, const char *prefix) {
  int i;
  char name[32];
  for (i = 0; i < len; i++) {
    snprintf(name, sizeof name, "%s%d", prefix, i);
    dst[i] = (uint8_t)(con(name) & 0xFF);
  }
}

/* The four ack immediates: each `MOV A,#imm` is E8 <imm> and is followed by `MOV $F4+off,A` (C4 F4..F7).
 * A pattern search keeps the base payload's four bytes unchanged while a larger future payload (the Plan 04
 * live DSP program) can carry other E8 immediates for its register writes without shifting the ack. */
static void derive_ack(const uint8_t *payload, int len, uint8_t ack[4]) {
  int i, k = 0;
  int seen[4] = {0, 0, 0, 0};
  for (i = 0; i + 3 < len; i++) {
    if (payload[i] == 0xE8 && payload[i + 2] == 0xC4 && payload[i + 3] >= 0xF4 && payload[i + 3] <= 0xF7) {
      int slot = payload[i + 3] - 0xF4;
      if (!seen[slot]) {
        ack[slot] = payload[i + 1];
        seen[slot] = 1;
        k++;
      }
    }
  }
  if (k != 4) {
    fprintf(stderr, "boot-model: the payload does not carry four MOV A,#imm / MOV $F4..$F7 ack pairs\n");
    exit(1);
  }
}

static long first_boundary(void) { return FRAME - PHASE0; }

static long frames_for(long end) {
  if (end < first_boundary()) return 0;
  return 1 + (end - first_boundary()) / FRAME;
}

/* ---- live variant: the 24-byte shadow at $7E:1F40 (GUEST-04), derived from the authored constants and the
 * measured guest-frame -> published-frame mapping. The guest increments its frame counter once per $4212
 * clear->set edge after display enable; the measured shadow at snes_frame_id N is N - LIVE_GUEST_ORIGIN (the
 * counter starts at 1), so the last sampled guest frame (the replay samples `frames` video frames, the last
 * at snes_frame_id `frames`) is frames - LIVE_GUEST_ORIGIN. LIVE_FIRST_VIDEO_FRAME is a separate quantity:
 * the first field whose pixels show an object (Plan 04's longer handshake moved it to 3). The control loop
 * writes nothing, so its initial shadow (frame 0, x 0, phase 0) is final. The sound fields are the DSP
 * program's authored LIVE_* / LIVE_CONTROL_* values. */
typedef struct {
  long frame, x, y, phase;
  unsigned flg, dir, mvol, pitch, note, kon, koff;
  unsigned long pad;
} live_shadow;

static void derive_live_shadow(const char *variant, long frames, live_shadow *ls) {
  int control = strcmp(variant, "boot-live-control") == 0;
  long guest = control ? 0 : frames - con("LIVE_GUEST_ORIGIN");
  if (guest < 0) guest = 0;
  ls->frame = guest;
  ls->x = (guest & con("LIVE_X_MASK")) * con("LIVE_PIXEL_STEP");
  ls->y = con("LIVE_OBJ_Y");
  ls->phase = guest >> con("LIVE_PHASE_SHIFT");
  ls->flg = (unsigned)(con(control ? "LIVE_CONTROL_FLG" : "LIVE_FLG") & 0xFF);
  ls->dir = (unsigned)(con(control ? "LIVE_CONTROL_DIR" : "LIVE_DIR") & 0xFF);
  ls->mvol = (unsigned)(con(control ? "LIVE_CONTROL_MVOL" : "LIVE_MVOL") & 0xFF);
  ls->pitch = (unsigned)(con(control ? "LIVE_CONTROL_PITCH" : "LIVE_PITCH") & 0xFFFF);
  ls->note = (unsigned)(con(control ? "LIVE_CONTROL_NOTE" : "LIVE_NOTE") & 0xFF);
  ls->kon = (unsigned)(con(control ? "LIVE_CONTROL_KON_COUNT" : "LIVE_KON_COUNT") & 0xFFFF);
  ls->koff = (unsigned)(con(control ? "LIVE_CONTROL_KOFF_COUNT" : "LIVE_KOFF_COUNT") & 0xFFFF);
  ls->pad = 0;
}

/* ---- variant -> expected report and extended-block values ---- */
typedef struct {
  unsigned verdict, failure, ppu;
  unsigned ext_sig, ext_cmd, ext_index, ext_frame;
  uint8_t ext_ack[4];
} expect_state;

static void derive_variant(const char *variant, const uint8_t ack[4], int len, expect_state *e) {
  unsigned sig = (unsigned)(((con("SIG1") & 0xFF) << 8) | (con("SIG0") & 0xFF));
  unsigned cmd = (unsigned)(con("CMD_FIRST") & 0xFF);
  e->ppu = 1; /* the CGRAM readback matches the authored backdrop in every variant */
  e->ext_frame = 1;
  memset(e->ext_ack, 0, 4);
  if (!strcmp(variant, "boot") || !strcmp(variant, "boot-wrong-register") || !strcmp(variant, "boot-tile16") ||
      !strcmp(variant, "boot-mosaic") || !strcmp(variant, "boot-live") || !strcmp(variant, "boot-live-control")) {
    e->failure = 0;
    e->ext_sig = sig;
    e->ext_cmd = cmd;
    e->ext_index = (unsigned)len;
    memcpy(e->ext_ack, ack, 4);
  } else if (!strcmp(variant, "boot-wrong-handshake")) {
    e->failure = (unsigned)(con("FAIL_SIG") & 0xFFFF);
    e->ext_sig = 0;
    e->ext_cmd = 0;
    e->ext_index = 0;
  } else if (!strcmp(variant, "boot-wrong-upload")) {
    e->failure = (unsigned)(con("FAIL_INDEX") & 0xFFFF);
    e->ext_sig = sig;
    e->ext_cmd = cmd;
    e->ext_index = 0;
  } else {
    fprintf(stderr, "boot-model: unknown variant %s\n", variant);
    exit(2);
  }
  e->verdict = e->failure == 0u ? (unsigned)(con("VERDICT_PASS") & 0xFFFF) : (unsigned)(con("VERDICT_FAIL") & 0xFFFF);
}

/* ---- scene shadows at $1F50: the guest writes each register value it wrote; the model re-derives the
 * same value from the authored constant. A variant maps the constants it changed (see k_variant_shadows). ---- */
typedef struct {
  const char *label;
  const char *shadow;
  const char *value;
  int width;
} shadow_def;

static const shadow_def k_shadows[] = {
    {"scene-bgmode", "EXT_BGMODE", "BGMODE_VAL", 1},
    {"scene-bg1sc", "EXT_BG1SC", "BG1SC_VAL", 1},
    {"scene-bg2sc", "EXT_BG2SC", "BG2SC_VAL", 1},
    {"scene-bg3sc", "EXT_BG3SC", "BG3SC_VAL", 1},
    {"scene-bg12nba", "EXT_BG12NBA", "BG12NBA_VAL", 1},
    {"scene-bg34nba", "EXT_BG34NBA", "BG34NBA_VAL", 1},
    {"scene-obsel", "EXT_OBSEL", "OBSEL_VAL", 1},
    {"scene-bg1hofs", "EXT_BG1HOFS", "BG1HOFS_VAL", 2},
    {"scene-bg1vofs", "EXT_BG1VOFS", "BG1VOFS_VAL", 2},
    {"scene-bg2hofs", "EXT_BG2HOFS", "BG2HOFS_VAL", 2},
    {"scene-bg2vofs", "EXT_BG2VOFS", "BG2VOFS_VAL", 2},
    {"scene-bg3hofs", "EXT_BG3HOFS", "BG3HOFS_VAL", 2},
    {"scene-bg3vofs", "EXT_BG3VOFS", "BG3VOFS_VAL", 2},
    {"scene-cgwsel", "EXT_CGWSEL", "CGWSEL_VAL", 1},
    {"scene-cgadsub", "EXT_CGADSUB", "CGADSUB_VAL", 1},
    {"scene-w12sel", "EXT_W12SEL", "W12SEL_VAL", 1},
    {"scene-w34sel", "EXT_W34SEL", "W34SEL_VAL", 1},
    {"scene-wobjsel", "EXT_WOBJSEL", "WOBJSEL_VAL", 1},
    {"scene-wh0", "EXT_WH0", "WH0_VAL", 1},
    {"scene-wh1", "EXT_WH1", "WH1_VAL", 1},
    {"scene-wh2", "EXT_WH2", "WH2_VAL", 1},
    {"scene-wh3", "EXT_WH3", "WH3_VAL", 1},
    {"scene-wbglog", "EXT_WBGLOG", "WBGLOG_VAL", 1},
    {"scene-wobjlog", "EXT_WOBJLOG", "WOBJLOG_VAL", 1},
    {"scene-tm", "EXT_TM", "TM_VAL", 1},
    {"scene-ts", "EXT_TS", "TS_VAL", 1},
    {"scene-tmw", "EXT_TMW", "TMW_VAL", 1},
    {"scene-tsw", "EXT_TSW", "TSW_VAL", 1},
    {"scene-inidisp", "EXT_INIDISP", "INIDISP_VAL", 1},
    {"scene-hdmaen", "EXT_HDMAEN", "HDMAEN_VAL", 1},
};

/* ---- variant -> scene-shadow source constants. Each entry maps a base shadow constant name to the
 * constant the variant's guest writes instead; an unmapped name keeps its base constant. A table keeps
 * the base descriptor's names and order exactly as written, so the base expect output is unchanged. */
typedef struct {
  const char *from;
  const char *to;
} shadow_map;

typedef struct {
  const char *variant;
  shadow_map map[12];
  int count;
  /* optional single extra shadow emitted after the base block (the mosaic variant's EXT_MOSAIC); NULL = none */
  const char *extra_label;
  const char *extra_shadow;
  const char *extra_value;
} variant_shadow;

static const variant_shadow k_variant_shadows[] = {
    {"boot-wrong-register",
     {{"CGWSEL_VAL", "CGWSEL_WRONG"}, {"CGADSUB_VAL", "CGADSUB_WRONG"}},
     2, NULL, NULL, NULL},
    {"boot-tile16",
     {{"BGMODE_VAL", "BGMODE_TILE16_VAL"},
      {"BG1SC_VAL", "BG1SC_TILE16_VAL"},
      {"BG2SC_VAL", "BG2SC_TILE16_VAL"},
      {"BG3SC_VAL", "BG3SC_TILE16_VAL"},
      {"BG12NBA_VAL", "BG12NBA_TILE16_VAL"},
      {"BG34NBA_VAL", "BG34NBA_TILE16_VAL"},
      {"TM_VAL", "TM_TILE16_VAL"},
      {"CGWSEL_VAL", "CGWSEL_OFF"},
      {"CGADSUB_VAL", "CGADSUB_OFF"},
      {"HDMAEN_VAL", "HDMAEN_OFF"}},
     10, NULL, NULL, NULL},
    {"boot-mosaic",
     {{"BG1HOFS_VAL", "BG1HOFS_MOSAIC_VAL"}, {"BG1VOFS_VAL", "BG1VOFS_MOSAIC_VAL"}},
     2, "scene-mosaic", "EXT_MOSAIC", "MOSAIC_VAL"},
};

static unsigned shadow_value(const char *variant, const char *value_name) {
  size_t i, j;
  for (i = 0; i < sizeof k_variant_shadows / sizeof k_variant_shadows[0]; i++) {
    if (strcmp(k_variant_shadows[i].variant, variant) != 0) continue;
    for (j = 0; j < (size_t)k_variant_shadows[i].count; j++)
      if (strcmp(k_variant_shadows[i].map[j].from, value_name) == 0)
        return (unsigned)(con(k_variant_shadows[i].map[j].to) & 0xFFFF);
  }
  return (unsigned)(con(value_name) & 0xFFFF);
}


int main(int argc, char **argv) {
  uint8_t payload[MAXPAY];
  uint8_t ack[4];
  expect_state st;
  const char *variant, *mode;
  int len;
  unsigned scene;
  long frames, last;
  int is_live;
  live_shadow ls;
  if (argc != 6) {
    fprintf(stderr, "usage: boot-model CONSTS INPUTS ASSETS_SPEC VARIANT end|expect|trace\n");
    return 2;
  }
  variant = argv[4];
  mode = argv[5];
  is_live = !strcmp(variant, "boot-live") || !strcmp(variant, "boot-live-control");
  load_consts(argv[1]);
  load_inputs(argv[2], run_for_variant(variant));
  scene = load_backdrop(argv[3]);
  load_hdma(argv[3]);
  len = (int)con(is_live ? "SPC_PAYLOAD_LEN_LIVE" : "SPC_PAYLOAD_LEN");
  if (len < 1 || len > MAXPAY) {
    fprintf(stderr, "boot-model: payload length out of range\n");
    return 1;
  }
  load_payload(payload, len, is_live ? "SPC_PAYLOAD_LIVE_" : "SPC_PAYLOAD_");
  derive_ack(payload, len, ack);
  derive_variant(variant, ack, len, &st);
  frames = frames_for(run_end);
  last = frames > 0 ? frames - 1 : 0;
  if (is_live) derive_live_shadow(variant, frames, &ls);

  if (!strcmp(mode, "end")) {
    printf("%ld\n", run_end);
    return 0;
  }
  if (!strcmp(mode, "trace")) {
    long k;
    printf("variant=%s\n", variant);
    /* The live variants no longer write the base handshake echoes, so report only what they do write:
     * the payload length is a model input, not an observed WRAM value. */
    if (!is_live) {
      printf("signature=%04x\n", st.ext_sig);
      printf("command=%02x\n", st.ext_cmd);
      printf("index_count=%u\n", st.ext_index);
    }
    printf("payload_len=%d\n", len);
    printf("exec_command=%u\n", (unsigned)(con(is_live ? "SPC_EXEC_CMD_LIVE" : "SPC_EXEC_CMD") & 0xFFFF));
    if (!is_live) printf("ack=%02x%02x%02x%02x\n", ack[0], ack[1], ack[2], ack[3]);
    printf("verdict=%04x\n", st.verdict);
    printf("failure_bits=%04x\n", st.failure);
    printf("ppu_tile_result=%u\n", st.ppu);
    printf("scene=%04x\n", scene);
    printf("bgmode=%02x\n", shadow_value(variant, "BGMODE_VAL") & 0xFFu);
    printf("tm=%02x\n", shadow_value(variant, "TM_VAL") & 0xFFu);
    printf("cgwsel=%02x\n", shadow_value(variant, "CGWSEL_VAL") & 0xFFu);
    printf("cgadsub=%02x\n", shadow_value(variant, "CGADSUB_VAL") & 0xFFu);
    printf("hdma_lines=%ld\n", hdma_lines);
    printf("hdma_bands=%ld\n", hdma_bands);
    printf("hdma_base=%ld\n", hdma_base);
    printf("hdma_blue_0=%ld\n", hdma_blue(0));
    printf("hdma_blue_112=%ld\n", hdma_blue(112));
    printf("hdma_blue_223=%ld\n", hdma_blue(223));
    printf("end=%ld\n", run_end);
    printf("frames=%ld\n", frames);
    printf("last_frame=%ld\n", last);
    if (is_live) {
      printf("live_first_video_frame=%ld\n", live_first_video_frame);
      printf("live_last_guest=%ld\n", ls.frame);
      printf("live_shadow_x=%ld\n", ls.x);
      printf("live_shadow_y=%ld\n", ls.y);
      printf("live_shadow_phase=%ld\n", ls.phase);
      printf("live_shadow_flg=%02x\n", ls.flg);
      printf("live_shadow_dir=%02x\n", ls.dir);
      printf("live_shadow_mvol=%02x\n", ls.mvol);
      printf("live_shadow_pitch=%u\n", ls.pitch);
      printf("live_shadow_note=%u\n", ls.note);
      printf("live_shadow_kon=%u\n", ls.kon);
      printf("live_shadow_koff=%u\n", ls.koff);
    }
    for (k = 0; k < frames; k++) printf("frame=%ld at=%ld static\n", k, first_boundary() + k * FRAME);
    return 0;
  }
  if (!strcmp(mode, "expect")) {
    size_t si;
    printf("# Derived by tools/boot-model.c from consts.inc + inputs.spec + assets.spec; never from an emulator run.\n");
    printf("# variant=%s; recording end=%ld; video.frames=%ld (last frame %ld).\n", variant, run_end, frames, last);
    printf("assert report-version guest.report.version == %u\n", (unsigned)(con("RPT_VERSION_VAL") & 0xFF));
    printf("assert report-verdict guest.report.verdict == 0x%04x\n", st.verdict);
    printf("assert report-failure guest.report.failure_bits == 0x%04x\n", st.failure);
    printf("assert report-ppu guest.report.ppu_tile_result == %u\n", st.ppu);
    printf("assert report-nmi guest.report.nmi_count == 0\n");
    printf("assert video-frames video.frames == %ld\n", frames);
    if (is_live) {
      printf("# Live shadow at $7E:1F40 (24 bytes, little-endian; the original DSP driver's register values).\n");
      printf("assert live-frame guest.wram.%04lx.4 == 0x%08lx\n", con("LIVE_SH_FRAME"), (unsigned long)ls.frame);
      printf("assert live-x guest.wram.%04lx.2 == 0x%04x\n", con("LIVE_SH_X"), (unsigned)(ls.x & 0xFFFF));
      printf("assert live-y guest.wram.%04lx.2 == 0x%04x\n", con("LIVE_SH_Y"), (unsigned)(ls.y & 0xFFFF));
      printf("assert live-phase guest.wram.%04lx.2 == 0x%04x\n", con("LIVE_SH_PHASE"), (unsigned)(ls.phase & 0xFFFF));
      printf("assert live-flg guest.wram.%04lx.1 == 0x%02x\n", con("LIVE_SH_FLG"), ls.flg);
      printf("assert live-dir guest.wram.%04lx.1 == 0x%02x\n", con("LIVE_SH_DIR"), ls.dir);
      printf("assert live-mvol guest.wram.%04lx.1 == 0x%02x\n", con("LIVE_SH_MVOL"), ls.mvol);
      printf("assert live-pitch guest.wram.%04lx.2 == 0x%04x\n", con("LIVE_SH_PITCH"), ls.pitch);
      printf("assert live-note guest.wram.%04lx.1 == 0x%02x\n", con("LIVE_SH_NOTE"), ls.note);
      printf("assert live-kon guest.wram.%04lx.2 == 0x%04x\n", con("LIVE_SH_KON"), ls.kon);
      printf("assert live-koff guest.wram.%04lx.2 == 0x%04x\n", con("LIVE_SH_KOFF"), ls.koff);
      printf("assert live-pad guest.wram.%04lx.4 == 0x%08lx\n", con("LIVE_SH_PAD"), ls.pad);
      /* The muted control uploads the base silent payload, so it must never carry a sounding expectation:
       * emit the non-zero-audio assertions only for the sounding live variant. */
      if (strcmp(variant, "boot-live-control") != 0) {
        printf("# Headless audio (GUEST-05): the tone's sample count and non-zero count; the analysis tool's\n");
        printf("# live.audio-nonzero, RMS and Goertzel checks are the independent dense evidence.\n");
        printf("assert live-audio-samples audio.samples_total >= 1\n");
        printf("assert live-audio-nonzero audio.nonzero_total >= %ld\n", con("LIVE_AUDIO_NONZERO_MIN"));
      }
      return 0;
    }
    printf("assert requested-progress progress.ticks >= %ld\n", run_end);
    printf("# Extended boot block at $7E:1F40 (guest.wram.ADDR.WIDTH, little-endian).\n");
    printf("assert ext-magic guest.wram.%04lx.2 == 0x%04x\n", con("EXT_MAGIC"), (unsigned)(con("EXT_MAGIC_VAL") & 0xFFFF));
    printf("assert ext-signature guest.wram.%04lx.2 == 0x%04x\n", con("EXT_SIGNATURE"), st.ext_sig);
    printf("assert ext-command guest.wram.%04lx.1 == 0x%02x\n", con("EXT_CMD"), st.ext_cmd);
    printf("assert ext-index guest.wram.%04lx.1 == %u\n", con("EXT_INDEX"), st.ext_index);
    printf("assert ext-ack0 guest.wram.%04lx.1 == 0x%02x\n", con("EXT_ACK"), st.ext_ack[0]);
    printf("assert ext-ack1 guest.wram.%04lx.1 == 0x%02x\n", con("EXT_ACK") + 1, st.ext_ack[1]);
    printf("assert ext-ack2 guest.wram.%04lx.1 == 0x%02x\n", con("EXT_ACK") + 2, st.ext_ack[2]);
    printf("assert ext-ack3 guest.wram.%04lx.1 == 0x%02x\n", con("EXT_ACK") + 3, st.ext_ack[3]);
    printf("assert ext-scene guest.wram.%04lx.2 == 0x%04x\n", con("EXT_SCENE"), scene);
    printf("assert ext-frame guest.wram.%04lx.1 == %u\n", con("EXT_FRAME"), st.ext_frame);
    printf("assert ext-failure guest.wram.%04lx.2 == 0x%04x\n", con("EXT_FAILURE"), st.failure);
    printf("# Scene shadows at $7E:1F50 (the values the guest wrote; the wrong-register variant changes CGWSEL/CGADSUB).\n");
    for (si = 0; si < sizeof k_shadows / sizeof k_shadows[0]; si++) {
      unsigned v = shadow_value(variant, k_shadows[si].value);
      if (k_shadows[si].width == 2)
        printf("assert %s guest.wram.%04lx.2 == 0x%04x\n", k_shadows[si].label, con(k_shadows[si].shadow), v);
      else
        printf("assert %s guest.wram.%04lx.1 == 0x%02x\n", k_shadows[si].label, con(k_shadows[si].shadow), v & 0xFFu);
    }
    /* optional per-variant extra shadow (the mosaic variant's raw $2106 byte), emitted only when declared */
    for (si = 0; si < sizeof k_variant_shadows / sizeof k_variant_shadows[0]; si++) {
      if (strcmp(k_variant_shadows[si].variant, variant) != 0) continue;
      if (k_variant_shadows[si].extra_label != NULL)
        printf("assert %s guest.wram.%04lx.1 == 0x%02x\n", k_variant_shadows[si].extra_label,
               con(k_variant_shadows[si].extra_shadow),
               (unsigned)(con(k_variant_shadows[si].extra_value) & 0xFFu));
    }
    return 0;
  }
  fprintf(stderr, "boot-model: unknown mode %s\n", mode);
  return 2;
}
