#include "cdsp_boot.h"
extern int64_t bm_pas_init_image(uint32_t,uint64_t);
extern int64_t bm_pas_mem_setup(uint32_t,uint64_t,uint64_t);
extern int64_t bm_pas_auth_reset(uint32_t);
static int secure(struct bm_cdsp *s,int64_t r){s->secure_status=r;return r?BM_IO:BM_OK;}
static int init_image(struct bm_cdsp *s,uint32_t id,uint64_t meta,uint64_t dst,uint64_t span){
 int r=secure(s,bm_pas_init_image(id,meta));
 if(r)return r;
 return secure(s,bm_pas_mem_setup(id,dst,span));
}
static int phase(void *ctx,enum bm_boot_phase p){
 struct bm_cdsp *s=ctx;const struct bm_cdsp_backend *b=s->backend;
 const struct bm_firmware *f=s->fw;uint64_t a=f->owned_base;
 switch(p){
 case BM_BOOT_DTB_INIT:{
  if(!b->prepare_smem)return BM_DENIED;
  int r=b->prepare_smem(b->ctx);
  return r?r:init_image(s,37,a+BM_FW_DTB_META_OFF,BM_FW_DTB_DEST,f->dtb.span);
 }
 case BM_BOOT_DTB_STAGE:return b->publish(b->ctx,a+BM_FW_DTB_OFF,BM_FW_DTB_DEST,f->dtb.span);
 case BM_BOOT_ICC:return b->icc_enable(b->ctx);
 case BM_BOOT_QMP_LOAD:{
  int r=bm_qmp_open(&s->qmp,&b->io,1);
  if(!r)r=bm_qmp_load(&s->qmp,&b->io,1);
  if(!r&&b->native_boot){if(!b->qmp_done)return BM_DENIED;r=b->qmp_done(b->ctx);}
  return r;
 }
 case BM_BOOT_ARC_XO:return b->native_boot?bm_rsc_arc_boot_vote(&s->rsc,&b->io,b->arc):bm_rsc_vote(&s->rsc,&b->io,b->arc,1,1);
 case BM_BOOT_DTB_RESET:return secure(s,bm_pas_auth_reset(37));
 case BM_BOOT_IMAGE_INIT:return init_image(s,18,a+BM_FW_CDSP_META_OFF,BM_FW_CDSP_DEST,f->cdsp.span);
 case BM_BOOT_IMAGE_STAGE:return b->publish(b->ctx,a,BM_FW_CDSP_DEST,f->cdsp.span);
 case BM_BOOT_IMAGE_RESET:{
  int r=bm_ready_arm(&s->ready,b->smem_read);
  if(!r&&b->native_boot)r=bm_ready_arm_peer(&s->ready,b->smem_read);
  return r?r:secure(s,bm_pas_auth_reset(18));
 }
 case BM_BOOT_READY:{
  int r=b->ready_wait(b->ctx);
  if(r==BM_READY_PEER&&b->native_boot&&s->ready.peer_candidate){
   /* Transport bootstrap only. Do not set seen or claim SMP2P READY. */
   return bm_ready_peer(&s->ready,b->smem_read,1)==BM_OK?BM_OK:BM_DRIFT;
  }
  return r?r:bm_ready_check(&s->ready,b->smem_read);
 }
 default:return BM_DENIED;
 }
}
int bm_cdsp_next(struct bm_cdsp *s,uint32_t gates){
 if(!s)return BM_DENIED;
 if(s->boot.failed)return BM_QUARANTINED;
 /* Even with gate bits set, no secure operation without all concrete
  * platform adapters. No guessed cleanup/shutdown on a partial failure. */
 if(bm_boot_missing(gates)||!bm_fw_valid(s->fw)||!s->backend||
    !s->backend->smem_read||!s->backend->publish||!s->backend->icc_enable||!s->backend->ready_wait||
    !s->backend->io.rd||!s->backend->io.wr||!s->backend->io.now||!s->backend->io.budget){
  if(s->boot.next)s->boot.failed=1;
  return BM_DENIED;
 }
 static const uint32_t addr[4]={0x30000,0x300a0,0x30090,0x300e0},val[4]={8,9,8,3};
 for(unsigned j=0;j<4;j++)if(s->backend->arc[j].addr!=addr[j]||
    s->backend->arc[j].value!=val[j]||s->backend->arc[j].floor>val[j]){
  if(s->boot.next)s->boot.failed=1;
  return BM_DENIED;
 }
 int (*fn)(void *,enum bm_boot_phase)=phase;
 __asm__ volatile("" : "+r"(fn)); /* runtime relative address, not ABS64 */
 struct bm_boot_ops ops;ops.ctx=s;ops.phase=fn;
 return bm_boot_next(&s->boot,gates,&ops);
}

int bm_cdsp_connect(struct bm_cdsp *s,uint32_t gates){
 if(!s||!s->boot.done||s->boot.failed||bm_boot_missing(gates)||!s->backend||s->link.started)return BM_DENIED;
 int r=s->backend->native_boot?bm_link_wait_peer(&s->link,&s->ready,s->backend->link_io):BM_OK;
 if(!r)r=bm_link_connect(&s->link,&s->ready,s->backend->link_io);
 if(r)s->boot.failed=1;
 return r;
}

int bm_cdsp_capability(struct bm_cdsp *s,uint32_t gates,const struct bm_rpc_dma *d,
                       uint32_t thread,uint64_t context,uint32_t out[BM_RPC_CAP_WORDS],int32_t *remote_status){
 if(!s||!s->boot.done||s->boot.failed||!s->link.connected||s->link.invoked||
    bm_boot_missing(gates)||!s->backend||!out||!remote_status)return BM_DENIED;
 if(!d||!d->cpu||d->bytes!=BM_RPC_CAPACITY)return BM_DENIED;
 uintptr_t a=(uintptr_t)d->cpu,o=(uintptr_t)out,rp=(uintptr_t)remote_status;
 if(a>UINTPTR_MAX-4096||o>UINTPTR_MAX-1024||rp>UINTPTR_MAX-sizeof *remote_status||
    (o<a+4096&&a<o+1024)||(rp<a+4096&&a<rp+sizeof *remote_status)||
    (o<rp+sizeof *remote_status&&rp<o+1024))return BM_DENIED;
 struct bm_rpc_call call;
 if(!bm_rpc_capability_prepare(d,thread,context,&call))return BM_DENIED;
 int r=bm_link_invoke(&s->link,s->backend->link_io,&call,d,remote_status);
 if(r){s->boot.failed=1;return r;}
 if(*remote_status!=0){s->boot.failed=1;return BM_IO;}
 if(!bm_rpc_capability_result(d,out)){s->boot.failed=1;return BM_IO;}
 return BM_OK;
}
