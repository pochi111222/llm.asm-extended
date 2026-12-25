#include "rpc_process.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char pkt[8192] __attribute__((aligned(4096)));
static unsigned char heapmem[2*1024*1024] __attribute__((aligned(4096)));
static unsigned char image[5000],sample[5000],reply[16];
static int permit,transport,remote_ret,corrupt;
static int valid(void *o,void *p,uint64_t bus,uint64_t bytes){(void)o;return (p==pkt&&bus==0x100100000ULL&&bytes==sizeof pkt)||(p==heapmem&&bus==0x102000000ULL&&bytes==sizeof heapmem);}
static int ok(void *p){(void)p;return 1;}
static int admits(void *o,const void *p,size_t n){(void)o;return permit&&p==image&&n==sizeof image;}
static uint64_t get(const unsigned char *b,unsigned n){uint64_t v=0;for(unsigned j=0;j<n;j++)v|=(uint64_t)b[j]<<(j*8);return v;}
int bm_link_invoke(struct bm_link *s,const struct bm_link_io *i,const struct bm_rpc_call *c,const struct bm_rpc_dma *d,int32_t *rr){
 (void)i;assert(d->cpu==pkt);if(transport)return transport;
 s->last_context=c->context>>4;s->invoked=1;s->complete=1;s->completed_calls++;
 if(c->handle==9){assert(c->scalars==0x03010100);uint64_t at=get(pkt+16,8)-(uintptr_t)pkt;assert(at+16<=sizeof pkt);memset(pkt+at,0xa7,16);if(corrupt)pkt[24]^=1;}
 else {assert(c->handle==1&&c->scalars==0x06040000&&(c->context&15)==1&&c->client==0);}
 *rr=remote_ret;return 0;
}
int main(void){
 struct bm_rpc_dma d={0,pkt,0x100100000ULL,sizeof pkt,valid,ok,ok};
 struct bm_rpc_dma heap={0,heapmem,0x102000000ULL,sizeof heapmem,valid,ok,ok};
 struct bm_rpc_packet p;
 struct bm_rpc_arg a[]={{sample,0,sizeof sample},{0,reply,sizeof reply}};
 for(unsigned i=0;i<sizeof sample;i++)sample[i]=(unsigned char)i;
 assert(bm_rpc_pack(&d,1,2,0x11,9,3,1,1,a,&p));
 assert(p.offset[0]==512&&p.length[0]==5000&&p.offset[1]==5632);
 assert(get(pkt+48,8)==d.bus&&get(pkt+56,8)==8192);
 assert(get(pkt+64,8)==d.bus+4096&&get(pkt+72,8)==4096);
 assert(!memcmp(pkt+512,sample,sizeof sample));
 struct bm_link link={.connected=1}; struct bm_link_io io={.live=ok};int32_t rr=0;
 assert(!bm_rpc_exchange(&link,&io,&d,1,2,0x11,9,3,1,1,a,&rr)&&reply[0]==0xa7);
 memset(reply,0,sizeof reply);corrupt=1;
 assert(bm_rpc_exchange(&link,&io,&d,1,2,0x21,9,3,1,1,a,&rr)==BM_DRIFT&&link.failed&&reply[0]==0);
 corrupt=0;
 assert(!bm_rpc_pack(&d,1,2,0x11,9,3,1,1,(struct bm_rpc_arg[]){{pkt,0,1},{0,reply,16}},&p));
 assert(!bm_rpc_pack(&d,1,2,0x11,9,3,1,1,(struct bm_rpc_arg[]){{sample,0,8192},{0,reply,16}},&p));
 puts("PASS multi-page inline packet, page descriptors, bounds, correlated output and corruption quarantine");
 struct bm_rpc_process proc={0};link=(struct bm_link){.connected=1};
 assert(bm_rpc_create_pd(&proc,&link,&io,&d,&heap,image,sizeof image,admits,0,1,2,1,&rr)==BM_DENIED&&!proc.state);
 permit=1;transport=BM_TIMEOUT;
 assert(bm_rpc_create_pd(&proc,&link,&io,&d,&heap,image,sizeof image,admits,0,1,2,1,&rr)==BM_TIMEOUT&&proc.state==3&&link.failed);
 proc=(struct bm_rpc_process){0};link=(struct bm_link){.connected=1};transport=0;remote_ret=-3;
 assert(bm_rpc_create_pd(&proc,&link,&io,&d,&heap,image,sizeof image,admits,0,1,2,1,&rr)==BM_IO&&proc.state==3&&rr==-3);
 proc=(struct bm_rpc_process){0};link=(struct bm_link){.connected=1};remote_ret=0;
 assert(!bm_rpc_create_pd(&proc,&link,&io,&d,&heap,image,sizeof image,admits,0,1,2,1,&rr)&&proc.state==2&&proc.heap_bytes==sizeof heapmem);
 assert(bm_rpc_create_pd(&proc,&link,&io,&d,&heap,image,sizeof image,admits,0,1,2,2,&rr)==BM_DENIED);
 proc=(struct bm_rpc_process){0};
 assert(!bm_rpc_process_prepare_mode(&proc,&d,&heap,image,sizeof image,admits,0,1,2,1,1,&p));
 assert(p.call.scalars==0x07040000&&get(pkt+p.offset[0]+16,4)==8);
 puts("PASS nonsecure unsigned PD method 7 attr 8");
 puts("PASS create PD packet, authenticated image required, heap retained, timeout and remote refusal quarantine");
 puts("SYNTHETIC TRANSPORT ONLY; physical=N/A; compute=N/A");
}
