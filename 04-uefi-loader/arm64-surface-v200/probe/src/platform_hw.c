#include "platform_hw.h"
#include "fwmap.h"
#include "platform_maps.h"
#include "pool_maps.h"
#define REG(x) ({uint64_t v;__asm__ volatile("mrs %0, " #x:"=r"(v));v;})
#define IPCC_BASE UINT64_C(0x00408000)
#define CDSP_READY_ID 0x60002u
#define CDSP_GLINK_ID 0x60000u
static int good(struct bm_platform_hw *p){
 if(!p||!p->authority||!p->authority->gates||p->dev.failed)return 0;
 p->gates=p->authority->gates(p->authority->ctx);
 return !bm_boot_missing(p->gates);
}
uint32_t bm_platform_hw_gates(void *o){struct bm_platform_hw *p=o;return good(p)?p->gates:0;}
static int icc(void *o){
 struct bm_platform_hw *p=o;
 if(!good(p)||p->h->power.icc_ok!=1)return BM_DENIED;
 if(p->authority->native_boot)return bm_rsc_icc_boot_vote(&p->state->rsc,&p->backend.io,&p->h->power.icc);
 return bm_rsc_icc_vote(&p->state->rsc,&p->backend.io,&p->h->power.icc,
                         p->authority->peak,p->authority->floor,1,1);
}
static int poll_ipcc(struct bm_platform_hw *p,uint32_t *event){
 return p->authority->native_boot&&p->state->ready.armed?
  bm_ipcc_poll_progress(&p->ipcc,&p->backend.io,1,event):
  bm_ipcc_poll_one(&p->ipcc,&p->backend.io,1,event);
}
static int kick_smp2p(void *o);
static int smem_diag_read(uint32_t,void *,size_t);
static int qmp_done(void *o){
 struct bm_platform_hw *p=o;
 if(!good(p)||!p->authority->native_boot)return BM_DENIED;
 return bm_ipcc_finish_qmp(&p->ipcc,&p->backend.io,1,&p->state->qmp);
}
static int quiet_ready(const char *s,uint64_t v){(void)s;(void)v;return 1;}
static int ready_nudge(struct bm_platform_hw *p){
 struct bm_smem_layout l={0};uint32_t state;
 unsigned char a[340],b[340];
 if(!good(p)||!p->smem_setup.done||!p->state->ready.armed)return BM_DENIED;
 if(!bm_device_sync(&p->dev))return BM_IO;
 int scan=bm_smem_scan(p->backend.smem_read,quiet_ready,&l);
 if(scan<0)return BM_IO;
 if(!scan)return BM_READY_PENDING;
 if(l.item[0].size!=340||!p->backend.smem_read(l.item[0].offset,a,sizeof a)||
    !p->backend.smem_read(l.item[0].offset,b,sizeof b))return BM_IO;
 for(unsigned j=0;j<sizeof a;j++)if(a[j]!=b[j])return BM_READY_PENDING;
 if(!bm_smp2p(a,sizeof a,0,5,&state)||state||a[5]||a[6]||a[7])return BM_DRIFT;
 if(!bm_device_sync(&p->dev)||!kick_smp2p(p))return BM_IO;
 p->ready_kicks++;return BM_OK;
}
static void ready_diag(struct bm_platform_hw *p){
 struct bm_smem_layout l={0};p->ready_scan_ok=bm_smem_scan(p->backend.smem_read,quiet_ready,&l)==1;
 if(p->ready_scan_ok){
  p->ready_item_mask=0;
  for(unsigned j=0;j<5;j++)if(l.item[j].size)p->ready_item_mask|=1u<<j;
  p->ready_uncached=l.uncached;p->ready_cached=l.cached;
  p->state->link.peer_rx_size=l.item[4].size;
 }
 (void)bm_smem_crash(smem_diag_read,&p->crash_after);
}
static int ready_wait(void *o){
 struct bm_platform_hw *p=o;uint64_t start=bm_device_ticks(&p->dev);
 if(p->authority->native_boot){
  int rc=qmp_done(p);if(rc)return rc;
  /* The first stable local header is re-signaled below, only if not ready. */
  start=bm_device_ticks(&p->dev);
 }
 /* Poll the admitted IPCC receive path and fresh SMP2P status, not
  * GIC delivery. A GLINK notification may precede READY; consuming
  * its notification is safe because the ring data remains pending.
  * bm_ready_arm/check still require a fresh ready transition. */
 for(unsigned n=0;n<200000;n++){
  uint32_t event,state;int present;
  if(!good(p))return BM_DENIED;
  int rc=poll_ipcc(p,&event);
  if(rc)return rc;
  if(p->authority->native_boot){
   rc=bm_ready_observe(p->backend.smem_read,&p->ready_obs);
   if(rc<0)return rc;
   present=rc==BM_OK&&p->ready_obs.present;
   state=p->ready_obs.state;
  }else{
   rc=bm_ready_sample(p->backend.smem_read,&state,&present);
   if(rc)return rc;
  }
  if(present&&(state&1))return BM_DRIFT;
  if(present&&(state&3)==2)return BM_OK;
  if(p->authority->native_boot){
   if(event==BM_IPCC_AOP_QMP&&!p->ipcc.qmp_acks){rc=qmp_done(p);if(rc)return rc;}
   if(!p->ready_kicks){rc=ready_nudge(p);if(rc<0)return rc;}
   if(event==BM_IPCC_GLINK&&p->peer_irq!=UINT32_MAX)p->peer_irq++;
   if(p->peer_irq&&!p->ready_obs.item_size){
    rc=bm_ready_peer(&p->state->ready,p->backend.smem_read,p->peer_irq);
    if(rc<0){ready_diag(p);return rc;}
    if(rc==BM_OK){ready_diag(p);return BM_READY_PEER;}
   }
  }
  uint64_t t=bm_device_ticks(&p->dev);
  if(t<start||t-start>=p->backend.io.budget*(p->authority->native_boot?3u:1u))break;
 }
 if(p->authority->native_boot){
  ready_diag(p);
 }
 return BM_TIMEOUT;
}
/* smem_read has no context parameter. Binding permits exactly one kernel
 * instance. Pointer valid only during this independent kernel lifetime. */
static struct bm_platform_hw *bound;
static int mem_span(struct bm_platform_hw *p,uint64_t a,size_t n,int wr){
 if(!good(p)||!n||n>BM_SMEM_SIZE||a<BM_SMEM_BASE||a-BM_SMEM_BASE>BM_SMEM_SIZE-n||
    !p->authority->allowed(p->authority->ctx,a,n,wr))return 0;
 for(uint64_t at=a&~UINT64_C(4095);at<a+n;at+=4096){
  uint64_t e=ak_lookup(&p->h->mmu,at),mask=(e&3)==1?UINT64_C(0x0000ffffffe00000):AK_ADDR_MASK;
  unsigned attr=(REG(mair_el1)>>(8*((e>>2)&7)))&255;
  /* Noncacheable SMEM only until a coherent shared-cache contract exists. */
  if(!(e&1)||(e&mask)!=(at&mask)||!(e&(1ULL<<10))||(e&(1ULL<<6))||
     !(e&(1ULL<<53))||!(e&(1ULL<<54))||(wr&&(e&(1ULL<<7)))||attr!=0x44)return 0;
 }
 return 1;
}
static int smem_read(uint32_t off,void *b,size_t n){
 struct bm_platform_hw *p=bound;uint64_t a=BM_SMEM_BASE+off;
 if(!p||!b||!mem_span(p,a,n,0))return 0;
 if(bm_copy_guard(b,(const void *)(uintptr_t)a,n,&p->dev.fault)){p->dev.failed=1;return 0;}
 return 1;
}
/* Optional evidence must not quarantine an otherwise usable boot path.
 * Still require the existing admitted SMEM mapping and guarded reads. */
static int smem_diag_read(uint32_t off,void *b,size_t n){
 struct bm_platform_hw *p=bound;uint64_t a=BM_SMEM_BASE+off;struct fault f={0};
 return p&&b&&mem_span(p,a,n,0)&&!bm_copy_guard(b,(const void *)(uintptr_t)a,n,&f);
}
static int smem_write(void *o,uint32_t off,const void *b,size_t n){
 struct bm_platform_hw *p=o;struct bm_link *l=&p->state->link;
 if(!b||!l->started||!((off==l->desc+4&&n==4)||(off==l->desc+8&&n==4)||
    (off>=l->tx&&off-l->tx<16384&&n<=16384-(off-l->tx)))||!mem_span(p,BM_SMEM_BASE+off,n,1))return 0;
 if(bm_copy_guard((void *)(uintptr_t)(BM_SMEM_BASE+off),b,n,&p->dev.fault)){p->dev.failed=1;return 0;}
 return 1;
}
static int sync_link(void *o){
 struct bm_platform_hw *p=o;
 return good(p)&&bm_device_sync(&p->dev);
}
static int poll_link(void *o){
 struct bm_platform_hw *p=o;uint32_t event;
 return sync_link(o)&&poll_ipcc(p,&event)==BM_OK;
}
static int kick(void *o){struct bm_platform_hw *p=o;return good(p)&&bm_device_write(&p->dev,IPCC_BASE+0xc,CDSP_GLINK_ID);}
static int live_link(void *o){return good(o);}
static int silent_field(const char *x,uint64_t v){(void)x;(void)v;return 1;}
static int lock_smem(void *o){
 struct bm_platform_hw *p=o;
 if(!good(p)||bm_smem_lock_acquire(&p->smem_lock,&p->backend.io)!=BM_OK)return 0;
 struct bm_smem_layout l={0};
 /* Restrict writes to new item extent and free-offset word only. */
 struct bm_smem_local_plan plan={0};
 if(bm_smem_scan(smem_read,silent_field,&l)!=1||
    !bm_smem_local_plan(smem_read,&l,p->authority->native_boot,&plan)||
    !mem_span(p,BM_SMEM_BASE+l.offset+l.uncached,plan.bytes,1)||
    !mem_span(p,BM_SMEM_BASE+l.offset+12,4,1)){
  (void)bm_smem_lock_release(&p->smem_lock,&p->backend.io);return 0;
 }
 p->smem_alloc_begin=l.offset+l.uncached;p->smem_alloc_end=p->smem_alloc_begin+plan.bytes;
 p->smem_free_ptr=l.offset+12;return 1;
}
static int unlock_smem(void *o){
 struct bm_platform_hw *p=o;p->smem_alloc_begin=p->smem_alloc_end=p->smem_free_ptr=0;
 return bm_smem_lock_release(&p->smem_lock,&p->backend.io)==BM_OK;
}
static int alloc_smem_write(void *o,uint32_t off,const void *b,size_t n){
 struct bm_platform_hw *p=o;uint32_t v;
 if(!b||!p->smem_lock.held||!p->smem_alloc_begin||
    !((off==p->smem_free_ptr&&n==4)||(off>=p->smem_alloc_begin&&off<p->smem_alloc_end&&n<=p->smem_alloc_end-off))||
    !good(p)||!bm_device_read(&p->dev,BM_SMEM_LOCK,&v)||v!=1||!mem_span(p,BM_SMEM_BASE+off,n,1))return 0;
 if(bm_copy_guard((void *)(uintptr_t)(BM_SMEM_BASE+off),b,n,&p->dev.fault)){p->dev.failed=1;return 0;}
 return 1;
}
static int kick_smp2p(void *o){struct bm_platform_hw *p=o;return good(p)&&bm_device_write(&p->dev,IPCC_BASE+0xc,CDSP_READY_ID);}
static int prepare_smem(void *o){
 struct bm_platform_hw *p=o;struct bm_smem_setup_io i={0};i.ctx=p;i.reuse_glink=p->authority->native_boot;
 /* Function pointers must be obtained relative to the independently
  * loaded kernel; the build verifies no absolute relocations. */
 #define REL(dst,fn) do { __typeof__(dst) v=(fn); __asm__ volatile("" : "+r"(v)); (dst)=v; } while(0)
 REL(i.rd,smem_read);REL(i.wr,alloc_smem_write);REL(i.lock,lock_smem);REL(i.unlock,unlock_smem);
 REL(i.live,live_link);REL(i.sync,sync_link);REL(i.kick_smp2p,kick_smp2p);
 #undef REL
 int rc=bm_ipcc_prepare(&p->ipcc,&p->backend.io,good(p));
 if(!rc)rc=bm_smem_setup_local(&p->smem_setup,&i);
 if(!rc&&p->authority->native_boot)(void)bm_smem_crash(smem_diag_read,&p->crash_before);
 return rc;
}
static uint64_t ticks(void *o){(void)o;return REG(cntvct_el0);}
static int dma_live(void *o,void *cpu,uint64_t bus,uint64_t bytes){
 struct bm_hw_dma_slice *sl=o;
 if(!sl||!sl->owner||(unsigned)sl->id>BM_POOL_GROW||sl->bytes!=bytes)return 0;
 struct bm_platform_hw *p=sl->owner;uint64_t pa,expected;
 if(!good(p)||!p->smmu.installed||p->smmu.failed||
    !p->authority->smmu_live(p->authority->ctx,&p->smmu.grant)||
    !bm_pool_slice(&p->h->pool,sl->id,bytes,&pa,&expected)||
    pa!=(uintptr_t)cpu||bus!=expected)return 0;
 return bm_pool_cpu_span(&p->h->mmu,REG(mair_el1),pa,bytes,p->h->pool.cache,1);
}
static int dma_cache(void *o,int from){
 struct bm_hw_dma_slice *sl=o;uint64_t pa,bus;
 if(!sl||!sl->owner||!bm_pool_slice(&sl->owner->h->pool,sl->id,sl->bytes,&pa,&bus)||
    !dma_live(o,(void *)(uintptr_t)pa,bus,sl->bytes))return 0;
 if(sl->owner->h->pool.cache==BM_POOL_NC){__asm__ volatile("dsb sy":::"memory");return 1;}
 uint64_t line=4ULL<<((REG(ctr_el0)>>16)&15u);
 if(line>4096)return 0;
 for(uint64_t x=pa;x<pa+sl->bytes;x+=line){
  if(from)__asm__ volatile("dc ivac, %0"::"r"(x):"memory");
  else __asm__ volatile("dc civac, %0"::"r"(x):"memory");
 }
 __asm__ volatile("dsb sy":::"memory");return 1;
}
static int dma_to(void *o){return dma_cache(o,0);}
static int dma_from(void *o){return dma_cache(o,1);}
static int smmu_live(void *o,const struct bm_smmu_grant *g){
 struct bm_platform_hw *p=bound;
 return p&&o==&p->dev&&good(p)&&p->authority->smmu_live(p->authority->ctx,g);
}
#define FN(dst,fn) do { __typeof__(dst) v=(fn); __asm__ volatile("" : "+r"(v)); (dst)=v; } while(0)
int bm_platform_hw_dma(struct bm_platform_hw *p,enum bm_pool_slice id,uint64_t bytes,struct bm_rpc_dma *d){
 uint64_t pa,bus;
 if(!p||!d||(unsigned)id>BM_POOL_GROW||!good(p)||!p->smmu.installed||
    !bm_pool_slice(&p->h->pool,id,bytes,&pa,&bus))return BM_DENIED;
 struct bm_hw_dma_slice *sl=&p->slices[id];
 /* Packet is resized only between correlated calls. Stale DMA views
  * fail dma_live. PD heap and service slice remain fixed for lifetime. */
 if(sl->owner&&sl->owner!=p)return BM_DENIED;
 if(sl->owner&&p->state)for(unsigned j=0;j<2;j++)if(p->state->link.slot[j].active&&
    (p->state->link.slot[j].dma.ctx==sl||p->state->link.slot[j].extra.ctx==sl))return BM_DENIED;
 if(sl->owner&&sl->bytes!=bytes){
  if((id!=BM_POOL_PACKET&&id!=BM_POOL_LISTENER&&id!=BM_POOL_LISTENER_DATA)||!p->state||p->state->link.failed)return BM_DENIED;
 }
 sl->owner=p;sl->id=id;sl->bytes=bytes;
 d->ctx=sl;d->cpu=(void *)(uintptr_t)pa;d->bus=bus;d->bytes=bytes;
 FN(d->valid,dma_live);FN(d->to_device,dma_to);FN(d->from_device,dma_from);
 return dma_live(sl,d->cpu,bus,bytes)?BM_OK:BM_DENIED;
}

int bm_platform_hw_bind(struct bm_platform_hw *p,const struct handoff *h,struct bm_cdsp *s,
 const struct bm_platform_authority *a){
 if(!p||!h||!s||!a||!a->gates||!a->allowed||!a->smmu_live||bound||s->backend||
   REG(CurrentEL)!=4||!bm_guard_ready()||(REG(ttbr0_el1)&AK_ADDR_MASK)!=h->mmu.base)return BM_DENIED;
 p->bind_stage=1;p->h=h;p->authority=a;p->state=s;
 if(!good(p)||!bm_fw_valid(&h->firmware)||!(REG(tcr_el1)&(1ull<<23))||
    !bm_fw_map_valid(&h->mmu,h->firmware.owned_base,REG(mair_el1))||
    !h->pool.root_pa||h->pool.root_pa>(UINT64_C(1)<<40)-BM_POOL_TABLES||h->pool.root_pa&4095)return BM_DENIED;
 p->bind_stage=2;
 if(!bm_pool_cpu_valid(&h->mmu,REG(mair_el1),&h->pool)||
    !bm_pool_valid((const void *)(uintptr_t)h->pool.root_pa,BM_POOL_TABLES,&h->pool))return BM_DENIED;
 p->bind_stage=3;
 struct bm_icc_command cmd[BM_ICC_COUNT];
 if(h->power.icc_ok!=1||!(a->native_boot?bm_icc_boot_commands(&h->power.icc,cmd):
       bm_icc_commands(&h->power.icc,a->peak,a->floor,1,cmd)))return BM_DENIED;
 static const uint32_t arcaddr[4]={0x30000,0x300a0,0x30090,0x300e0},arcval[4]={8,9,8,3};
 for(unsigned j=0;j<4;j++)if(a->arc[j].addr!=arcaddr[j]||a->arc[j].value!=arcval[j]||a->arc[j].floor>arcval[j])return BM_DENIED;
 p->dev.h=h;p->dev.authority=a->ctx;p->dev.allowed=a->allowed;
 p->pub.h=h;p->pub.state=s;p->pub.gates=&p->gates;
 p->backend.native_boot=a->native_boot;
 p->backend.ctx=p;FN(p->backend.publish,bm_kernel_publish);FN(p->backend.icc_enable,icc);
 FN(p->backend.qmp_done,qmp_done);FN(p->backend.prepare_smem,prepare_smem);FN(p->backend.ready_wait,ready_wait);FN(p->backend.smem_read,smem_read);
 p->backend.io.ctx=&p->dev;FN(p->backend.io.rd,bm_device_read);FN(p->backend.io.wr,bm_device_write);
 FN(p->backend.io.now,bm_device_ticks);p->backend.io.budget=REG(cntfrq_el0)*5;
 /* Before the first SMMU write require all later-stage mappings.
  * Exact bank is derived from live geometry after authority admission. */
 p->bind_stage=4;
 if(bm_hw_map_missing(h,REG(mair_el1),0)&~BM_MAP_SMMU_BANK)return BM_DENIED;
 uint32_t id0,id1,id2,cr;struct bm_smmu_geometry geo;
 if(!bm_device_read(&p->dev,0x15000020,&id0)||!bm_device_read(&p->dev,0x15000024,&id1)||
    !bm_device_read(&p->dev,0x15000028,&id2)||!bm_device_read(&p->dev,0x15000000,&cr)||
    !bm_smmu_geometry(id0,id1,id2,cr,&geo)||geo.reg_shift!=12||a->smmu.bank>=geo.banks)return BM_DENIED;
 if(bm_hw_map_missing(h,REG(mair_el1),0x15000000+geo.cb_offset+4096ULL*a->smmu.bank))return BM_DENIED;
 for(unsigned j=0;j<4;j++)p->backend.arc[j]=a->arc[j];
 p->link.ctx=p;FN(p->link.rd,smem_read);FN(p->link.wr,smem_write);FN(p->link.sync,poll_link);
 FN(p->link.kick,kick);FN(p->link.live,live_link);FN(p->link.now,ticks);p->link.budget=p->backend.io.budget;
 p->backend.link_io=&p->link;
 /* Native-only, after owner and all map/pool checks, before SMMU writes.
  * Pending ID is checked in non-destructive mode, never auto-cleared. */
 if(a->native_boot){
  p->bind_stage=8;
  int cfg_rc=bm_ipcc_native_configure(&p->ipcc,&p->backend.io,good(p));
  if(cfg_rc)return cfg_rc;
 }
 bound=p;
 struct bm_smmu_io io={0};io.regs=p->backend.io;FN(io.wr64,bm_device_write64);FN(io.live,smmu_live);FN(io.sync,bm_device_sync);
 p->bind_stage=5;
 int rc=a->native_boot?bm_smmu_attach_pool_native(&p->smmu,&io,&a->smmu,&h->pool,
    (const void *)(uintptr_t)h->pool.root_pa,h->native.initial_sctlr):
    bm_smmu_attach_pool(&p->smmu,&io,&a->smmu,&h->pool,(const void *)(uintptr_t)h->pool.root_pa);
 if(rc){p->dev.failed=1;return rc;}
 p->bind_stage=6;
 if(bm_platform_hw_dma(p,BM_POOL_PACKET,4096,&p->dma)!=BM_OK){p->dev.failed=1;return BM_DENIED;}
 s->fw=&h->firmware;s->backend=&p->backend;p->bind_stage=7;return BM_OK;
}

/* These blobs are embedded only after build-probe.sh checks exact sizes
 * and SHA256. The independent kernel ELF maps .rodata read-only. */
extern const unsigned char bm_shell_start[],bm_shell_end[],bm_htp_start[],bm_htp_end[];
static int compute_dma(void *o,enum bm_pool_slice id,uint64_t bytes,struct bm_rpc_dma *d){
 struct bm_hw_compute *c=o;return bm_platform_hw_dma(c->hw,id,bytes,d);
}
static int compute_admit(void *o,const void *p,size_t bytes){
 struct bm_hw_compute *c=o;
 if(!c||!good(c->hw))return 0;
 if(!((p==bm_shell_start&&bytes==BM_UNSIGNED_SHELL_SIZE&&
       (uintptr_t)bm_shell_end-(uintptr_t)bm_shell_start==bytes)||
      (p==bm_htp_start&&bytes==BM_HTP_DSP_SIZE&&
       (uintptr_t)bm_htp_end-(uintptr_t)bm_htp_start==bytes)))return 0;
 uint64_t start=(uintptr_t)p,mair=REG(mair_el1);
 for(uint64_t a=start&~UINT64_C(4095);a<start+bytes;a+=4096){
  uint64_t e=ak_lookup(&c->hw->h->mmu,a),mask=(e&3)==1?UINT64_C(0x0000ffffffe00000):AK_ADDR_MASK;
  if(!(e&1)||(e&mask)!=(a&mask)||!(e&(1ULL<<10))||(e&(1ULL<<6))||
    !(e&(1ULL<<7))||!(e&(1ULL<<53))||!(e&(1ULL<<54))||((mair>>(8*((e>>2)&7)))&255)!=0xff)return 0;
 }
 return 1;
}
static int compute_log(void *o,uint32_t phase,uint32_t handle,uint32_t sc,int rc,uint64_t detail){
 struct bm_hw_compute *c=o;return c->log(c->trace,phase,handle,sc,rc,detail);
}
static int compute_htp_log(void *o,const struct bm_htp_event *e){
 struct bm_hw_compute *c=o;return c->htp_log(c->trace,e);
}
static int compute_binding(void *o,const struct bm_rpc_process *pd,const struct bm_htp_binding *b){
 struct bm_hw_compute *c=o;return c&&good(c->hw)&&c->hw->smmu.installed&&
   pd==&c->session.pd&&pd->state==2&&b==&c->session.binding&&b->handle>8&&
   !c->session.dlerror&&b->fd==0x42&&b->setclocks==2&&b->register_pool==3&&b->execute==4&&
   compute_admit(c,bm_htp_start,BM_HTP_DSP_SIZE);
}
int bm_platform_hw_compute(struct bm_hw_compute *c,struct bm_platform_hw *p,void *trace,
 int (*log)(void *,uint32_t,uint32_t,uint32_t,int,uint64_t),int (*htp_log)(void *,const struct bm_htp_event *)){
 if(!c||!p||!log||!htp_log||c->hw||!good(p)||!p->state||!p->state->boot.done||p->state->boot.failed||
    !p->state->link.connected||!p->state->link.complete||p->state->link.failed)return BM_DENIED;
 c->hw=p;c->trace=trace;c->log=log;c->htp_log=htp_log;
 c->io.ctx=c;FN(c->io.dma,compute_dma);FN(c->io.admit,compute_admit);FN(c->io.log,compute_log);
 c->hooks.ctx=c;FN(c->hooks.binding_valid,compute_binding);FN(c->hooks.log,compute_htp_log);
 /* Dedicated single PD client and local FD key; no OS descriptor or
  * arbitrary pointer exposed. Service callbacks remain pinned; kernel
  * parks on return, with no further listener activity. */
 (void)bm_smem_crash(smem_diag_read,&p->crash_compute_before);
 int rc=bm_service_run(&c->session,&c->io,&p->state->link,&p->link,bm_shell_start,BM_UNSIGNED_SHELL_SIZE,
   bm_htp_start,BM_HTP_DSP_SIZE,1,2,0x42,&c->hooks);
 (void)bm_smem_crash(smem_diag_read,&p->crash_compute_after);return rc;
}
