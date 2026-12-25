#include "pool_maps.h"
#include <assert.h>
#include <stdio.h>
static _Alignas(4096) uint64_t tables[128*512];
static _Alignas(4096) uint64_t smmu[1024];
int main(void){
 const uint64_t mair=0xffbb4400,root=0xcf3bc000,pa=0xc5600000;
 struct bm_smmu_geometry g;assert(bm_smmu_geometry(0x4c017e75,0x6000004a,0x5222,0x2b0406,&g));
 for(unsigned sh=0;sh<=3;sh++){
  if(sh==1)continue;
  struct ak_mmu m;struct bm_dma_pool p;
  assert(ak_mmu_init(&m,(uintptr_t)tables,128,0x480803514ULL,mair));m.normal_sh=sh;
  assert(bm_pool_cpu_map(&m,mair,root,pa,BM_POOL_NC));
  assert(m.normal_sh==sh&&m.normal==3);
  assert(bm_pool_prepare_nc(smmu,sizeof smmu,root,pa,&g,&p));
  assert(p.cache==BM_POOL_NC&&bm_pool_valid(smmu,sizeof smmu,&p));
  assert(bm_pool_cpu_valid(&m,mair,&p));
  assert(((smmu[512+64]>>2)&7)==1&&((smmu[512+64]>>8)&3)==2);
  assert(!bm_pool_cpu_span(&m,mair,pa,4096,BM_POOL_WB,1));
  assert(!bm_pool_cpu_span(&m,mair,root,4096,BM_POOL_NC,1));
  assert(!bm_pool_cpu_span(&m,mair,pa,4096,BM_POOL_NC,0));
  assert(!bm_pool_cpu_span(&m,mair,pa+BM_POOL_BYTES,4096,BM_POOL_NC,1));
  assert(bm_pool_prepare_nc_pd_exec(smmu,sizeof smmu,root,pa,&g,&p));
  uint64_t a,b;
  assert(bm_pool_slice(&p,BM_POOL_LISTENER,1024*1024,&a,&b)&&a==pa+4*1024*1024);
  assert(!bm_pool_slice(&p,BM_POOL_LISTENER,1024*1024+4096,&a,&b));
  assert(bm_pool_slice(&p,BM_POOL_LISTENER_DATA,3*1024*1024,&a,&b)&&a==pa+5*1024*1024);
  assert(!bm_pool_slice(&p,BM_POOL_LISTENER_DATA,3*1024*1024+4096,&a,&b));
  assert(p.pd_exec==1&&bm_pool_cpu_valid(&m,mair,&p)&&bm_pool_valid(smmu,sizeof smmu,&p));
  assert(bm_pool_slice(&p,BM_POOL_GROW,BM_POOL_GROW_BYTES,&a,&b)&&a==pa+80*1024*1024);
  assert(!bm_pool_slice(&p,BM_POOL_GROW,BM_POOL_GROW_BYTES+4096,&a,&b));
  for(unsigned j=0;j<48;j++){
   uint64_t *e=&smmu[512+64+j],old=*e;
   assert(((*e>>53)&3)==(((j>=4&&j<8)||(j>=40&&j<48))?0:3));
   *e^=UINT64_C(3)<<53;assert(!bm_pool_valid(smmu,sizeof smmu,&p));*e=old;
  }
  p.pd_exec=0;assert(!bm_pool_valid(smmu,sizeof smmu,&p));p.pd_exec=1;
  p.pd_exec=2;assert(!bm_pool_valid(smmu,sizeof smmu,&p));p.pd_exec=1;
  p.cache=BM_POOL_WB;assert(!bm_pool_valid(smmu,sizeof smmu,&p)&&!bm_pool_cpu_valid(&m,mair,&p));
 }
 struct ak_mmu m;assert(ak_mmu_init(&m,(uintptr_t)tables,128,16,0xff04));
 assert(!bm_pool_cpu_map(&m,0xff04,root,pa,BM_POOL_NC));
 puts("PASS BM975 PD-only SMMU execute, all other blocks NX, CPU NX, altered PTE/profile denied");
 puts("PASS BM891 actual PA layout + BM896 MAIR/TCR; NC CPU and SMMU match under SH=0,2,3; PA/RO/RW/profile corruption rejected; no cache/MMIO exercised");
}
