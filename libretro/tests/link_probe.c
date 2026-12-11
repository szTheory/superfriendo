#include "libretro.h"
#include <stdlib.h>

_Static_assert(RETRO_API_VERSION == 1, "the pinned Libretro ABI must be visible to the probe");

#if defined(SUPERFRIENDO_LINK_PROBE_LOADER)

#include <dlfcn.h>
#include <stdio.h>

typedef int (*superfriendo_libretro_link_probe_fn)(void);

int main(int argc, char **argv) {
  void *module;
  const char *error;
  union {
    void *object;
    superfriendo_libretro_link_probe_fn function;
  } entry;
  int result;

  if (argc != 2) {
    fprintf(stderr, "usage: superfriendo_link_probe_loader MODULE\n");
    return 2;
  }
  module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (module == NULL) {
    fprintf(stderr, "dlopen failed: %s\n", dlerror());
    return 1;
  }
  (void)dlerror();
  entry.object = dlsym(module, "superfriendo_libretro_link_probe");
  error = dlerror();
  if (error != NULL || entry.object == NULL) {
    fprintf(stderr, "dlsym failed: %s\n", error != NULL ? error : "missing probe symbol");
    (void)dlclose(module);
    return 1;
  }
  result = entry.function();
  if (result != 0) {
    fprintf(stderr, "probe call failed with status %d\n", result);
    (void)dlclose(module);
    return 1;
  }
  if (dlclose(module) != 0) {
    fprintf(stderr, "dlclose failed: %s\n", dlerror());
    return 1;
  }
  puts("PASS: loaded arm64 module and called superfriendo_create/superfriendo_destroy through the public facade");
  return 0;
}

#else

#include <superfriendo/superfriendo.h>

static void *probe_alloc(void *ctx, uint32_t bytes) {
  (void)ctx;
  return malloc((size_t)bytes);
}

static void probe_free(void *ctx, void *ptr, uint32_t bytes) {
  (void)ctx;
  (void)bytes;
  free(ptr);
}

__attribute__((visibility("default"))) int superfriendo_libretro_link_probe(void) {
  superfriendo_allocator allocator = {NULL, probe_alloc, probe_free};
  superfriendo_machine *machine = NULL;
  const char *refusal_id = NULL;
  superfriendo_status status = superfriendo_create("s0-ntsc-lorom", &allocator, &machine, &refusal_id);

  if (status != SUPERFRIENDO_OK || machine == NULL) {
    return 10 + (int)status;
  }
  status = superfriendo_destroy(&machine);
  if (status != SUPERFRIENDO_OK || machine != NULL) {
    return 20 + (int)status;
  }
  return 0;
}

#endif
