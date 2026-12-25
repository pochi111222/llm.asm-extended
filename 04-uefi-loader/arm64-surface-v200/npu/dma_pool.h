#ifndef BM_DMA_POOL_H
#define BM_DMA_POOL_H
#include "smmu_table.h"
/* 4 MiB RPC packet, 1 MiB listener packet + 3 MiB listener data, 8 MiB PD heap, 64 MiB service pool, 16 MiB PD growth, disjoint slices.
 * One 96 MiB region of caller-owned, 2 MiB aligned contiguous RAM.
 * No physical allocation or grant is inferred from building these tables. */
#define BM_POOL_BLOCK (2u*1024u*1024u)
#define BM_POOL_BYTES (96u*1024u*1024u)
#define BM_POOL_GROW_BYTES (16u*1024u*1024u)
#define BM_POOL_TABLES 8192u
#define BM_POOL_IOVA 0x08000000u
enum {BM_POOL_WB=0,BM_POOL_NC=1};
struct bm_dma_pool {uint64_t root_pa,data_pa,bus;uint32_t bytes,iova,prepared,cache,pd_exec;};
enum bm_pool_slice {BM_POOL_PACKET,BM_POOL_PD,BM_POOL_SERVICE,BM_POOL_LISTENER,BM_POOL_LISTENER_DATA,BM_POOL_GROW};
int bm_pool_prepare(void *,size_t,uint64_t table_pa,uint64_t data_pa,
 const struct bm_smmu_geometry *,struct bm_dma_pool *);
int bm_pool_prepare_nc(void *,size_t,uint64_t,uint64_t,const struct bm_smmu_geometry *,struct bm_dma_pool *);
/* Native PD heap only: SMMU executable, CPU mappings remain NX. */
int bm_pool_prepare_nc_pd_exec(void *,size_t,uint64_t,uint64_t,const struct bm_smmu_geometry *,struct bm_dma_pool *);
int bm_pool_valid(const void *,size_t,const struct bm_dma_pool *);
int bm_pool_slice(const struct bm_dma_pool *,enum bm_pool_slice,uint64_t requested,
 uint64_t *pa,uint64_t *bus);
#endif
