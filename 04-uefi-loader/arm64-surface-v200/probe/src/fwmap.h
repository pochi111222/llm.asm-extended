#ifndef BM_FWMAP_H
#define BM_FWMAP_H
#include "mmu.h"
#include "firmware.h"
static inline int bm_fw_map(struct ak_mmu *m,uint64_t a,uint64_t mair){
 unsigned nc=8;for(unsigned i=0;i<8;i++)if(((mair>>(8*i))&255)==0x44){nc=i;break;}
 if(!m||nc==8||m->normal>7||((mair>>(8*m->normal))&255)!=0xff||
    !a||a>=m->limit||BM_FW_BYTES>m->limit-a)return 0;
 if(!ak_map(m,a,BM_FW_CDSP_META_OFF,AK_READ))return 0;
 unsigned old=m->normal,sh=m->normal_sh;m->normal=nc;m->normal_sh=2;
 int ok=ak_map(m,a+BM_FW_CDSP_META_OFF,2*BM_FW_META_CAP,AK_READ);
 m->normal=old;m->normal_sh=sh;return ok;
}
static inline int bm_fw_map_valid(const struct ak_mmu *m,uint64_t a,uint64_t mair){
 if(!m||!a||(a&4095)||a>=m->limit||BM_FW_BYTES>m->limit-a)return 0;
 for(uint64_t off=0;off<BM_FW_BYTES;off+=4096){
  uint64_t v=a+off,e=ak_lookup(m,v);
  uint64_t mask=(e&3)==1?UINT64_C(0x0000ffffffe00000):AK_ADDR_MASK;
  if(!(e&1)||(e&mask)!=(v&mask)||!(e&(1ull<<10))||(e&(1ull<<6))||
     !(e&(1ull<<7))||!(e&(1ull<<53))||!(e&(1ull<<54))||
     ((mair>>(8*((e>>2)&7)))&255)!=(off<BM_FW_CDSP_META_OFF?0xff:0x44))return 0;
 }
 return 1;
}
#endif
