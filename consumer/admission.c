/*
 * superfriendo-admit - build-tree admission diagnostic (Phase 43; ADMIT-01, ADMIT-02).
 *
 * Classifies one content file's load admission into a machine-readable line, with nine fields in the
 * locked order profile, class, reason, stage, admitted, fallback, mapping, region, size:
 *
 *   ADMIT profile=<id> class=<class> reason=<reason> stage=<stage> admitted=<admitted>
 *         fallback=<fallback> mapping=<mapping-source> region=<region-source> size=<size-source>
 *
 * class is one of none, region, size, header, cartridge, content-size (or unclassified when the
 * core returns a refusal id outside the table). reason is the core's static refusal id, or none on
 * an accepted load. stage is the farthest stage actually observed, ordered:
 *   refused-at-load  the facade refused the content
 *   loaded           the facade accepted it and no advance was made
 *   rendered         an advance completed at least one frame
 *
 * admitted is a derived summary of the three attribute sources, never recomputed from the image:
 * declared iff mapping, region and size are all declared, inferred iff any is inferred, otherwise
 * none (a refusal, which carries no descriptor). fallback is a closed set, currently none or an
 * ordered comma-joined subset of ntsc-assumed, mapping-inferred, header-inferred, mirrored,
 * checksum-mismatch and copier-stripped; all six are emitted today. checksum-mismatch is recomputed
 * here from the file bytes because the admission accessor is frozen and does not carry the core's
 * checksum marker (Phase 56, HEADER-01); it is never emitted on a headerless admission, where the
 * marker is not applicable. mapping is a source word: declared, inferred-lorom, inferred-hirom or
 * none (Phase 56, HEADER-03 names the inferred mapping); region and size are source words (declared,
 * inferred or none), and an inferred region is always the NTSC assumption, so it prints
 * inferred-ntsc. A refusal prints the fixed tail
 *   admitted=none fallback=none mapping=none region=none size=none
 * so a later refusal-to-admission flip changes values, not line shape.
 *
 * The table maps every content-refusal id returned by the two validators in c/core/sys.c to exactly
 * one class. snes.null-envelope is excluded: it is a null argument to power_on_cart, not a content
 * admission result. The completeness diff in checks/admission-sweep.sh compares this table with the
 * core in both directions.
 *
 * Privacy: the tool reads only the file named by --content, prints no path and writes nothing. The
 * repository check runs it on ledger-pinned generated images and one-byte mutations in a task-owned
 * temporary directory; it never reads an owner ROM, save or capture. This is admission evidence,
 * not a compatibility, accuracy or timing claim.
 *
 * Usage: superfriendo-admit --content PATH [--profile ID] [--advance N]
 *   --profile ID  optional; without it the adapter rule is mirrored (see below).
 *   --advance N   number of 1364-clock advance calls to make; default 1024, 0 means no advance.
 * The tool classifies by file length before reading: a file over the 4 MiB content cap prints
 * class=content-size reason=snes.size-over-cap from its length, after reading at most 0x7FD7 bytes for the profile byte,
 * without allocating the claimed length or calling superfriendo_load (SIZE-05 precision; D-07).
 * Exit: 0 a report line was printed; 1 an unclassified refusal or a facade failure; 2 usage or a
 * read failure. Error detail goes to stderr and never names a path.
 */
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "superfriendo/superfriendo.h"

#ifndef SUPERFRIENDO_BUILD_ID
#error "SUPERFRIENDO_BUILD_ID must be defined (consumer/CMakeLists.txt requires it non-empty)"
#endif

/* The candidate scanline in clocks: one advance call cannot complete more than one field. */
#define ADMIT_ADVANCE_UNITS 1364u
#define ADMIT_DEFAULT_ADVANCE_CALLS 1024ul
#define ADMIT_MAX_ADVANCE_CALLS 1000000ul
#define ADMIT_SEED 0x0123456789abcdefull

/* profile-rule-begin */
static const char *profile_for(const uint8_t *bytes, size_t size) {
  return (size > (size_t)0x7fd6u && bytes[0x7fd6u] == 0x02u) ? "s0-ntsc-lorom-sram" : "s0-ntsc-lorom";
}
/* profile-rule-end */

typedef struct admission_row {
  const char *reason;
  const char *class_name;
} admission_row;

/* One row per content-refusal id of c/core/sys.c, minus the null-argument snes.null-envelope. */
static const admission_row k_admission[] = {
    {"snes.region-ambiguous", "region"},
    {"snes.region-not-ntsc", "region"},
    {"snes.size-unsupported-shape", "size"},
    {"snes.header-missing", "header"},
    {"snes.header-truncated", "header"},
    {"snes.header-ambiguous", "header"},
    {"snes.mapping-unsupported", "header"},
    {"snes.mapping-profile-mismatch", "header"},
    {"snes.reset-vector-invalid", "header"},
    {"snes.cartridge-unsupported", "cartridge"},
    {"snes.sram-unsupported", "cartridge"},
    {"snes.sram-type-mismatch", "cartridge"},
    {"snes.null-content", "content-size"},
    {"snes.size-too-small", "content-size"},
    {"snes.size-over-cap", "content-size"},
    {"snes.declared-size-invalid", "content-size"},
    {"snes.declared-size-mismatch", "content-size"},
};

static const char *admission_class(const char *reason) {
  size_t i;
  if (reason == NULL) return NULL;
  for (i = 0u; i < sizeof k_admission / sizeof k_admission[0]; i++) {
    if (strcmp(k_admission[i].reason, reason) == 0) return k_admission[i].class_name;
  }
  return NULL;
}

/* One source word for a SUPERFRIENDO_ADMISSION_SOURCE_* value; anything outside the two known
 * sources is none. */
static const char *source_word(uint32_t source) {
  if (source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED) return "declared";
  if (source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED) return "inferred";
  return "none";
}

/* The region-specific rendering of a source word: every inferred region is an NTSC assumption (the
 * descriptor carries no region code and the public boundary must not grow one), so the only inferred
 * region word is inferred-ntsc. */
static const char *region_word(uint32_t source) {
  if (source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED) return "declared";
  if (source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED) return "inferred-ntsc";
  return "none";
}

/* The mapping-specific rendering of a source word (Phase 56, HEADER-03): a headerless admission infers which
 * of the two supported mappings the content is, so an inferred mapping names it (inferred-lorom when the
 * descriptor mapping is LoROM, inferred-hirom when HiROM). A declared mapping keeps the generic word. */
static const char *mapping_word(const superfriendo_admission_info *info) {
  if (info->mapping_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED) return "declared";
  if (info->mapping_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED)
    return info->mapping == 1u ? "inferred-hirom" : "inferred-lorom";
  return "none";
}

/* admitted is a checked derived summary of the three attribute sources: any inferred -> inferred;
 * else all three declared -> declared; otherwise none. */
static const char *admitted_word(const superfriendo_admission_info *info) {
  if (info->mapping_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED ||
      info->region_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED ||
      info->size_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED) {
    return "inferred";
  }
  if (info->mapping_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED &&
      info->region_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED &&
      info->size_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED) {
    return "declared";
  }
  return "none";
}

/* Appends one word to the ordered comma-joined fallback list (docs/admission.md order: ntsc-assumed,
 * mapping-inferred, header-inferred, mirrored, checksum-mismatch, copier-stripped). The caller emits none when
 * nothing was appended. A bounded local buffer; the tool is not bound by the core codegen rules. */
static void fallback_add(char *buffer, size_t capacity, const char *word) {
  size_t used = strlen(buffer);
  size_t need = strlen(word);
  size_t sep = used != 0u ? 1u : 0u;
  /* Check the whole append (separator + word + NUL) before writing anything, so a word that
   * does not fit can never leave a trailing comma or an unterminated buffer. */
  if (used + sep + need + 1u > capacity) return;
  if (sep != 0u) buffer[used++] = ',';
  memcpy(buffer + used, word, need + 1u);
}

/* Tool-side checksum fold (Phase 56, HEADER-01). The core records the marker in reserved[], but the admission accessor
 * is frozen, so the tool recomputes the same normalized-view fold from the file bytes plus the descriptor's source_bytes
 * and mapping. The tool is not bound by the core codegen rules. Returns 1 only for a declared header whose consistent pair
 * does not match the fold; an inconsistent or degenerate pair is checksum absent and emits no fallback word. */
static uint32_t tool_next_pow2(uint32_t n) {
  uint32_t p = 1u;
  while (p < n) p <<= 1u;
  return p;
}

static uint32_t tool_map_offset(uint32_t index, uint32_t byte_count) {
  uint32_t mapped = tool_next_pow2(byte_count);
  uint32_t low = 1u;
  uint32_t high;
  uint32_t i;
  if ((byte_count & (byte_count - 1u)) == 0u) return index & (byte_count - 1u);
  while ((low << 1u) <= byte_count) low <<= 1u;
  high = byte_count - low;
  i = index & (mapped - 1u);
  if (i < low) return i;
  return low + ((i - low) & (high - 1u));
}

static uint32_t tool_checksum_fold(const uint8_t *content, uint32_t content_bytes, uint32_t header_offset) {
  uint32_t mapped = tool_next_pow2(content_bytes);
  uint32_t sum = 0u;
  uint32_t i;
  for (i = 0u; i < mapped; i++) {
    uint32_t off = tool_map_offset(i, content_bytes);
    if (off >= header_offset + 0x1Cu && off < header_offset + 0x20u)
      sum += (off == header_offset + 0x1Cu || off == header_offset + 0x1Du) ? 0xFFu : 0x00u; /* the 0xFFFF/0x0000 preset */
    else
      sum += content[off];
  }
  return sum & 0xFFFFu;
}

static int checksum_mismatch(const superfriendo_admission_info *info, const uint8_t *file, uint32_t file_bytes) {
  uint32_t content_bytes;
  uint32_t header_offset;
  const uint8_t *content;
  uint32_t complement;
  uint32_t checksum;
  if (info->mapping_source != SUPERFRIENDO_ADMISSION_SOURCE_DECLARED) return 0; /* an inferred mapping has no declared header */
  content_bytes = info->source_bytes;
  if (content_bytes > file_bytes) return 0;
  header_offset = info->mapping == 1u ? 0xFFC0u : 0x7FC0u;
  if (header_offset + 0x20u > content_bytes) return 0;
  content = file + (file_bytes - content_bytes); /* the copier prefix is not part of the folded view */
  complement = (uint32_t)content[header_offset + 0x1Cu] | ((uint32_t)content[header_offset + 0x1Du] << 8);
  checksum = (uint32_t)content[header_offset + 0x1Eu] | ((uint32_t)content[header_offset + 0x1Fu] << 8);
  if ((checksum ^ complement) != 0xFFFFu || checksum == 0u || checksum == 0xFFFFu) return 0;
  return tool_checksum_fold(content, content_bytes, header_offset) != checksum ? 1 : 0;
}

static void *admit_alloc(void *ctx, uint32_t bytes) {
  (void)ctx;
  return malloc((size_t)bytes);
}

static void admit_free(void *ctx, void *ptr, uint32_t bytes) {
  (void)ctx;
  (void)bytes;
  free(ptr);
}

static int usage(const char *message) {
  fprintf(stderr, "superfriendo-admit: %s\n", message);
  fprintf(stderr, "usage: superfriendo-admit --content PATH [--profile ID] [--advance N]\n");
  return 2;
}

/* Reads the content file. Returns 0 on failure, 1 when the whole file is in *out, and 2 when the file length exceeds
 * the facade's content cap: then *out holds only a bounded prefix of min(length, 0x7FD7) bytes (enough for the profile
 * byte at 0x7FD6) and *size_out holds the claimed file length, so the caller classifies by length and never allocates
 * or passes a buffer smaller than the claimed size (SIZE-05 precision; D-07). */
static int read_content(const char *path, uint8_t **out, uint32_t *size_out) {
  FILE *fp;
  long length;
  uint8_t *buf;
  size_t bytes;
  fp = fopen(path, "rb");
  if (fp == NULL) return 0;
  if (fseek(fp, 0L, SEEK_END) != 0) {
    fclose(fp);
    return 0;
  }
  length = ftell(fp);
  if (length < 0) {
    fclose(fp);
    return 0;
  }
  if ((unsigned long)length > (unsigned long)SUPERFRIENDO_S0_MAX_CONTENT_BYTES) {
    bytes = (size_t)length < 0x7FD7u ? (size_t)length : 0x7FD7u;
    if (fseek(fp, 0L, SEEK_SET) != 0) {
      fclose(fp);
      return 0;
    }
    buf = (uint8_t *)malloc(bytes > 0u ? bytes : 1u);
    if (buf == NULL) {
      fclose(fp);
      return 0;
    }
    if (bytes > 0u && fread(buf, 1u, bytes, fp) != bytes) {
      free(buf);
      fclose(fp);
      return 0;
    }
    fclose(fp);
    *out = buf;
    *size_out = (uint32_t)length;
    return 2;
  }
  if (fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    return 0;
  }
  bytes = (size_t)length;
  buf = (uint8_t *)malloc(bytes > 0u ? bytes : 1u);
  if (buf == NULL) {
    fclose(fp);
    return 0;
  }
  if (bytes > 0u && fread(buf, 1u, bytes, fp) != bytes) {
    free(buf);
    fclose(fp);
    return 0;
  }
  fclose(fp);
  *out = buf;
  *size_out = (uint32_t)bytes;
  return 1;
}

/* Parses a strict non-negative decimal count; returns 0 on any non-digit, sign or overflow. */
static int parse_count(const char *text, unsigned long *out) {
  char *end = NULL;
  unsigned long value;
  if (text == NULL || text[0] == '\0') return 0;
  if (text[0] == '-' || text[0] == '+') return 0;
  errno = 0;
  value = strtoul(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0') return 0;
  if (value > ADMIT_MAX_ADVANCE_CALLS) return 0;
  *out = value;
  return 1;
}

int main(int argc, char **argv) {
  const char *content = NULL;
  const char *profile = NULL;
  unsigned long advance_calls = ADMIT_DEFAULT_ADVANCE_CALLS;
  uint8_t *bytes = NULL;
  uint32_t size = 0u;
  superfriendo_allocator alloc = {NULL, admit_alloc, admit_free};
  superfriendo_machine *machine = NULL;
  const char *refusal = NULL;
  superfriendo_status status;
  superfriendo_progress progress;
  superfriendo_admission_info info;
  char fallback[128];
  unsigned long call;
  int i;

  for (i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--content") == 0) {
      if (i + 1 >= argc) return usage("--content needs a path");
      content = argv[++i];
    } else if (strcmp(argv[i], "--profile") == 0) {
      if (i + 1 >= argc) return usage("--profile needs an id");
      profile = argv[++i];
    } else if (strcmp(argv[i], "--advance") == 0) {
      if (i + 1 >= argc || !parse_count(argv[++i], &advance_calls)) return usage("--advance needs a count in 0..1000000");
    } else {
      return usage("unknown argument");
    }
  }
  if (content == NULL) return usage("--content is required");
  {
    int read_status = read_content(content, &bytes, &size);
    if (read_status == 0) return usage("cannot read the content file");
    if (read_status == 2) {
      /* Classify by file length before reading: an over-cap file reports the core's own size-over-cap id rather than a
       * read failure, and the bounded prefix only supplies the profile byte (D-07, SIZE-05 precision). */
      if (profile == NULL) profile = profile_for(bytes, size);
      printf("ADMIT profile=%s class=content-size reason=snes.size-over-cap stage=refused-at-load"
             " admitted=none fallback=none mapping=none region=none size=none\n", profile);
      free(bytes);
      return 0;
    }
  }

  /* The same profile rule as the adapter (libretro/superfriendo_libretro.c); checks/profile-rule-cross-check.sh
   * extracts both marked bodies and requires identical answers over a fixture set. */
  if (profile == NULL) profile = profile_for(bytes, size);

  status = superfriendo_create(profile, &alloc, &machine, &refusal);
  if (status != SUPERFRIENDO_OK || machine == NULL) {
    fprintf(stderr, "superfriendo-admit: create failed status=%s reason=%s\n",
            superfriendo_status_name(status), refusal != NULL ? refusal : "none");
    free(bytes);
    return 1;
  }

  /* The content buffer is retained until the fallback builder has run: the checksum fold is recomputed from these bytes
   * (the accessor is frozen), so it is freed on every exit path below, never immediately after the load. */
  status = superfriendo_load(machine, bytes, size, ADMIT_SEED, &refusal);
  if (status == SUPERFRIENDO_UNSUPPORTED) {
    const char *reason = refusal != NULL ? refusal : "none";
    const char *class_name = admission_class(reason);
    if (class_name == NULL) {
      printf("ADMIT profile=%s class=unclassified reason=%s stage=refused-at-load"
             " admitted=none fallback=none mapping=none region=none size=none\n", profile, reason);
      free(bytes);
      (void)superfriendo_destroy(&machine);
      return 1;
    }
    printf("ADMIT profile=%s class=%s reason=%s stage=refused-at-load"
           " admitted=none fallback=none mapping=none region=none size=none\n", profile, class_name, reason);
    free(bytes);
    (void)superfriendo_destroy(&machine);
    return 0;
  }
  if (status != SUPERFRIENDO_OK) {
    fprintf(stderr, "superfriendo-admit: load failed status=%s\n", superfriendo_status_name(status));
    free(bytes);
    (void)superfriendo_destroy(&machine);
    return 1;
  }

  memset(&progress, 0, sizeof progress);
  for (call = 0u; call < advance_calls; call++) {
    status = superfriendo_advance(machine, ADMIT_ADVANCE_UNITS, &progress);
    if (status != SUPERFRIENDO_OK) {
      fprintf(stderr, "superfriendo-admit: advance failed status=%s\n", superfriendo_status_name(status));
      free(bytes);
      (void)superfriendo_destroy(&machine);
      return 1;
    }
    if (progress.frames > 0u) break;
  }
  /* The descriptor was written by the admission decision at load; read it back rather than infer
   * the sources from the image. */
  status = superfriendo_read_admission(machine, &info);
  if (status != SUPERFRIENDO_OK) {
    fprintf(stderr, "superfriendo-admit: read_admission failed status=%s\n",
            superfriendo_status_name(status));
    free(bytes);
    (void)superfriendo_destroy(&machine);
    return 1;
  }
  fallback[0] = '\0';
  if (info.region_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED) fallback_add(fallback, sizeof fallback, "ntsc-assumed");
  /* A headerless admission infers the mapping (and the whole absent header, so region and size too): the ordered
   * fallback names both the mapping inference and the absent header. The checksum marker is not applicable without a
   * header, so checksum_mismatch() returns 0 and no checksum-mismatch word is emitted. */
  if (info.mapping_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED) {
    fallback_add(fallback, sizeof fallback, "mapping-inferred");
    fallback_add(fallback, sizeof fallback, "header-inferred");
  }
  if (info.mapped_bytes != info.source_bytes) fallback_add(fallback, sizeof fallback, "mirrored");
  if (checksum_mismatch(&info, bytes, size) != 0) fallback_add(fallback, sizeof fallback, "checksum-mismatch");
  if (size != info.source_bytes) fallback_add(fallback, sizeof fallback, "copier-stripped"); /* file length vs stripped content */
  if (fallback[0] == '\0') memcpy(fallback, "none", 5u);
  printf("ADMIT profile=%s class=none reason=none stage=%s admitted=%s fallback=%s"
         " mapping=%s region=%s size=%s\n",
         profile, progress.frames > 0u ? "rendered" : "loaded", admitted_word(&info), fallback,
         mapping_word(&info), region_word(info.region_source),
         source_word(info.size_source));
  free(bytes);
  (void)superfriendo_destroy(&machine);
  return 0;
}
