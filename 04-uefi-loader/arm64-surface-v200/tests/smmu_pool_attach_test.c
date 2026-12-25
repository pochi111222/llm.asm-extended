#include "smmu_attach.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define BASE 0x15000000ULL
static uint32_t r[0x100000/4];
static _Alignas(4096) unsigned char table[16384];
static unsigned grant,writes,limit,tcr2_extra,sctlr_drop,fsr_after_sctlr,fsr_after_route,fsr_after_publish,fsr_read_fail;
static struct bm_smmu_grant want;static uint64_t time;
static int rd(void *c,uint64_t a,uint32_t *v){(void)c;if(a<BASE||a>=BASE+sizeof r||(a&3))return 0;if(fsr_read_fail&&a==BASE+0x80000+want.bank*4096+0x58)return 0;*v=r[(a-BASE)/4];return 1;}
static int wr(void *c,uint64_t a,uint32_t v){(void)c;if(!grant||++writes==limit)return 0;assert(a>=BASE&&a<BASE+sizeof r);if(a==BASE+0x80000+want.bank*4096+0x10)v|=tcr2_extra;
 uint64_t cb=BASE+0x80000+want.bank*4096;
 assert(a!=cb+0x58); /* No writes to FSR (W1C), including error cases. */
 if(a==cb){v&=~sctlr_drop;r[(cb-BASE+0x58)/4]=fsr_after_sctlr;}
 if(a==BASE+0xc00+want.slot*4&&v==(want.bank|(2u<<24))&&fsr_after_route)r[(cb-BASE+0x58)/4]=fsr_after_route;
 if(a==BASE+0x800+want.slot*4&&(v>>31)&&fsr_after_publish)r[(cb-BASE+0x58)/4]=fsr_after_publish;
 r[(a-BASE)/4]=v;return 1;}
static int wr64(void *c,uint64_t a,uint64_t v){return wr(c,a,(uint32_t)v)&&wr(c,a+4,(uint32_t)(v>>32));}
static int live(void *c,const struct bm_smmu_grant *g){(void)c;return grant&&g->slot==want.slot&&g->bank==want.bank&&g->asid==want.asid;}
static int syncio(void *c){(void)c;return 1;}
static uint64_t now(void *c){(void)c;return ++time;}
static void reset(void){memset(r,0,sizeof r);r[0]=0x2b0406;r[8]=0x4c017e75;r[9]=0x6000004a;r[10]=0x5222;grant=1;want=(struct bm_smmu_grant){10,20,9};writes=limit=tcr2_extra=sctlr_drop=fsr_after_sctlr=fsr_after_route=fsr_after_publish=fsr_read_fail=0;time=0;}
int main(void){
 struct bm_smmu_geometry geo;struct bm_dma_candidate p;
 struct bm_smmu_io io={{0,rd,wr,now,20},wr64,live,syncio};
 struct bm_smmu_grant g={10,20,9};struct bm_smmu_attach s={0};
 reset();assert(bm_smmu_geometry(r[8],r[9],r[10],r[0],&geo));
 assert(bm_dma_candidate_prepare(table,sizeof table,0x50000000,BM_DMA_IOVA,&geo,&p));
 grant=0;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_DENIED&&!writes);
 grant=1;r[0x800/4]=0x80200c01;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_DENIED&&!writes);
 reset();r[0x800/4]=0x80000001;r[0xc00/4]=20;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_DENIED&&!writes);
 reset();assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_OK&&s.installed&&s.attempted&&writes);
 assert(r[(0x800+40)/4]==0x80200c01&&r[(0xc00+40)/4]==(20u|(2u<<24))&&r[0]==0x2b0406);
 assert(r[(0x80000+20*4096+0x20)/4]==0x50000000);
 unsigned n=writes;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_DENIED&&writes==n);
 reset();s=(struct bm_smmu_attach){0};limit=4;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_IO&&s.failed);
 n=writes;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_QUARANTINED&&writes==n);
 puts("PASS granted MMU-500 context install, stream-last; deny missing grant/overlap/bank use; failed write quarantined (register fixture only)");
 reset();s=(struct bm_smmu_attach){0};r[(0x80000+20*4096+0x7f4)/4]=1;
 assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_TIMEOUT&&s.failed&&!s.installed&&!(r[(0x800+40)/4]&0x80000000));
 puts("PASS TLB timeout prevents stream publication");

 reset();s=(struct bm_smmu_attach){0};struct bm_dma_pool pool;
 assert(bm_pool_prepare(table,BM_POOL_TABLES,0x50000000,0x60000000,&geo,&pool));
 grant=0;assert(bm_smmu_attach_pool(&s,&io,&g,&pool,table)==BM_DENIED&&!writes);
 grant=1;assert(bm_smmu_attach_pool(&s,&io,&g,&pool,table)==BM_OK&&s.installed);
 puts("PASS pool reaches reused SMMU backend given explicit mock grant; physical not run");
 reset();s=(struct bm_smmu_attach){0};r[(0x80000+20*4096)/4]=0x1200;
 assert(bm_smmu_attach_pool(&s,&io,&g,&pool,table)==BM_DENIED&&!writes);
 assert(bm_smmu_attach_pool_native(&s,&io,&g,&pool,table,0x1000)==BM_DENIED&&!writes);
 assert(bm_smmu_attach_pool_native(&s,&io,&g,&pool,table,0x1201)==BM_DENIED&&!writes);
 assert(bm_smmu_attach_pool_native(&s,&io,&g,&pool,table,0x1200)==BM_OK&&s.installed);
 puts("PASS native exact disabled SCTLR revalidation; reject drift and enabled bank, normal path unchanged");
 reset();s=(struct bm_smmu_attach){0};r[(0x80000+20*4096)/4]=0x0df7e31e;
 assert(bm_pool_prepare_nc(table,BM_POOL_TABLES,0xcf3bc000,0xc5600000,&geo,&pool));
 assert(bm_smmu_attach_pool_native(&s,&io,&g,&pool,table,0x0df7e31e)==BM_OK&&s.installed);
 assert(r[(0x80000+20*4096+0x30)/4]==((1u<<23)|(2u<<12)|32u));
 assert(r[(0x80000+20*4096+0x38)/4]==0x44ff);
 puts("PASS BM891 observed disabled SCTLR with NC SMMU walk and payload MAIR profile");
 reset();s=(struct bm_smmu_attach){0};r[0]=0x2a0406;r[(0x80000+20*4096)/4]=0x0df7e31e;
 assert(bm_smmu_attach_pool_native(&s,&io,&g,&pool,table,0x0df7e31e)==BM_OK&&s.installed&&r[0]==0x2a0406);
 reset();s=(struct bm_smmu_attach){0};r[0]=0x3a0406;r[(0x80000+20*4096)/4]=0x0df7e31e;
 assert(bm_smmu_attach_pool_native(&s,&io,&g,&pool,table,0x0df7e31e)==BM_DENIED&&!writes);
 puts("PASS BM896 CR0/NC attach fixture; active override rejected before writes");
 /* Match BM914 readback at selected bank with a synthetic backend.
  * Use observed disabled SCTLR and NC table attributes. */
 reset();s=(struct bm_smmu_attach){0};tcr2_extra=0x60;
 r[(0x80000+20*4096)/4]=0x0df7c31e;
 assert(bm_smmu_attach_pool_native(&s,&io,&g,&pool,table,0x0df7c31e)==BM_OK&&s.installed&&s.phase==8&&s.tcr2_actual==0x38062);
 reset();s=(struct bm_smmu_attach){0};tcr2_extra=0x60;sctlr_drop=1u<<12;
 assert(bm_smmu_attach_pool_native(&s,&io,&g,&pool,table,0)==BM_OK&&s.installed&&s.sctlr_actual==0x27);
 for(unsigned bit=0;bit<32;bit++){
  reset();s=(struct bm_smmu_attach){0};
  /* Exercise every one-bit deviation, including individual TBI bits. */
  uint32_t v=BM_SMMU_TCR2^(1u<<bit);
  assert(!bm_smmu_tcr2_ok(v,1));
 }
 reset();s=(struct bm_smmu_attach){0};tcr2_extra=0x10;
 assert(bm_smmu_attach_pool_native(&s,&io,&g,&pool,table,0)==BM_IO&&s.failed&&s.phase==2&&!(r[(0x800+40)/4]&0x80000000));
 reset();s=(struct bm_smmu_attach){0};sctlr_drop=1u;
 assert(bm_smmu_attach_pool_native(&s,&io,&g,&pool,table,0)==BM_IO&&s.failed&&s.phase==5&&!(r[(0x800+40)/4]&0x80000000));
 reset();s=(struct bm_smmu_attach){0};tcr2_extra=0x60;
 assert(bm_smmu_attach_pool(&s,&io,&g,&pool,table)==BM_IO&&s.failed&&!s.installed);
 reset();s=(struct bm_smmu_attach){0};want=(struct bm_smmu_grant){8,4,1};tcr2_extra=0x60;
 r[(0x80000+4*4096)/4]=0x0df7c31e;
 assert(bm_pool_prepare_nc(table,BM_POOL_TABLES,0xcf3bb000,0xc5600000,&geo,&pool));
 assert(bm_smmu_attach_pool_native(&s,&io,&want,&pool,table,0x0df7c31e)==BM_OK&&s.installed&&
        r[(0x800+8*4)/4]==0x80200c01&&r[(0xc00+8*4)/4]==(4u|(2u<<24))&&
        r[(0x80000+4*4096+0x20)/4]==0xcf3bb000&&s.tcr2_actual==0x38062);
 puts("PASS BM914 actual slot8/bank4/ASID1 and PA pool fixture");
 /* BM919: disabled bank FSR=0; changes to long-format field on enabling.
  * Real hardware is not present; inject exact observed values. */
 const unsigned cb4=0x84000,smr8=0x820;
 reset();s=(struct bm_smmu_attach){0};want=(struct bm_smmu_grant){8,4,1};
 r[0]=0x2a0406;r[cb4/4]=0x1df7e31e;tcr2_extra=0x60;sctlr_drop=1u<<12;fsr_after_sctlr=0x400;
 assert(bm_smmu_attach_pool_native(&s,&io,&want,&pool,table,0x1df7e31e)==BM_OK&&s.installed&&s.phase==8&&
        s.fsr_read_ok&&s.fsr_actual==0x400&&s.tcr2_actual==0x38062&&s.sctlr_actual==0x27&&r[smr8/4]==0x80200c01);
 puts("PASS BM919 exact register fixture: FSR Format-only survives both final checks, stream published last");
 for(unsigned f=0;f<=0x600;f+=0x200){
  assert(bm_smmu_fsr_ok(f,1));
  if(f)assert(!bm_smmu_fsr_ok(f,0));
  for(unsigned bit=0;bit<32;bit++)if(bit!=9&&bit!=10)assert(!bm_smmu_fsr_ok(f|(1u<<bit),1));
 }
 for(unsigned bit=0;bit<32;bit++)if(bit!=9&&bit!=10){
  reset();s=(struct bm_smmu_attach){0};want=(struct bm_smmu_grant){8,4,1};
  fsr_after_sctlr=0x400|(1u<<bit);
  assert(bm_smmu_attach_pool_native(&s,&io,&want,&pool,table,0)==BM_IO&&s.failed&&s.phase==6&&
         s.fsr_read_ok&&s.fsr_actual==fsr_after_sctlr&&!r[smr8/4]);
  n=writes;assert(bm_smmu_attach_pool_native(&s,&io,&want,&pool,table,0)==BM_QUARANTINED&&writes==n);
 }
 reset();s=(struct bm_smmu_attach){0};want=(struct bm_smmu_grant){8,4,1};
 r[(cb4+0x58)/4]=0x402;
 assert(bm_smmu_attach_pool_native(&s,&io,&want,&pool,table,0)==BM_DENIED&&!writes);
 reset();s=(struct bm_smmu_attach){0};want=(struct bm_smmu_grant){8,4,1};
 r[(cb4+0x58)/4]=0x400;fsr_after_sctlr=0x400;
 assert(bm_smmu_attach_pool_native(&s,&io,&want,&pool,table,0)==BM_OK&&s.fsr_actual==0x400);
 reset();s=(struct bm_smmu_attach){0};want=(struct bm_smmu_grant){8,4,1};fsr_after_route=0x402;
 assert(bm_smmu_attach_pool_native(&s,&io,&want,&pool,table,0)==BM_IO&&s.phase==7&&s.failed&&!r[smr8/4]);
 reset();s=(struct bm_smmu_attach){0};want=(struct bm_smmu_grant){8,4,1};fsr_after_publish=0x402;
 assert(bm_smmu_attach_pool_native(&s,&io,&want,&pool,table,0)==BM_IO&&s.phase==7&&s.failed&&!s.installed&&s.fsr_actual==0x402);
 reset();s=(struct bm_smmu_attach){0};want=(struct bm_smmu_grant){8,4,1};fsr_read_fail=1;
 assert(bm_smmu_attach_pool_native(&s,&io,&want,&pool,table,0)==BM_DENIED&&!writes&&!s.fsr_read_ok);
 reset();s=(struct bm_smmu_attach){0};fsr_after_sctlr=0x400;
 assert(bm_smmu_attach_pool(&s,&io,&g,&pool,table)==BM_IO&&s.failed&&s.phase==7&&!s.installed);
 puts("PASS format mask only, all 30 other bits rejected, no W1C, FSR read fault, late pre-publish fault, post-publish quarantine, strict non-native");
 puts("PASS BM914 TCR2 fixed bits and optional ASIDPNE hint; all single-bit TCR2 drift and lost M rejected before stream publication");
}
