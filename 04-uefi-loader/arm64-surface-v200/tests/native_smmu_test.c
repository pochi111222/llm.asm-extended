#include "native_smmu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t reg[0x100000/4];
static int fail;
static int read(void *c,uint64_t a,uint32_t *v){
 (void)c;if(a<BM_NATIVE_SMMU_BASE||a>=BM_NATIVE_SMMU_BASE+0x100000||a&3||fail)return 0;
 *v=reg[(a-BM_NATIVE_SMMU_BASE)/4];return 1;
}
static void init(void){
 memset(reg,0,sizeof reg);reg[0]=0x2b0406;reg[0x20/4]=0x4c017e75;reg[0x24/4]=0x6000004a;reg[0x28/4]=0x5222;
 reg[0x800/4]=0x80000099;reg[0xc00/4]=0;reg[0x80000/4]=1;
 reg[(0x80000+0x24)/4]=1<<16;
}
int main(void){
 struct bm_native_plan p={0},q={0};struct bm_native_diag d={0};init();
 assert(bm_native_select(0,read,&p));assert(p.grant.slot==1&&p.grant.bank==1&&p.grant.asid==2&&p.cb==0x15081000);
 assert(bm_native_select(0,read,&q)&&bm_native_same(&p,&q));
 assert(bm_native_access(&p,0x15000804,4,1)&&bm_native_access(&p,0x15081020,8,1));
 assert(!bm_native_access(&p,0x15000800,4,1)&&!bm_native_access(&p,0x15080000,4,1)&&!bm_native_access(&p,0x15000000,4,1));
 assert(!bm_native_access(&p,0x17520000,4,1)&&bm_native_access(&p,0x17520d00,4,1));
 assert(bm_native_access(&p,0x00408008,4,1)&&bm_native_access(&p,0x00408014,4,1));
 assert(!bm_native_access(&p,0x00408010,4,1)&&!bm_native_access(&p,0x00408008,8,1));
 reg[0x804/4]=0x80200c01;assert(!bm_native_select(0,read,&q));init();
 reg[(0x81000+0x58)/4]=1;assert(bm_native_select(0,read,&q)&&q.grant.bank==2&&!bm_native_same(&p,&q));
 fail=1;assert(!bm_native_select_report(0,read,&q,&d)&&d.reason==BM_NS_READ&&d.address==BM_NATIVE_SMMU_BASE+0x20);fail=0;
 init();reg[0x20/4]++;assert(!bm_native_select_report(0,read,&q,&d)&&d.reason==BM_NS_ID);
 init();reg[0]^=2;reg[0x81000/4]=0x1200;reg[0x81024/4]=2u<<16;
 assert(bm_native_select_report(0,read,&q,&d)&&q.initial_sctlr==0x1200&&q.grant.bank==1&&q.grant.asid==2&&d.active_banks==1);
 reg[0]^=4;struct bm_native_plan v={0};assert(bm_native_select(0,read,&v)&&bm_native_same(&q,&v));
 reg[0]|=1;assert(!bm_native_select_report(0,read,&q,&d)&&d.reason==BM_NS_CR);
 init();reg[0]|=8;assert(!bm_native_select_report(0,read,&q,&d)&&d.reason==BM_NS_CR);
 init();reg[0x804/4]=0x80200c01;assert(!bm_native_select_report(0,read,&q,&d)&&d.reason==BM_NS_TARGET&&d.index==1);
 init();for(unsigned j=1;j<74;j++)reg[(0x80000+4096*j)/4]=1;
 assert(!bm_native_select_report(0,read,&q,&d)&&d.reason==BM_NS_BANK);
 init();reg[0]=0x2b0406;assert(bm_native_select(0,read,&p));
 reg[0]=0x2a0406;assert(bm_native_select_report(0,read,&q,&d)&&d.reason==BM_NS_OK&&bm_native_same(&p,&q));
 for(unsigned j=0;j<16;j++){
  reg[0]=(0x2b0406&~BM_NATIVE_CR_INACTIVE_MEMATTR)|(j<<16);
  assert(bm_native_select(0,read,&q)&&bm_native_same(&p,&q));
  reg[0]|=BM_NATIVE_CR_MTCFG;
  assert(!bm_native_select_report(0,read,&q,&d)&&d.reason==BM_NS_CR);
 }
 init();reg[0]^=1u<<10;assert(!bm_native_select_report(0,read,&q,&d)&&d.reason==BM_NS_CR);
 init();reg[(0x81000+0x58)/4]=0x400;assert(bm_native_select(0,read,&q)&&q.grant.bank==1);
 for(unsigned bit=0;bit<32;bit++)if(bit!=9&&bit!=10){
  reg[(0x81000+0x58)/4]=0x400|(1u<<bit);
  assert(bm_native_select(0,read,&q)&&q.grant.bank==2);
 }
 assert(!bm_native_access(&q,q.cb+0x58,4,1)); /* Never clear prior faults. */
 puts("PASS native selector accepts Format-only FSR; excludes every other bit, no FSR writes");
 puts("PASS both physical CR0 values; inactive MemAttr variants accepted only with MTCFG=0; effective control drift denied");
 puts("PASS disabled nonzero SCTLR, stale inactive ASID, CR fault-report variation; reject CLIENTPD/EXID and active banks; explicit reason codes");
 puts("PASS scoped native allocator: preserve foreign stream/bank/ASID, reject target overlap, stale plan, fault and unknown geometry");
}
