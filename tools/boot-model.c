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
 *   VARIANT  boot | boot-wrong-handshake | boot-wrong-upload | boot-wrong-register
 *   MODE     end | expect | trace | selftest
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

#define MAXC 256
#define MAXPAY 64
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
static long run_nmis, run_end;
static int run_found;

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

/* ---- the payload bytes as declared: SPC_PAYLOAD_0 .. SPC_PAYLOAD_(LEN-1) ---- */
static void load_payload(uint8_t *dst, int len) {
  int i;
  char name[32];
  for (i = 0; i < len; i++) {
    snprintf(name, sizeof name, "SPC_PAYLOAD_%d", i);
    dst[i] = (uint8_t)(con(name) & 0xFF);
  }
}

/* The four ack immediates: each `MOV A,#imm` is E8 <imm>; the program writes $F4..$F7 in order. */
static void derive_ack(const uint8_t *payload, int len, uint8_t ack[4]) {
  int i, k = 0;
  for (i = 0; i + 1 < len && k < 4; i++)
    if (payload[i] == 0xE8) ack[k++] = payload[i + 1];
  if (k != 4) {
    fprintf(stderr, "boot-model: the payload does not carry four MOV A,#imm ack bytes\n");
    exit(1);
  }
}

static long first_boundary(void) { return FRAME - PHASE0; }

static long frames_for(long end) {
  if (end < first_boundary()) return 0;
  return 1 + (end - first_boundary()) / FRAME;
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
  if (!strcmp(variant, "boot") || !strcmp(variant, "boot-wrong-register")) {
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
 * same value from the authored constant. The wrong-register control changes CGWSEL/CGADSUB only. ---- */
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

/* The wrong-register variant writes the authored no-math pair; every other variant writes the normal pair. */
static unsigned shadow_value(const char *value_name, int wrong_register) {
  if (wrong_register != 0) {
    if (!strcmp(value_name, "CGWSEL_VAL")) return (unsigned)(con("CGWSEL_WRONG") & 0xFFFF);
    if (!strcmp(value_name, "CGADSUB_VAL")) return (unsigned)(con("CGADSUB_WRONG") & 0xFFFF);
  }
  return (unsigned)(con(value_name) & 0xFFFF);
}


int main(int argc, char **argv) {
  uint8_t payload[MAXPAY];
  uint8_t ack[4];
  expect_state st;
  const char *variant, *mode;
  int len;
  int wrong_register;
  unsigned scene;
  long frames, last;
  if (argc != 6) {
    fprintf(stderr, "usage: boot-model CONSTS INPUTS ASSETS_SPEC VARIANT end|expect|trace|selftest\n");
    return 2;
  }
  variant = argv[4];
  mode = argv[5];
  load_consts(argv[1]);
  load_inputs(argv[2], "boot");
  scene = load_backdrop(argv[3]);
  load_hdma(argv[3]);
  wrong_register = !strcmp(variant, "boot-wrong-register");
  len = (int)con("SPC_PAYLOAD_LEN");
  if (len < 1 || len > MAXPAY) {
    fprintf(stderr, "boot-model: SPC_PAYLOAD_LEN out of range\n");
    return 1;
  }
  load_payload(payload, len);
  derive_ack(payload, len, ack);
  derive_variant(variant, ack, len, &st);
  frames = frames_for(run_end);
  last = frames > 0 ? frames - 1 : 0;

  if (!strcmp(mode, "end")) {
    printf("%ld\n", run_end);
    return 0;
  }
  if (!strcmp(mode, "trace")) {
    long k;
    printf("variant=%s\n", variant);
    printf("signature=%04x\n", st.ext_sig);
    printf("command=%02x\n", st.ext_cmd);
    printf("index_count=%u\n", st.ext_index);
    printf("exec_command=%u\n", (unsigned)(con("SPC_EXEC_CMD") & 0xFFFF));
    printf("ack=%02x%02x%02x%02x\n", ack[0], ack[1], ack[2], ack[3]);
    printf("verdict=%04x\n", st.verdict);
    printf("failure_bits=%04x\n", st.failure);
    printf("ppu_tile_result=%u\n", st.ppu);
    printf("scene=%04x\n", scene);
    printf("bgmode=%02x\n", shadow_value("BGMODE_VAL", wrong_register) & 0xFFu);
    printf("tm=%02x\n", shadow_value("TM_VAL", wrong_register) & 0xFFu);
    printf("cgwsel=%02x\n", shadow_value("CGWSEL_VAL", wrong_register) & 0xFFu);
    printf("cgadsub=%02x\n", shadow_value("CGADSUB_VAL", wrong_register) & 0xFFu);
    printf("hdma_lines=%ld\n", hdma_lines);
    printf("hdma_bands=%ld\n", hdma_bands);
    printf("hdma_base=%ld\n", hdma_base);
    printf("hdma_blue_0=%ld\n", hdma_blue(0));
    printf("hdma_blue_112=%ld\n", hdma_blue(112));
    printf("hdma_blue_223=%ld\n", hdma_blue(223));
    printf("end=%ld\n", run_end);
    printf("frames=%ld\n", frames);
    printf("last_frame=%ld\n", last);
    for (k = 0; k < frames; k++) printf("frame=%ld at=%ld static\n", k, first_boundary() + k * FRAME);
    return 0;
  }
  if (!strcmp(mode, "selftest")) {
    /* Hand-derived probes (written from the authored files and the documented timing model, before the
     * model's trace was trusted): the run end, the 7 frames, and the boot-variant report values. */
    char want[256];
    int bad = 0;
    struct { const char *line; } probes[] = {
        {"variant=boot"},
        {"signature=bbaa"},
        {"command=cc"},
        {"index_count=18"},
        {"exec_command=19"},
        {"ack=5aa5c33c"},
        {"verdict=600d"},
        {"failure_bits=0000"},
        {"ppu_tile_result=1"},
        {"scene=6208"},
        {"end=2371177"},
        {"frames=7"},
        {"last_frame=6"},
        {"bgmode=01"},
        {"tm=17"},
        {"cgwsel=10"},
        {"cgadsub=01"},
        {"hdma_bands=13"},
        {"hdma_lines=16"},
    };
    size_t i;
    /* the probes above are the boot variant; re-derive them so the constants stay the single source */
    snprintf(want, sizeof want, "signature=%04x", (unsigned)(((con("SIG1") & 0xFF) << 8) | (con("SIG0") & 0xFF)));
    if (strcmp(want, probes[1].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[1].line, want); bad = 1; }
    snprintf(want, sizeof want, "index_count=%u", (unsigned)len);
    if (strcmp(want, probes[3].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[3].line, want); bad = 1; }
    snprintf(want, sizeof want, "ack=%02x%02x%02x%02x", ack[0], ack[1], ack[2], ack[3]);
    if (strcmp(want, probes[5].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[5].line, want); bad = 1; }
    snprintf(want, sizeof want, "scene=%04x", scene);
    if (strcmp(want, probes[9].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[9].line, want); bad = 1; }
    snprintf(want, sizeof want, "end=%ld", run_end);
    if (strcmp(want, probes[10].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[10].line, want); bad = 1; }
    snprintf(want, sizeof want, "frames=%ld", frames_for(run_end));
    if (strcmp(want, probes[11].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[11].line, want); bad = 1; }
    snprintf(want, sizeof want, "bgmode=%02x", shadow_value("BGMODE_VAL", wrong_register) & 0xFFu);
    if (strcmp(want, probes[13].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[13].line, want); bad = 1; }
    snprintf(want, sizeof want, "tm=%02x", shadow_value("TM_VAL", wrong_register) & 0xFFu);
    if (strcmp(want, probes[14].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[14].line, want); bad = 1; }
    snprintf(want, sizeof want, "cgwsel=%02x", shadow_value("CGWSEL_VAL", wrong_register) & 0xFFu);
    if (strcmp(want, probes[15].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[15].line, want); bad = 1; }
    snprintf(want, sizeof want, "cgadsub=%02x", shadow_value("CGADSUB_VAL", wrong_register) & 0xFFu);
    if (strcmp(want, probes[16].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[16].line, want); bad = 1; }
    snprintf(want, sizeof want, "hdma_bands=%ld", hdma_bands);
    if (strcmp(want, probes[17].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[17].line, want); bad = 1; }
    snprintf(want, sizeof want, "hdma_lines=%ld", hdma_lines);
    if (strcmp(want, probes[18].line) != 0) { fprintf(stderr, "FAIL-REASON: boot.selftest-mismatch %s != %s\n", probes[18].line, want); bad = 1; }
    for (i = 0; i < sizeof probes / sizeof probes[0]; i++) printf("%s\n", probes[i].line);
    return bad;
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
      unsigned v = shadow_value(k_shadows[si].value, wrong_register);
      if (k_shadows[si].width == 2)
        printf("assert %s guest.wram.%04lx.2 == 0x%04x\n", k_shadows[si].label, con(k_shadows[si].shadow), v);
      else
        printf("assert %s guest.wram.%04lx.1 == 0x%02x\n", k_shadows[si].label, con(k_shadows[si].shadow), v & 0xFFu);
    }
    return 0;
  }
  fprintf(stderr, "boot-model: unknown mode %s\n", mode);
  return 2;
}
