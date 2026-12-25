#ifndef BM_CDSP_RUN_H
#define BM_CDSP_RUN_H
#include "cdsp_boot.h"
enum bm_run_stage { BM_RUN_LINK=BM_BOOT_PHASES, BM_RUN_CAPABILITY, BM_RUN_DONE };
enum bm_run_event { BM_RUN_BEGIN=1, BM_RUN_END=2 };
struct bm_run_record {
 uint32_t stage,event,gates;
 int32_t status;
 int64_t secure_status;
};
struct bm_run_io {
 void *ctx;
 /* The platform revalidates independently proved gates before EVERY
  * operation. This callback must not itself issue state-changing commands. */
 uint32_t (*gates)(void *);
 /* Synchronously publish BEGIN before the operation and END afterwards. */
 int (*record)(void *,const struct bm_run_record *);
};
int bm_cdsp_run(struct bm_cdsp *,const struct bm_run_io *,const struct bm_rpc_dma *,
                uint32_t thread,uint64_t context,uint32_t out[BM_RPC_CAP_WORDS],int32_t *remote);
#endif
