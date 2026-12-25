#ifndef BM_PUBLISH_H
#define BM_PUBLISH_H
#include "handoff.h"
#include "cdsp_boot.h"
#include "probe.h"
/* Trusted kernel context, not a facility for acquiring ownership.
 * An actual platform owner must supply the live verified gate mask.
 * No writable carveout mapping is installed by this patch. */
struct bm_publish_ctx {
 const struct handoff *h;
 const struct bm_cdsp *state;
 const uint32_t *gates;
 unsigned attempted,failed;
 struct fault fault;
};
int bm_publish_plan(const struct bm_publish_ctx *,uint64_t,uint64_t,uint64_t,
                    uint64_t,uint64_t,unsigned *);
int bm_kernel_publish(void *,uint64_t,uint64_t,uint64_t);
#endif
