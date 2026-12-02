/*
 * SCRATCH, NON-QUALIFYING, NOT PART OF THE PRODUCT. Newly authored for Superfriendo Phase 5.
 * libfuturo's dispatcher is a closed set of profiles, so this proof does not edit it. Instead the scratch build
 * compiles libfuturo's own dispatcher source unmodified with its public entry points renamed by the preprocessor
 * (lf_create -> lf_base_create and so on), and this file defines the public lf_* entry points: the profile
 * "xkq-s0-ntsc-lorom-v0" is served by the adapter, every other request is forwarded to the unmodified base.
 * That a new profile needs such a seam (or an edit of the dispatcher) is recorded in GAP-LIST.md.
 */
#include "xkq_adapter.h"

#include <stdlib.h>
#include <string.h>

static const char k_xkq_profile_id[] = "xkq-s0-ntsc-lorom-v0";

lf_status lf_base_get_profile(const char *, const char *, lf_profile *);
lf_status lf_base_get_capability(const char *, const char *, lf_capability, uint32_t *);
lf_status lf_base_create(const char *, const lf_create_options *, lf_instance **);
lf_status lf_base_destroy(lf_instance **);
lf_status lf_base_set_input(lf_instance *, const lf_input *);
lf_status lf_base_load(lf_instance *, const lf_load_request *, lf_load_result *);
lf_status lf_base_advance(lf_instance *, const lf_run_request *, lf_run_result *);
lf_status lf_base_copy_media(lf_instance *, uint8_t *, size_t, lf_media_info *);
lf_status lf_base_import_media(lf_instance *, const char *, const uint8_t *, size_t);
lf_status lf_base_get_snapshot_size(lf_instance *, size_t *);
lf_status lf_base_capture_snapshot(lf_instance *, uint8_t *, size_t);
lf_status lf_base_restore_snapshot(lf_instance *, const uint8_t *, size_t);

typedef struct xq_instance {
  lf_xkq_state *state;
  lf_deallocate_fn deallocate;
  void *allocator_context;
} xq_instance;

#define XQ_REGISTRY 8U
static xq_instance *g_live[XQ_REGISTRY];

static int is_xkq(const char *profile_id) { return profile_id != NULL && strcmp(profile_id, k_xkq_profile_id) == 0; }

static xq_instance *as_xq(lf_instance *instance) {
  size_t i = 0U;
  for (i = 0U; i < XQ_REGISTRY; ++i) {
    if (instance != NULL && (void *)g_live[i] == (void *)instance) { return g_live[i]; }
  }
  return NULL;
}

static void *default_allocate(void *context, size_t bytes) { (void)context; return malloc(bytes); }
static void default_deallocate(void *context, void *allocation) { (void)context; free(allocation); }

lf_status lf_get_profile(const char *profile_id, const char *configuration_id, lf_profile *out) {
  if (is_xkq(profile_id)) {
    if (out == NULL || out->struct_size != sizeof(*out)) { return LF_INVALID_ARGUMENT; }
    *out = (lf_profile){.struct_size = sizeof(*out)};
    return lf_xkq_query_profile(configuration_id, out);
  }
  return lf_base_get_profile(profile_id, configuration_id, out);
}

lf_status lf_get_capability(const char *profile_id, const char *configuration_id, lf_capability capability,
                            uint32_t *supported) {
  if (is_xkq(profile_id)) {
    lf_status status = LF_OK;
    if (supported == NULL) { return LF_INVALID_ARGUMENT; }
    *supported = 0U;
    status = lf_xkq_validate_configuration(configuration_id);
    if (status != LF_OK) { return status; }
    switch (capability) {
      case LF_CAP_LOGICAL_INPUT:
      case LF_CAP_BOUNDED_EXECUTION:
      case LF_CAP_SOFTWARE_VIDEO:
      case LF_CAP_AUDIO:
        *supported = 1U;
        return LF_OK;
      case LF_CAP_IN_MEMORY_MEDIA_COPY:
      case LF_CAP_SNAPSHOT:
      case LF_CAP_HARDWARE_VIDEO:
      case LF_CAP_CONCURRENT_USE:
        return LF_UNSUPPORTED;
    }
    return LF_INVALID_ARGUMENT;
  }
  return lf_base_get_capability(profile_id, configuration_id, capability, supported);
}

lf_status lf_create(const char *profile_id, const lf_create_options *options, lf_instance **out) {
  lf_allocate_fn allocate = default_allocate;
  lf_deallocate_fn deallocate = default_deallocate;
  void *allocator_context = NULL;
  xq_instance *wrapper = NULL;
  lf_status status = LF_OK;
  size_t slot = 0U;
  if (!is_xkq(profile_id)) { return lf_base_create(profile_id, options, out); }
  if (out == NULL) { return LF_INVALID_ARGUMENT; }
  *out = NULL;
  if (options != NULL) {
    if (options->struct_size != sizeof(*options) || ((options->allocate == NULL) != (options->deallocate == NULL))) {
      return LF_INVALID_ARGUMENT;
    }
    if (options->allocate != NULL) {
      allocate = options->allocate;
      deallocate = options->deallocate;
      allocator_context = options->allocator_context;
    }
  }
  for (slot = 0U; slot < XQ_REGISTRY && g_live[slot] != NULL; ++slot) {}
  if (slot == XQ_REGISTRY) { return LF_LIMIT_EXCEEDED; }
  wrapper = allocate(allocator_context, sizeof(*wrapper));
  if (wrapper == NULL) { return LF_RESOURCE_EXHAUSTED; }
  memset(wrapper, 0, sizeof(*wrapper));
  wrapper->deallocate = deallocate;
  wrapper->allocator_context = allocator_context;
  status = lf_xkq_create(allocate, deallocate, allocator_context, &wrapper->state);
  if (status != LF_OK) {
    deallocate(allocator_context, wrapper);
    return status;
  }
  g_live[slot] = wrapper;
  *out = (lf_instance *)(void *)wrapper;
  return LF_OK;
}

lf_status lf_destroy(lf_instance **owned) {
  xq_instance *wrapper = NULL;
  size_t i = 0U;
  if (owned == NULL) { return LF_INVALID_ARGUMENT; }
  wrapper = as_xq(*owned);
  if (wrapper == NULL) { return lf_base_destroy(owned); }
  for (i = 0U; i < XQ_REGISTRY; ++i) {
    if (g_live[i] == wrapper) { g_live[i] = NULL; }
  }
  *owned = NULL;
  lf_xkq_destroy(&wrapper->state);
  wrapper->deallocate(wrapper->allocator_context, wrapper);
  return LF_OK;
}

lf_status lf_set_input(lf_instance *instance, const lf_input *input) {
  xq_instance *wrapper = as_xq(instance);
  return wrapper != NULL ? lf_xkq_set_input(wrapper->state, input) : lf_base_set_input(instance, input);
}

lf_status lf_load(lf_instance *instance, const lf_load_request *request, lf_load_result *out) {
  xq_instance *wrapper = as_xq(instance);
  return wrapper != NULL ? lf_xkq_load(wrapper->state, request, out) : lf_base_load(instance, request, out);
}

lf_status lf_advance(lf_instance *instance, const lf_run_request *request, lf_run_result *out) {
  xq_instance *wrapper = as_xq(instance);
  return wrapper != NULL ? lf_xkq_advance(wrapper->state, request, out) : lf_base_advance(instance, request, out);
}

lf_status lf_copy_media(lf_instance *instance, uint8_t *destination, size_t capacity_bytes, lf_media_info *out) {
  if (as_xq(instance) != NULL) { return LF_UNSUPPORTED; } /* S0 has no persistent media */
  return lf_base_copy_media(instance, destination, capacity_bytes, out);
}

lf_status lf_import_media(lf_instance *instance, const char *identity, const uint8_t *source, size_t extent_bytes) {
  if (as_xq(instance) != NULL) { return LF_UNSUPPORTED; }
  return lf_base_import_media(instance, identity, source, extent_bytes);
}

lf_status lf_get_snapshot_size(lf_instance *instance, size_t *required_bytes) {
  if (as_xq(instance) != NULL) { return LF_UNSUPPORTED; }
  return lf_base_get_snapshot_size(instance, required_bytes);
}

lf_status lf_capture_snapshot(lf_instance *instance, uint8_t *destination, size_t capacity_bytes) {
  if (as_xq(instance) != NULL) { return LF_UNSUPPORTED; }
  return lf_base_capture_snapshot(instance, destination, capacity_bytes);
}

lf_status lf_restore_snapshot(lf_instance *instance, const uint8_t *source, size_t extent_bytes) {
  if (as_xq(instance) != NULL) { return LF_UNSUPPORTED; }
  return lf_base_restore_snapshot(instance, source, extent_bytes);
}
