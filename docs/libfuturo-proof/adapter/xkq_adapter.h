/*
 * SCRATCH, NON-QUALIFYING, NOT PART OF THE PRODUCT. Newly authored for Superfriendo Phase 5 (LFU-01..03).
 * Declarations only; no libfuturo public declaration is extended and no libfuturo file is edited.
 */
#ifndef XKQ_LF_ADAPTER_H
#define XKQ_LF_ADAPTER_H

#include <libfuturo/libfuturo.h>

typedef struct lf_xkq_state lf_xkq_state;

lf_status lf_xkq_validate_configuration(const char *configuration_id);
lf_status lf_xkq_query_profile(const char *configuration_id, lf_profile *out);
lf_status lf_xkq_create(lf_allocate_fn allocate, lf_deallocate_fn deallocate, void *allocator_context,
                        lf_xkq_state **out);
void lf_xkq_destroy(lf_xkq_state **owned);
lf_status lf_xkq_load(lf_xkq_state *state, const lf_load_request *request, lf_load_result *out);
lf_status lf_xkq_set_input(lf_xkq_state *state, const lf_input *input);
lf_status lf_xkq_advance(lf_xkq_state *state, const lf_run_request *request, lf_run_result *out);

#endif
