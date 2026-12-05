#include "libretro.h"
#include <stdlib.h>

_Static_assert(RETRO_API_VERSION == 1, "the pinned Libretro ABI must be visible to the probe");

#if defined(XKQ_LINK_PROBE_LOADER)

#include <dlfcn.h>
#include <stdio.h>

typedef int (*xkq_libretro_link_probe_fn)(void);

int main(int argc, char **argv) {
  void *module;
  const char *error;
  union {
    void *object;
    xkq_libretro_link_probe_fn function;
  } entry;
  int result;

  if (argc != 2) {
    fprintf(stderr, "usage: xkq_link_probe_loader MODULE\n");
    return 2;
  }
  module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (module == NULL) {
    fprintf(stderr, "dlopen failed: %s\n", dlerror());
    return 1;
  }
  (void)dlerror();
  entry.object = dlsym(module, "xkq_libretro_link_probe");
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
  puts("PASS: loaded arm64 module and called xkq_create/xkq_destroy through the public facade");
  return 0;
}

#else

#include <xkq/xkq.h>

static void *probe_alloc(void *ctx, uint32_t bytes) {
  (void)ctx;
  return malloc((size_t)bytes);
}

static void probe_free(void *ctx, void *ptr, uint32_t bytes) {
  (void)ctx;
  (void)bytes;
  free(ptr);
}

__attribute__((visibility("default"))) int xkq_libretro_link_probe(void) {
  xkq_allocator allocator = {NULL, probe_alloc, probe_free};
  xkq_machine *machine = NULL;
  const char *refusal_id = NULL;
  xkq_status status = xkq_create("s0-ntsc-lorom", &allocator, &machine, &refusal_id);

  if (status != XKQ_OK || machine == NULL) {
    return 10 + (int)status;
  }
  status = xkq_destroy(&machine);
  if (status != XKQ_OK || machine != NULL) {
    return 20 + (int)status;
  }
  return 0;
}

#endif
