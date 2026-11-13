/*
 * Split git cat-file --batch output into exact blob files for check-rights.sh.
 * This removes one Git process launch per historical object; blob bytes and scan
 * order remain owned by the shell checker.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *message) {
  fprintf(stderr, "rights-history-unpack: %s\n", message);
  return 2;
}

static int valid_oid(const char *oid) {
  size_t length = strlen(oid);
  size_t index;
  if (length != 40u && length != 64u) return 0;
  for (index = 0u; index < length; index++) {
    if (!isxdigit((unsigned char)oid[index])) return 0;
  }
  return 1;
}

int main(int argc, char **argv) {
  FILE *batch;
  char *path;
  size_t path_length;
  int status = 0;

  if (argc != 3) return fail("usage: rights-history-unpack BATCH-FILE OUTPUT-DIR");
  batch = fopen(argv[1], "rb");
  if (batch == NULL) return fail("cannot open batch file");
  path_length = strlen(argv[2]) + 66u;
  path = (char *)malloc(path_length);
  if (path == NULL) {
    (void)fclose(batch);
    return fail("cannot allocate output path");
  }

  for (;;) {
    char header[160];
    char oid[65];
    char type[16];
    char extra;
    unsigned long long remaining;
    size_t used = 0u;
    int byte;
    FILE *output;

    while ((byte = fgetc(batch)) != EOF && byte != '\n') {
      if (used + 1u >= sizeof header) {
        status = fail("batch header is too long");
        goto done;
      }
      header[used++] = (char)byte;
    }
    if (byte == EOF) {
      if (ferror(batch)) status = fail("cannot read batch header");
      break;
    }
    header[used] = '\0';
    if (sscanf(header, "%64s %15s %llu%c", oid, type, &remaining, &extra) != 3 ||
        !valid_oid(oid) || strcmp(type, "blob") != 0) {
      status = fail("unexpected object header");
      goto done;
    }
    if (snprintf(path, path_length, "%s/%s", argv[2], oid) < 0) {
      status = fail("cannot format output path");
      goto done;
    }
    output = fopen(path, "wb");
    if (output == NULL) {
      status = fail("cannot create blob file");
      goto done;
    }
    while (remaining > 0u) {
      unsigned char buffer[65536];
      size_t request = remaining < sizeof buffer ? (size_t)remaining : sizeof buffer;
      size_t count = fread(buffer, 1u, request, batch);
      if (count == 0u || fwrite(buffer, 1u, count, output) != count) {
        (void)fclose(output);
        status = fail("cannot copy blob bytes");
        goto done;
      }
      remaining -= (unsigned long long)count;
    }
    if (fclose(output) != 0) {
      status = fail("cannot finish blob file");
      goto done;
    }
    if (fgetc(batch) != '\n') {
      status = fail("blob separator is missing");
      goto done;
    }
  }
  if (ferror(batch)) status = fail("batch file read failed");

done:
  free(path);
  if (fclose(batch) != 0 && status == 0) status = fail("cannot close batch file");
  return status;
}
