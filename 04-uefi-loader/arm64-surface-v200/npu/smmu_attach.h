#ifndef BM_SMMU_ATTACH_H
#define BM_SMMU_ATTACH_H
#include "smmu_table.h"
#include "dma_pool.h"
#include "control.h"
/* An independent platform owner must grant a nonsecure stream slot,
 * stage-1 context bank and unique ASID, with the stream quiesced.
 * Merely finding an invalid SMR/disabled bank is NOT a grant. */
struct bm_smmu_grant {uint32_t slot,bank,asid;};
struct bm_smmu_io {
 struct bm_io regs;
 int (*wr64)(void *,uint64_t,uint64_t);
 int (*live)(void *,const struct bm_smmu_grant *);
 int (*sync)(void *);
};
/* Native MMU-500 readback policy: exactly commanded TCR2 or observed
 * fixed TBI0/TBI1 pair; ASIDPNE is an optional broadcast-TLB hint.
 * No other configuration bit may differ. Store and recheck actual values. */
#define BM_SMMU_TCR2 ((7u<<15)|2u)
#define BM_SMMU_SCTLR ((1u<<12)|(1u<<5)|(1u<<2)|(1u<<1)|1u)
#define BM_SMMU_CBAR ((1u<<16)|(15u<<12)|(3u<<8))
static inline int bm_smmu_tcr2_ok(uint32_t v,int native){
 return v==BM_SMMU_TCR2||(native&&v==(BM_SMMU_TCR2|0x60u));
}
static inline int bm_smmu_sctlr_ok(uint32_t v,int native){
 return v==BM_SMMU_SCTLR||(native&&v==(BM_SMMU_SCTLR&~(1u<<12)));
}
/* ARM IHI0062D.c 3.7 FaultSetIn: bits [10:9] describe Format,
 * not a pending fault. All other bits (including reserved/unknown, SS,
 * MULTI and every fault class) must be zero. Never W1C/RESUME here.
 * Keep the pre-existing strict non-native policy unchanged. */
#define BM_SMMU_FSR_FORMAT_MASK UINT32_C(0x600)
static inline int bm_smmu_fsr_ok(uint32_t v,int native){
 return native?(v&~BM_SMMU_FSR_FORMAT_MASK)==0:v==0;
}
struct bm_smmu_attach {
 unsigned attempted,failed,installed;struct bm_smmu_grant grant;
 uint32_t tcr2_actual,sctlr_actual,phase,fsr_actual,fsr_read_ok;
 uint64_t fault_iova,fault_pte;
 uint32_t fsynr0,fsynr1,fault_diag_mask;
};
int bm_smmu_attach(struct bm_smmu_attach *,const struct bm_smmu_io *,
 const struct bm_smmu_grant *,const struct bm_dma_candidate *,const void *tables);
int bm_smmu_attach_pool(struct bm_smmu_attach *,const struct bm_smmu_io *,
 const struct bm_smmu_grant *,const struct bm_dma_pool *,const void *tables);
/* Exact disabled SCTLR selected by native allocator; no relaxation of
 * foreign-stream, live grant or pre-write revalidation checks. */
int bm_smmu_attach_pool_native(struct bm_smmu_attach *,const struct bm_smmu_io *,
 const struct bm_smmu_grant *,const struct bm_dma_pool *,const void *tables,uint32_t initial_sctlr);
#endif
