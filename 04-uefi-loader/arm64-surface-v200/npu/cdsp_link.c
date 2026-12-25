#include "cdsp_link.h"
static int quiet(const char *s,uint64_t v){(void)s;(void)v;return 1;}
static uint32_t le32(const unsigned char *p){
 return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static void put(unsigned char *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));}
static int eq(const unsigned char *a,const unsigned char *b,size_t n){for(size_t i=0;i<n;i++)if(a[i]!=b[i])return 0;return 1;}
int bm_ready_sample(bm_smem_read rd,uint32_t *state,int *present){
 struct bm_smem_layout s={0};
 unsigned char a[340],b[340];uint32_t v;
 if(!rd||!state||!present)return BM_DENIED;
 if(bm_smem_scan(rd,quiet,&s)!=1)return BM_IO;
 if(!s.item[1].size){*present=0;*state=0;return BM_OK;}
 size_t n=s.item[1].size;
 if(n>sizeof a)n=sizeof a;
 if(n<20||!rd(s.item[1].offset,a,n)||!rd(s.item[1].offset,b,n))return BM_IO;
 if(!eq(a,b,n)||!bm_smp2p(a,n,5,0,&v))return BM_DRIFT;
 *state=v;*present=1;return BM_OK;
}
int bm_ready_observe(bm_smem_read rd,struct bm_ready_observation *o){
 if(!rd||!o)return BM_DENIED;
 if(o->samples!=UINT32_MAX)o->samples++;
 struct bm_smem_layout s={0};unsigned char a[340],b[340];
 int rc=bm_smem_scan(rd,quiet,&s);
 if(rc<0)return BM_IO;
 if(!rc)return BM_READY_PENDING; /* unstable layout: no writes */
 o->item_size=s.item[1].size;o->present=0;o->state=0;
 o->header_version=0;o->valid_entries=0;
 if(!o->item_size)return BM_READY_PENDING;
 size_t n=o->item_size;if(n>sizeof a)n=sizeof a;
 if(n<20)return BM_DRIFT;
 if(!rd(s.item[1].offset,a,n)||!rd(s.item[1].offset,b,n))return BM_IO;
 if(!eq(a,b,n))return BM_READY_PENDING;
 o->header_version=a[4];o->valid_entries=(uint32_t)a[14]|(uint32_t)a[15]<<8;
 /* Linux publishes version last; version 0 is not a valid state. */
 if(!a[4])return BM_READY_PENDING;
 if(le32(a)!=0x504d5324||a[4]!=1||a[8]!=5||a[9]||a[10]||a[11]||
    a[12]!=16||a[13]||o->valid_entries>16||n<20+20*o->valid_entries)return BM_DRIFT;
 if(!o->valid_entries)return BM_READY_PENDING;
 static const unsigned char name[]="slave-kernel";
 unsigned found=0;
 for(unsigned j=0;j<o->valid_entries;j++)if(eq(a+20+20*j,name,sizeof name))found++;
 if(!found)return BM_READY_PENDING;
 if(found!=1||!bm_smp2p(a,n,5,0,&o->state))return BM_DRIFT;
 o->present=1;
 return BM_OK;
}
int bm_ready_arm(struct bm_ready *r,bm_smem_read rd){
 uint32_t v;int p;
 if(!r||r->armed||r->seen||r->failed)return BM_DENIED;
 int rc=bm_ready_sample(rd,&v,&p);
 if(rc||(p&&(v&3))){r->failed=1;return rc?rc:BM_DRIFT;}
 r->armed=1;return BM_OK;
}
int bm_ready_check(struct bm_ready *r,bm_smem_read rd){
 uint32_t v;int p;
 if(!r||!r->armed||r->seen||r->failed)return BM_DENIED;
 int rc=bm_ready_sample(rd,&v,&p);
 if(rc||!p||(v&3)!=2){r->failed=1;return rc?rc:BM_DRIFT;}
 r->seen=1;return BM_OK;
}
/* Pre-PAS snapshot: no RX or SMP2P publication and all active
 * descriptor words idle. Never accept a pre-existing remote allocation. */
int bm_ready_arm_peer(struct bm_ready *r,bm_smem_read rd){
 struct bm_smem_layout sm={0};unsigned char a[16],b[16];
 if(!r||!rd||!r->armed||r->failed||r->peer_armed)return BM_DENIED;
 if(bm_smem_scan(rd,quiet,&sm)!=1||sm.item[1].size||sm.item[4].size||
    sm.item[2].size!=32||sm.item[3].size!=16384||((sm.item[2].offset|sm.item[3].offset)&7))return BM_DRIFT;
 if(!rd(sm.item[2].offset,a,16)||!rd(sm.item[2].offset,b,16))return BM_IO;
 if(!eq(a,b,16)||le32(a)||le32(a+4)||le32(a+8)||le32(a+12))return BM_DRIFT;
 r->peer_desc=sm.item[2].offset;r->peer_tx=sm.item[3].offset;r->peer_armed=1;
 return BM_OK;
}
int bm_ready_peer(struct bm_ready *r,bm_smem_read rd,unsigned notified){
 struct bm_smem_layout sm={0};unsigned char a[16],b[16],v[8],w[8];
 if(!r||!rd||!r->armed||!r->peer_armed||r->failed||r->seen||!notified)return BM_DENIED;
 int scan=bm_smem_scan(rd,quiet,&sm);
 if(scan<0)return BM_IO;
 if(!scan||sm.item[1].size||!sm.item[4].size)return BM_READY_PENDING;
 if(sm.item[2].offset!=r->peer_desc||sm.item[3].offset!=r->peer_tx||
    sm.item[2].size!=32||sm.item[3].size!=16384||sm.item[4].size!=16384||
    (sm.item[4].offset&7))return BM_DRIFT;
 if(!rd(r->peer_desc,a,16)||!rd(r->peer_desc,b,16))return BM_IO;
 if(!eq(a,b,16))return BM_READY_PENDING;
 uint32_t h=le32(a+12),used,free;
 if(le32(a)||le32(a+4)||le32(a+8)||!bm_glink_ring(16384,h,0,&used,&free))return BM_DRIFT;
 r->peer_head=h;r->peer_word=0;r->peer_param=0;
 /* An empty fresh FIFO may wait for our VERSION. If there is already
  * data, the initial record must be a real GLINK v1 VERSION. */
 if(h){
  if(h<8)return BM_READY_PENDING;
  if(!rd(sm.item[4].offset,v,8)||!rd(sm.item[4].offset,w,8))return BM_IO;
  if(!eq(v,w,8))return BM_READY_PENDING;
  r->peer_word=le32(v);r->peer_param=le32(v+4);
  if(r->peer_word!=0x10000)return BM_DRIFT;
 }
 if(r->peer_candidate&&r->peer_rx!=sm.item[4].offset)return BM_DRIFT;
 r->peer_rx=sm.item[4].offset;r->peer_candidate=1;return BM_OK;
}
static int ready_live(struct bm_link *s,const struct bm_link_io *i);
static int layout_live(struct bm_link *s,const struct bm_link_io *i);
static int io_valid(const struct bm_link_io *i){
 return i&&i->rd&&i->wr&&i->sync&&i->kick&&i->live&&i->now&&i->budget;
}
static int read32(const struct bm_link_io *i,uint32_t off,uint32_t *v){
 unsigned char b[4];
 if(!i->sync(i->ctx)||!i->rd(off,b,4))return 0;
 *v=le32(b);return 1;
}
static int write_bytes(const struct bm_link_io *i,uint32_t off,const void *p,size_t n){
 return i->live(i->ctx)&&i->wr(i->ctx,off,p,n);
}
static int write32(const struct bm_link_io *i,uint32_t off,uint32_t v){
 unsigned char b[4];put(b,v);return write_bytes(i,off,b,4);
}
struct pipe {uint32_t tail,head,base,size;};
static int indices(const struct bm_link_io *i,const struct pipe *p,uint32_t *h,uint32_t *t,uint32_t *used,uint32_t *free){
 return read32(i,p->head,h)&&read32(i,p->tail,t)&&bm_glink_ring(p->size,*h,*t,used,free);
}
static int ring_read(const struct bm_link_io *i,const struct pipe *p,uint32_t at,unsigned char *b,uint32_t n){
 uint32_t first=p->size-at;if(first>n)first=n;
 return i->rd(p->base+at,b,first)&&(n==first||i->rd(p->base,b+first,n-first));
}
static int ring_write(const struct bm_link_io *i,const struct pipe *p,uint32_t at,const unsigned char *b,uint32_t n){
 uint32_t first=p->size-at;if(first>n)first=n;
 return write_bytes(i,p->base+at,b,first)&&(n==first||write_bytes(i,p->base,b+first,n-first));
}
static int send(const struct bm_link_io *i,const struct pipe *p,const unsigned char *b,uint32_t n){
 uint32_t h,t,u,f,check;
 if(!indices(i,p,&h,&t,&u,&f)||n>f)return BM_DRIFT;
 if(!ring_write(i,p,h,b,n)||!i->sync(i->ctx)||
    !read32(i,p->head,&check)||check!=h||
    !write32(i,p->head,(h+n)%p->size)||!i->sync(i->ctx)||!i->kick(i->ctx))return BM_IO;
 return BM_OK;
}
static int control(const struct bm_link_io *i,const struct pipe *p,unsigned cmd,unsigned id){
 unsigned char b[8]={0};put(b,cmd|(id<<16));return send(i,p,b,8);
}
static int with_param(const struct bm_link_io *i,const struct pipe *p,unsigned cmd,unsigned id,uint32_t param){
 unsigned char b[8];put(b,cmd|(id<<16));put(b+4,param);return send(i,p,b,8);
}
static int collect_intents(struct bm_link *s,const unsigned char *b,unsigned count){
 if(!count||count>BM_LINK_INTENTS-s->nintents)return 0;
 for(unsigned j=0;j<count;j++){
  uint32_t bytes=le32(b+8+8*j),id=le32(b+12+8*j);
  if(!bytes||id>INT32_MAX)return 0;
  for(unsigned k=0;k<s->nintents;k++)if(s->intents[k].id==id)return 0;
  s->intents[s->nintents++]=(struct bm_link_intent){id,bytes};
 }
 return 1;
}
/* Linux binding name plus two narrowly scoped, experimental OEM candidates.
 * Candidate names are NEVER transmitted speculatively; peer must advertise
 * the exact NUL-terminated name before selecting it. Capability RPC is
 * still required to prove the expected service, not merely the name. */
static const unsigned char name[]="fastrpcglink-apps-dsp";
static const unsigned char name_apps[]="fastrpcglink-apps";
static const unsigned char name_cdsp[]="fastrpcglink-cdsp";
static unsigned channel(const unsigned char *p,unsigned len){
 if(len==sizeof name&&eq(p,name,len))return 1;
 if(len==sizeof name_apps&&eq(p,name_apps,len))return 2;
 if(len==sizeof name_cdsp&&eq(p,name_cdsp,len))return 3;
 return 0;
}
static int open_req(const struct bm_link_io *i,const struct pipe *p,unsigned kind){
 const unsigned char *n=name;unsigned len=sizeof name;
 if(kind==2){n=name_apps;len=sizeof name_apps;}
 else if(kind==3){n=name_cdsp;len=sizeof name_cdsp;}
 else if(kind!=1)return BM_DENIED;
 unsigned char b[40]={0};put(b,2|(1u<<16));put(b+4,len);
 for(unsigned j=0;j<len;j++)b[8+j]=n[j];
 return send(i,p,b,(8+len+7)&~7u);
}
static int open_observe(struct bm_link *s,const unsigned char *b,unsigned id,uint32_t param){
 unsigned len=param&65535;
 /* OPEN's low16 length includes NUL; high16 may carry priority.
  * Do not accept embedded NULs, control characters or duplicate IDs. */
 if(!id||len<2||len>32||b[8+len-1])return 0;
 for(unsigned j=0;j+1<len;j++)if(b[8+j]<0x21||b[8+j]>0x7e)return 0;
 s->open_id=id;s->open_param=param;
 for(unsigned j=0;j<33;j++){
  char c=j<len?(char)b[8+j]:0;s->last_open[j]=c;
  if(!s->open_count)s->first_open[j]=c;
 }
 if(s->open_count!=UINT32_MAX)s->open_count++;
 return 1;
}
static int unbound_open(struct bm_link *s,unsigned id){
 if(id==s->remote||s->nunbound==BM_LINK_UNBOUND)return 0;
 for(unsigned j=0;j<s->nunbound;j++)if(s->unbound[j]==id)return 0;
 s->unbound[s->nunbound++]=(uint16_t)id;
 return 1;
}
static int unbound_id(const struct bm_link *s,unsigned id){
 for(unsigned j=0;j<s->nunbound;j++)if(s->unbound[j]==id)return 1;
 return 0;
}
static int fail_at(struct bm_link *s,int rc,unsigned line){s->failed=1;s->fail_line=line;return rc;}
#define failed(s,rc) fail_at((s),(rc),__LINE__)
/* Linux v6.18 qcom_glink_handle_intent() advances non-existing-channel
 * INTENT metadata. Never bind/ACK a foreign service or borrow its intent.
 * Native CDSP link only; bound the number of discarded passive records. */
static int foreign_metadata(struct bm_link *s,unsigned cmd,unsigned id,const unsigned char *b,unsigned param){
 if(!s->peer_candidate||!id||id==s->remote||s->foreign_count>=128)return 0;
 if(cmd!=5&&cmd!=15)return 0;
 if(cmd==5){
  if(!param||param>BM_LINK_INTENTS)return 0;
  for(unsigned j=0;j<param;j++)if(!le32(b+8+8*j)||le32(b+12+8*j)>INT32_MAX)return 0;
 }
 s->foreign_count++;s->foreign_id=id;return 1;
}
static void observe_intent(struct bm_link *s,const unsigned char *b){
 s->intent_size=le32(b+8);s->intent_id=le32(b+12);
}
static int expired(const struct bm_link_io *i,uint64_t start){
 uint64_t n=i->now(i->ctx);return n<start||n-start>=i->budget;
}
int bm_link_wait_peer(struct bm_link *s,const struct bm_ready *r,const struct bm_link_io *i){
 if(!s||s->started||s->failed||!r||!r->armed||(!r->seen&&!r->peer_candidate)||r->failed||!io_valid(i))return BM_DENIED;
 uint64_t start=i->now(i->ctx);
 for(unsigned j=0;j<200000;j++){
  if(!i->live(i->ctx)||!i->sync(i->ctx))return BM_IO;
  struct bm_ready_observation o={0};
  int rc=bm_ready_observe(i->rd,&o);
  if(rc<0)return rc;
  if(rc==BM_OK&&(o.state&3)!=2)return BM_DRIFT;
  if(r->peer_candidate&&o.item_size&&rc!=BM_OK)return BM_DRIFT;
  struct bm_smem_layout sm={0};
  int scan=bm_smem_scan(i->rd,quiet,&sm);
  if(scan<0)return BM_IO;
  if(scan==1){
   s->peer_rx_size=sm.item[4].size;
   if(sm.item[2].size!=32||sm.item[3].size!=16384||
      ((sm.item[2].offset|sm.item[3].offset)&7))return BM_DRIFT;
   if(s->peer_rx_size&&(s->peer_rx_size!=16384||(sm.item[4].offset&7)))return BM_DRIFT;
   if(s->peer_rx_size&&(rc==BM_OK||(r->peer_candidate&&!o.item_size))){
    if(r->peer_candidate&&(sm.item[2].offset!=r->peer_desc||sm.item[3].offset!=r->peer_tx||sm.item[4].offset!=r->peer_rx))return BM_DRIFT;
    return BM_OK;
   }
  }
  if(expired(i,start))return BM_TIMEOUT;
 }
 return BM_TIMEOUT;
}
int bm_link_connect(struct bm_link *s,const struct bm_ready *r,const struct bm_link_io *i){
 if(!s)return BM_DENIED;
 if(s->failed)return BM_QUARANTINED;
 if(s->started||!r||!r->armed||(!r->seen&&!r->peer_candidate)||r->failed||!io_valid(i)||!i->live(i->ctx))return BM_DENIED;
 uint32_t ready_state;int ready_present;
 if(bm_ready_sample(i->rd,&ready_state,&ready_present)!=BM_OK||
    (ready_present?(ready_state&3)!=2:!r->peer_candidate))return BM_DENIED;
 struct bm_smem_layout sm={0};
 if(bm_smem_scan(i->rd,quiet,&sm)!=1||sm.item[2].size!=32||
    sm.item[3].size!=16384||sm.item[4].size!=16384||
    ((sm.item[2].offset|sm.item[3].offset|sm.item[4].offset)&7))return BM_DENIED;
 if(r->peer_candidate&&(!r->peer_armed||sm.item[2].offset!=r->peer_desc||sm.item[3].offset!=r->peer_tx||sm.item[4].offset!=r->peer_rx))return BM_DRIFT;
 /* Actual SMEM descriptor words: TX tail/head, RX tail/head. No reset.
  * The existing parser proves nonoverlapping entries and partition extents. */
 struct pipe tx={sm.item[2].offset,sm.item[2].offset+4,sm.item[3].offset,sm.item[3].size};
 struct pipe rx={sm.item[2].offset+8,sm.item[2].offset+12,sm.item[4].offset,sm.item[4].size};
 uint32_t h,t,u,f;
 if(!indices(i,&tx,&h,&t,&u,&f)||h||t||!indices(i,&rx,&h,&t,&u,&f)||t)return BM_DRIFT;
 /* Start from fresh local indices. Peer may already have queued VERSION.
  * Version 1, features 0 (intent-based, NOT intentless). */
 s->peer_candidate=r->peer_candidate;s->peer_ready_seen=!!ready_present;
 s->started=1;s->desc=sm.item[2].offset;s->tx=sm.item[3].offset;s->rx=sm.item[4].offset;
 uint64_t start=i->now(i->ctx);
 int rc=control(i,&tx,0,1);if(rc)return failed(s,rc);
 unsigned version_ack=0,peer_version=0,opened=0,open_ack=0,peer_open_ack=0,reoffer=0;
 for(unsigned polls=0;polls<200000;polls++){
  if(!i->live(i->ctx))return failed(s,BM_DENIED);
  if(s->peer_candidate&&!layout_live(s,i))return failed(s,BM_DRIFT);
  if(expired(i,start))return failed(s,BM_TIMEOUT);
  if(!indices(i,&rx,&h,&t,&u,&f))return failed(s,BM_IO);
  if(u<8){
   /* Native alternate: allow the remote-initiated OPEN dance first.
    * If peer remains passive, try the known Linux name ONCE, before
    * any RPC, with remaining deadline. Never switch a live local ID. */
   if(s->peer_candidate&&peer_version&&version_ack&&!opened){
    uint64_t now=i->now(i->ctx);
    if(now>=start&&now-start>=i->budget/4){
     s->channel_kind=1;rc=open_req(i,&tx,1);if(rc)return failed(s,rc);opened=1;s->neg_flags|=4;
    }
   }
   continue;
  }
  unsigned char b[8+8*BM_LINK_INTENTS],again[8+8*BM_LINK_INTENTS];
  if(!ring_read(i,&rx,t,b,8))return failed(s,BM_IO);
  uint32_t word=le32(b),param=le32(b+4);unsigned cmd=word&65535,id=word>>16,n=8;
  s->last_command=word;s->last_param=param;
  if(cmd==2){unsigned len=param&65535;if(!len||len>32)return failed(s,BM_DRIFT);n=(8+len+7)&~7u;}
  if(cmd==5){if(!param||param>BM_LINK_INTENTS)return failed(s,BM_DRIFT);n=8+8*param;}
  if(u<n)continue; /* peer has not published a complete record */
  if(!ring_read(i,&rx,t,b,n)||!i->sync(i->ctx)||!ring_read(i,&rx,t,again,n)||!eq(b,again,n)||
     le32(b)!=word||le32(b+4)!=param)return failed(s,BM_DRIFT);
  switch(cmd){
   case 0: if(id!=1)return failed(s,BM_DRIFT);peer_version=1;s->peer_features=param;s->neg_flags|=1;rc=control(i,&tx,1,1);break;
   case 1:
    if(id!=1)return failed(s,BM_DRIFT);
    if(param){
     if(!s->peer_candidate||!peer_version||version_ack||reoffer||(param&~s->peer_features))return failed(s,BM_DRIFT);
     reoffer=1;s->neg_flags|=32;rc=control(i,&tx,0,1);break;
    }
    version_ack=1;s->neg_flags|=2;rc=BM_OK;break;
   case 2:{
    if(!open_observe(s,b,id,param)||!peer_version||(!version_ack&&!s->peer_candidate)||unbound_id(s,id))return failed(s,BM_DRIFT);
    unsigned kind=channel(b+8,param&65535);
    if(!s->peer_candidate&&kind!=1)return failed(s,BM_DRIFT);
    if(!kind){
     /* Like an unbound rpmsg device: consume only a well-formed OPEN,
      * no OPEN_ACK, no local channel, no intent or payload. */
     if(!s->peer_candidate||!unbound_open(s,id))return failed(s,BM_DRIFT);
     rc=BM_OK;break;
    }
    if(s->remote||(opened&&kind!=s->channel_kind))return failed(s,BM_DRIFT);
    s->channel_kind=kind;s->remote=(uint16_t)id;s->neg_flags|=8;
    rc=BM_OK;break;
   }
   case 4: if(!opened||id!=1||param||open_ack)return failed(s,BM_DRIFT);open_ack=1;s->neg_flags|=16;rc=BM_OK;break;
   case 5:
    observe_intent(s,b);
    if(id!=s->remote){if(!foreign_metadata(s,cmd,id,b,param))return failed(s,BM_DRIFT);}
    else if(!opened||!s->remote||!collect_intents(s,b,param))return failed(s,BM_DRIFT);
    rc=BM_OK;break;
   case 15: if((!s->remote||id!=s->remote)&&!foreign_metadata(s,cmd,id,b,param))return failed(s,BM_DRIFT);rc=BM_OK;break;
   case 13: if(id||param)return failed(s,BM_DRIFT);rc=BM_OK;break;
   default: return failed(s,BM_DRIFT); /* do not consume unknown/data */
  }
  if(rc)return failed(s,rc);
  uint32_t current;
  if(!read32(i,rx.tail,&current)||current!=t||!write32(i,rx.tail,(t+n)%rx.size)||!i->sync(i->ctx))return failed(s,BM_IO);
  if(cmd==13&&!i->kick(i->ctx))return failed(s,BM_IO);
  if(peer_version&&version_ack&&s->remote&&!peer_open_ack){
   rc=control(i,&tx,4,s->remote);if(rc)return failed(s,rc);peer_open_ack=1;
  }
  if(peer_version&&version_ack&&!opened&&(!s->peer_candidate||s->remote)){
   if(!s->channel_kind)s->channel_kind=1;
   rc=open_req(i,&tx,s->channel_kind);if(rc)return failed(s,rc);opened=1;s->neg_flags|=4;
  }
  if(opened&&open_ack&&s->remote&&peer_open_ack){s->connected=1;return BM_OK;}
 }
 return failed(s,BM_TIMEOUT);
}


/* A narrow, sequential FastRPC data transfer. Packet lengths are fixed by
 * the wire ABI; larger / fragmented records are not accepted. Remote intent
 * advertisements carry (size,id) pairs; choose one adequate intent, never
 * reuse. Only publish local TX head and RX tail. */
static int pick(const struct bm_link *s){
 int best=-1;uint32_t capacity=UINT32_MAX;
 for(unsigned j=0;j<s->nintents;j++){
  if(s->intents[j].bytes>=BM_RPC_REQUEST&&s->intents[j].bytes<=capacity){
   best=(int)j;capacity=s->intents[j].bytes;
  }
 }
 return best;
}
static int lease(const struct bm_rpc_dma *d,const struct bm_rpc_call *r){
 return d&&r&&d->cpu&&d->bus==r->bus&&d->bytes==r->bytes&&d->bytes&&
  d->bytes<=UINTPTR_MAX-(uintptr_t)d->cpu&&
  !(((uintptr_t)d->cpu|d->bus|d->bytes)&4095)&&d->valid&&d->to_device&&d->from_device&&
  d->valid(d->ctx,d->cpu,d->bus,d->bytes);
}
static int disjoint(uint64_t a,uint64_t n,uint64_t b,uint64_t m){
 return a<=UINT64_MAX-n&&b<=UINT64_MAX-m&&(a+n<=b||b+m<=a);
}
static int outside(const struct bm_rpc_dma *d,const void *p,size_t n){
 return p&&disjoint((uintptr_t)d->cpu,d->bytes,(uintptr_t)p,n);
}
static int ready_live(struct bm_link *s,const struct bm_link_io *i){
 uint32_t rv;int present;
 int rc=BM_IO;
 for(unsigned j=0;j<(s->peer_candidate?4u:1u);j++){
  rc=bm_ready_sample(i->rd,&rv,&present);
  if(rc!=BM_IO)break;
  if(!i->live(i->ctx)||!i->sync(i->ctx))return 0;
 }
 if(rc!=BM_OK)return 0;
 if(present){if((rv&3)!=2)return 0;s->peer_ready_seen=1;return 1;}
 return s->peer_candidate&&!s->peer_ready_seen;
}
static int layout_live(struct bm_link *s,const struct bm_link_io *i){
 struct bm_smem_layout sm={0};
 if(!ready_live(s,i))return 0;
 int scan=0;
 for(unsigned j=0;j<(s->peer_candidate?4u:1u);j++){
  scan=bm_smem_scan(i->rd,quiet,&sm);
  if(scan)break;
  if(!i->live(i->ctx)||!i->sync(i->ctx))return 0;
 }
 return scan==1&&sm.item[2].size==32&&sm.item[3].size==16384&&
  sm.item[4].size==16384&&sm.item[2].offset==s->desc&&sm.item[3].offset==s->tx&&sm.item[4].offset==s->rx;
}
static unsigned active(const struct bm_link *s){return s->slot[0].active+s->slot[1].active;}
static unsigned sent_pending(const struct bm_link *s){
 unsigned n=0;for(unsigned j=0;j<2;j++)if(s->slot[j].active&&!s->slot[j].reply)n++;return n;
}
static unsigned rx_capacity(const struct bm_link *s){return s->peer_candidate?BM_RPC_RESPONSE_V2:BM_RPC_RESPONSE;}
static unsigned rx_available(const struct bm_link *s){
 unsigned n=0;for(unsigned j=0;j<BM_LINK_RX_INTENTS;j++)n+=!!s->rx_intent[j];return n;
}
static int advertise(struct bm_link *s,const struct bm_link_io *i,const struct pipe *tx){
 unsigned j=0;while(j<BM_LINK_RX_INTENTS&&s->rx_intent[j])j++;
 if(j==BM_LINK_RX_INTENTS||s->issued_intents==UINT32_MAX)return BM_DRIFT;
 unsigned char adv[16];uint32_t id=++s->issued_intents;
 put(adv,5|(1u<<16));put(adv+4,1);put(adv+8,rx_capacity(s));put(adv+12,id);
 s->rx_intent[j]=id;return send(i,tx,adv,sizeof adv);
}
static int extra_valid(const struct bm_rpc_dma *d){
 return d&&d->cpu&&d->bus&&d->bytes&&d->bytes<=3u*1024u*1024u&&
  d->bytes<=UINTPTR_MAX-(uintptr_t)d->cpu&&d->bytes<=UINT64_MAX-d->bus&&
  !(((uintptr_t)d->cpu|d->bus|d->bytes)&4095)&&d->valid&&d->to_device&&d->from_device&&
  d->valid(d->ctx,d->cpu,d->bus,d->bytes);
}
static int separate(const struct bm_rpc_dma *a,const struct bm_rpc_dma *b){
 return disjoint((uintptr_t)a->cpu,a->bytes,(uintptr_t)b->cpu,b->bytes)&&disjoint(a->bus,a->bytes,b->bus,b->bytes);
}
static int begin(struct bm_link *s,const struct bm_link_io *i,unsigned k,
 const struct bm_rpc_call *c,const struct bm_rpc_dma *d,unsigned held,const struct bm_rpc_dma *extra){
 if(!s)return BM_DENIED;
 if(s->failed)return BM_QUARANTINED;
 if(k>=2||held>1||s->slot[k].active||!s->connected||!s->remote||
    !io_valid(i)||!i->live(i->ctx)||!lease(d,c)||
    !outside(d,s,sizeof *s)||!outside(d,i,sizeof *i)||!outside(d,c,sizeof *c)||!outside(d,d,sizeof *d)||
    s->last_context>=255||((c->context>>4)<=s->last_context))return BM_DENIED;
 const struct bm_link_slot *other=&s->slot[1-k];
 if(other->active&&((held&&other->held)||
    !disjoint((uintptr_t)d->cpu,d->bytes,(uintptr_t)other->dma.cpu,other->dma.bytes)||
    !disjoint(d->bus,d->bytes,other->dma.bus,other->dma.bytes)))return BM_DENIED;
 if(other->active&&other->extra.bytes&&!separate(d,&other->extra))return BM_DENIED;
 if(extra&&(!held||k!=1||c->handle!=7||c->scalars!=0x06020200||!extra_valid(extra)||
   !separate(d,extra)||!outside(extra,s,sizeof *s)||!outside(extra,i,sizeof *i)||
   !outside(extra,c,sizeof *c)||!outside(extra,d,sizeof *d)||!outside(extra,extra,sizeof *extra)||
   (other->active&&(!separate(extra,&other->dma)||(other->extra.bytes&&!separate(extra,&other->extra))))))return BM_DENIED;
 struct bm_link_slot q={0};if(!bm_rpc_encode(c,q.wire))return BM_DENIED;
 if(!layout_live(s,i))return failed(s,BM_DRIFT);
 if(!d->to_device(d->ctx)||!lease(d,c))return failed(s,BM_IO);
 if(extra){if(!extra->to_device(extra->ctx)||!extra_valid(extra))return failed(s,BM_IO);q.extra=*extra;}
 q.call=*c;q.dma=*d;q.active=1;q.held=held;q.start=q.progress=i->now(i->ctx);
 s->slot[k]=q;s->last_context=(uint32_t)(c->context>>4);s->invoked=1;s->complete=0;
 struct pipe tx={s->desc,s->desc+4,s->tx,16384};
 unsigned n=rx_available(s);
 if(n<sent_pending(s)){int rc=advertise(s,i,&tx);if(rc)return failed(s,rc);}
 return BM_OK;
}
int bm_link_begin(struct bm_link *s,const struct bm_link_io *i,unsigned k,
 const struct bm_rpc_call *c,const struct bm_rpc_dma *d,unsigned held){return begin(s,i,k,c,d,held,0);}
int bm_link_begin_mapped(struct bm_link *s,const struct bm_link_io *i,const struct bm_rpc_call *c,
 const struct bm_rpc_dma *d,const struct bm_rpc_dma *extra){
 if(!extra)return BM_DENIED;
 return begin(s,i,1,c,d,1,extra);
}
static int module_open(const struct bm_link *s,unsigned k){
 const struct bm_link_slot *q=&s->slot[k];
 return k==0&&s->peer_candidate&&s->service&&q->active&&!q->held&&q->call.handle==8&&q->call.scalars==0x02020200;
}
static int slot_timeout(struct bm_link *s,unsigned k){
 s->timeout_slot=k+1;s->timeout_context=(uint32_t)s->slot[k].call.context;
 return failed(s,BM_TIMEOUT);
}
int bm_link_pump(struct bm_link *s,const struct bm_link_io *i){
 if(!s)return BM_DENIED;
 if(s->failed)return BM_QUARANTINED;
 if(!active(s)||!io_valid(i))return BM_DENIED;
 if(!i->live(i->ctx))return failed(s,BM_DENIED);
 if(s->peer_candidate&&!layout_live(s,i))return failed(s,BM_DRIFT);
 for(unsigned j=0;j<2;j++){
  struct bm_link_slot *q=&s->slot[j];if(!q->active||q->ready)continue;
  if(!lease(&q->dma,&q->call)||(q->extra.bytes&&!extra_valid(&q->extra)))return failed(s,BM_DENIED);
  if(!(q->held&&q->sent&&q->txdone)){
   int timeout=module_open(s,j)&&q->sent&&q->txdone?
    bm_link_open_expired(i->now(i->ctx),q->start,q->progress,i->budget):expired(i,q->start);
   if(timeout)return slot_timeout(s,j);
  }
 }
 struct pipe tx={s->desc,s->desc+4,s->tx,16384},rx={s->desc+8,s->desc+12,s->rx,16384};
 uint32_t h,t,u,f;if(!indices(i,&rx,&h,&t,&u,&f))return failed(s,BM_IO);
 if(u>=8){
  unsigned char b[8+8*BM_LINK_INTENTS],again[8+8*BM_LINK_INTENTS];
  if(!ring_read(i,&rx,t,b,8))return failed(s,BM_IO);
  uint32_t word=le32(b),param=le32(b+4);unsigned cmd=word&65535,id=word>>16,n=8;
  s->last_command=word;s->last_param=param;
  if(cmd==5){if(!param||param>BM_LINK_INTENTS)return failed(s,BM_DRIFT);n=8+8*param;}
  if(cmd==2&&s->peer_candidate){unsigned len=param&65535;if(len<2||len>32)return failed(s,BM_DRIFT);n=(8+len+7)&~7u;}
  if(cmd==9){
   if(u<16)return BM_OK;
   if(!ring_read(i,&rx,t,b,16)||le32(b)!=word||le32(b+4)!=param)return failed(s,BM_DRIFT);
   s->response_size=le32(b+8);s->response_left=le32(b+12);
   if((s->response_size!=BM_RPC_RESPONSE&&
       !(s->peer_candidate&&s->response_size==BM_RPC_RESPONSE_V2))||s->response_left)return failed(s,BM_DRIFT);
   n=16+s->response_size;
  }
  if(u<n)return BM_OK;
  if(!ring_read(i,&rx,t,b,n)||!i->sync(i->ctx)||!ring_read(i,&rx,t,again,n)||!eq(b,again,n)||
    le32(b)!=word||le32(b+4)!=param)return failed(s,BM_DRIFT);
  s->rx_records++;
  if(cmd==5)observe_intent(s,b);
  if(cmd==9){s->response_size=le32(b+8);s->response_left=le32(b+12);s->response_context=le32(b+16);}
  unsigned foreign=cmd!=13&&!(cmd==2&&s->peer_candidate)&&id!=s->remote;
  if(foreign&&!foreign_metadata(s,cmd,id,b,param))return failed(s,BM_DRIFT);
  int rc=BM_OK;
  if(!foreign)switch(cmd){
   case 2:
    if(!s->peer_candidate||!open_observe(s,b,id,param)||channel(b+8,param&65535)||!unbound_open(s,id))return failed(s,BM_DRIFT);
    break;
   case 5:
    for(unsigned j=0;j<param;j++)for(unsigned k=0;k<2;k++)
     if(s->slot[k].active&&s->slot[k].sent&&!s->slot[k].txdone&&s->slot[k].remote_id==le32(b+12+8*j))return failed(s,BM_DRIFT);
    if(!collect_intents(s,b,param))return failed(s,BM_DRIFT);
    break;
   case 8: if(!s->requested||s->granted||param!=1)return failed(s,BM_DRIFT);s->granted=1;break;
   case 6: case 14:{
    unsigned j=0;while(j<2&&!(s->slot[j].active&&s->slot[j].sent&&!s->slot[j].txdone&&s->slot[j].remote_id==param))j++;
    if(j==2)return failed(s,BM_DRIFT);
    if(cmd==14){
     if(s->nintents==BM_LINK_INTENTS)return failed(s,BM_DRIFT);
     for(unsigned k=0;k<s->nintents;k++)if(s->intents[k].id==param)return failed(s,BM_DRIFT);
     s->intents[s->nintents++]=(struct bm_link_intent){param,s->slot[j].remote_bytes};
    }
    s->slot[j].txdone=1;break;
   }
   case 7:{
    /* Native peer asked for 24 bytes (BM959). Like Linux, grant
     * an additional bounded intent on request even if others exist.
     * No shared DMA allocation; these are small incoming wire packets. */
    unsigned available=rx_available(s);
    s->rx_req_size=param;
    int grant=s->peer_candidate?
     ((param==BM_RPC_RESPONSE||param==BM_RPC_RESPONSE_V2)&&sent_pending(s)&&available<BM_LINK_RX_INTENTS):
     (param==BM_RPC_RESPONSE&&available<sent_pending(s));
    if(grant){rc=advertise(s,i,&tx);if(rc)return failed(s,rc);s->rx_grants++;}
    else s->rx_denials++;
    rc=with_param(i,&tx,8,1,(uint32_t)grant);if(rc)return failed(s,rc);
    break;
   }
   case 9:{
    unsigned k=0;while(k<BM_LINK_RX_INTENTS&&s->rx_intent[k]!=param)k++;
    if(!param||k==BM_LINK_RX_INTENTS||le32(b+8)>rx_capacity(s)||le32(b+12))return failed(s,BM_DRIFT);
    unsigned j=0;int32_t rr=0;uint32_t flags=0,version=1;
    if(s->response_size==BM_RPC_RESPONSE_V2){
     s->response_flags=le32(b+28);s->response_version=le32(b+36);
    }else{s->response_flags=0;s->response_version=1;}
    while(j<2&&!(s->slot[j].active&&s->slot[j].sent&&!s->slot[j].reply&&
      (s->response_size==BM_RPC_RESPONSE_V2?
       bm_rpc_response_v2(b+16,BM_RPC_RESPONSE_V2,s->slot[j].call.context,&rr,&flags,&version):
       bm_rpc_response(b+16,BM_RPC_RESPONSE,s->slot[j].call.context,&rr))))j++;
    if(j==2)return failed(s,BM_DRIFT);
    s->rx_intent[k]=0;
    if(flags==1||flags==2){
     /* No polling-memory ABI admitted. A hint never releases DMA.
      * Wait for a correlated normal/complete signal within same budget. */
     if(s->slot[j].early>=8)return failed(s,BM_DRIFT);
     s->slot[j].early++;s->early_count++;
    }else{s->slot[j].reply=1;s->slot[j].response=rr;}
    break;
   }
   case 13:if(id||param)return failed(s,BM_DRIFT);break;
   case 15:break;
   default:return failed(s,BM_DRIFT);
  }
  uint32_t current;
  if(!read32(i,rx.tail,&current)||current!=t||!write32(i,rx.tail,(t+n)%rx.size)||!i->sync(i->ctx))return failed(s,BM_IO);
  if(cmd==13&&!i->kick(i->ctx))return failed(s,BM_IO);
  if(cmd==9){
   rc=with_param(i,&tx,6,1,param);if(rc)return failed(s,rc);
   if(s->peer_candidate&&rx_available(s)<sent_pending(s)){
    rc=advertise(s,i,&tx);if(rc)return failed(s,rc);
   }
  }
 }
 for(unsigned j=0;j<2;j++){
  struct bm_link_slot *q=&s->slot[j];
  if(!q->active||q->ready||!q->reply||!q->txdone)continue;
  if(!i->live(i->ctx)||!lease(&q->dma,&q->call)||(q->extra.bytes&&!extra_valid(&q->extra))||!q->dma.from_device(q->dma.ctx))return failed(s,BM_IO);
  q->ready=1;s->completed_calls++;
 }
 for(unsigned j=0;j<2;j++){
  struct bm_link_slot *q=&s->slot[j];if(!q->active||q->sent)continue;
  int pos=pick(s);
  if(pos>=0&&(!s->requested||s->granted)){
   uint32_t iid=s->intents[pos].id;
   unsigned char frame[16+BM_RPC_REQUEST]={0};
   put(frame,9|(1u<<16));put(frame+4,iid);put(frame+8,BM_RPC_REQUEST);
   for(unsigned k=0;k<BM_RPC_REQUEST;k++)frame[16+k]=q->wire[k];
   q->remote_id=iid;q->remote_bytes=s->intents[pos].bytes;
   s->intents[pos]=s->intents[--s->nintents];s->requested=s->granted=0;
   int rc=send(i,&tx,frame,sizeof frame);if(rc)return failed(s,rc);q->sent=1;s->tx_requests++;
  }else if(!s->requested&&!u){
   int rc=with_param(i,&tx,7,1,BM_RPC_REQUEST);if(rc)return failed(s,rc);s->requested=1;
  }
  break;
 }
 return BM_OK;
}
int bm_link_take(struct bm_link *s,const struct bm_link_io *i,unsigned k,int32_t *out){
 if(!s)return BM_DENIED;
 if(s->failed)return BM_QUARANTINED;
 if(k>=2||!s->slot[k].active||!io_valid(i)||!outside(&s->slot[k].dma,out,sizeof *out)||
    !disjoint((uintptr_t)s,sizeof *s,(uintptr_t)out,sizeof *out))return BM_DENIED;
 struct bm_link_slot *q=&s->slot[k];
 if(!q->ready)return 0;
 if(s->peer_candidate&&!layout_live(s,i))return failed(s,BM_DRIFT);
 if(!i->live(i->ctx)||!lease(&q->dma,&q->call)||(q->extra.bytes&&!extra_valid(&q->extra)))return failed(s,BM_DENIED);
 for(unsigned j=0;j<2;j++)if(s->slot[j].active&&
   ((j!=k&&!outside(&s->slot[j].dma,out,sizeof *out))||
    (s->slot[j].extra.bytes&&!outside(&s->slot[j].extra,out,sizeof *out))))return BM_DENIED;
 *out=q->response;*q=(struct bm_link_slot){0};s->complete=!active(s);return 1;
}
int bm_link_invoke(struct bm_link *s,const struct bm_link_io *i,const struct bm_rpc_call *call,
                   const struct bm_rpc_dma *d,int32_t *retval){
 if(!s)return BM_DENIED;
 if(s->failed)return BM_QUARANTINED;
 if(s->servicing||s->slot[0].active||(s->slot[1].active&&(!s->slot[1].held||!s->service))||!d||!outside(d,retval,sizeof *retval)||
    !disjoint((uintptr_t)s,sizeof *s,(uintptr_t)retval,sizeof *retval))return BM_DENIED;
 int rc=bm_link_begin(s,i,0,call,d,0);if(rc)return rc;
 for(unsigned polls=0;polls<(module_open(s,0)?4000000u:200000u);polls++){
  rc=bm_link_pump(s,i);if(rc)return rc;
  if(s->slot[1].active&&s->slot[1].ready){
   if(!s->service)return failed(s,BM_DENIED);
   s->servicing=1;rc=s->service(s->service_ctx,s,i);s->servicing=0;
   if(rc||s->failed||!s->slot[1].active||!s->slot[1].held||s->slot[1].ready)return failed(s,rc?rc:BM_DRIFT);
   if(module_open(s,0)){
    uint64_t now=i->now(i->ctx);
    if(now<s->slot[0].progress||now<s->slot[0].start||(now-s->slot[0].start)/i->budget>=24)return slot_timeout(s,0);
    s->slot[0].progress=now;s->progress_count++;
   }
  }
  rc=bm_link_take(s,i,0,retval);if(rc)return rc==1?BM_OK:rc;
 }
 return slot_timeout(s,0);
}
