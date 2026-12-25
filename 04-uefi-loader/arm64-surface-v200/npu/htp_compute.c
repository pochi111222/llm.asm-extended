#include "htp_compute.h"
#include <stddef.h>
_Static_assert(sizeof(struct bm_htp_header)==24,"header ABI");
_Static_assert(sizeof(struct bm_htp_op)==256,"op ABI");
_Static_assert(sizeof(struct bm_htp_tensor)==112,"tensor ABI");
_Static_assert(offsetof(struct bm_htp_op,htp_opcode)==252,"opcode ABI");
_Static_assert(offsetof(struct bm_htp_tensor,data_offset)==104,"tensor offset ABI");
_Static_assert(BM_HTP_BATCH_BYTES==384+3*sizeof(struct bm_htp_tensor),"batch layout");
static uint32_t bits(int32_t value){
 if(!value)return 0;
 uint32_t sign=value<0?0x80000000u:0;
 uint32_t x=(uint32_t)(value<0?-value:value),e=0;
 for(uint32_t q=x;q>1;q>>=1)e++;
 return sign|((127u+e)<<23)|((x<<(23-e))&0x7fffffu);
}
static uint32_t mix(uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
static int weight(unsigned m,unsigned k,unsigned v){return (int)(mix(m*512u+k+v*0x12345u)%3)-1;}
static int act(unsigned n,unsigned k,unsigned v){return (int)(mix(n*512u+k+v*0x65789u+0xabcdefu)%3)-1;}
static int shape(unsigned n,unsigned v){return (n==1||n==64)&&(v==1||v==2);}
static int32_t expected(unsigned m,unsigned j,unsigned v){
 int32_t sum=0;for(unsigned k=0;k<BM_HTP_K;k++)sum+=weight(m,k,v)*act(j,k,v);
 return sum;
}
static void tensor(struct bm_htp_tensor *t,unsigned type,unsigned x,unsigned y,unsigned elem,unsigned off,unsigned flags){
 *t=(struct bm_htp_tensor){0};t->type=(int32_t)type;t->ne[0]=(int32_t)x;t->ne[1]=(int32_t)y;t->ne[2]=t->ne[3]=1;
 t->nb[0]=(int32_t)elem;t->nb[1]=(int32_t)(elem*x);t->nb[2]=t->nb[3]=(int32_t)(elem*x*y);
 t->flags=flags;t->data_offset=off;t->data_len=elem*x*y;
}
/* STEP589 HMX FP16 tiles: column block, K block, K pair, column, K lane.
 * Source: hmx-mm-f16-kernels.h convert_f16_weight_to_fp16_tiles_task
 * and hmx-utils.h hmx_transpose_scatter_offsets. */
static unsigned tile_index(unsigned m,unsigned k){
 return (m/32*(BM_HTP_K/32)+k/32)*1024+(k%32/2)*64+(m%32)*2+k%2;
}
/* Flat weights require explicit kernel params: the DSP-side HMX builder
 * unconditionally sets tile_size. Match the STEP589 AP-side flat solver.
 * Fixed shape: m_rows=64, k=512, n_cols=256, chunk 64x32.
 * VTCM: scales 2048 + act 65536 + 2*(32768+32768+4096+8192).
 * F32 prep overlaps group B; its minimum size for <=2 threads fits. */
static void flat_hmx(struct bm_htp_op *o,unsigned threads){
 int32_t *k=o->kernel_params;
 k[0]=0x101; /* HMX_F16_2D, PIPELINE */
 k[1]=(int32_t)(1|(threads<<8)|(threads<<16)|(16u<<24));
 k[3]=64;k[4]=32;k[8]=223232;k[11]=1;
 const unsigned shifts[9]={6,6,0,0,0,threads==2?1u:0u,9,0,4};
 for(unsigned i=0;i<9;i++){k[12+2*i]=1;k[13+2*i]=(int32_t)shifts[i];}
 k[31]=1; /* vtcm_wtype F16 */
}
static unsigned base_for(unsigned n,unsigned flat){return n==1?0:flat?BM_HTP_FLAT_BASE:BM_HTP_TILE_BASE;}
static int prepare(void *pool,size_t bytes,unsigned n,unsigned v,unsigned flat,unsigned threads){
 if(!pool||((uintptr_t)pool&127)||bytes!=BM_HTP_POOL_BYTES||(uintptr_t)pool>UINTPTR_MAX-bytes||!shape(n,v))return 0;
 if(flat&&(n!=64||threads<1||threads>2))return 0;
 unsigned base=base_for(n,flat),tiled=n==64&&!flat;
 unsigned char *p=(unsigned char *)pool+base;
 for(unsigned i=0;i<BM_HTP_BATCH_BYTES;i++)p[BM_HTP_BATCH_OFF+i]=0;
 struct bm_htp_header *h=(void *)(p+BM_HTP_BATCH_OFF);
 *h=(struct bm_htp_header){1,3,128,384,BM_HTP_BATCH_BYTES,0};
 struct bm_htp_op *o=(void *)((unsigned char *)h+128);
 /* HTP_OP_MUL_MAT=4. GGML_OP_MUL_MAT=28. Zero kernel_params requests
  * the real DSP-side solver (entry.c build_mm_kernel_params). */
 o->opcode=28;o->htp_opcode=4;
 for(unsigned i=0;i<10;i++)o->src_idx[i]=-1;
 for(unsigned i=0;i<4;i++)o->dst_idx[i]=-1;
 o->src_idx[0]=0;o->src_idx[1]=1;o->dst_idx[0]=2;
 if(flat)flat_hmx(o,threads);
 struct bm_htp_tensor *t=(void *)((unsigned char *)h+384);
 tensor(t,1,BM_HTP_K,BM_HTP_M,2,base+BM_HTP_WEIGHT_OFF,tiled?3:2);
 tensor(t+1,0,BM_HTP_K,n,4,base+BM_HTP_ACT_OFF,0);
 tensor(t+2,0,BM_HTP_M,n,4,base+BM_HTP_DST_OFF,0);
 uint16_t *w=(void *)(p+BM_HTP_WEIGHT_OFF);
 uint32_t *a=(void *)(p+BM_HTP_ACT_OFF),*d=(void *)(p+BM_HTP_DST_OFF);
 for(unsigned m=0;m<BM_HTP_M;m++)for(unsigned k=0;k<BM_HTP_K;k++){
  int q=weight(m,k,v);w[tiled?tile_index(m,k):m*BM_HTP_K+k]=(uint16_t)(q<0?0xbc00:q?0x3c00:0);
 }
 for(unsigned j=0;j<n;j++)for(unsigned k=0;k<BM_HTP_K;k++)a[j*BM_HTP_K+k]=bits(act(j,k,v));
 for(unsigned i=0;i<BM_HTP_M*n;i++)d[i]=0x7fc00000u; /* poison: no host prefill */
 for(unsigned i=0;i<32;i++)d[BM_HTP_M*n+i]=0x5a7e9d13u;
 return 1;
}
int bm_htp_prepare(void *pool,size_t bytes,unsigned n,unsigned v){return prepare(pool,bytes,n,v,0,0);}
/* Monotone encoding of finite binary32, with two adjacent encodings
 * for signed zero. All expected sums and +/- 2^-10 bounds are exactly
 * representable: |sum|<=512. No FP/SIMD instructions on APSS. */
static uint32_t order(uint32_t x){return x&0x80000000u?~x:x^0x80000000u;}
static uint32_t bound(int32_t q10){
 return q10?bits(q10)-(10u<<23):0;
}
static uint32_t error_q20(int32_t ref,uint32_t o){
 unsigned e=(o>>23)&255u;
 if(e>=138)return UINT32_MAX; /* magnitude >=2048 or nonfinite */
 uint64_t mant=(o&0x7fffffu)|(e?0x800000u:0);
 int shift=(int)(e?e:1)-130;
 uint64_t floor=0,ceil=0;
 if(shift>=0)floor=ceil=mant<<(unsigned)shift;
 else if(shift<=-32)ceil=mant?1:0;
 else{
  unsigned r=(unsigned)-shift;
  floor=mant>>r;ceil=floor+!!(mant&((1ULL<<r)-1));
 }
 int64_t target=(int64_t)ref*1048576,lo,hi;
 if(o&0x80000000u){lo=-(int64_t)ceil;hi=-(int64_t)floor;}
 else{lo=(int64_t)floor;hi=(int64_t)ceil;}
 lo-=target;hi-=target;
 uint64_t a=lo<0?(uint64_t)-lo:(uint64_t)lo,b=hi<0?(uint64_t)-hi:(uint64_t)hi;
 return (uint32_t)(a>b?a:b);
}
static int verify(const void *pool,size_t bytes,unsigned n,unsigned v,unsigned flat,struct bm_htp_score *s){
 if(!pool||((uintptr_t)pool&127)||bytes!=BM_HTP_POOL_BYTES||(uintptr_t)pool>UINTPTR_MAX-bytes||!shape(n,v)||!s||
    (uintptr_t)s>UINTPTR_MAX-sizeof *s||((uintptr_t)s<(uintptr_t)pool+bytes&&(uintptr_t)pool<(uintptr_t)s+sizeof *s))return 0;
 const uint32_t *d=(const void *)((const unsigned char *)pool+base_for(n,flat)+BM_HTP_DST_OFF);
 *s=(struct bm_htp_score){.first_bad=UINT32_MAX};
 for(unsigned j=0;j<n;j++)for(unsigned m=0;m<BM_HTP_M;m++){
  unsigned i=j*BM_HTP_M+m;int32_t ref=expected(m,j,v);
  uint32_t e=bits(ref),o=d[i];
  unsigned finite=((o>>23)&255u)!=255u;
  unsigned exact=e==o||(e==0&&o==0x80000000u);
  unsigned ok=finite&&order(o)>=order(bound(ref*1024-1))&&order(o)<=order(bound(ref*1024+1));
  uint32_t err=error_q20(ref,o);
  s->checked++;s->nonexact+=!exact;s->nonfinite+=!finite;
  if(err>s->max_error_q20)s->max_error_q20=err;
  if(!ok){if(!s->bad){s->first_bad=i;s->expected=e;s->observed=o;}s->bad++;}
 }
 for(unsigned i=0;i<32;i++)if(d[BM_HTP_M*n+i]!=0x5a7e9d13u){
  if(!s->bad){s->first_bad=BM_HTP_M*n+i;s->expected=0x5a7e9d13u;s->observed=d[BM_HTP_M*n+i];}
  s->bad++;s->guard_bad++;
 }
 return s->bad==0;
}
int bm_htp_verify(const void *pool,size_t bytes,unsigned n,unsigned v,struct bm_htp_score *s){return verify(pool,bytes,n,v,0,s);}
static int valid(const struct bm_rpc_dma *d,uint64_t bytes){
 return d&&d->cpu&&d->bytes==bytes&&d->bus&&
  !( ((uintptr_t)d->cpu|d->bus)&4095)&&
  (uintptr_t)d->cpu<=UINTPTR_MAX-bytes&&d->bus<=UINT64_MAX-bytes&&
  d->valid&&d->to_device&&d->from_device&&d->valid(d->ctx,d->cpu,d->bus,bytes);
}
static int intersect(uint64_t a,uint64_t n,uint64_t b,uint64_t m){return a<b+m&&b<a+n;}
static int report(const struct bm_htp_hooks *h,unsigned stage,unsigned begin,int rc,int32_t rr,uint64_t detail,struct bm_htp_score s){
 struct bm_htp_event e={stage,begin,rc,rr,detail,s};return h->log(h->ctx,&e);
}
static int invoke(struct bm_link *l,const struct bm_link_io *io,const struct bm_rpc_dma *d,
 uint32_t client,uint32_t thread,uint32_t handle,uint32_t method,unsigned ni,unsigned no,const struct bm_rpc_arg *args,int32_t *rr){
 if(l->last_context>=255)return BM_DENIED;
 return bm_rpc_exchange(l,io,d,client,thread,((uint64_t)(l->last_context+1)<<4)|1,handle,method,ni,no,args,rr);
}
static int live(const struct bm_htp_hooks *h,const struct bm_rpc_process *pd,const struct bm_htp_binding *b,
 const struct bm_link_io *io,const struct bm_rpc_dma *p,const struct bm_rpc_dma *pool){
 return pd->state==2&&io->live&&io->live(io->ctx)&&h->binding_valid(h->ctx,pd,b)&&valid(p,4096)&&valid(pool,BM_HTP_POOL_BYTES);
}
int bm_htp_run(struct bm_htp_session *s,struct bm_rpc_process *pd,struct bm_link *l,
 const struct bm_link_io *io,const struct bm_rpc_dma *p,const struct bm_rpc_dma *pool,
 const struct bm_htp_binding *b,const struct bm_htp_hooks *h,uint32_t thread){
 if(!s||s->started||!pd||!pd->client||!l||!io||!b||!h||!h->log||!h->binding_valid||!thread||
    b->handle<=2||b->fd>0x7fffffffu||b->setclocks!=2||b->register_pool!=3||b->execute!=4||
    !l->connected||l->failed||!live(h,pd,b,io,p,pool)||!pd->heap_bytes||
    pd->heap_bus>UINT64_MAX-pd->heap_bytes||
    intersect(p->bus,p->bytes,pool->bus,pool->bytes)||
    intersect(pd->heap_bus,pd->heap_bytes,pool->bus,pool->bytes)||
    intersect(pd->heap_bus,pd->heap_bytes,p->bus,p->bytes)||
    intersect((uintptr_t)p->cpu,p->bytes,(uintptr_t)pool->cpu,pool->bytes))return BM_DENIED;
 s->started=1;
 int numeric_bad=0;
 for(unsigned stage=BM_HTP_MAP;stage<=BM_HTP_MATMUL_FLAT;stage++){
  struct bm_htp_score score={0};int32_t rr=0;int rc=BM_DENIED;uint64_t detail=0;
  if(!report(h,stage,1,0,0,0,score)||!live(h,pd,b,io,p,pool))goto fail;
  if(stage==BM_HTP_MAP){
   /* Linux v6.18 fastrpc_req_mem_map: handle 1, method 10, 3 in/1 out.
    * Kernel request client 0, USER_PD context, client inside descriptor.
    * FD delayed map is completed by HAP_mmap in register_rpcmem. */
   struct {uint32_t client,fd,offset,flags;uint64_t va;uint32_t num,data_len;} req={pd->client,b->fd,0,3,(uintptr_t)pool->cpu,16,0};
   struct {uint64_t addr,size;} pages={pool->bus,pool->bytes};
   uint64_t rsp=UINT64_MAX;
   _Static_assert(sizeof req==32,"map request ABI");
   const struct bm_rpc_arg args[]={{&req,0,32},{&pages,0,16},{0,0,0},{0,&rsp,8}};
   rc=invoke(l,io,p,0,thread,1,10,3,1,args,&rr);
   if(!rc&&rsp==UINT64_MAX)rc=BM_DRIFT;
   s->remote_va=rsp;detail=rsp;
  }else if(stage==BM_HTP_CLOCKS){
   uint32_t in[2]={0,2},actual=0;
   const struct bm_rpc_arg args[]={{in,0,8},{0,&actual,4}};
   rc=invoke(l,io,p,pd->client,thread,b->handle,b->setclocks,1,1,args,&rr);
   if(!rc&&(actual==0||actual>2))rc=BM_DRIFT;
   s->threads=actual;detail=actual;
  }else if(stage==BM_HTP_REGISTER){
   uint32_t in[3]={b->fd,BM_HTP_POOL_BYTES,0};
   const struct bm_rpc_arg args[]={{in,0,12}};
   rc=invoke(l,io,p,pd->client,thread,b->handle,b->register_pool,1,0,args,&rr);
  }else{
   uint32_t in[2]={0,0};
   unsigned compute=stage>=BM_HTP_MATVEC,n=stage==BM_HTP_MATVEC?1:64,v=stage==BM_HTP_MATVEC?1:2;
   if(stage==BM_HTP_CACHE_MODE){in[1]=0xfffc;/* disable cache shortcuts */}
   else if(stage==BM_HTP_WARMUP)in[1]=0xfffb;
   else{
    unsigned flat=stage==BM_HTP_MATMUL_FLAT;
    if(!prepare(pool->cpu,pool->bytes,n,v,flat,s->threads)||!pool->to_device(pool->ctx)){rc=BM_IO;goto fail;}
    in[0]=base_for(n,flat)+BM_HTP_BATCH_OFF;in[1]=BM_HTP_BATCH_BYTES;
   }
   const struct bm_rpc_arg args[]={{in,0,8}};
   rc=invoke(l,io,p,pd->client,thread,b->handle,b->execute,1,0,args,&rr);
   if(!rc&&compute){
    if(!pool->from_device(pool->ctx))rc=BM_IO;
    else if(!verify(pool->cpu,pool->bytes,n,v,stage==BM_HTP_MATMUL_FLAT,&score))rc=BM_DRIFT;
   }
  }
  if(!report(h,stage,0,rc,rr,detail,score)){rc=BM_IO;goto quarantine;}
  /* A fully received finite output with intact guard but excess
   * error is a numerical failure, not a DMA/transport failure.
   * Preserve its result and collect the second shape in the same boot.
   * Never continue on nonfinite/poison, damaged guard or failed RPC. */
  if(rc==BM_DRIFT&&stage==BM_HTP_MATVEC&&!rr&&score.checked==BM_HTP_M&&
     score.bad&&!score.nonfinite&&!score.guard_bad){numeric_bad=1;continue;}
  /* Only a completed finite tiled result may trigger a distinct flat
   * layout attempt; transport/guard faults never trigger another call. */
  if(rc==BM_DRIFT&&stage==BM_HTP_MATMUL&&!rr&&score.checked==BM_HTP_M*64&&
     score.bad&&!score.nonfinite&&!score.guard_bad)continue;
  if(rc)goto quarantine;
  if(stage>=BM_HTP_MATMUL){if(numeric_bad){rc=BM_DRIFT;goto quarantine;}break;}
  continue;
 fail:
  /* Record before returning even on local visibility failure. Preserve
   * all allocations and do not issue a second request after uncertainty. */
  (void)report(h,stage,0,rc?rc:BM_IO,rr,detail,score);
 quarantine:
  s->quarantined=1;pd->state=3;l->failed=1;return rc?rc:BM_IO;
 }
 s->completed=1;return BM_OK; /* module/PD teardown not yet supplied */
}

/* Reuse the authenticated single PD, registered pool and tested MATVEC ABI.
 * No new mapping, no speculative RPC context reuse. */
int bm_htp_model_tile(struct bm_htp_session *s,struct bm_rpc_process *pd,struct bm_link *l,
 const struct bm_link_io *io,const struct bm_rpc_dma *packet,const struct bm_rpc_dma *pool,
 const struct bm_htp_binding *b,const struct bm_htp_hooks *h,uint32_t thread,
 const uint16_t *weights,const uint32_t *activation,uint32_t *result){
 if(!s||!pd||!l||!io||!b||!h||!weights||!activation||!result||
    !s->completed||s->quarantined||l->failed||!l->connected||l->last_context>=250||
    !live(h,pd,b,io,packet,pool))return BM_DENIED;
 unsigned char *p=pool->cpu;
 /* Construct fixed ABI without the synthetic test vectors. */
 for(unsigned j=0;j<BM_HTP_BATCH_BYTES;j++)p[BM_HTP_BATCH_OFF+j]=0;
 struct bm_htp_header *hdr=(void *)(p+BM_HTP_BATCH_OFF);
 *hdr=(struct bm_htp_header){1,3,128,384,BM_HTP_BATCH_BYTES,0};
 struct bm_htp_op *o=(void *)((unsigned char *)hdr+128);
 o->opcode=28;o->htp_opcode=4;
 for(unsigned j=0;j<10;j++)o->src_idx[j]=-1;
 for(unsigned j=0;j<4;j++)o->dst_idx[j]=-1;
 o->src_idx[0]=0;o->src_idx[1]=1;o->dst_idx[0]=2;
 struct bm_htp_tensor *t=(void *)((unsigned char *)hdr+384);
 tensor(t,1,512,256,2,BM_HTP_WEIGHT_OFF,2);
 tensor(t+1,0,512,1,4,BM_HTP_ACT_OFF,0);
 tensor(t+2,0,256,1,4,BM_HTP_DST_OFF,0);
 uint16_t *w=(void *)(p+BM_HTP_WEIGHT_OFF);
 uint32_t *a=(void *)(p+BM_HTP_ACT_OFF),*d=(void *)(p+BM_HTP_DST_OFF);
 for(unsigned j=0;j<256*512;j++)w[j]=weights[j];
 for(unsigned j=0;j<512;j++)a[j]=activation[j];
 for(unsigned j=0;j<256;j++)d[j]=0x7fc00000u;
 for(unsigned j=0;j<32;j++)d[256+j]=0x5a7e9d13u;
 int rc=BM_IO;int32_t rr=0;
 if(!pool->to_device(pool->ctx))goto bad;
 uint32_t in[2]={BM_HTP_BATCH_OFF,BM_HTP_BATCH_BYTES};
 const struct bm_rpc_arg args[]={{in,0,8}};
 rc=invoke(l,io,packet,pd->client,thread,b->handle,b->execute,1,0,args,&rr);
 if(rc||rr){if(!rc)rc=BM_IO;goto bad;}
 if(!pool->from_device(pool->ctx)){rc=BM_IO;goto bad;}
 for(unsigned j=0;j<256;j++)if(((d[j]>>23)&255)==255){rc=BM_DRIFT;goto bad;}
 for(unsigned j=0;j<32;j++)if(d[256+j]!=0x5a7e9d13u){rc=BM_DRIFT;goto bad;}
 for(unsigned j=0;j<256;j++)result[j]=d[j];
 return BM_OK;
 bad:s->quarantined=1;pd->state=3;l->failed=1;return rc;
}
