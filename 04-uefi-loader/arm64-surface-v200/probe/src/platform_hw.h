#ifndef BM_PLATFORM_HW_H
#define BM_PLATFORM_HW_H
#include "device_io.h"
#include "publish.h"
#include "cdsp_run.h"
#include "smem_setup.h"
#include "rpc_service.h"
#include "ipcc_poll.h"
/* Normal provider needs proven ownership and inherited floors.
 * Experimental native_boot instead declares a new APSS driver policy after
 * EBS and strict machine preflight. It is not an external firmware grant. */
struct bm_platform_authority {
 void *ctx;
 uint32_t (*gates)(void *);
 int (*allowed)(void *,uint64_t,size_t,int);
 int (*smmu_live)(void *,const struct bm_smmu_grant *);
 struct bm_smmu_grant smmu;
 struct bm_icc_floor floor[BM_ICC_COUNT];
 struct bm_arc arc[4];
 uint32_t peak;
 unsigned native_boot;
};
struct bm_platform_hw;
struct bm_hw_dma_slice {struct bm_platform_hw *owner;enum bm_pool_slice id;uint64_t bytes;};
struct bm_platform_hw {
 struct bm_publish_ctx pub; /* address must equal enclosing object */
 struct bm_device_io dev;
 const struct handoff *h;
 const struct bm_platform_authority *authority;
 struct bm_cdsp *state;
 uint32_t gates,bind_stage;
 struct bm_cdsp_backend backend;
 struct bm_link_io link;
 struct bm_rpc_dma dma;
 struct bm_hw_dma_slice slices[6];
 struct bm_smmu_attach smmu;
 struct bm_ipcc_poll ipcc;
 struct bm_ready_observation ready_obs;
 uint32_t peer_irq,ready_kicks,ready_scan_ok,ready_item_mask,ready_uncached,ready_cached;
 struct bm_crash_reason crash_before,crash_after,crash_compute_before,crash_compute_after;
 struct bm_smem_hwlock smem_lock;
 struct bm_smem_setup smem_setup;
 uint32_t smem_alloc_begin,smem_alloc_end,smem_free_ptr;
};
_Static_assert(offsetof(struct bm_platform_hw,pub)==0,"publish callback context must be first");
int bm_platform_hw_bind(struct bm_platform_hw *,const struct handoff *,struct bm_cdsp *,
 const struct bm_platform_authority *);
uint32_t bm_platform_hw_gates(void *);
/* Once the actual pool is attached, issue exact named slice only. */
int bm_platform_hw_dma(struct bm_platform_hw *,enum bm_pool_slice,uint64_t,struct bm_rpc_dma *);
/* Requires genuine platform bind and successful capability call. */
struct bm_hw_compute {
 struct bm_platform_hw *hw;
 struct bm_service_session session;
 struct bm_service_io io;
 struct bm_htp_hooks hooks;
 void *trace;
 int (*log)(void *,uint32_t,uint32_t,uint32_t,int,uint64_t);
 int (*htp_log)(void *,const struct bm_htp_event *);
};
int bm_platform_hw_compute(struct bm_hw_compute *,struct bm_platform_hw *,void *,
 int (*)(void *,uint32_t,uint32_t,uint32_t,int,uint64_t),int (*)(void *,const struct bm_htp_event *));
#endif
