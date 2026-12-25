#include "platform_observe.h"
#include "rpmh.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t sm[1024],gi[1024];
static unsigned calls,drift,match,valid,gic,seen;
static int rd(void *ctx,uint64_t a,uint32_t *v){
 (void)ctx;assert(!(a&3));
 if(a>=BM_APPS_SMMU&&a<BM_APPS_SMMU+4096){
  unsigned o=(a-BM_APPS_SMMU)/4;*v=sm[o];if(++calls==9&&drift)*v^=1;return 1;
 }
 assert(a>=BM_GICD&&a<BM_GICD+4096);*v=gi[(a-BM_GICD)/4];return 1;
}
static int field(void *ctx,const char *n,uint64_t v){
 (void)ctx;
 if(!strcmp(n,"SMMU_TARGET_OVERLAPS"))match=(unsigned)v;
 if(!strcmp(n,"SMMU_VALID_STREAMS"))valid=(unsigned)v;
 if(!strcmp(n,"GICD_INTID_PRESENT")){if(v)seen++;}
 if(!strcmp(n,"GICD_ENABLE_BIT"))gic+=(unsigned)v;
 return 1;
}
static void init(int ex){
 memset(sm,0,sizeof sm);calls=drift=match=valid=0;
 sm[0x20/4]=(1u<<27)|(1u<<30)|(12u<<9)|2u|(ex?1u<<8:0);
 sm[0x24/4]=16;sm[0x28/4]=1u<<12;sm[0]=ex?8:0;
 sm[0x800/4]=0x0c01u|(0x20u<<16)|(ex?0:1u<<31);
 sm[0xc00/4]=1u|(ex?1u<<10:0);
 sm[0x804/4]=0x0c04u|(ex?0:1u<<31);
 sm[0xc04/4]=2u|(ex?1u<<10:0);
}
int main(void){
 init(0);assert(bm_observe_smmu(0,rd,field)&&match==1&&valid==2);
 init(1);sm[0x804/4]=0x0c21u;assert(bm_observe_smmu(0,rd,field)&&match==2&&valid==2);
 init(0);drift=1;assert(!bm_observe_smmu(0,rd,field));
 init(0);sm[0x20/4]=0;assert(!bm_observe_smmu(0,rd,field));
 puts("PASS normal/extended stream matching, overlap counts, drift and unsupported refusal");
 gi[1]=31;gi[(0x100+4*(261/32))/4]=1u<<(261%32);
 assert(bm_observe_gicd(0,rd,field)&&seen==2&&gic==1);
 puts("PASS bounded GICD INTID observations");
 unsigned char m[40]={0};m[8]=0;m[9]=0;m[10]=0;m[11]=0x15;m[24]=1;
 assert(bm_device_nomap_read(m,40,40,1,BM_APPS_SMMU,4096));
 m[0]=7;assert(!bm_device_nomap_read(m,40,40,1,BM_APPS_SMMU,4096));
 assert(!bm_device_nomap_read(m,40,40,1,BM_APPS_SMMU,8192));
 puts("PASS exact new MMIO allowlist denies ordinary RAM and wider span");
}
