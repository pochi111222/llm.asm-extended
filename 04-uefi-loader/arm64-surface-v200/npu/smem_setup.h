#ifndef BM_SMEM_SETUP_H
#define BM_SMEM_SETUP_H
#include "smem.h"
#include "control.h"
/* Allocator backend must hold the actual SMEM hwspinlock throughout.
 * A CPU-only lock is insufficient. live() independently verifies platform
 * ownership. No backend defaults or write permission are inferred. */
/* Plan only; reuse permits an empty preallocated descriptor + TX FIFO.
 * Never admit existing SMP2P items or a peer RX FIFO. */
struct bm_smem_local_plan {uint32_t bytes,count;};
int bm_smem_local_plan(bm_smem_read,const struct bm_smem_layout *,unsigned,
                       struct bm_smem_local_plan *);
struct bm_smem_setup_io {
 void *ctx;
 bm_smem_read rd;
 int (*wr)(void *,uint32_t,const void *,size_t);
 int (*lock)(void *);
 int (*unlock)(void *);
 int (*live)(void *);
 int (*sync)(void *);
 int (*kick_smp2p)(void *);
 unsigned reuse_glink;
};
struct bm_smem_setup {unsigned attempted,failed,done;};
int bm_smem_setup_local(struct bm_smem_setup *,const struct bm_smem_setup_io *);
/* X1E80100 DTS SMEM lock #3; qcom,tcsr-mutex stride 0x1000.
 * Caller must already have exclusive APSS software ownership. */
#define BM_SMEM_LOCK UINT64_C(0x01f43000)
struct bm_smem_hwlock {unsigned held,failed;};
int bm_smem_lock_acquire(struct bm_smem_hwlock *,const struct bm_io *);
int bm_smem_lock_release(struct bm_smem_hwlock *,const struct bm_io *);
#endif
