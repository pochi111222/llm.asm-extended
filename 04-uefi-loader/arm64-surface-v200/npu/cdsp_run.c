#include "cdsp_run.h"
static int record(const struct bm_run_io *io,const struct bm_cdsp *s,unsigned stage,
                  unsigned event,uint32_t gates,int status){
 struct bm_run_record r={stage,event,gates,status,s->secure_status};
 return io->record(io->ctx,&r);
}
int bm_cdsp_run(struct bm_cdsp *s,const struct bm_run_io *io,const struct bm_rpc_dma *dma,
                uint32_t thread,uint64_t context,uint32_t out[BM_RPC_CAP_WORDS],int32_t *remote){
 if(!s||!io||!io->gates||!io->record||s->boot.next||s->boot.done||s->boot.failed||
    s->link.started||!out||!remote)return BM_DENIED;
 /* Run every admitted phase in the SAME boot. Stop at the first error,
  * including a logging failure. Do not run a partial boot twice. */
 for(unsigned stage=0;stage<=BM_RUN_CAPABILITY;stage++){
  uint32_t g=io->gates(io->ctx);
  s->secure_status=0;
  if(!record(io,s,stage,BM_RUN_BEGIN,g,0)){s->boot.failed=1;return BM_IO;}
  int rc;
  if(bm_boot_missing(g))rc=BM_DENIED;
  else if(stage<BM_BOOT_PHASES)rc=bm_cdsp_next(s,g);
  else if(stage==BM_RUN_LINK)rc=bm_cdsp_connect(s,g);
  else rc=bm_cdsp_capability(s,g,dma,thread,context,out,remote);
  if(!rc&&stage<BM_BOOT_PHASES&&(s->boot.next!=stage+1||
     !!s->boot.done!=(stage+1==BM_BOOT_PHASES)))rc=BM_DRIFT;
  if(!rc&&stage==BM_RUN_LINK&&!s->link.connected)rc=BM_DRIFT;
  if(!rc&&stage==BM_RUN_CAPABILITY&&(!s->link.complete||*remote!=0))rc=BM_DRIFT;
  if(!record(io,s,stage,BM_RUN_END,g,rc)){s->boot.failed=1;return BM_IO;}
  if(rc){s->boot.failed=1;return rc;}
 }
 if(!record(io,s,BM_RUN_DONE,BM_RUN_END,io->gates(io->ctx),0)){
  s->boot.failed=1;return BM_IO;
 }
 return BM_OK;
}
