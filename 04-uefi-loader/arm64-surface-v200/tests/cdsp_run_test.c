#include "cdsp_run.h"
#include <assert.h>
#include <stdio.h>
static unsigned performed,events,fail_stage,gate_drop,log_fail;
static struct bm_run_record rows[32];
static uint32_t gates(void *p){(void)p;return performed==gate_drop?BM_G_EBS:BM_G_ALL;}
static int record(void *p,const struct bm_run_record *r){
 (void)p;if(events==log_fail)return 0;assert(events<32);rows[events++]=*r;return 1;
}
static int operation(struct bm_cdsp *s,unsigned phase,uint32_t g){
 assert(g==BM_G_ALL&&phase==performed);
 assert(events&&rows[events-1].event==BM_RUN_BEGIN&&rows[events-1].stage==phase);
 performed++;
 if(phase==fail_stage){s->secure_status=-7;return BM_IO;}
 return BM_OK;
}
int bm_cdsp_next(struct bm_cdsp *s,uint32_t g){
 int r=operation(s,s->boot.next,g);if(r)return r;
 if(++s->boot.next==BM_BOOT_PHASES)s->boot.done=1;
 return BM_OK;
}
int bm_cdsp_connect(struct bm_cdsp *s,uint32_t g){
 int r=operation(s,BM_RUN_LINK,g);if(!r)s->link.connected=1;return r;
}
int bm_cdsp_capability(struct bm_cdsp *s,uint32_t g,const struct bm_rpc_dma *d,
                       uint32_t thread,uint64_t context,uint32_t out[BM_RPC_CAP_WORDS],int32_t *remote){
 (void)d;(void)thread;(void)context;(void)out;
 int r=operation(s,BM_RUN_CAPABILITY,g);if(!r){s->link.complete=1;*remote=0;}return r;
}
static void reset(void){performed=events=0;fail_stage=gate_drop=log_fail=999;}
int main(void){
 struct bm_run_io io={0,gates,record};struct bm_cdsp s={0};uint32_t out[BM_RPC_CAP_WORDS];int32_t remote=-1;
 reset();assert(bm_cdsp_run(&s,&io,0,1,0x50,out,&remote)==BM_OK);
 assert(performed==BM_RUN_CAPABILITY+1&&events==2*performed+1&&rows[events-1].stage==BM_RUN_DONE);
 puts("PASS one run reaches all ten boot phases, GLINK and capability without intermediate stop (stub operations)");
 for(unsigned k=0;k<=BM_RUN_CAPABILITY;k++){
  reset();s=(struct bm_cdsp){0};fail_stage=k;
  assert(bm_cdsp_run(&s,&io,0,1,0x50,out,&remote)==BM_IO&&s.boot.failed&&performed==k+1);
  assert(rows[events-1].stage==k&&rows[events-1].event==BM_RUN_END&&rows[events-1].secure_status==-7);
 }
 puts("PASS every injected operation failure records exact phase, return and secure status; no later operation");
 reset();s=(struct bm_cdsp){0};gate_drop=3;
 assert(bm_cdsp_run(&s,&io,0,1,0x50,out,&remote)==BM_DENIED&&performed==3&&s.boot.failed&&rows[events-1].gates==BM_G_EBS);
 reset();s=(struct bm_cdsp){0};log_fail=4;
 assert(bm_cdsp_run(&s,&io,0,1,0x50,out,&remote)==BM_IO&&performed==2&&s.boot.failed);
 puts("PASS lost admission and failed BEGIN log prevent next operation");
 puts("STUB ONLY; PHYSICAL=NOT_RUN");
}
