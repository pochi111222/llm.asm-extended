#ifndef BM_SMMU_TABLE_H
#define BM_SMMU_TABLE_H
#include <stdint.h>
#include <stddef.h>
#define BM_DMA_CANDIDATE_PAGES 4u
#define BM_DMA_TABLE_BYTES (3u*4096u)
#define BM_DMA_IOVA UINT32_C(0x00100000)
/* Physical observations from BM831; candidate construction only. A live
 * controller owner must revalidate geometry, context, SMR and ownership
 * before any hardware programming. No stream or context is selected. */
struct bm_smmu_geometry {
 uint16_t groups,banks;
 uint8_t reg_shift,ias,oas;
 uint64_t cb_offset;
};
struct bm_dma_candidate {
 uint64_t root_pa,data_pa,bus;
 uint32_t iova;
 uint32_t prepared;
};
int bm_smmu_geometry(uint32_t id0,uint32_t id1,uint32_t id2,uint32_t cr,
                    struct bm_smmu_geometry *);
int bm_dma_candidate_prepare(void *owned,size_t bytes,uint64_t pa,uint32_t iova,
                             const struct bm_smmu_geometry *,struct bm_dma_candidate *);
int bm_dma_candidate_valid(const void *,size_t,const struct bm_dma_candidate *);
#endif
