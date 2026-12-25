#include "rpc_process.h"
static void put(unsigned char *p,uint64_t x,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(unsigned char)(x>>(8*i));}
static uint64_t get(const unsigned char *p,unsigned n){uint64_t x=0;for(unsigned i=0;i<n;i++)x|=(uint64_t)p[i]<<(8*i);return x;}
static int span(uintptr_t a,size_t n){return n<=UINTPTR_MAX-a;}
static int overlap(uintptr_t a,size_t n,uintptr_t b,size_t m){return n&&m&&a<b+m&&b<a+n;}
static int dma(const struct bm_rpc_dma *d,uint64_t max){
 return d&&d->cpu&&d->bus&&d->bytes&&d->bytes<=max&&span((uintptr_t)d->cpu,d->bytes)&&
  d->bytes<=UINT64_MAX-d->bus&&!(((uintptr_t)d->cpu|d->bus|d->bytes)&4095)&&
  d->valid&&d->to_device&&d->from_device&&d->valid(d->ctx,d->cpu,d->bus,d->bytes);
}
static int outside(const struct bm_rpc_dma *d,const void *p,size_t n){
 return p&&span((uintptr_t)p,n)&&!overlap((uintptr_t)d->cpu,d->bytes,(uintptr_t)p,n);
}
uint64_t bm_rpc_packet_bytes(unsigned ni,unsigned no,const struct bm_rpc_arg *args){
 if(ni>BM_RPC_ARGS||no>BM_RPC_ARGS-ni||(!args&&(ni+no)))return 0;
 uint64_t at=(40u*(ni+no)+384u+127u)&~UINT64_C(127);
 for(unsigned j=0;j<ni+no;j++){at=(at+args[j].len+127)&~UINT64_C(127);if(at>BM_RPC_PACKET_MAX)return 0;}
 return (at+4095)&~UINT64_C(4095);
}
int bm_rpc_pack(const struct bm_rpc_dma *d,uint32_t client,uint32_t thread,uint64_t ctx,
 uint32_t handle,uint32_t method,unsigned ni,unsigned no,
 const struct bm_rpc_arg *args,struct bm_rpc_packet *p){
 if(!dma(d,BM_RPC_PACKET_MAX)||!thread||!handle||method>31||ni>BM_RPC_ARGS||no>BM_RPC_ARGS-ni||
    (!ni&&!no&&(handle!=7||method!=5)))return 0;
 unsigned n=ni+no;
 if(!outside(d,args,n*sizeof *args)||!outside(d,p,sizeof *p)||!outside(d,d,sizeof *d)||
    overlap((uintptr_t)args,n*sizeof *args,(uintptr_t)p,sizeof *p)||
    overlap((uintptr_t)d,sizeof *d,(uintptr_t)p,sizeof *p))return 0;
 struct bm_rpc_packet q={0};
 q.call=(struct bm_rpc_call){client,thread,handle,(method<<24)|(ni<<16)|(no<<8),ctx,d->bus,d->bytes};
 unsigned char wire[BM_RPC_REQUEST];if(!bm_rpc_encode(&q.call,wire)||(ctx&15)>2)return 0;
 q.count=n;q.inputs=ni;
 uint64_t at=(40u*n+384u+127u)&~UINT64_C(127);
 for(unsigned j=0;j<n;j++){
  uint32_t len=args[j].len;
  if(j<ni?args[j].out!=0:args[j].in!=0)return 0;
  if(!len){if(args[j].in||args[j].out)return 0;continue;}
  const void *v=j<ni?args[j].in:args[j].out;
  if(!outside(d,v,len)||overlap((uintptr_t)v,len,(uintptr_t)p,sizeof *p)||
     overlap((uintptr_t)v,len,(uintptr_t)args,n*sizeof *args)||
     overlap((uintptr_t)v,len,(uintptr_t)d,sizeof *d))return 0;
  /* No aliased inline arguments: avoids undocumented DSP overlap semantics. */
  for(unsigned k=0;k<j;k++){
   const void *w=k<ni?args[k].in:args[k].out;
   if(overlap((uintptr_t)v,len,(uintptr_t)w,args[k].len))return 0;
  }
  if(at>d->bytes||len>d->bytes-at)return 0;
  q.offset[j]=(uint32_t)at;q.length[j]=len;at=(at+len+127)&~UINT64_C(127);
 }
 if(((at+4095)&~UINT64_C(4095))!=d->bytes)return 0;
 unsigned char *b=d->cpu;
 for(size_t j=0;j<d->bytes;j++)b[j]=0;
 for(unsigned j=0;j<n;j++){
  uint32_t off=q.offset[j],len=q.length[j];
  put(b+16*j,len?(uintptr_t)b+off:0,8);put(b+16*j+8,len,8);
  put(b+16*n+8*j,len?1:0,4);put(b+16*n+8*j+4,j,4);
  if(!len)continue;
  uint64_t start=off&~UINT64_C(4095),end=((uint64_t)off+len+4095)&~UINT64_C(4095);
  put(b+24*n+16*j,d->bus+start,8);put(b+24*n+16*j+8,end-start,8);
  if(j<ni){const unsigned char *v=args[j].in;for(unsigned k=0;k<len;k++)b[off+k]=v[k];}
 }
 q.prepared=1;*p=q;return 1;
}
int bm_rpc_pack_listener_mapped(const struct bm_rpc_dma *d,const struct bm_rpc_dma *data,
 uint32_t client,uint32_t thread,uint64_t ctx,const struct bm_rpc_arg *a,struct bm_rpc_packet *p){
 if(!a||!p||!dma(d,BM_RPC_PACKET_MAX)||!dma(data,3u*1024u*1024u)||
    a[0].len!=16||a[2].len!=16||a[1].len<65536||a[1].out||
    ((uint64_t)a[1].len+4095)/4096*4096!=data->bytes||
    !outside(d,data->cpu,data->bytes)||!outside(d,data,sizeof *data)||
    !outside(data,d,sizeof *d)||!outside(data,data,sizeof *data)||
    !outside(d,a,4*sizeof *a)||!outside(data,a,4*sizeof *a)||!outside(data,p,sizeof *p)||
    overlap((uintptr_t)a,4*sizeof *a,(uintptr_t)p,sizeof *p)||
    overlap((uintptr_t)a[1].in,a[1].len,(uintptr_t)p,sizeof *p)||
    !outside(d,a[1].in,a[1].len)||!outside(data,a[1].in,a[1].len)||
    (d->bus<data->bus+data->bytes&&data->bus<d->bus+d->bytes))return 0;
 for(unsigned j=0;j<4;j++)if(a[j].len&&!outside(data,j<2?a[j].in:a[j].out,a[j].len))return 0;
 struct bm_rpc_arg small[4]={a[0],{0},a[2],a[3]};
 if(!bm_rpc_pack(d,client,thread,ctx,7,6,2,2,small,p))return 0;
 unsigned char *b=d->cpu,*m=data->cpu;const unsigned char *src=a[1].in;
 for(uint64_t j=0;j<data->bytes;j++)m[j]=j<a[1].len?src[j]:0;
 put(b+16,(uintptr_t)m,8);put(b+24,a[1].len,8);
 put(b+64+8,1,4);put(b+96+16,data->bus,8);put(b+96+24,data->bytes,8);
 p->mapped=1;p->map_cpu=(uintptr_t)m;p->map_bus=data->bus;p->map_bytes=data->bytes;p->length[1]=a[1].len;
 return 1;
}
int bm_rpc_unpack(const struct bm_rpc_dma *d,const struct bm_rpc_packet *p,const struct bm_rpc_arg *args){
 if(!dma(d,BM_RPC_PACKET_MAX)||!outside(d,p,sizeof *p)||!p->prepared||(!p->count&&(p->call.handle!=7||p->call.scalars!=0x05000000))||
    p->mapped>1||(p->mapped&&(p->count!=4||p->inputs!=2))||p->count>BM_RPC_ARGS||p->inputs>p->count||p->call.bus!=d->bus||p->call.bytes!=d->bytes||
    !outside(d,args,p->count*sizeof *args))return 0;
 const unsigned char *b=d->cpu;unsigned n=p->count;
 /* Do NOT use DSP-provided addresses or lengths as CPU pointers. Verify
  * metadata before copying any output, so corruption never partially copies. */
 for(unsigned j=0;j<n;j++){
  if(p->mapped&&j==1){
   if(n!=4||p->inputs!=2||p->call.handle!=7||p->call.scalars!=0x06020200||
      p->length[1]!=args[1].len||p->map_bytes!=((uint64_t)args[1].len+4095)/4096*4096||
      get(b+16,8)!=p->map_cpu||get(b+24,8)!=args[1].len||
      get(b+72,4)!=1||get(b+76,4)!=1||get(b+112,8)!=p->map_bus||get(b+120,8)!=p->map_bytes)return 0;
   continue;
  }
  uint64_t off=p->offset[j],len=p->length[j],start=off&~UINT64_C(4095),end=(off+len+4095)&~UINT64_C(4095);
  if(len!=args[j].len||off>d->bytes||len>d->bytes-off||
     (len&&(off<((40u*n+384u+127u)&~127u)||(off&127)))||
     get(b+16*j,8)!=(len?(uintptr_t)b+off:0)||get(b+16*j+8,8)!=len||
     get(b+16*n+8*j,4)!=(len?1:0)||get(b+16*n+8*j+4,4)!=j||
     get(b+24*n+16*j,8)!=(len?d->bus+start:0)||get(b+24*n+16*j+8,8)!=(len?end-start:0))return 0;
  if(j>=p->inputs&&len&&(!outside(d,args[j].out,len)||
     overlap((uintptr_t)args[j].out,len,(uintptr_t)p,sizeof *p)||
     overlap((uintptr_t)args[j].out,len,(uintptr_t)args,n*sizeof *args)||
     overlap((uintptr_t)args[j].out,len,(uintptr_t)d,sizeof *d)))return 0;
 }
 /* Inline calls supplied no file descriptors; nonzero fd-list unexpected. */
 for(unsigned j=0;j<128;j++)if(b[40*n+j])return 0;
 for(unsigned j=p->inputs;j<n;j++){
  unsigned char *v=args[j].out;
  for(unsigned k=0;k<p->length[j];k++)v[k]=b[p->offset[j]+k];
 }
 return 1;
}
int bm_rpc_process_prepare_mode(struct bm_rpc_process *s,const struct bm_rpc_dma *d,
 const struct bm_rpc_dma *heap,const void *image,uint32_t size,
 int (*admitted)(void *,const void *,size_t),void *auth,
 uint32_t client,uint32_t thread,uint64_t sequence,unsigned mode,struct bm_rpc_packet *p){
 if(mode>1||!s||s->state||!client||!thread||!sequence||sequence>255||!admitted||!image||
    !size||size>2*1024*1024u||!dma(d,BM_RPC_PACKET_MAX)||!dma(heap,64u*1024*1024)||
    !outside(d,s,sizeof *s)||!outside(heap,s,sizeof *s)||!outside(heap,p,sizeof *p)||
    !outside(heap,image,size)||!outside(d,image,size)||
    !outside(d,heap,sizeof *heap)||!outside(heap,d,sizeof *d)||!outside(heap,heap,sizeof *heap)||
    !p||overlap((uintptr_t)s,sizeof *s,(uintptr_t)p,sizeof *p)||
    overlap((uintptr_t)d->cpu,d->bytes,(uintptr_t)heap->cpu,heap->bytes)||
    (d->bus<heap->bus+heap->bytes&&heap->bus<d->bus+d->bytes))return BM_DENIED;
 uint64_t need=size*4ull;if(need<2*1024*1024)need=2*1024*1024;
 need=(need+1048575)&~UINT64_C(1048575);
 if(heap->bytes!=need||!admitted(auth,image,size))return BM_DENIED;
 unsigned char hdr[24]={0},pg[16]={0};static const char name[]="bm-npu";
 put(hdr,client,4);put(hdr+4,sizeof name,4);put(hdr+8,size,4);put(hdr+12,1,4);put(hdr+16,mode?8:0,4);
 put(pg,heap->bus,8);put(pg+8,heap->bytes,8);
 const struct bm_rpc_arg args[4]={{hdr,0,24},{name,0,sizeof name},{image,0,size},{pg,0,16}};
 uint64_t ctx=(sequence<<4)|1;
 if(!bm_rpc_pack(d,0,thread,ctx,1,mode?7:6,4,0,args,p))return BM_DENIED;
 /* Initial memory is explicitly retained by the caller, and cleared before
  * remote use. No release after a failed/ambiguous remote invocation. */
 unsigned char *h=heap->cpu;for(size_t j=0;j<heap->bytes;j++)h[j]=0;
 s->state=1;s->client=client;s->heap_bus=heap->bus;s->heap_bytes=heap->bytes;s->context=ctx;
 if(!heap->to_device(heap->ctx)){s->state=3;return BM_IO;}
 return BM_OK;
}
int bm_rpc_process_prepare(struct bm_rpc_process *s,const struct bm_rpc_dma *d,
 const struct bm_rpc_dma *heap,const void *image,uint32_t size,int (*admitted)(void *,const void *,size_t),
 void *auth,uint32_t client,uint32_t thread,uint64_t sequence,struct bm_rpc_packet *p){
 return bm_rpc_process_prepare_mode(s,d,heap,image,size,admitted,auth,client,thread,sequence,0,p);
}
int bm_rpc_process_finish(struct bm_rpc_process *s,const struct bm_rpc_dma *heap,int transport,int32_t remote){
 if(!s||s->state!=1)return BM_DENIED;
 if(transport||remote||!dma(heap,64u*1024*1024)||heap->bus!=s->heap_bus||heap->bytes!=s->heap_bytes){
  s->state=3;return transport?transport:BM_IO;
 }
 s->state=2;return BM_OK;
}


static int packet_idle(const struct bm_link *s,const struct bm_rpc_dma *d){
 for(unsigned j=0;j<2;j++)if(s->slot[j].active){
  for(unsigned a=0;a<2;a++){
  const struct bm_rpc_dma *q=a?&s->slot[j].extra:&s->slot[j].dma;
  if(!q->bytes)continue;
  if(overlap((uintptr_t)d->cpu,d->bytes,(uintptr_t)q->cpu,q->bytes)||
     (d->bus<q->bus+q->bytes&&q->bus<d->bus+d->bytes))return 0;
  }
 }
 return 1;
}
static int link_ready(const struct bm_link *s,uint64_t ctx){
 return s&&s->connected&&!s->failed&&!s->servicing&&!s->slot[0].active&&
   (!s->slot[1].active||(s->slot[1].held&&s->service))&&
   s->completed_calls<255&&ctx<=0xfff&&(ctx>>4)>s->last_context;
}
int bm_rpc_exchange(struct bm_link *s,const struct bm_link_io *io,
 const struct bm_rpc_dma *d,uint32_t client,uint32_t thread,uint64_t ctx,
 uint32_t handle,uint32_t method,unsigned ni,unsigned no,const struct bm_rpc_arg *args,int32_t *remote){
 struct bm_rpc_packet p;
 if(!link_ready(s,ctx)||!dma(d,BM_RPC_PACKET_MAX)||!outside(d,remote,sizeof *remote)||
    !packet_idle(s,d)||!outside(d,s,sizeof *s)||!outside(d,io,sizeof *io)||!io->live||!io->live(io->ctx)||
    !bm_rpc_pack(d,client,thread,ctx,handle,method,ni,no,args,&p))return BM_DENIED;
 int32_t rr=0;
 int r=bm_link_invoke(s,io,&p.call,d,&rr);
 if(r)return r;
 *remote=rr;
 if(rr)return BM_IO;
 if(!bm_rpc_unpack(d,&p,args)){s->failed=1;return BM_DRIFT;}
 return BM_OK;
}
int bm_rpc_create_pd_mode(struct bm_rpc_process *s,struct bm_link *link,const struct bm_link_io *io,
 const struct bm_rpc_dma *d,const struct bm_rpc_dma *heap,const void *image,uint32_t bytes,
 int (*admitted)(void *,const void *,size_t),void *auth,
 uint32_t client,uint32_t thread,uint64_t sequence,unsigned mode,int32_t *remote){
 struct bm_rpc_packet p;
 if(sequence>255||!link_ready(link,(sequence<<4)|1)||!dma(d,BM_RPC_PACKET_MAX)||
    !dma(heap,64u*1024*1024)||!packet_idle(link,d)||!packet_idle(link,heap)||!outside(d,link,sizeof *link)||!outside(heap,link,sizeof *link)||
    !outside(d,io,sizeof *io)||!outside(heap,io,sizeof *io)||
    !outside(d,remote,sizeof *remote)||!outside(heap,remote,sizeof *remote)||
    !io->live||!io->live(io->ctx))return BM_DENIED;
 int r=bm_rpc_process_prepare_mode(s,d,heap,image,bytes,admitted,auth,client,thread,sequence,mode,&p);
 if(r)return r;
 int32_t rr=0;
 r=bm_link_invoke(link,io,&p.call,d,&rr);
 if(!r)*remote=rr;
 int rc=bm_rpc_process_finish(s,heap,r,rr);
 if(rc)link->failed=1;
 return rc;
}

int bm_rpc_create_pd(struct bm_rpc_process *s,struct bm_link *link,const struct bm_link_io *io,
 const struct bm_rpc_dma *d,const struct bm_rpc_dma *heap,const void *image,uint32_t bytes,
 int (*admitted)(void *,const void *,size_t),void *auth,uint32_t client,uint32_t thread,uint64_t sequence,int32_t *remote){
 return bm_rpc_create_pd_mode(s,link,io,d,heap,image,bytes,admitted,auth,client,thread,sequence,0,remote);
}
