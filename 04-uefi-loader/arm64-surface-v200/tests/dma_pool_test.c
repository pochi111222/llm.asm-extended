#include "dma_pool.h"
#include <assert.h>
#include <stdio.h>
static _Alignas(4096) uint64_t tbl[1024];
int main(void){
 struct bm_smmu_geometry g;struct bm_dma_pool p;uint64_t pa,bus;
 assert(bm_smmu_geometry(0x4c017e75,0x6000004a,0x5222,0x2b0406,&g));
 assert(!bm_pool_prepare(tbl,sizeof tbl,0x50000000,0x8b900000,&g,&p));
 assert(!bm_pool_prepare(tbl,sizeof tbl,0x50000000,0x50000000,&g,&p));
 assert(!bm_pool_prepare(tbl,sizeof tbl,0x50000000,0x60001000,&g,&p));
 assert(bm_pool_prepare(tbl,sizeof tbl,0x50000000,0x60000000,&g,&p));
 assert(bm_pool_valid(tbl,sizeof tbl,&p));
 assert(tbl[0]==0x50001003&&tbl[512+63]==0&&tbl[512+112]==0);
 for(unsigned j=0;j<48;j++)assert((tbl[512+64+j]&0x0000ffffffe00000ULL)==0x60000000ULL+0x200000ULL*j);
 assert(bm_pool_slice(&p,BM_POOL_PACKET,8192,&pa,&bus)&&pa==0x60000000&&bus==0x108000000ULL);
 assert(bm_pool_slice(&p,BM_POOL_LISTENER,1*1024*1024,&pa,&bus)&&pa==0x60400000&&bus==0x108400000ULL);
 assert(!bm_pool_slice(&p,BM_POOL_PACKET,4*1024*1024+4096,&pa,&bus));
 assert(!bm_pool_slice(&p,BM_POOL_LISTENER,1*1024*1024+4096,&pa,&bus));
 assert(!bm_pool_slice(&p,BM_POOL_GROW,BM_POOL_GROW_BYTES,&pa,&bus));
 assert(bm_pool_slice(&p,BM_POOL_PD,8*1024*1024,&pa,&bus)&&pa==0x60800000);
 assert(bm_pool_slice(&p,BM_POOL_SERVICE,64*1024*1024,&pa,&bus)&&pa==0x61000000);
 assert(!bm_pool_slice(&p,BM_POOL_PD,8*1024*1024+4096,&pa,&bus));
 tbl[512+112]=1;assert(!bm_pool_valid(tbl,sizeof tbl,&p));
 puts("PASS 96 MiB bounded SMMU pool table; 4+4+8+64+16 MiB distinct slices; no foreign mapping; corruption denied (candidate only)");
}
