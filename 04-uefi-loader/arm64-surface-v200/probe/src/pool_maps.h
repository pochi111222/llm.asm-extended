#ifndef BM_POOL_MAPS_H
#define BM_POOL_MAPS_H
#include "mmu.h"
#include "dma_pool.h"
/* In native mode both CPU mappings and the SMMU payload/walk use Normal
 * NC/Outer Shareable. Only these private, disjoint EFI allocations change
 * memory type at root handoff. Legacy WB profile retains existing behavior. */
static inline int bm_pool_cpu_map(struct ak_mmu *m,uint64_t mair,uint64_t table,uint64_t data,unsigned cache){
 if(!m||cache>BM_POOL_NC)return 0;
 unsigned a=m->normal,h=m->normal_sh,idx=8;
 unsigned attr=cache==BM_POOL_NC?0x44:0xff;
 for(unsigned j=0;j<8;j++)if(((mair>>(8*j))&255)==attr){idx=j;break;}
 if(idx==8)return 0;
 m->normal=idx;m->normal_sh=cache==BM_POOL_NC?2:h;
 int ok=ak_map(m,table,BM_POOL_TABLES,AK_READ)&&ak_map(m,data,BM_POOL_BYTES,AK_READ|AK_WRITE);
 m->normal=a;m->normal_sh=h;return ok;
}
static inline int bm_pool_cpu_span(const struct ak_mmu *m,uint64_t mair,uint64_t a,uint64_t n,unsigned cache,int wr){
 if(!m||cache>BM_POOL_NC||!n||((a|n)&4095)||a>=m->limit||n>m->limit-a)return 0;
 unsigned attr=cache==BM_POOL_NC?0x44:0xff,sh=cache==BM_POOL_NC?2:3;
 for(uint64_t v=a;v<a+n;v+=4096){
  uint64_t e=ak_lookup(m,v),mask=(e&3)==1?UINT64_C(0x0000ffffffe00000):AK_ADDR_MASK;
  if(!(e&1)||(e&mask)!=(v&mask)||!(e&(1ULL<<10))||(e&(1ULL<<6))||
     !(e&(1ULL<<53))||!(e&(1ULL<<54))||!!(e&(1ULL<<7))==wr||
     ((mair>>(8*((e>>2)&7)))&255)!=attr||((e>>8)&3)!=sh)return 0;
 }
 return 1;
}
static inline int bm_pool_cpu_valid(const struct ak_mmu *m,uint64_t mair,const struct bm_dma_pool *p){
 return p&&p->prepared==1&&p->bytes==BM_POOL_BYTES&&
  bm_pool_cpu_span(m,mair,p->root_pa,BM_POOL_TABLES,p->cache,0)&&
  bm_pool_cpu_span(m,mair,p->data_pa,p->bytes,p->cache,1);
}
#endif
