#include "smmu_attach.h"
#include "smmu_cr_policy.h"
#define SMMU UINT64_C(0x15000000)
#define SID 0xc01u
#define MASK 0x20u
#define VALID (1u<<31)
#define TCR ((1u<<23)|(3u<<12)|(1u<<10)|(1u<<8)|32u)
static int rd(const struct bm_smmu_io *i,uint64_t a,uint32_t *v){return i->regs.rd(i->regs.ctx,a,v);}
static int live(const struct bm_smmu_io *i,const struct bm_smmu_grant *g){return i->live(i->regs.ctx,g);}
static int w(const struct bm_smmu_io *i,const struct bm_smmu_grant *g,uint64_t a,uint32_t v){
 return live(i,g)&&i->regs.wr(i->regs.ctx,a,v)&&i->sync(i->regs.ctx);
}
static int same(const struct bm_smmu_io *i,uint64_t a,uint32_t v){uint32_t q;return rd(i,a,&q)&&q==v;}
static int fsr_ok(struct bm_smmu_attach *s,const struct bm_smmu_io *i,uint64_t cb,int native){
 uint32_t v=0;
 s->fsr_read_ok=0;
 if(!rd(i,cb+0x58,&v))return 0;
 s->fsr_actual=v;s->fsr_read_ok=1;
 return bm_smmu_fsr_ok(v,native);
}
static int set(const struct bm_smmu_io *i,const struct bm_smmu_grant *g,uint64_t a,uint32_t v){return w(i,g,a,v)&&same(i,a,v);}
static int set64(const struct bm_smmu_io *i,const struct bm_smmu_grant *g,uint64_t a,uint64_t v){
 return live(i,g)&&i->wr64(i->regs.ctx,a,v)&&i->sync(i->regs.ctx)&&same(i,a,(uint32_t)v)&&same(i,a+4,(uint32_t)(v>>32));
}
static int attach_root(struct bm_smmu_attach *s,const struct bm_smmu_io *i,
 const struct bm_smmu_grant *g,uint64_t root,uint32_t initial_sctlr,unsigned cache,int native){
 if(!s||!i||!g||!root||!i->regs.rd||!i->regs.wr||!i->regs.now||!i->regs.budget||!i->wr64||!i->live||!i->sync)return BM_DENIED;
 if(s->failed)return BM_QUARANTINED;
 if((initial_sctlr&1u)||s->attempted||!live(i,g)||!g->asid||g->asid>255)return BM_DENIED;
 uint32_t id0,id1,id2,cr;
 if(!rd(i,SMMU+0x20,&id0)||!rd(i,SMMU+0x24,&id1)||!rd(i,SMMU+0x28,&id2)||!rd(i,SMMU,&cr))return BM_IO;
 struct bm_smmu_geometry geo;
 if(!bm_smmu_geometry(id0,id1,id2,cr,&geo)||geo.reg_shift!=12||(cr&1)||
    (native&&!bm_cr_native_ok(cr))||g->slot>=geo.groups||g->bank>=geo.banks||g->bank<((id1>>16)&255u))return BM_DENIED;
 uint64_t cb=SMMU+geo.cb_offset+4096ull*g->bank;
 uint64_t smr=SMMU+0x800+4ull*g->slot,s2cr=SMMU+0xc00+4ull*g->slot;
 /* Compare every live stream against the exact target and granted bank.
  * No global reset, invalidation or foreign mapping change. */
 for(unsigned pass=0;pass<2;pass++){
  for(unsigned n=0;n<geo.groups;n++){
   uint32_t m,c;
   if(!rd(i,SMMU+0x800+4ull*n,&m)||!rd(i,SMMU+0xc00+4ull*n,&c))return BM_IO;
   if(n==g->slot&&(m&VALID))return BM_DENIED;
   if(m&VALID){
    if(!(((m&0x7fffu)^SID)&~(((m>>16)&0x7fffu)|MASK)))return BM_DENIED;
    if(!(c&(3u<<16))&&(c&255u)==g->bank)return BM_DENIED;
   }
  }
  uint32_t nowcr;if(!rd(i,SMMU,&nowcr)||(native?!bm_cr_native_same(cr,nowcr):nowcr!=cr)||!same(i,cb,initial_sctlr)||!fsr_ok(s,i,cb,native)||!live(i,g))return BM_DENIED;
 }
 s->attempted=1;s->grant=*g;
 /* Owner guarantees stream idle and unique ASID, context secure configuration
  * done, private tables cleaned. Install mapping after bank/TLB configuration.
  * On any error keep allocation pinned; no guessed rollback. */
 uint32_t tcr=cache==BM_POOL_NC?((1u<<23)|(2u<<12)|32u):TCR;
 uint32_t mair=cache==BM_POOL_NC?0x44ff:0xff;
 uint64_t ttbr=root|((uint64_t)g->asid<<48);
 s->phase=1;
 if(!set(i,g,s2cr,2u<<16)||!set(i,g,SMMU+0x1000+4ull*g->bank,BM_SMMU_CBAR)||
    !set(i,g,SMMU+0x1800+4ull*g->bank,1)||
    !set64(i,g,cb+0x20,ttbr)||!set64(i,g,cb+0x28,0))goto failed;
 s->phase=2;
 if(!w(i,g,cb+0x10,BM_SMMU_TCR2)||!rd(i,cb+0x10,&s->tcr2_actual)||
    !bm_smmu_tcr2_ok(s->tcr2_actual,native))goto failed;
 s->phase=3;
 if(!set(i,g,cb+0x30,tcr)||!set(i,g,cb+0x38,mair)||!set(i,g,cb+0x3c,0)||
    !w(i,g,cb+0x610,g->asid)||!w(i,g,cb+0x7f0,0))goto failed;
 s->phase=4;
 uint64_t start=i->regs.now(i->regs.ctx);unsigned n;
 for(n=0;n<200000;n++){
  uint32_t v;if(!live(i,g)||!rd(i,cb+0x7f4,&v))goto failed;
  if(!(v&1))break;
  uint64_t now=i->regs.now(i->regs.ctx);if(now<start||now-start>=i->regs.budget)break;
 }
 if(n==200000||!same(i,cb+0x7f4,0)){s->failed=1;return BM_TIMEOUT;}
 s->phase=5;
 if(!w(i,g,cb,BM_SMMU_SCTLR)||!rd(i,cb,&s->sctlr_actual)||
    !bm_smmu_sctlr_ok(s->sctlr_actual,native))goto failed;
 s->phase=6;
 /* Revalidate critical bank configuration before a stream can use it.
  * Optional readback values are now fixed per installation. */
 if(native&&(!same(i,SMMU+0x1000+4ull*g->bank,BM_SMMU_CBAR)||
    !same(i,SMMU+0x1800+4ull*g->bank,1)||!same(i,cb+0x20,(uint32_t)ttbr)||
    !same(i,cb+0x24,(uint32_t)(ttbr>>32))||!same(i,cb+0x28,0)||!same(i,cb+0x2c,0)||
    !same(i,cb+0x10,s->tcr2_actual)||!same(i,cb+0x30,tcr)||
    !same(i,cb+0x38,mair)||!same(i,cb+0x3c,0)||!same(i,cb,s->sctlr_actual)||
    !fsr_ok(s,i,cb,native)))goto failed;
 s->phase=7;
 if(!set(i,g,s2cr,g->bank|(2u<<24))||
    (native&&!fsr_ok(s,i,cb,1))||!set(i,g,smr,VALID|(MASK<<16)|SID)||!fsr_ok(s,i,cb,native))goto failed;
 s->phase=8;s->installed=1;return BM_OK;
failed:s->failed=1;return BM_IO;
}

int bm_smmu_attach(struct bm_smmu_attach *s,const struct bm_smmu_io *i,
 const struct bm_smmu_grant *g,const struct bm_dma_candidate *p,const void *tables){
 if(s&&s->failed)return BM_QUARANTINED;
 if(!bm_dma_candidate_valid(tables,4*4096,p))return BM_DENIED;
 return attach_root(s,i,g,p->root_pa,0,BM_POOL_WB,0);
}
int bm_smmu_attach_pool(struct bm_smmu_attach *s,const struct bm_smmu_io *i,
 const struct bm_smmu_grant *g,const struct bm_dma_pool *p,const void *tables){
 if(s&&s->failed)return BM_QUARANTINED;
 if(!bm_pool_valid(tables,BM_POOL_TABLES,p))return BM_DENIED;
 return attach_root(s,i,g,p->root_pa,0,p->cache,0);
}

int bm_smmu_attach_pool_native(struct bm_smmu_attach *s,const struct bm_smmu_io *i,
 const struct bm_smmu_grant *g,const struct bm_dma_pool *p,const void *tables,uint32_t initial_sctlr){
 if(s&&s->failed)return BM_QUARANTINED;
 if(!bm_pool_valid(tables,BM_POOL_TABLES,p))return BM_DENIED;
 return attach_root(s,i,g,p->root_pa,initial_sctlr,p->cache,1);
}
