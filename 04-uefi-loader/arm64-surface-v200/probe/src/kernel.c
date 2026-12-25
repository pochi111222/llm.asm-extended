#include "platform_maps.h"
#include "pool_maps.h"
#include "handoff.h"
#include "fwmap.h"
#include "probe.h"
#include "smem.h"
#include "rpmh.h"
#include "control.h"
#include "platform_hw.h"
#include "native_owner.h"
#include "gemma_npu.h"
#include "arm64-model/model.h"
#define REG(x) ({uint64_t r;__asm__ volatile("mrs %0, " #x:"=r"(r));r;})
static __attribute__((noreturn)) void park(void){for(;;)__asm__ volatile("wfe");}
static void row(const struct screen *fb,unsigned y,const char *s,unsigned c){
 /* Avoid overlaying progress text and results, as on BM711. */
 rect(fb,0,y,fb->width,30,0x102235);line(fb,24,y,s,c);__asm__ volatile("dsb sy":::"memory");
}
static void hexrow(const struct screen *fb,unsigned y,const char *label,uint64_t v){
 char b[40];unsigned i=0;while(label[i]&&i<20){b[i]=label[i];i++;}b[i++]=' ';
 for(int j=60;j>=0;j-=4)b[i++]="0123456789ABCDEF"[(v>>j)&15];
 b[i]=0;row(fb,y,b,0xffffff);
}
static void name_row(const struct screen *fb,unsigned y,const char *label,const char *name){
 char b[44];unsigned j=0;
 while(label[j]&&j<10){b[j]=label[j];j++;}b[j++]=' ';
 for(unsigned n=0;n<32&&name[n];n++){char c=name[n];b[j++]=(c>='a'&&c<='z')?(char)(c-32):c;}
 b[j]=0;row(fb,y,b,0xffffff);
}
static int ro(const struct handoff *h,uint64_t a){
 uint64_t p=ak_lookup(&h->mmu,a);
 return (p&1)&&(p&(1ULL<<7))&&(p&(1ULL<<53));
}
static int rd(uint64_t a,uint32_t *v){
 struct fault f={0};
 return !bm_read32_guard(v,(const volatile uint32_t *)(uintptr_t)a,&f);
}
static int smem_read(uint32_t off,void *d,size_t n){
 if(off>BM_SMEM_SIZE||n>BM_SMEM_SIZE-off)return 0;
 struct fault f={0};return !bm_copy_guard(d,(const void *)(uintptr_t)(BM_SMEM_BASE+off),n,&f);
}
static int ignore_field(const char *name,uint64_t value){(void)name;(void)value;return 1;}
/* Dedicated owned kernel RAM trace; survives a parked CPU, not power loss.
 * Each BEGIN is rendered before any operation. The framebuffer is the
 * post-EBS evidence channel until a physical storage driver is available. */
struct kernel_trace {
 const struct screen *fb;uint32_t gates;
 unsigned count;
 struct bm_platform_hw *live_hw;
 struct bm_run_record entries[2*(BM_RUN_CAPABILITY+1)+1];
};
static struct kernel_trace trace;
static struct bm_platform_hw hw;
#if BM_NATIVE_BOOT
static struct bm_native_owner owner;
#endif
static struct bm_hw_compute compute;
struct service_event {uint32_t phase,handle,scalar;int status;uint64_t detail;};
static struct service_event svc_log[1024];
static unsigned svc_count;
static uint64_t vec_score,mat_score,tile_score,flat_score;
static unsigned mat_path;
static struct bm_htp_score vec_detail,mat_detail;
static int service_record(void *p,uint32_t phase,uint32_t handle,uint32_t sc,int rc,uint64_t detail){
 const struct screen *fb=p;
 if(svc_count>=1024)return 0;
 svc_log[svc_count++]=(struct service_event){phase,handle,sc,rc,detail};
 if(phase>=2&&phase<=5){if(!(svc_count%8))hexrow(fb,192,"EVENTS",svc_count);return 1;}
 hexrow(fb,12,"SERVICE PHASE",phase);hexrow(fb,48,"HANDLE",handle);
 hexrow(fb,84,"SCALARS",sc);hexrow(fb,120,"STATUS",(uint32_t)rc);
 hexrow(fb,156,"DETAIL",detail);hexrow(fb,192,"EVENTS",svc_count);return 1;
}
static int htp_record(void *p,const struct bm_htp_event *e){
 const struct screen *fb=p;
 if(!e->begin&&e->stage==BM_HTP_MATVEC){vec_detail=e->score;vec_score=((uint64_t)e->score.checked<<32)|e->score.bad;}
 if(!e->begin&&e->stage>=BM_HTP_MATMUL){mat_detail=e->score;mat_score=((uint64_t)e->score.checked<<32)|e->score.bad;
  if(e->stage==BM_HTP_MATMUL){tile_score=mat_score;mat_path=1;}else{flat_score=mat_score;mat_path=2;}}
 if(!service_record(p,0x100+e->stage*2+!e->begin,0,0,e->status,e->detail))return 0;
 hexrow(fb,228,"DSP STATUS",(uint32_t)e->remote);
 hexrow(fb,264,"CHECKED",e->score.checked);hexrow(fb,300,"BAD",e->score.bad);
 hexrow(fb,336,"FIRST BAD",e->score.first_bad);
 hexrow(fb,372,"EXPECTED",e->score.expected);hexrow(fb,408,"OBSERVED",e->score.observed);
 return 1;
}
static uint32_t live_gates(void *p){struct kernel_trace *t=p;return t->live_hw?bm_platform_hw_gates(t->live_hw):t->gates;}
static void shorthex(char *b,uint32_t v){
 for(unsigned i=0;i<8;i++)b[i]="0123456789ABCDEF"[(v>>(28-4*i))&15];
}
static void reverse_row(const struct screen *fb,unsigned y,const struct service_event *e){
 char b[40]="H00000000 S00000000 R00000000 N00000000";
 shorthex(b+1,e->handle);shorthex(b+11,e->scalar);shorthex(b+21,(uint32_t)e->status);shorthex(b+31,(uint32_t)e->detail);
 row(fb,y,b,e->status?0xffa050:0x68ff9b);
}
static int trace_record(void *p,const struct bm_run_record *r){
 struct kernel_trace *t=p;
 if(!t||!r||t->count>=sizeof t->entries/sizeof t->entries[0])return 0;
 t->entries[t->count++]=*r;
 const struct screen *fb=t->fb;
 unsigned y=12+(r->stage+2)*32;
 if(t->count==1)rect(fb,0,0,fb->width,fb->height,0x102235);
 /* Keep the last phase visible, even on a short framebuffer. */
 if(y+96>fb->height)y=fb->height-96;
 row(fb,12,t->live_hw&&t->live_hw->smmu.installed?"BM1031 SMMU ATTACH PASS":"BM1031 NATIVE TRACE",0x68ff9b);
 hexrow(fb,44,"MISSING",bm_boot_missing(r->gates));
 char b[27]="P00 BEGIN";
 b[1]="0123456789ABCDEF"[(r->stage>>4)&15];b[2]="0123456789ABCDEF"[r->stage&15];
 if(r->event==BM_RUN_END){
  b[4]='R';b[5]='C';b[6]=' ';shorthex(b+7,(uint32_t)r->status);b[15]=0;
 }
 if(r->stage==BM_BOOT_READY&&r->event==BM_RUN_END&&!r->status&&t->live_hw&&t->live_hw->state->ready.peer_candidate)
  row(fb,y,"P09 PEER CANDIDATE",0xffa050);
 else row(fb,y,b,r->event==BM_RUN_BEGIN?0xffa050:r->status?0xff5555:0x68ff9b);
 hexrow(fb,fb->height-64,"SECURE",r->secure_status);
 hexrow(fb,fb->height-32,"EVENTS",t->count);
 __asm__ volatile("dsb sy":::"memory");
 return 1;
}
static const struct screen *model_fb;
struct model_run {uint64_t hz,prefill,decode;uint32_t token[16];unsigned n,chars;char text[73];};
static struct model_run runs[2];
static unsigned model_mode,capture_text;
static int same(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
void bm_model_progress(unsigned done,unsigned total){if(model_fb)hexrow(model_fb,288,"NPU TILE BEGIN",((uint64_t)done<<32)|total);}
static void model_put(char ch){struct model_run *r=&runs[model_mode];if(capture_text&&r->chars<72){r->text[r->chars++]=(ch>=32&&ch<127)?ch:'?';r->text[r->chars]=0;}}
static void model_message(const char *s){capture_text=same(s,"TEXT: ");}
static void model_field(const char *s,uint64_t v){
 struct model_run *r=&runs[model_mode];
 if(same(s,"Timer Hz: "))r->hz=v;
 else if(same(s,"Prefill ticks including first logits: ")){r->prefill=v;if(model_mode)bm_model_decode_phase();}
 else if(same(s,"Decode ticks after prefill: "))r->decode=v;
 else if(same(s,"Generated token: ")&&r->n<16)r->token[r->n++]=(uint32_t)v;
 else if(same(s,"Prefill completed position: "))hexrow(model_fb,252,"PREFILL POSITION",v);
}
static void token_rows(const struct screen *fb,unsigned y,const char *name,const struct model_run *r){
 row(fb,y,name,0xffffff);
 for(unsigned j=0;j<r->n;j+=4){
  char b[40];unsigned p=0;
  for(unsigned i=j;i<r->n&&i<j+4;i++){shorthex(b+p,r->token[i]);p+=8;b[p++]=' ';}
  b[p]=0;row(fb,y+36+36*(j/4),b,0xffffff);
 }
}
static void clear_arena(const struct ak_bootinfo *b){
 volatile unsigned char *p=(void *)(uintptr_t)b->runtime_base;
 for(uint64_t i=0;i<b->runtime_bytes;i++)p[i]=0;
}
void kernel_main(const struct handoff *h){
 if(!h||h->magic!=BM_MAGIC||!screen_valid(&h->fb))park();
 const struct screen *fb=&h->fb;
 rect(fb,0,0,fb->width,fb->height,0x102235);
 row(fb,12,"BM1031 NPU KERNEL",0x68ff9b);
 if(REG(CurrentEL)!=4||(REG(ttbr0_el1)&AK_ADDR_MASK)!=h->mmu.base||
    (h->oldroot&AK_ADDR_MASK)==h->mmu.base||!bm_guard_ready()){
  row(fb,48,"FAIL ROOT OR EL",0xff5555);park();
 }
 row(fb,48,"OWN TTBR0 PASS",0x68ff9b);
#if BM_NATIVE_BOOT
 if(h->native.profile!=BM_NATIVE_PROFILE||bm_hw_map_missing(h,REG(mair_el1),h->native.cb))goto map_fail;
 row(fb,84,"NATIVE MAP CANDIDATE",0x68ff9b);
#else
 for(uint64_t a=RSC_BASE;a<RSC_BASE+RSC_SPAN;a+=4096)
  if(!ro(h,a))goto map_fail;
 if(!ro(h,QMP_BASE)||!ro(h,0x00408000))goto map_fail;
 for(uint64_t a=BM_SMEM_BASE;a<BM_SMEM_BASE+BM_SMEM_SIZE;a+=4096)
  if(!ro(h,a))goto map_fail;
 row(fb,84,"NPU PAGES READ ONLY",0x68ff9b);
#endif
 uint32_t a=0,b=0,c=0;
 if(!rd(RSC_BASE,&a)||!rd(QMP_BASE,&b)||!rd(0x00408008,&c))goto fault;
 if(a!=0x30000||b!=0x4d41494c){row(fb,120,"DEVICE SIGNATURE FAIL",0xff5555);park();}
 row(fb,120,"RSC QMP READ PASS",0x68ff9b);
 struct bm_smem_layout layout={0};
 int sr=bm_smem_scan(smem_read,ignore_field,&layout);
 if(sr<0)goto fault;
 row(fb,156,sr==1?"SMEM LAYOUT PASS":"SMEM UNAVAILABLE",sr==1?0x68ff9b:0xffa050);
 int icc=h->power.icc_ok==1&&bm_icc_snapshot_valid(&h->power.icc);
 row(fb,192,icc?"ICC SNAPSHOT PASS":"ICC UNAVAILABLE",icc?0x68ff9b:0xffa050);
 uint32_t rv=0;int present=0;
 int rr=bm_ready_sample(smem_read,&rv,&present);
 if(rr==BM_OK&&present)hexrow(fb,228,"SMP2P RX",rv);
 else row(fb,228,rr==BM_OK?"SMP2P RX ABSENT":"SMP2P RX INVALID",0xffa050);
 row(fb,264,h->power.arc_ok==1?"ARC PLAN ONLY":"ARC UNAVAILABLE",0xffffff);
 /* Snapshot information is not ownership, effective votes, IRQ readiness,
  * authenticated image placement or coherent metadata. No such gates are set. */
 uint32_t gates=BM_G_EBS;
 int fw=bm_fw_valid(&h->firmware)&&
   (REG(tcr_el1)&(1ull<<23))&&bm_fw_map_valid(&h->mmu,h->firmware.owned_base,REG(mair_el1));
 if(fw){
  for(uint64_t off=0;off<BM_FW_BYTES;off+=4096)
   if(!ro(h,h->firmware.owned_base+off)){fw=0;break;}
 }
 if(fw){
  /* Only our own RAM, not the DSP carveout. PAS and metadata DMA gates
   * deliberately stay unset. */
  gates|=BM_G_FIRMWARE;
  row(fb,300,"OEM STAGING PASS",0x68ff9b);
 }else row(fb,300,"OEM STAGING FAIL",0xff5555);

 /* Candidate only. No lease, no controller state change. Verify the
  * exact four CPU mappings before reading the candidate tables. */
 int dma=h->dma.prepared==1&&h->dma.root_pa&&!(h->dma.root_pa&4095)&&
     h->dma.root_pa<=(UINT64_C(1)<<40)-4*4096;
 if(dma){
  uint64_t mair=REG(mair_el1);
  for(unsigned j=0;j<4;j++){
   uint64_t a=h->dma.root_pa+4096*j,p=ak_lookup(&h->mmu,a);
   if((p&3)!=3||(p&AK_ADDR_MASK)!=a||!(p&(1ULL<<10))||(p&(1ULL<<6))||
      !(p&(1ULL<<53))||!(p&(1ULL<<54))||!!(p&(1ULL<<7))!=(j<3)||
      ((mair>>(8*((p>>2)&7)))&255)!=0xff||((p>>8)&3)!=3){dma=0;break;}
  }
 }
 if(dma)dma=bm_dma_candidate_valid((const void *)(uintptr_t)h->dma.root_pa,4*4096,&h->dma);
 row(fb,336,dma?"DMA TABLE PLAN ONLY":"DMA TABLE UNAVAILABLE",dma?0x68ff9b:0xffa050);
 int pool=bm_pool_cpu_valid(&h->mmu,REG(mair_el1),&h->pool);
 if(pool)pool=bm_pool_valid((const void *)(uintptr_t)h->pool.root_pa,BM_POOL_TABLES,&h->pool);
 if(!pool){row(fb,372,"DMA POOL FAIL",0xff5555);park();}
 row(fb,372,h->pool.cache==BM_POOL_NC?"96M NC POOL PREPARED":"96M WB POOL PREPARED",0x68ff9b);
 struct bm_cdsp state={0};
 state.fw=&h->firmware;
 /* No platform ownership proof is supplied yet. The runner must record
  * the denied first stage without doing a physical write or SMC. */
 /* No trusted platform handoff provider currently exists. Never pass a
  * fabricated authority. Retain exact fail-closed diagnostic. */
#if BM_NATIVE_BOOT
 row(fb,408,"NATIVE OWNER PREFLIGHT",0xffa050);
 int auth=bm_native_open(&owner,h,&hw);
 hexrow(fb,444,"NATIVE OWNER RC",(uint32_t)auth);
 if(auth!=BM_OK){hexrow(fb,480,"OWNER STAGE",owner.stage);
  if(owner.stage==2){hexrow(fb,516,"SMMU SELECT REASON",owner.selection.reason);
   hexrow(fb,552,"SMMU SELECT ADDR",owner.selection.address);hexrow(fb,588,"SMMU SELECT INDEX",owner.selection.index);}
  if(owner.stage==3){hexrow(fb,516,"SMEM SCAN OK",owner.smem_scan_ok);
   hexrow(fb,552,"SMEM ITEM MASK",owner.smem_item_mask);hexrow(fb,588,"SMEM FREE BYTES",owner.smem_free);
   hexrow(fb,624,"SMEM NEW ITEMS",owner.smem_plan_count);}
  if(owner.stage==4){hexrow(fb,516,"CHECK ADDRESS",owner.check_addr);hexrow(fb,552,"EXPECTED",owner.check_expected);hexrow(fb,588,"ACTUAL",owner.check_actual);hexrow(fb,624,"READ OK",owner.check_read_ok);hexrow(fb,660,"CHECK FAIL MASK",owner.check_failed_mask);}
  park();}
 row(fb,408,"SMMU ATTACH BEGIN",0xffa050);
 int bind=bm_platform_hw_bind(&hw,h,&state,&owner.authority);
 hexrow(fb,444,"BIND RC",(uint32_t)bind);
 if(bind!=BM_OK){
  hexrow(fb,480,"LAST ACCESS",hw.dev.last_address);
  hexrow(fb,588,"BIND STAGE",hw.bind_stage);
  hexrow(fb,624,"LAST WRITE ADDR",hw.dev.last_wr_address);hexrow(fb,660,"LAST WRITE VAL",hw.dev.last_wr_value);hexrow(fb,696,"LAST READ VAL",hw.dev.last_rd_value);
  hexrow(fb,732,"SMMU PHASE",hw.smmu.phase);
  hexrow(fb,768,"TCR2 ACTUAL",hw.smmu.tcr2_actual);
  hexrow(fb,804,"SCTLR ACTUAL",hw.smmu.sctlr_actual);
  hexrow(fb,840,"SMMU FSR LAST",hw.smmu.fsr_actual);
  hexrow(fb,876,"FSR READ OK",hw.smmu.fsr_read_ok);
  hexrow(fb,516,"FAULT ESR",hw.dev.fault.esr);
  hexrow(fb,552,"FAULT FAR",hw.dev.fault.far);
  park();
 }
#else
 int bind=bm_platform_hw_bind(&hw,h,&state,0);
#endif
 if(bind!=BM_DENIED&&bind!=BM_OK){row(fb,372,"BIND FAILED",0xff5555);park();}
 trace.fb=fb;trace.gates=gates;
 struct bm_run_io run={0};run.ctx=&trace;
 uint32_t (*g)(void *)=live_gates;
 int (*r)(void *,const struct bm_run_record *)=trace_record;
 __asm__ volatile("" : "+r"(g),"+r"(r));
 run.gates=g;run.record=r;
 if(bind==BM_OK)trace.live_hw=&hw;
 uint32_t out[BM_RPC_CAP_WORDS];int32_t remote=0;
 int br=bm_cdsp_run(&state,&run,bind==BM_OK?&hw.dma:0,1,0x50,out,&remote);
 if(bind==BM_OK&&br==BM_OK){
  int (*sl)(void *,uint32_t,uint32_t,uint32_t,int,uint64_t)=service_record;
  int (*hl)(void *,const struct bm_htp_event *)=htp_record;
  __asm__ volatile("" : "+r"(sl),"+r"(hl));
  rect(fb,0,0,fb->width,fb->height,0x102235);
  row(fb,408,"BM1031 CAPABILITY PASS",0x68ff9b);
  int cr=bm_platform_hw_compute(&compute,&hw,(void *)fb,sl,hl);
  row(fb,876,state.ready.peer_candidate?"PEER PATH / NOT SMP2P READY":"SMP2P READY PATH",0xffa050);
  hexrow(fb,908,"PD EXEC FAULT MASK",((uint64_t)h->pool.pd_exec<<32)|hw.smmu.fault_diag_mask);
  hexrow(fb,940,"RPC TIMEOUT CTX",((uint64_t)state.link.timeout_slot<<32)|state.link.timeout_context);
  hexrow(fb,972,"OPEN RC REMOTE",((uint64_t)(uint32_t)compute.session.open_transport<<32)|(uint32_t)compute.session.open_remote);
  name_row(fb,1004,"LAST PATH",compute.session.reverse.last_path);
  name_row(fb,1036,"DSP PRINT",compute.session.reverse.last_print);
  if(cr&&svc_count&&svc_log[svc_count-1].phase<0x100){
   hexrow(fb,228,"OPEN PROGRESS",state.link.progress_count);
   if(compute.session.reverse.mem_calls){
    const struct bm_reverse *r=&compute.session.reverse;
    hexrow(fb,264,"MEM HEAP LFLAGS",((uint64_t)r->mem_heap<<32)|r->mem_local_flags);
    hexrow(fb,300,"MEM FLAGS LEN",((uint64_t)r->mem_flags<<32)|(uint32_t)r->mem_len);
    hexrow(fb,336,"MEM RC REMOTE",((uint64_t)(uint32_t)r->mem_transport<<32)|(uint32_t)r->mem_remote);
    hexrow(fb,372,"MEM DSP VA",r->mem_va);
   }else{
   hexrow(fb,264,"LAST READ OFF LEN",((uint64_t)compute.session.reverse.last_read_offset<<32)|compute.session.reverse.last_read_bytes);
   hexrow(fb,300,"MAPPED REPLY COUNT",((uint64_t)compute.session.reverse.mapped_replies<<32)|compute.session.reverse.mapped_bytes);
   hexrow(fb,336,"CRASH BEFORE AFTER",((uint64_t)hw.crash_compute_before.hash<<32)|hw.crash_compute_after.hash);
   if(hw.crash_compute_after.scan_ok&&hw.crash_compute_after.hash!=hw.crash_compute_before.hash)
    name_row(fb,372,"CRASH",hw.crash_compute_after.text);
   else name_row(fb,372,"OPEN ERROR",compute.session.error);
   }
  }
  row(fb,444,cr==BM_OK?"NPU MATVEC MATMUL PASS":"BM1031 NPU SERVICE STOP",cr?0xff5555:0x68ff9b);
  hexrow(fb,480,"COMPUTE RC",(uint32_t)cr);
  hexrow(fb,516,"SMMU FSR LAST",hw.smmu.fsr_actual);
  hexrow(fb,552,"FSR READ OK",hw.smmu.fsr_read_ok);
  if(hw.smmu.fault_diag_mask){
   hexrow(fb,588,"SMMU FAULT IOVA",hw.smmu.fault_iova);
   hexrow(fb,624,"SMMU FSYNR0 1",((uint64_t)hw.smmu.fsynr0<<32)|hw.smmu.fsynr1);
   hexrow(fb,660,"SMMU FAULT PTE",hw.smmu.fault_pte);
  }else{
   hexrow(fb,588,"LAST ACCESS",hw.dev.last_address);
   hexrow(fb,624,"FAULT ESR",hw.dev.fault.esr);
   hexrow(fb,660,"FAULT FAR",hw.dev.fault.far);
  }
  hexrow(fb,696,"MATVEC CHECK BAD",vec_score);
  hexrow(fb,732,"MATMUL CHECK BAD",mat_score);
  hexrow(fb,768,"RPC COMPLETE CALLS",state.link.completed_calls);
  hexrow(fb,800,"GLINK FAIL LINE",state.link.fail_line);
  hexrow(fb,832,"RX TX RECORDS",((uint64_t)state.link.rx_records<<32)|state.link.tx_requests);
  unsigned y=1068;
  if(vec_detail.checked||mat_detail.checked){
   hexrow(fb,1068,"TOL Q20",BM_HTP_TOL_Q20);
   hexrow(fb,1100,"VEC EXACT MAXQ20",((uint64_t)(vec_detail.checked-vec_detail.nonexact)<<32)|vec_detail.max_error_q20);
   hexrow(fb,1132,"MAT EXACT MAXQ20",((uint64_t)(mat_detail.checked-mat_detail.nonexact)<<32)|mat_detail.max_error_q20);
   hexrow(fb,1164,"VEC NAN GUARD",((uint64_t)vec_detail.nonfinite<<32)|vec_detail.guard_bad);
   hexrow(fb,1196,"MAT NAN GUARD",((uint64_t)mat_detail.nonfinite<<32)|mat_detail.guard_bad);
   hexrow(fb,1228,"VEC FIRST BAD",vec_detail.first_bad);
   hexrow(fb,1260,"FLAT CHECK BAD",flat_score);
   y=1292;
  }
  for(unsigned j=svc_count;j&&y+32<=fb->height&&y<1292;){
   const struct service_event *e=&svc_log[--j];if(e->phase!=3)continue;
   reverse_row(fb,y,e);y+=32;
  }
  if(compute.session.reverse.mem_calls){
   const struct bm_reverse *r=&compute.session.reverse;
   hexrow(fb,1292,mat_path==2?"MAT PATH FLAT":"MAT PATH TILED",mat_path);
   if(mat_detail.checked){
    hexrow(fb,1324,"MAT FIRST BAD",mat_detail.first_bad);
    hexrow(fb,1356,"MAT EXPECT OBS",((uint64_t)mat_detail.expected<<32)|mat_detail.observed);
   }else{
    hexrow(fb,1324,"MEM VIN",r->mem_vin);
    hexrow(fb,1356,"MEM LEN64",r->mem_len);
   }
   hexrow(fb,1388,"TILE CHECK BAD",tile_score);
   hexrow(fb,1420,"CRASH BEFORE AFTER",((uint64_t)hw.crash_compute_before.hash<<32)|hw.crash_compute_after.hash);
  }
  if(cr==BM_OK){
   model_fb=fb;rect(fb,0,0,fb->width,fb->height,0x102235);
   row(fb,12,"BM1031 HTP MATVEC MATMUL PASS",0x68ff9b);
   row(fb,48,"CPU BASELINE THEN NPU HYBRID",0xffffff);
   model_mode=0;bm_model_bind(0);clear_arena(&h->model);
   int cpu_ok=ak_model_infer(&h->model,model_message,model_field,model_put);
   hexrow(fb,84,"CPU RUN OK",cpu_ok);
   if(!cpu_ok){row(fb,120,"CPU BASELINE STOP",0xff5555);park();}
   model_mode=1;bm_model_bind(&compute);clear_arena(&h->model);
   row(fb,120,"HYBRID RUN BEGIN",0xffa050);
   int ok=ak_model_infer(&h->model,model_message,model_field,model_put);
   const struct bm_model_stats *s=&bm_model_stats;
   unsigned mismatch=(runs[0].n!=runs[1].n);
   for(unsigned i=0;i<runs[0].n&&i<runs[1].n;i++)mismatch+=runs[0].token[i]!=runs[1].token[i];
   /* 16-token cap; natural EOS accepted only after four tokens, with
    * real NPU activity in both phases. No context wrap or retry on fault. */
   int pass=ok&&runs[0].n>=4&&!mismatch&&runs[0].hz&&runs[0].hz==runs[1].hz&&
    s->prefill==4&&s->decode>=1&&s->decode<=6&&s->committed==s->prefill+s->decode&&
    s->tiles==8*s->committed&&s->checked==256*s->tiles&&!s->error&&!s->bad&&
    !state.link.failed&&!state.link.timeout_context&&!state.link.fail_line;
   rect(fb,0,0,fb->width,fb->height,0x102235);
   row(fb,12,pass?"BM1031 V200 RC PASS":"BM1031 V200 RC STOP",pass?0x68ff9b:0xff5555);
   hexrow(fb,48,"PREFILL DECODE NPU",((uint64_t)s->prefill<<32)|s->decode);
   hexrow(fb,84,"NPU TILES CHECKED",((uint64_t)s->tiles<<32)|s->checked);
   hexrow(fb,120,"NPU COMMIT BAD",((uint64_t)s->committed<<32)|s->bad);
   hexrow(fb,156,"CPU PROJECTIONS",s->cpu_ops);
   hexrow(fb,192,"ERROR",(uint32_t)s->error);
   hexrow(fb,228,"RPC COMPLETE",state.link.completed_calls);
   hexrow(fb,264,"RPC LAST CONTEXT",state.link.last_context);
   hexrow(fb,300,"TOKEN COUNT DIFF",((uint64_t)runs[1].n<<32)|mismatch);
   hexrow(fb,336,"TIMER HZ",runs[0].hz);
   hexrow(fb,372,"CPU PREFILL TICKS",runs[0].prefill);
   hexrow(fb,408,"NPU PREFILL TICKS",runs[1].prefill);
   hexrow(fb,444,"CPU DECODE TICKS",runs[0].decode);
   hexrow(fb,480,"NPU DECODE TICKS",runs[1].decode);
   hexrow(fb,516,"FIRST BAD",s->first_bad);
   hexrow(fb,552,"GLINK FAIL LINE",state.link.fail_line);
   hexrow(fb,588,"RPC TIMEOUT CTX",state.link.timeout_context);
   hexrow(fb,624,"SMMU FSR",hw.smmu.fsr_actual);
   hexrow(fb,660,"MODEL HASH",h->model.model_hash);
   token_rows(fb,696,"CPU TOKEN IDS", &runs[0]);
   token_rows(fb,876,"HYBRID TOKEN IDS", &runs[1]);
   row(fb,1056,"HYBRID TEXT (ASCII PREVIEW)",0xffffff);
   char preview[37];for(unsigned i=0;i<36;i++)preview[i]=runs[1].text[i];preview[36]=0;
   row(fb,1092,preview,0xffffff);
   row(fb,1128,"CPU REMAINDER / NO FULL NPU",0xffa050);

  }
  park();
 }
#if BM_NATIVE_BOOT
 /* Compact failure evidence: most relevant link fields visible at
  * the actual Surface GOP height (previous 1600 threshold hid them). */
 if(fb->height>=1300){
  hexrow(fb,fb->height-832,"RX REQ GRANTS",((uint64_t)state.link.rx_req_size<<32)|state.link.rx_grants);
  hexrow(fb,fb->height-800,"RSP VERSION FLAGS",((uint64_t)state.link.response_version<<32)|state.link.response_flags);
  hexrow(fb,fb->height-768,"EARLY DENIALS",((uint64_t)state.link.early_count<<32)|state.link.rx_denials);
 }
 if(fb->height>=1200){
  name_row(fb,fb->height-736,"FIRST OPEN",state.link.first_open);
  name_row(fb,fb->height-704,"LAST OPEN",state.link.last_open);
  hexrow(fb,fb->height-672,"GLINK REMOTE KIND",((uint64_t)state.link.remote<<32)|state.link.channel_kind);
  hexrow(fb,fb->height-640,"FOREIGN ID COUNT",((uint64_t)state.link.foreign_id<<32)|state.link.foreign_count);
  hexrow(fb,fb->height-608,"INTENT SIZE ID",((uint64_t)state.link.intent_size<<32)|state.link.intent_id);
  hexrow(fb,fb->height-576,"GLINK FAIL LINE",state.link.fail_line);
  hexrow(fb,fb->height-544,"RX TX RECORDS",((uint64_t)state.link.rx_records<<32)|state.link.tx_requests);
  hexrow(fb,fb->height-512,"RESPONSE SIZE LEFT",((uint64_t)state.link.response_size<<32)|state.link.response_left);
  hexrow(fb,fb->height-480,"RESPONSE CTX RC",((uint64_t)state.link.response_context<<32)|(uint32_t)remote);
  hexrow(fb,fb->height-448,"RPC DONE INTENTS",((uint64_t)state.link.completed_calls<<32)|state.link.nintents);
  hexrow(fb,fb->height-416,"CRASH BEFORE AFTER",((uint64_t)hw.crash_before.hash<<32)|hw.crash_after.hash);
  hexrow(fb,fb->height-384,"GLINK FLAGS RX",((uint64_t)state.link.neg_flags<<32)|state.link.peer_rx_size);
  hexrow(fb,fb->height-352,"GLINK CMD PARAM",((uint64_t)state.link.last_command<<32)|state.link.last_param);
 }
 hexrow(fb,fb->height-320,"SMMU FSR LAST",hw.smmu.fsr_actual);
 hexrow(fb,fb->height-288,"FSR READ OK",hw.smmu.fsr_read_ok);
 hexrow(fb,fb->height-256,"LAST WRITE ADDR",hw.dev.last_wr_address);
 hexrow(fb,fb->height-224,"LAST WRITE VAL",hw.dev.last_wr_value);
 hexrow(fb,fb->height-192,"LAST READ VAL",hw.dev.last_rd_value);
 hexrow(fb,fb->height-160,"LAST ACCESS",hw.dev.last_address);
 hexrow(fb,fb->height-128,"FAULT ESR",hw.dev.fault.esr);
 hexrow(fb,fb->height-96,"FAULT FAR",hw.dev.fault.far);
 park();
#endif
 if(bind==BM_DENIED){
  hexrow(fb,188,"MAP MISSING",bm_hw_map_missing(h,REG(mair_el1),0));
  row(fb,224,"AUTHORITY NOT SUPPLIED",0xffa050);
 }
 if(br!=BM_DENIED||state.boot.next||state.boot.done){
  row(fb,76,"UNEXPECTED RUN STATE",0xff5555);
 }
 park();
 map_fail:row(fb,84,"FAIL NPU MAP",0xff5555);park();
 fault:row(fb,120,"FAULT STOP NO WRITES",0xff5555);park();
}
