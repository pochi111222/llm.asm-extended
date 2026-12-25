#include "htp_compute.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
static unsigned calls,failcall,events,corrupt;
static struct bm_rpc_dma packet,pool;
static struct bm_htp_binding bind={0x1234,7,2,3,4}; /* method IDs confirmed by STEP860 host-stub disassembly; handle/FD remain fixture */
static int dma_valid(void *ctx,void *cpu,uint64_t bus,uint64_t bytes){struct bm_rpc_dma *d=ctx;return d->cpu==cpu&&d->bus==bus&&d->bytes==bytes;}
static int sync(void *c){(void)c;return 1;}
static int live(void *c){(void)c;return 1;}
static int binding(void *ctx,const struct bm_rpc_process *p,const struct bm_htp_binding *b){
 (void)ctx;return p->client==42&&!memcmp(b,&bind,sizeof bind);
}
static int logevent(void *c,const struct bm_htp_event *e){
 (void)c;events++;if(!e->begin&&e->stage>=BM_HTP_MATVEC&&e->score.checked)
 printf("FIXTURE stage=%u checked=%u bad=%u\n",e->stage,e->score.checked,e->score.bad);
 return 1;
}
/* Independent host reference, using the actual input data, not bm_htp_verify.
 * Tests transport sequencing and output validation only. Never hardware proof. */
static void simulate(unsigned n,unsigned base){
 unsigned char *p=(unsigned char *)pool.cpu+base;
 const uint16_t *w=(void *)(p+BM_HTP_WEIGHT_OFF);const float *a=(void *)(p+BM_HTP_ACT_OFF);float *d=(void *)(p+BM_HTP_DST_OFF);
 const struct bm_htp_header *h=(void *)(p+BM_HTP_BATCH_OFF);
 const struct bm_htp_op *op=(void *)((const unsigned char *)h+h->ops_offset);
 const struct bm_htp_tensor *t=(void *)((const unsigned char *)h+h->tensors_offset);
 assert(h->n_ops==1&&h->n_tensors==3&&h->ops_offset==128&&h->tensors_offset==384&&h->total_size==720);
 assert(op->opcode==28&&op->htp_opcode==4&&op->src_idx[0]==0&&op->src_idx[1]==1&&op->dst_idx[0]==2);
 for(unsigned i=2;i<10;i++)assert(op->src_idx[i]==-1);
 for(unsigned i=1;i<4;i++)assert(op->dst_idx[i]==-1);
 if(base==BM_HTP_FLAT_BASE){
  assert(op->kernel_params[0]==0x101&&op->kernel_params[1]==0x10020201);
  assert(op->kernel_params[3]==64&&op->kernel_params[4]==32);
  assert(!op->kernel_params[5]&&!op->kernel_params[6]&&op->kernel_params[8]==223232);
  assert(op->kernel_params[12]==1&&op->kernel_params[13]==6&&op->kernel_params[31]==1);
 }else for(unsigned i=0;i<32;i++)assert(!op->kernel_params[i]);
 assert(t[0].data_offset==base+BM_HTP_WEIGHT_OFF&&t[0].data_len==262144&&t[0].type==1&&t[0].flags==(base==BM_HTP_TILE_BASE?3u:2u)&&t[0].nb[1]==1024);
 assert(t[1].data_offset==base+BM_HTP_ACT_OFF&&t[1].ne[1]==(int)n&&t[1].nb[1]==2048);
 assert(t[2].data_offset==base+BM_HTP_DST_OFF&&t[2].ne[0]==256&&t[2].ne[1]==(int)n);
 for(unsigned j=0;j<n;j++)for(unsigned m=0;m<BM_HTP_M;m++){
  float sum=0;for(unsigned k=0;k<BM_HTP_K;k++){
   unsigned index=m*BM_HTP_K+k;
   if(base==BM_HTP_TILE_BASE){
    /* Independently decode byte offsets: each tile 2048 bytes;
     * each K-pair row 128 bytes, each output column 4 bytes. */
    unsigned block=(m/32)*16+k/32;
    index=(block*2048+(k%32/2)*128+(m%32)*4+(k%2)*2)/2;
   }
   uint16_t q=w[index];assert(q==0||q==0xbc00||q==0x3c00);
   sum+=(q==0xbc00?-1.0f:q?1.0f:0.0f)*a[j*BM_HTP_K+k];
  }
  d[j*BM_HTP_M+m]=sum;
 }
 if(base==BM_HTP_FLAT_BASE&&corrupt==6)d[0]+=1.0f;
 if(base==BM_HTP_TILE_BASE&&corrupt>=5){
  if(corrupt==7){uint32_t z=0x7fc00000;memcpy(d,&z,4);}
  else d[0]+=1.0f;
 }
 if(corrupt&&n==1){
  if(corrupt==1)d[0]+=1.0f;
  if(corrupt==2){uint32_t z=0x7fc00000u;memcpy(d,&z,4);}
  if(corrupt==3){uint32_t z=0x41600002u;assert(d[0]==14.0f);memcpy(d,&z,4);}
  if(corrupt==4){uint32_t z=0;memcpy(d+256,&z,4);}
 }
}
static uint64_t read64(const unsigned char *p){uint64_t v=0;for(unsigned i=0;i<8;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static void *arg(const struct bm_rpc_dma *d,unsigned i,unsigned len){
 unsigned char *p=d->cpu;
 uint64_t address=read64(p+16*i),bytes=read64(p+16*i+8);
 assert(bytes==len);
 if(!len){assert(!address);return NULL;}
 assert(address>=(uintptr_t)p&&address-(uintptr_t)p<=d->bytes-len);
 return (void *)(uintptr_t)address;
}
int bm_link_invoke(struct bm_link *l,const struct bm_link_io *io,const struct bm_rpc_call *c,
 const struct bm_rpc_dma *d,int32_t *rr){
 (void)io;assert(d==&packet&&c->thread==1&&c->context==((l->last_context+1)*16u|1u));
 calls++;l->last_context++;l->invoked=l->complete=1;l->completed_calls++;
 if(calls==failcall){*rr=-77;return BM_OK;}
 *rr=0;
 if(calls==1){assert(c->client==0&&c->handle==1&&c->scalars==0x0a030100);
  const uint32_t *q=arg(d,0,32);const uint64_t *pg=arg(d,1,16);assert(!arg(d,2,0));
  assert(q[0]==42&&q[1]==7&&q[2]==0&&q[3]==3&&q[6]==16&&q[7]==0&&pg[0]==pool.bus&&pg[1]==pool.bytes);
  *(uint64_t *)arg(d,3,8)=0;
 }else{
  assert(c->client==42&&c->handle==bind.handle);
  if(calls==2){const uint32_t *in=arg(d,0,8);assert(c->scalars==(bind.setclocks<<24|0x10100u)&&in[0]==0&&in[1]==2);*(uint32_t *)arg(d,1,4)=2;}
  else if(calls==3){const uint32_t *in=arg(d,0,12);assert(c->scalars==(bind.register_pool<<24|0x10000u)&&in[0]==7&&in[1]==BM_HTP_POOL_BYTES&&in[2]==0);}
  else {const uint32_t *in=arg(d,0,8);assert(c->scalars==(bind.execute<<24|0x10000u));
   if(calls==4)assert(in[0]==0&&in[1]==0xfffc);
   else if(calls==5)assert(in[0]==0&&in[1]==0xfffb);
   else if(calls>=20){assert(in[0]==BM_HTP_BATCH_OFF&&in[1]==BM_HTP_BATCH_BYTES);
    const unsigned char *q=(const unsigned char *)pool.cpu;
    const struct bm_htp_tensor *t=(const void *)(q+BM_HTP_BATCH_OFF+384);
    assert(t[0].ne[0]==512&&t[0].ne[1]==256&&t[0].flags==2&&t[1].ne[1]==1);
    const uint16_t *w=(const void *)(q+BM_HTP_WEIGHT_OFF);
    const uint32_t *a=(const void *)(q+BM_HTP_ACT_OFF);
    assert(w[0]==0x3c00&&a[0]==0x40000000);
    uint32_t *y=(void *)((unsigned char *)pool.cpu+BM_HTP_DST_OFF);
    assert(y[0]==0x7fc00000&&y[256]==0x5a7e9d13u);
    for(unsigned r=0;r<256;r++)y[r]=0x40000000;
    if(corrupt)y[256]=0;
   }
   else {unsigned base=calls==6?0:calls==7?BM_HTP_TILE_BASE:BM_HTP_FLAT_BASE;assert(in[0]==base+BM_HTP_BATCH_OFF&&in[1]==BM_HTP_BATCH_BYTES);simulate(calls==6?1:64,base);}
  }
 }
 return BM_OK;
}
static int run(unsigned fail,unsigned damage){
 struct bm_htp_session s={0};struct bm_rpc_process pd={.state=2,.client=42,.heap_bus=0x10800000,.heap_bytes=8u*1024*1024};
 struct bm_link l={.connected=1,.last_context=5};struct bm_link_io io={.live=live};
 struct bm_htp_hooks h={.binding_valid=binding,.log=logevent};
 calls=events=0;failcall=fail;corrupt=damage;
 int rc=bm_htp_run(&s,&pd,&l,&io,&packet,&pool,&bind,&h,1);
 assert(s.started);if(fail||(damage&&damage!=3&&damage!=5)){assert(rc!=0&&s.quarantined&&pd.state==3&&l.failed);assert(calls==(fail?fail:damage==1||damage==7?7:damage==6?8:6));}
 else assert(rc==0&&s.completed&&!s.quarantined&&calls==(damage==5?8u:7u)&&events==2*calls);
 assert(bm_htp_run(&s,&pd,&l,&io,&packet,&pool,&bind,&h,1)==BM_DENIED);
 return rc;
}
int main(void){
 packet=(struct bm_rpc_dma){.ctx=&packet,.cpu=aligned_alloc(4096,4096),.bus=0x10000000,.bytes=4096,.valid=dma_valid,.to_device=sync,.from_device=sync};
 pool=(struct bm_rpc_dma){.ctx=&pool,.cpu=aligned_alloc(4096,BM_HTP_POOL_BYTES),.bus=0x11000000,.bytes=BM_HTP_POOL_BYTES,.valid=dma_valid,.to_device=sync,.from_device=sync};
 assert(packet.cpu&&pool.cpu);
 struct bm_htp_score score;
 assert(!bm_htp_prepare(pool.cpu,pool.bytes,2,1));
 assert(bm_htp_prepare(pool.cpu,pool.bytes,1,1)&&!bm_htp_verify(pool.cpu,pool.bytes,1,1,&score)&&score.bad==256);
 assert(run(0,0)==0);
 for(unsigned i=1;i<=7;i++)assert(run(i,0)!=0);
 assert(run(0,1)!=0); /* finite numerical failure still collects matmul */
 assert(run(0,2)!=0); /* poison stops before matmul */
 assert(run(0,3)==0); /* BM999 actual first observed word */
 assert(run(0,5)==0); /* finite tiled mismatch => correct flat fallback */
 assert(run(0,6)!=0); /* both layouts fail */
 assert(run(0,7)!=0); /* tiled poison => never try flat */
 assert(run(8,5)!=0); /* fallback RPC failure */
 assert(run(0,4)!=0); /* guard stops before matmul */
 corrupt=0;assert(bm_htp_prepare(pool.cpu,pool.bytes,1,1));simulate(1,0);
 assert(bm_htp_verify(pool.cpu,pool.bytes,1,1,&score));
 uint32_t *d=(void *)((unsigned char *)pool.cpu+BM_HTP_DST_OFF);
 assert(d[0]==0x41600000u);
 d[0]=0x41600002u;
 assert(bm_htp_verify(pool.cpu,pool.bytes,1,1,&score)&&score.nonexact==1&&score.max_error_q20==2);
 simulate(1,0);
 /* Exact +/- bound, then one representable float beyond; independent
  * reference computed from actual prepared tensors in simulate(). */
 for(unsigned i=0;i<256;i++){
  uint32_t old=d[i];float ref,obs;memcpy(&ref,&old,4);
  for(int sign=-1;sign<=1;sign+=2){
   obs=ref+sign*(1.0f/1024.0f);memcpy(&d[i],&obs,4);
   assert(bm_htp_verify(pool.cpu,pool.bytes,1,1,&score)&&score.nonexact==1&&score.max_error_q20==1024);
   if(obs>=0)d[i]+=(sign>0?1u:UINT32_MAX);
   else d[i]+=(sign<0?1u:UINT32_MAX);
   assert(!bm_htp_verify(pool.cpu,pool.bytes,1,1,&score)&&score.bad==1&&score.first_bad==i&&score.max_error_q20>1024);
  }
  d[i]=old;
 }
 d[0]=0x7f800000u;assert(!bm_htp_verify(pool.cpu,pool.bytes,1,1,&score)&&score.nonfinite==1&&score.max_error_q20==UINT32_MAX);
 simulate(1,0);
 d[256]=0;
 assert(!bm_htp_verify(pool.cpu,pool.bytes,1,1,&score)&&score.first_bad==256);
 /* run(0,5) wrote raw variant-2 in disjoint fallback pool; emulate
  * the observed old tiled interpretation of that raw buffer. */
 const unsigned char *raw=(unsigned char *)pool.cpu+BM_HTP_FLAT_BASE;
 const uint16_t *w=(const void *)(raw+BM_HTP_WEIGHT_OFF);
 const float *a=(const void *)(raw+BM_HTP_ACT_OFF);
 float wrong=0,right=0;
 for(unsigned k=0;k<512;k++){
  unsigned idx=(k/32)*1024+((k%32)/2)*64+k%2;
  uint16_t x=w[idx], y=w[k];
  wrong+=(x==0xbc00?-1:x?1:0)*a[k];
  right+=(y==0xbc00?-1:y?1:0)*a[k];
 }
 assert(wrong==5.0f&&right==-27.0f);
 puts("PASS BM1007 reproduced old first result: raw=-27, misread as tile=5");
 static uint16_t mw[256*512];static uint32_t ma[512],mr[256];
 mw[0]=0x3c00;ma[0]=0x40000000;
 struct bm_htp_session ms={.started=1,.completed=1};
 struct bm_rpc_process mp={.state=2,.client=42};
 struct bm_link ml={.connected=1,.last_context=20};struct bm_link_io mi={.live=live};
 struct bm_htp_hooks mh={.binding_valid=binding,.log=logevent};
 calls=19;failcall=0;corrupt=0;
 assert(!bm_htp_model_tile(&ms,&mp,&ml,&mi,&packet,&pool,&bind,&mh,1,mw,ma,mr)&&mr[0]==0x40000000);
 corrupt=1;assert(bm_htp_model_tile(&ms,&mp,&ml,&mi,&packet,&pool,&bind,&mh,1,mw,ma,mr)!=0&&ms.quarantined&&ml.failed);
 puts("PASS caller model tile ABI, destination poison and guard, correlated result; guard corruption quarantines (mock wire)");
 free(packet.cpu);free(pool.cpu);puts("PASS fixture only: 16640 results, BM999 2 ULP, +/- tolerance boundaries across 256 outputs, finite mismatch continuation, poison and guard halt");
}
