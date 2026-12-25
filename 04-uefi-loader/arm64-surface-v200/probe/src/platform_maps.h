#ifndef BM_PLATFORM_MAPS_H
#define BM_PLATFORM_MAPS_H
#include "handoff.h"
#include "rpmh.h"
#include "smem.h"
#include "smem_setup.h"
/* Page table availability alone is NOT hardware ownership. No MMIO here. */
enum { BM_MAP_RSC=1, BM_MAP_QMP=2, BM_MAP_IPCC=4, BM_MAP_LOCK=8,
 BM_MAP_SMMU_GLOBAL=16, BM_MAP_SMMU_BANK=32, BM_MAP_SMEM=64,
 BM_MAP_IMAGE=128, BM_MAP_DTB=256 };
static inline int bm_map_rw(const struct ak_mmu *m,uint64_t a,uint64_t n,
 uint64_t mair,int device){
 if(!m||!n||((a|n)&4095)||a>=m->limit||n>m->limit-a)return 0;
 for(uint64_t v=a;v<a+n;v+=4096){
  uint64_t p=ak_lookup(m,v),mask=(p&3)==1?UINT64_C(0x0000ffffffe00000):AK_ADDR_MASK;
  unsigned attr=(mair>>(8*((p>>2)&7)))&255;
  if(!(p&1)||(p&mask)!=(v&mask)||!(p&(1ULL<<10))||
    (p&((1ULL<<6)|(1ULL<<7)))||!(p&(1ULL<<53))||!(p&(1ULL<<54))||
    (device?(attr!=0&&attr!=4&&attr!=8&&attr!=12):attr!=0x44))return 0;
 }
 return 1;
}
static inline uint32_t bm_hw_map_missing(const struct handoff *h,uint64_t mair,uint64_t cb){
 if(!h)return 511;
 const struct ak_mmu *m=&h->mmu;uint32_t r=0;
 if(!bm_map_rw(m,RSC_BASE,RSC_SPAN,mair,1))r|=BM_MAP_RSC;
 if(!bm_map_rw(m,QMP_BASE,QMP_SPAN,mair,1))r|=BM_MAP_QMP;
 if(!bm_map_rw(m,0x00408000,4096,mair,1))r|=BM_MAP_IPCC;
 if(!bm_map_rw(m,BM_SMEM_LOCK,4096,mair,1))r|=BM_MAP_LOCK;
 if(!bm_map_rw(m,0x15000000,8192,mair,1))r|=BM_MAP_SMMU_GLOBAL;
 if(cb<0x15002000||cb>=0x15100000||!bm_map_rw(m,cb,4096,mair,1))r|=BM_MAP_SMMU_BANK;
 if(!bm_map_rw(m,BM_SMEM_BASE,BM_SMEM_SIZE,mair,0))r|=BM_MAP_SMEM;
 if(!bm_map_rw(m,BM_FW_CDSP_DEST,h->firmware.cdsp.span,mair,0))r|=BM_MAP_IMAGE;
 if(!bm_map_rw(m,BM_FW_DTB_DEST,h->firmware.dtb.span,mair,0))r|=BM_MAP_DTB;
 return r;
}
#endif
