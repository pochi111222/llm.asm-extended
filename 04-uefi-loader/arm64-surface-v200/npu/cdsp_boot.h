#ifndef BM_CDSP_BOOT_H
#define BM_CDSP_BOOT_H
#include "control.h"
#include "firmware.h"
#include "cdsp_link.h"
/* Actual start sequence binding. The platform must independently prove
 * every BM_G_* gate before calling any write phase. Backend callbacks
 * must enforce ownership, DMA/cache coherence and bounded ready wait. */
struct bm_cdsp_backend {
 unsigned native_boot;
 void *ctx;
 int (*publish)(void *,uint64_t,uint64_t,uint64_t); /* source PA,dest PA,span; returns BM_OK */
 int (*icc_enable)(void *);
 int (*prepare_smem)(void *);
 int (*qmp_done)(void *); /* native completion notification */
 int (*ready_wait)(void *); /* IRQ reception, NOT a proof of fresh state */
 bm_smem_read smem_read;
 const struct bm_link_io *link_io;
 struct bm_io io;
 struct bm_arc arc[4];
};
struct bm_cdsp {
 struct bm_boot boot;
 struct bm_ready ready;
 struct bm_link link;
 struct bm_qmp qmp;
 struct bm_rsc rsc;
 int64_t secure_status;
 const struct bm_firmware *fw;
 const struct bm_cdsp_backend *backend;
};
int bm_cdsp_next(struct bm_cdsp *,uint32_t gates);
int bm_cdsp_connect(struct bm_cdsp *,uint32_t gates);
int bm_cdsp_capability(struct bm_cdsp *,uint32_t gates,const struct bm_rpc_dma *,
                        uint32_t thread,uint64_t context,uint32_t out[BM_RPC_CAP_WORDS],int32_t *remote_status);
#endif
