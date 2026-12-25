#ifndef BM_ARM_KERNEL_MMU_H
#define BM_ARM_KERNEL_MMU_H
#include <stdint.h>
#include "elf.h"
#define AK_ADDR_MASK 0x0000fffffffff000ULL
#define AK_MMU_PAGES 512ULL
enum {AK_READ=1,AK_WRITE=2,AK_EXEC=4,AK_DEVICE=8};
struct ak_mmu {
 uint64_t base,capacity,used,limit;
 unsigned start,normal,device,normal_sh,device_sh;
};
/* 4KiB TTBR0, no LPA2. Existing TCR and MAIR are retained during the
 * root transition; select the actual normal/device attributes from MAIR. */
static inline int ak_mmu_init(struct ak_mmu *m,uint64_t base,uint64_t pages,uint64_t tcr,uint64_t mair){
 unsigned bits=64-(unsigned)(tcr&63);
 if(!m||!base||(base&4095)||base>AK_ADDR_MASK||!pages||pages>(AK_ADDR_MASK-base)/AK_PAGE+1||
    bits<32||bits>48||(tcr&(3ULL<<14))||(tcr&(1ULL<<7))||(tcr&(1ULL<<59)))return 0;
 unsigned norm=8,dev=8;
 for(unsigned i=0;i<8;i++){
  unsigned a=(unsigned)(mair>>(i*8))&255;
  if(a==0xff&&norm==8)norm=i;
  if((a==0||a==4)&&dev==8)dev=i;
 }
 if(norm==8||dev==8)return 0;
 m->base=base;m->capacity=pages;m->used=1;m->limit=1ULL<<bits;
 m->start=bits>39?0:bits>30?1:2;m->normal=norm;m->device=dev;m->normal_sh=3;m->device_sh=3;
 uint64_t *p=(uint64_t *)(uintptr_t)base;
 for(unsigned i=0;i<512;i++)p[i]=0;
 return 1;
}
static inline uint64_t ak_new_table(struct ak_mmu *m){
 if(m->used>=m->capacity)return 0;
 uint64_t a=m->base+m->used++*AK_PAGE;
 uint64_t *p=(uint64_t *)(uintptr_t)a;for(unsigned i=0;i<512;i++)p[i]=0;
 return a;
}
static inline uint64_t ak_leaf(struct ak_mmu *m,uint64_t a,unsigned perm,unsigned level){
 uint64_t attr=(perm&AK_DEVICE)?m->device:m->normal;
 /* EL1 only; AttrIdx, AF, shareable, AP[2:1]=10 for RO; UXN all;
  * PXN unless explicit executable. No writable-executable entries. */
 return a|(level==3?3ULL:1ULL)|(attr<<2)|((uint64_t)((perm&AK_DEVICE)?m->device_sh:m->normal_sh)<<8)|(1ULL<<10)|
     ((perm&AK_WRITE)?0:1ULL<<7)|(1ULL<<54)|((perm&AK_EXEC)?0:1ULL<<53);
}
static inline int ak_map_one(struct ak_mmu *m,uint64_t a,unsigned perm,unsigned level){
 uint64_t table=m->base;
 for(unsigned l=m->start;l<=level;l++){
  uint64_t *p=(uint64_t *)(uintptr_t)table;
  unsigned shift=39-9*l,idx=(unsigned)(a>>shift)&511;
  if(l==level){
   uint64_t v=ak_leaf(m,a,perm,l);
   if(p[idx]&&p[idx]!=v)return 0;
   p[idx]=v;return 1;
  }
  if(!p[idx]){
   uint64_t child=ak_new_table(m);if(!child)return 0;p[idx]=child|3;
  }else if((p[idx]&3)!=3)return 0;
  table=p[idx]&AK_ADDR_MASK;
  if(table<m->base||table>=m->base+m->used*AK_PAGE)return 0;
 }
 return 0;
}
/* Build-only interface; failure invalidates the candidate tree for handoff.
 * No replacement of existing mappings, no active page-table edits. */
static inline int ak_map(struct ak_mmu *m,uint64_t a,uint64_t n,unsigned perm){
 if(!m||!n||(a|n)&(AK_PAGE-1)||a>=m->limit||n>m->limit-a||
    !(perm&AK_READ)||(perm&~15u)||((perm&AK_WRITE)&&(perm&AK_EXEC))||
    ((perm&AK_DEVICE)&&(perm&AK_EXEC)))return 0;
 while(n){
  unsigned l=(m->start<=2&&!(a&0x1fffff)&&n>=0x200000)?2:3;
  uint64_t size=l==2?0x200000:AK_PAGE;
  if(!ak_map_one(m,a,perm,l))return 0;
  a+=size;n-=size;
 }
 return 1;
}
/* Software walker used by hosted checks and kernel selftest. */
static inline uint64_t ak_lookup(const struct ak_mmu *m,uint64_t a){
 if(!m||a>=m->limit)return 0;
 uint64_t root=m->base;
 for(unsigned l=m->start;l<=3;l++){
  const uint64_t *p=(const uint64_t *)(uintptr_t)root;
  uint64_t e=p[(a>>(39-9*l))&511];
  if(!(e&1))return 0;
  if(l==3||((e&3)==1&&l==2))return e;
  if((e&3)!=3)return 0;
  root=e&AK_ADDR_MASK;
  if(root<m->base||root>=m->base+m->used*AK_PAGE)return 0;
 }
 return 0;
}
#endif
