#ifndef BM_CONTROL_H
#define BM_CONTROL_H
#include <stdint.h>
#include <stddef.h>
#include "icc.h"
#define BM_QMP_BASE UINT64_C(0x0c300000)
#define BM_IPCC_SEND UINT64_C(0x0040800c)
#define BM_RSC_BASE UINT64_C(0x17520000)
enum bm_status { BM_OK=0,BM_DENIED=-1,BM_IO=-2,BM_TIMEOUT=-3,BM_DRIFT=-4,BM_QUARANTINED=-5 };
/* Positive proof of independent kernel, exclusive endpoint ownership and
 * known resource baseline must come from platform integration, not idle bits.
 * Callbacks are synchronous, execute a single access; CPU timeout cannot
 * recover a non-returning callback. No physical adapter is linked by kit. */
struct bm_io {
 void *ctx;
 int (*rd)(void *,uint64_t,uint32_t *);
 int (*wr)(void *,uint64_t,uint32_t);
 uint64_t (*now)(void *);
 uint64_t budget;
};
struct bm_qmp {unsigned opened,loaded,quarantined;};
struct bm_arc {uint32_t addr,value,floor;};
struct bm_rsc {unsigned quarantined,used;};
int bm_qmp_open(struct bm_qmp *,const struct bm_io *,int ownership);
int bm_qmp_load(struct bm_qmp *,const struct bm_io *,int icc_ready);
int bm_qmp_completed(const struct bm_qmp *,const struct bm_io *);
int bm_qmp_close(struct bm_qmp *,const struct bm_io *);
int bm_rsc_icc_vote(struct bm_rsc *,const struct bm_io *,const struct bm_icc_snapshot *,uint32_t peak,
                    const struct bm_icc_floor [BM_ICC_COUNT],int ownership,int baseline_known);
/* Native experimental replacement of the APSS boot vote only. */
int bm_rsc_icc_boot_vote(struct bm_rsc *,const struct bm_io *,const struct bm_icc_snapshot *);
int bm_rsc_arc_boot_vote(struct bm_rsc *,const struct bm_io *,const struct bm_arc [4]);
int bm_rsc_vote(struct bm_rsc *,const struct bm_io *,const struct bm_arc [4],int ownership,int baseline_known);
/* Existing PAS/MDT and pipeline interfaces remain separate. */
/* These are admission conditions, not phase completion. Native experimental
 * policy admits its own new software request ledger, not measured previous
 * firmware votes. Actual MMIO/PAS/ready responses still determine success. */
enum bm_gate {
 BM_G_EBS=1u<<0,BM_G_QMP_OWNER=1u<<1,BM_G_RSC_OWNER=1u<<2,
 BM_G_BASELINE=1u<<3,BM_G_ICC=1u<<4,BM_G_IRQ=1u<<5,
 BM_G_FIRMWARE=1u<<6,BM_G_METADATA=1u<<7,BM_G_RESERVED=1u<<8,
 BM_G_SCM=1u<<9,BM_G_READY_EVENT=1u<<10
};
#define BM_G_ALL ((1u<<11)-1)
enum bm_boot_phase {BM_BOOT_DTB_INIT,BM_BOOT_DTB_STAGE,BM_BOOT_ICC,BM_BOOT_QMP_LOAD,
 BM_BOOT_ARC_XO,BM_BOOT_DTB_RESET,BM_BOOT_IMAGE_INIT,BM_BOOT_IMAGE_STAGE,
 BM_BOOT_IMAGE_RESET,BM_BOOT_READY,BM_BOOT_PHASES};
struct bm_boot_ops {void *ctx;int (*phase)(void *,enum bm_boot_phase);};
struct bm_boot {unsigned next,failed,done;};
uint32_t bm_boot_missing(uint32_t evidence);
int bm_boot_next(struct bm_boot *,uint32_t evidence,const struct bm_boot_ops *);
#endif
