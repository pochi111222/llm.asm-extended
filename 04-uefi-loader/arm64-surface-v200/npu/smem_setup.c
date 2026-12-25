#include "smem_setup.h"
static int quiet(const char *n,uint64_t v){(void)n;(void)v;return 1;}
static void p16(unsigned char *b,unsigned v){b[0]=(unsigned char)v;b[1]=(unsigned char)(v>>8);}
static void p32(unsigned char *b,uint32_t v){p16(b,v);p16(b+2,v>>16);}
static int write(const struct bm_smem_setup_io *i,uint32_t o,const void *p,size_t n){
 return i->live(i->ctx)&&i->wr(i->ctx,o,p,n);
}
int bm_smem_local_plan(bm_smem_read rd,const struct bm_smem_layout *l,unsigned reuse,
                       struct bm_smem_local_plan *out){
 if(!rd||!l||!out||reuse>1||l->item[0].size||l->item[1].size||l->item[4].size||
    (l->uncached&7)||l->uncached>l->cached||l->cached>l->size||
    l->offset>BM_SMEM_SIZE||l->size>BM_SMEM_SIZE-l->offset)return 0;
 struct bm_smem_local_plan plan={16+344+16+32+16+16384,3};
 if(l->item[2].size||l->item[3].size){
  if(!reuse||l->item[2].size!=32||l->item[3].size!=16384||
     ((l->item[2].offset|l->item[3].offset)&7))return 0;
  unsigned char a[32],b[32];
  if(!rd(l->item[2].offset,a,sizeof a)||!rd(l->item[2].offset,b,sizeof b))return 0;
  for(unsigned j=0;j<32;j++)if(a[j]!=b[j]||(j<16&&a[j]))return 0;
  plan=(struct bm_smem_local_plan){16+344,1};
 }
 if(plan.bytes>l->cached-l->uncached)return 0;
 *out=plan;return 1;
}
int bm_smem_setup_local(struct bm_smem_setup *s,const struct bm_smem_setup_io *i){
 if(!s||!i||!i->rd||!i->wr||!i->lock||!i->unlock||!i->live||!i->sync||!i->kick_smp2p)return BM_DENIED;
 if(s->failed)return BM_QUARANTINED;
 if(s->attempted||!i->live(i->ctx)||!i->lock(i->ctx))return BM_DENIED;
 int r=BM_DENIED;struct bm_smem_layout l={0};
 /* Reuse only an observed idle GLINK pair, under the actual hwlock.
  * Remote RX allocation belongs to CDSP. Never reset old indices/data. */
 struct bm_smem_local_plan plan={0};
 if(!i->live(i->ctx)||bm_smem_scan(i->rd,quiet,&l)!=1||
    !bm_smem_local_plan(i->rd,&l,i->reuse_glink,&plan))goto done;
 static const uint16_t ids[3]={94,478,479};
 static const uint32_t bytes[3]={340,32,16384};
 uint32_t pos=l.uncached,loc[3];
 if(pos&7)goto done;
 for(unsigned j=0;j<plan.count;j++){
  uint32_t n=(bytes[j]+7)&~7u;
  if(pos>l.cached||16+n>l.cached-pos)goto done;
  loc[j]=l.offset+pos+16;pos+=16+n;
 }
 s->attempted=1;
 static const unsigned char zero[128]={0};
 uint32_t at=l.uncached;
 for(unsigned j=0;j<plan.count;j++){
  uint32_t n=(bytes[j]+7)&~7u;
  unsigned char h[16]={0};p16(h,0xa5a5);p16(h+2,ids[j]);p32(h+4,n);p16(h+8,n-bytes[j]);
  if(!write(i,l.offset+at,h,sizeof h)){r=BM_IO;goto done;}
  for(uint32_t k=0;k<n;k+=sizeof zero){
   size_t len=n-k;if(len>sizeof zero)len=sizeof zero;
   if(!write(i,loc[j]+k,zero,len)){r=BM_IO;goto done;}
  }
  at+=16+n;
 }
 /* Prepare owned SMP2P TX; only feature set 0, no SSR-ack advertised.
  * Publish version last, then publish all newly constructed entries with
  * a single uncached-free pointer update while still holding the lock. */
 unsigned char h[40]={0};
 p32(h,0x504d5324);p16(h+8,0);p16(h+10,5);p16(h+12,16);p16(h+14,1);
 const char name[]="master-kernel";for(unsigned j=0;j<sizeof name;j++)h[20+j]=(unsigned char)name[j];
 unsigned char one=1,end[4];p32(end,pos);
 if(!write(i,loc[0],h,sizeof h)||!i->sync(i->ctx)||!write(i,loc[0]+4,&one,1)||
    !i->sync(i->ctx)){r=BM_IO;goto done;}
 /* Revalidate before making the new item(s) discoverable. */
 struct bm_smem_layout prior={0};struct bm_smem_local_plan again={0};
 if(bm_smem_scan(i->rd,quiet,&prior)!=1||prior.offset!=l.offset||
    prior.uncached!=l.uncached||prior.cached!=l.cached||
    prior.item[2].offset!=l.item[2].offset||prior.item[3].offset!=l.item[3].offset||
    !bm_smem_local_plan(i->rd,&prior,i->reuse_glink,&again)||
    again.count!=plan.count||again.bytes!=plan.bytes){r=BM_DRIFT;goto done;}
 if(!write(i,l.offset+12,end,4)||!i->sync(i->ctx)){r=BM_IO;goto done;}
 struct bm_smem_layout check={0};
 if(bm_smem_scan(i->rd,quiet,&check)!=1||check.uncached!=pos||
    check.item[0].offset!=loc[0]||check.item[0].size!=340||
    check.item[2].offset!=(plan.count==1?l.item[2].offset:loc[1])||check.item[2].size!=32||
    check.item[3].offset!=(plan.count==1?l.item[3].offset:loc[2])||check.item[3].size!=16384||
    check.item[1].size||check.item[4].size){r=BM_DRIFT;goto done;}
 r=BM_OK;
done:
 if(!i->unlock(i->ctx)){s->failed=1;return BM_IO;}
 if(r){if(s->attempted)s->failed=1;return r;}
 if(!i->live(i->ctx)||!i->kick_smp2p(i->ctx)){s->failed=1;return BM_IO;}
 s->done=1;return BM_OK;
}

int bm_smem_lock_acquire(struct bm_smem_hwlock *s,const struct bm_io *i){
 if(!s||s->held||s->failed||!i||!i->rd||!i->wr||!i->now||!i->budget)return BM_DENIED;
 uint64_t start=i->now(i->ctx);
 for(unsigned n=0;n<200000;n++){
  uint32_t v;
  if(!i->rd(i->ctx,BM_SMEM_LOCK,&v)){s->failed=1;return BM_IO;}
  if(v==1){s->failed=1;return BM_DRIFT;} /* stale APSS owner; never steal */
  if(v==0){
   if(!i->wr(i->ctx,BM_SMEM_LOCK,1)||!i->rd(i->ctx,BM_SMEM_LOCK,&v)){s->failed=1;return BM_IO;}
   if(v==1){s->held=1;return BM_OK;}
  }
  uint64_t now=i->now(i->ctx);if(now<start||now-start>=i->budget)return BM_TIMEOUT;
 }
 return BM_TIMEOUT;
}
int bm_smem_lock_release(struct bm_smem_hwlock *s,const struct bm_io *i){
 uint32_t v;
 if(!s||!s->held||s->failed||!i||!i->rd||!i->wr)return BM_DENIED;
 /* A different remote may grab it immediately after release. Do not
  * demand a zero readback (or release a second time). */
 if(!i->rd(i->ctx,BM_SMEM_LOCK,&v)||v!=1||!i->wr(i->ctx,BM_SMEM_LOCK,0)){
  s->failed=1;return BM_IO;
 }
 s->held=0;return BM_OK;
}
