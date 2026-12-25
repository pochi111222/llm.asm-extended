#include "smmu_table.h"
#include "admission.h"
#define PA40_LIMIT (UINT64_C(1)<<40)
#define PTE_FLAGS (UINT64_C(3)|(UINT64_C(1)<<6)|(UINT64_C(3)<<8)|(UINT64_C(1)<<10)|(UINT64_C(1)<<11)|(UINT64_C(3)<<53))
/* 4K, AArch64 S1, 32-bit IOVA, 40-bit output. AttrIndx=0 must be
 * configured WB (MAIR0=0xff), inner shareable, unprivileged RW, AF, nG, XN.
 * No secure aliases, block maps, or private table mapping in the IOVA. */
static unsigned bits(unsigned v){
 switch(v){case 0:return 32;case 1:return 36;case 2:return 40;case 3:return 42;
 case 4:return 44;case 5:return 48;default:return 0;}
}
int bm_smmu_geometry(uint32_t id0,uint32_t id1,uint32_t id2,uint32_t cr,
                    struct bm_smmu_geometry *out){
 if(!out||!(id0&(1u<<30))||!(id0&(1u<<27))||!(id0&(1u<<14))||
    !(id2&(1u<<12))||(cr&(1u<<3))||((id0>>9)&15u)!=15u)return 0;
 unsigned groups=id0&255u,banks=id1&255u,shift=(id1>>31)?16:12;
 unsigned ias=bits(id2&15u),oas=bits((id2>>4)&15u);
 uint64_t off=UINT64_C(1)<<(shift+((id1>>28)&7u)+1);
 if(!groups||!banks||ias<32||oas!=40||off>0x100000||
    (uint64_t)banks*(UINT64_C(1)<<shift)>0x100000-off)return 0;
 *out=(struct bm_smmu_geometry){.groups=(uint16_t)groups,.banks=(uint16_t)banks,
  .reg_shift=(uint8_t)shift,.ias=(uint8_t)ias,.oas=(uint8_t)oas,.cb_offset=off};
 return 1;
}
static int candidate_fields(const struct bm_dma_candidate *p){
 return p&&p->prepared==1&&p->root_pa&&!(p->root_pa&4095)&&
  p->root_pa<=PA40_LIMIT-4*4096&&bm_npu_alloc_disjoint(p->root_pa,4)&&
  p->data_pa==p->root_pa+BM_DMA_TABLE_BYTES&&p->iova&&!(p->iova&4095)&&
  p->bus==((UINT64_C(1)<<32)|p->iova);
}
static uint64_t entry(const struct bm_dma_candidate *p,unsigned level,unsigned j){
 if(level==0&&j==(p->iova>>30))return (p->root_pa+4096)|3;
 if(level==1&&j==((p->iova>>21)&511u))return (p->root_pa+8192)|3;
 if(level==2&&j==((p->iova>>12)&511u))return p->data_pa|PTE_FLAGS;
 return 0;
}
int bm_dma_candidate_valid(const void *owned,size_t bytes,const struct bm_dma_candidate *p){
 if(!owned||((uintptr_t)owned&4095)||bytes!=4*4096||!candidate_fields(p))return 0;
 const uint64_t *v=owned;
 for(unsigned l=0;l<3;l++)for(unsigned j=0;j<512;j++)if(v[l*512+j]!=entry(p,l,j))return 0;
 return 1;
}
int bm_dma_candidate_prepare(void *owned,size_t bytes,uint64_t pa,uint32_t iova,
                             const struct bm_smmu_geometry *g,struct bm_dma_candidate *out){
 if(!owned||!out||!g||!g->groups||!g->banks||g->ias<32||g->oas!=40||
    ((uintptr_t)owned&4095)||bytes!=4*4096||bytes>UINTPTR_MAX-(uintptr_t)owned||
    sizeof *out>UINTPTR_MAX-(uintptr_t)out||
    ((uintptr_t)out<(uintptr_t)owned+bytes&&(uintptr_t)owned<(uintptr_t)out+sizeof *out))return 0;
 struct bm_dma_candidate p={.root_pa=pa,.data_pa=pa+BM_DMA_TABLE_BYTES,.bus=(UINT64_C(1)<<32)|iova,
                            .iova=iova,.prepared=1};
 if(!candidate_fields(&p))return 0;
 uint64_t *v=owned;
 for(unsigned l=0;l<3;l++)for(unsigned j=0;j<512;j++)v[l*512+j]=entry(&p,l,j);
 for(unsigned j=1536;j<2048;j++)v[j]=0;
 if(!bm_dma_candidate_valid(owned,bytes,&p))return 0;
 *out=p;return 1;
}
