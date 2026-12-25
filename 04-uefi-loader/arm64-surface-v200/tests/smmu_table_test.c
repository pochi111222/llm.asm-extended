#include "smmu_table.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint64_t ram[2048] __attribute__((aligned(4096)));
int main(void){
 struct bm_smmu_geometry g;struct bm_dma_candidate p={0};
 assert(bm_smmu_geometry(0x4c017e75,0x6000004a,0x5222,0x2b0406,&g));
 assert(g.groups==117&&g.banks==74&&g.reg_shift==12&&g.cb_offset==0x80000&&g.ias==40&&g.oas==40);
 assert(!bm_smmu_geometry(0x4c017e75,0x6000004a,0x5222,0x2b040e,&g));
 puts("PASS BM831 geometry, 4K register pages and 40-bit addresses");
 const uint64_t pa=0xcb000000;
 const uint32_t iova=0xf2345000;
 memset(ram,0xff,sizeof ram);
 assert(bm_dma_candidate_prepare(ram,sizeof ram,pa,iova,&g,&p));
 assert(p.root_pa==pa&&p.data_pa==pa+0x3000&&p.bus==0x1f2345000ULL);
 assert(bm_dma_candidate_valid(ram,sizeof ram,&p));
 unsigned l1=iova>>30,l2=(iova>>21)&511,l3=(iova>>12)&511;
 assert(ram[l1]==((pa+4096)|3));assert(ram[512+l2]==((pa+8192)|3));
 uint64_t leaf=ram[1024+l3];
 assert((leaf&UINT64_C(0x000000fffffff000))==p.data_pa);
 assert((leaf&0xfff)==0xf43&&(leaf>>53)==3);
 unsigned n=0;for(unsigned i=0;i<1536;i++)n+=ram[i]!=0;assert(n==3);
 for(unsigned i=1536;i<2048;i++)assert(ram[i]==0);
 puts("PASS three private 4K tables, exactly one RW/NX DMA page, session-tagged IOVA");
 ram[0]=3;assert(!bm_dma_candidate_valid(ram,sizeof ram,&p));ram[0]=0;
 ram[1024+l3]^=0x80;assert(!bm_dma_candidate_valid(ram,sizeof ram,&p));
 assert(!bm_dma_candidate_prepare(ram,sizeof ram,0x8b900000,iova,&g,&p));
 assert(!bm_dma_candidate_prepare(ram,sizeof ram,UINT64_C(1)<<40,iova,&g,&p));
 assert(!bm_dma_candidate_prepare(ram,sizeof ram,pa,0,&g,&p));
 assert(!bm_dma_candidate_prepare(ram,sizeof ram,pa,iova+1,&g,&p));
 assert(!bm_dma_candidate_prepare(ram,sizeof ram,pa,iova,&g,(struct bm_dma_candidate*)ram));
 puts("PASS extra/mutated PTE, protected PA, out-of-range PA, bad IOVA, aliased output rejected");
 puts("SMMU_PROGRAMMING=NOT_RUN; DMA_LEASE=UNAVAILABLE; DSP=NOT_RUN");
}
