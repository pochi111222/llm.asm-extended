#include "native_owner.h"
#include "platform_maps.h"
#define REG(x) ({uint64_t v;__asm__ volatile("mrs %0, " #x:"=r"(v));v;})
#define S BM_NATIVE_SMMU_BASE
#if BM_NATIVE_BOOT
static int raw(void *ctx,uint64_t a,uint32_t *v){
 (void)ctx;struct fault f={0};return !bm_read32_guard(v,(const volatile uint32_t *)(uintptr_t)a,&f);
}
static int gate_live(struct bm_native_owner *o){
 return o&&o->active&&o->h&&o->h->native.profile==BM_NATIVE_PROFILE&&o->hw&&!o->hw->dev.failed&&
 REG(CurrentEL)==4&&(REG(ttbr0_el1)&AK_ADDR_MASK)==o->h->mmu.base&&bm_guard_ready();
}
static uint32_t gates(void *p){
 struct bm_native_owner *o=p;
 if(!gate_live(o))return 0;
 /* Admission to operations only. Power votes, secure authentication,
  * and remote ready have not completed when these bits are returned. */
 return BM_G_ALL;
}
static int allowed(void *p,uint64_t a,size_t n,int wr){
 struct bm_native_owner *o=p;return gate_live(o)&&bm_native_access(&o->h->native,a,n,wr);
}
static int same(uint64_t a,uint32_t want){uint32_t v;return raw(0,a,&v)&&v==want;}
static int check(struct bm_native_owner *o,uint64_t a,uint32_t want,uint32_t mask){
 uint32_t v=0;int ok=raw(0,a,&v);
 if(!ok||(v&mask)!=want){
  if(!o->check_failed_mask){o->check_addr=a;o->check_expected=want;o->check_read_ok=ok;o->check_actual=v;}
  return 0;
 }
 return 1;
}
/* On a real context fault take a read-only snapshot before returning false.
 * No FSR acknowledgement, resume, new DMA, or wider mapping on failure.
 * mask bits: 0 FAR, 1 FSYNR0, 2 FSYNR1, 3 owned L2 PTE. */
static int fsr_live(struct bm_native_owner *o,uint64_t cb){
 struct bm_smmu_attach *s=&o->hw->smmu; uint32_t v,lo=0,hi=0;
 s->fsr_read_ok=0;
 if(!raw(0,cb+0x58,&v))return 0;
 s->fsr_actual=v;s->fsr_read_ok=1;
 if(bm_smmu_fsr_ok(v,1))return 1;
 if(!s->fault_diag_mask){
  if(raw(0,cb+0x60,&lo)&&raw(0,cb+0x64,&hi)){
   s->fault_iova=((uint64_t)hi<<32)|lo;s->fault_diag_mask|=1;
   const struct bm_dma_pool *p=&o->h->pool;
   if(s->fault_iova>=p->iova&&s->fault_iova-p->iova<p->bytes&&
      bm_pool_valid((const void *)(uintptr_t)p->root_pa,BM_POOL_TABLES,p)){
    const uint64_t *t=(const uint64_t *)(uintptr_t)p->root_pa;
    s->fault_pte=t[512+((s->fault_iova>>21)&511)];s->fault_diag_mask|=8;
   }
  }
  if(raw(0,cb+0x68,&s->fsynr0))s->fault_diag_mask|=2;
  if(raw(0,cb+0x6c,&s->fsynr1))s->fault_diag_mask|=4;
 }
 return 0;
}
static int live(void *p,const struct bm_smmu_grant *g){
 struct bm_native_owner *o=p;if(!gate_live(o)||!g)return 0;
 const struct bm_native_plan *q=&o->h->native;uint32_t cr;
 if(g->slot!=q->grant.slot||g->bank!=q->grant.bank||g->asid!=q->grant.asid||
    !raw(0,S,&cr)||!bm_native_cr_same(cr,q->cr))return 0;
 uint32_t smr;if(!raw(0,S+0x800+4*g->slot,&smr))return 0;
 if(!o->hw->smmu.installed)
  return !(smr>>31)||smr==(0x80000000u|(0x20u<<16)|0xc01u);
 uint64_t root=o->h->pool.root_pa|((uint64_t)g->asid<<48);
 return smr==(0x80000000u|(0x20u<<16)|0xc01u)&&
  same(S+0xc00+4*g->slot,g->bank|(2u<<24))&&same(q->cb+0x20,(uint32_t)root)&&
  same(q->cb+0x24,(uint32_t)(root>>32))&&same(q->cb+0x28,0)&&same(q->cb+0x2c,0)&&
  same(S+0x1000+4*g->bank,BM_SMMU_CBAR)&&same(S+0x1800+4*g->bank,1)&&
  bm_smmu_sctlr_ok(o->hw->smmu.sctlr_actual,1)&&same(q->cb,o->hw->smmu.sctlr_actual)&&
  bm_smmu_tcr2_ok(o->hw->smmu.tcr2_actual,1)&&same(q->cb+0x10,o->hw->smmu.tcr2_actual)&&
  same(q->cb+0x30,o->h->pool.cache==BM_POOL_NC?((1u<<23)|(2u<<12)|32u):((1u<<23)|(3u<<12)|(1u<<10)|(1u<<8)|32u))&&
  same(q->cb+0x38,o->h->pool.cache==BM_POOL_NC?0x44ff:0xff)&&same(q->cb+0x3c,0)&&
  fsr_live(o,q->cb);
}
static int smread(uint32_t off,void *dst,size_t n){
 if(n>BM_SMEM_SIZE||off>BM_SMEM_SIZE-n)return 0;
 struct fault f={0};return !bm_copy_guard(dst,(const void *)(uintptr_t)(BM_SMEM_BASE+off),n,&f);
}
static int ignore(const char *s,uint64_t v){(void)s;(void)v;return 1;}
#define REL(dst,fn) do{__typeof__(dst) x=(fn);__asm__ volatile("" : "+r"(x));(dst)=x;}while(0)
#endif
int bm_native_open(struct bm_native_owner *o,const struct handoff *h,struct bm_platform_hw *hw){
#if BM_NATIVE_BOOT
 if(o&&!o->active)o->stage=1;
 if(!o||!h||!hw||o->active||h->magic!=BM_MAGIC||h->native.profile!=BM_NATIVE_PROFILE||
   REG(CurrentEL)!=4||(REG(ttbr0_el1)&AK_ADDR_MASK)!=h->mmu.base||
   (h->oldroot&AK_ADDR_MASK)==h->mmu.base||!bm_guard_ready()||
   h->power.icc_ok!=1||h->power.arc_ok!=1||!bm_icc_native_profile_valid(&h->power.icc)||
   !bm_arc_native_profile_valid(h->power.arc)||!bm_fw_valid(&h->firmware)||bm_hw_map_missing(h,REG(mair_el1),h->native.cb))return BM_DENIED;
 o->stage=2;struct bm_native_plan now={0};
 if(!bm_native_select_report(0,raw,&now,&o->selection)||!bm_native_same(&now,&h->native))return BM_DRIFT;
 o->stage=3;struct bm_smem_layout l={0};
 o->smem_scan_ok=bm_smem_scan(smread,ignore,&l)==1;
 if(!o->smem_scan_ok)return BM_DENIED;
 for(unsigned j=0;j<5;j++)if(l.item[j].size)o->smem_item_mask|=1u<<j;
 o->smem_free=l.size>=l.uncached&&l.uncached<=l.cached&&l.cached<=l.size?l.cached-l.uncached:0;
 struct bm_smem_local_plan smplan={0};
 if(!bm_smem_local_plan(smread,&l,1,&smplan))return BM_DENIED;
 o->smem_plan_count=smplan.count;o->smem_plan_bytes=smplan.bytes;
 /* Reject an existing CDSP session; initial QMP channel must be down.
  * No MMIO writes prior to completed native preflight. */
 o->stage=4;
 if(!check(o,QMP_BASE,0x4d41494c,UINT32_MAX))o->check_failed_mask|=1u<<0;
 if(!check(o,QMP_BASE+0x2c,0xffff0000,UINT32_MAX))o->check_failed_mask|=1u<<1;
 if(!check(o,QMP_BASE+0x30,0xffff0000,UINT32_MAX))o->check_failed_mask|=1u<<2;
 if(!check(o,QMP_BASE+0x128,0,UINT32_MAX))o->check_failed_mask|=1u<<3;
 /* RECV_ID may clear pending events while firmware CONFIG.bit0=1.
  * Defer pending check to native IPCC configure before SMMU attach. */
 if(!check(o,RSC_BASE,0x30000,UINT32_MAX))o->check_failed_mask|=1u<<5;
 if(!check(o,RSC_BASE+0xd04,0,UINT32_MAX))o->check_failed_mask|=1u<<6;
 if(!check(o,RSC_BASE+0xd00+2*672+0x24,0,UINT32_MAX))o->check_failed_mask|=1u<<7;
 if(!check(o,RSC_BASE+0xd00+2*672+0x28,1,UINT32_MAX))o->check_failed_mask|=1u<<8;
 if(!check(o,RSC_BASE+0xd00+2*672+0x2c,0,UINT32_MAX))o->check_failed_mask|=1u<<9;
 if(!check(o,0x00408008,0,~BM_IPCC_CLEAR_ON_READ))o->check_failed_mask|=1u<<10;
 if(o->check_failed_mask)return BM_DENIED;
 o->stage=5;
 if(!bm_arc_native_profile_valid(h->power.arc))return BM_DRIFT;
 o->h=h;o->hw=hw;
 o->authority.ctx=o;REL(o->authority.gates,gates);REL(o->authority.allowed,allowed);REL(o->authority.smmu_live,live);
 o->authority.smmu=now.grant;o->authority.peak=UINT32_MAX;
 /* Explicit boot takeover uses new APSS request ledger, not inherited
  * firmware votes. Mark the policy separately, never claim a verified floor. */
 o->authority.native_boot=1;
 for(unsigned j=0;j<BM_ICC_COUNT;j++)o->authority.floor[j]=(struct bm_icc_floor){h->power.icc.resources[j].addr,0,0};
 for(unsigned j=0;j<4;j++)o->authority.arc[j]=(struct bm_arc){h->power.arc[j].addr,h->power.arc[j].data,0};
 o->stage=6;o->active=1;return BM_OK;
#else
 (void)o;(void)h;(void)hw;return BM_DENIED;
#endif
}
