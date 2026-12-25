#include "ipcc_poll.h"
static int ok(const struct bm_io *i){return i&&i->rd&&i->wr;}
static int read(const struct bm_io *i,uint32_t off,uint32_t *v){return i->rd(i->ctx,BM_IPCC_BASE+off,v);}
static int write(const struct bm_io *i,uint32_t off,uint32_t v){return i->wr(i->ctx,BM_IPCC_BASE+off,v);}
/* Linux qcom-ipcc probe disables clear-on-read inherited from firmware.
 * This board observed only CONFIG 0/1; reject unknown bits. Read RECV_ID
 * only after verifying non-destructive mode. Never ACK foreign events. */
int bm_ipcc_native_configure(struct bm_ipcc_poll *s,const struct bm_io *i,int owned){
 if(!s||!ok(i)||!owned||s->attempted||s->configured||s->failed)return BM_DENIED;
 uint32_t cfg,id;
 if(!read(i,8,&cfg)||cfg>1)return BM_DENIED;
 if(cfg&1){
  if(!write(i,8,0)||!read(i,8,&cfg)||cfg!=0){s->failed=1;return BM_IO;}
 }
 if(!read(i,8,&cfg)||cfg||!read(i,0x10,&id)){s->failed=1;return BM_IO;}
 if(id!=UINT32_MAX){s->failed=1;return BM_DRIFT;}
 s->configured=1;return BM_OK;
}
int bm_ipcc_prepare(struct bm_ipcc_poll *s,const struct bm_io *i,int owned){
 if(!s||!ok(i)||!owned||s->attempted||s->failed)return BM_DENIED;
 uint32_t cfg,id;
 if(!read(i,8,&cfg)||(cfg&1)||!read(i,0x10,&id)||id!=UINT32_MAX)return BM_DENIED;
 s->attempted=1;
 if(!write(i,0x14,BM_IPCC_READY)||!write(i,0x14,BM_IPCC_GLINK)){
  s->failed=1;return BM_IO;
 }
 s->enabled=1;return BM_OK;
}
static int poll(struct bm_ipcc_poll *s,const struct bm_io *i,int owned,uint32_t *id,int progress){
 if(!s||!ok(i)||!owned||!s->enabled||s->failed||!id)return BM_DENIED;
 uint32_t cfg,v;
 if(!read(i,8,&cfg)||(progress?cfg!=0:(cfg&1))||!read(i,0x10,&v)){s->failed=1;return BM_IO;}
 *id=v;s->last_id=v;
 if(v==UINT32_MAX)return BM_OK;
 /* Foreign pending event is not ours to consume. Fail without ack. */
 if(v!=BM_IPCC_READY&&v!=BM_IPCC_GLINK){
  s->foreign_id=v;if(s->foreign_samples!=UINT32_MAX)s->foreign_samples++;
  if(progress)return BM_OK;
  s->failed=1;return BM_DRIFT;
 }
 if(!write(i,0x1c,v)){s->failed=1;return BM_IO;}
 s->events++;return BM_OK;
}

int bm_ipcc_poll_one(struct bm_ipcc_poll *s,const struct bm_io *i,int owned,uint32_t *id){
 return poll(s,i,owned,id,0);
}
int bm_ipcc_poll_progress(struct bm_ipcc_poll *s,const struct bm_io *i,int owned,uint32_t *id){
 if(!s||!s->configured)return BM_DENIED;
 return poll(s,i,owned,id,1);
}

int bm_ipcc_finish_qmp(struct bm_ipcc_poll *s,const struct bm_io *i,int owned,const struct bm_qmp *q){
 if(!s||!ok(i)||!owned||!s->configured||!s->enabled||s->failed)return BM_DENIED;
 if(s->qmp_acks)return BM_OK; /* no repeated clear after one completed exchange */
 int rc=bm_qmp_completed(q,i);if(rc)return rc;
 uint32_t cfg,id;
 if(!read(i,8,&cfg)||cfg||!read(i,0x10,&id)){s->failed=1;return BM_IO;}
 s->last_id=id;s->qmp_last_after=id;
 if(id!=BM_IPCC_AOP_QMP)return BM_OK; /* CDSP/foreign stays pending */
 if(!write(i,0x1c,BM_IPCC_AOP_QMP)){s->failed=1;return BM_IO;}
 s->qmp_acks=1;
 if(!read(i,8,&cfg)||cfg||!read(i,0x10,&s->qmp_last_after)){s->failed=1;return BM_IO;}
 return BM_OK;
}
