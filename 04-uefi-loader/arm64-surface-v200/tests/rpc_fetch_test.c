#include "rpc_service.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct bm_reverse s;
static unsigned char buf[BM_REVERSE_IN+4096] __attribute__((aligned(4096)));
static uint32_t wanted,mode,started,maps;
static uint64_t next_va=0x90000000,expected_bus,expected_len;
static unsigned char growth[BM_POOL_GROW_BYTES] __attribute__((aligned(4096)));
static int valid_g(void *c,void *p,uint64_t b,uint64_t n){(void)c;return p==growth&&b==0x108000000ULL&&n==sizeof growth;}
static int valid(void *c,void *p,uint64_t b,uint64_t n){(void)c;return p==buf&&b==0x100000&&n<=sizeof buf;}
static int sync_dma(void *c){(void)c;return 1;}
static int allocate(void *c,enum bm_pool_slice id,uint64_t n,struct bm_rpc_dma *d){
 (void)c;if(id==BM_POOL_GROW){assert(n==sizeof growth);*d=(struct bm_rpc_dma){0,growth,0x108000000ULL,n,valid_g,sync_dma,sync_dma};return BM_OK;}assert(id==BM_POOL_LISTENER);*d=(struct bm_rpc_dma){0,buf,0x100000,n,valid,sync_dma,sync_dma};return BM_OK;
}
static uint64_t get(unsigned at){uint64_t v=0;memcpy(&v,buf+at,8);return v;}
int bm_link_begin(struct bm_link *l,const struct bm_link_io *i,unsigned slot,const struct bm_rpc_call *c,const struct bm_rpc_dma *d,unsigned held){
 (void)i;(void)d;assert(slot==1&&!held&&l->slot[0].active&&l->servicing);
 if(mode>=4){
  assert(c->handle==1&&c->client==0&&c->thread==2&&c->context==0x21);
  const uint32_t *a=(void *)(uintptr_t)get(0);
  assert(a[0]==1);
  if(c->scalars==0x04020100){
   assert(a[1]==0x1000&&a[2]==0&&a[3]==0&&a[4]==16&&a[5]==0);
   const uint64_t *b=(void *)(uintptr_t)get(16);
   assert(b[0]==expected_bus&&b[1]==expected_len);maps++;
  }else{assert(c->scalars==0x05010000&&a[1]==0);
   uint64_t va,n;memcpy(&va,a+2,8);memcpy(&n,a+4,8);assert(va==0x90000000&&n==0x201000);}
  l->slot[1].active=1;return BM_OK;
 }
 assert(c->handle==7&&c->scalars==0x07010200);
 assert(c->context==0x21);
 uint32_t *in=(void *)(uintptr_t)get(0);
 assert(in[0]==81&&in[1]==BM_REVERSE_FIRST&&in[2]==((wanted+4095u)&~4095u)-BM_REVERSE_FIRST);
 l->slot[1].active=1;started++;return BM_OK;
}
int bm_link_pump(struct bm_link *l,const struct bm_link_io *i){(void)i;assert(l->slot[0].active);return mode==3||mode==6?BM_IO:BM_OK;}
int bm_link_take(struct bm_link *l,const struct bm_link_io *i,unsigned slot,int32_t *rr){
 (void)i;assert(slot==1&&l->slot[0].active);*rr=mode==2||mode==5?9:0;
 if(mode>=4){if(mode!=7&&!*rr)memcpy((void *)(uintptr_t)get(32),&next_va,8);l->slot[1].active=0;return 1;}
 uint32_t total=wanted+(mode==1);memcpy((void *)(uintptr_t)get(16),&total,4);
 memset((void *)(uintptr_t)get(32),0x6a,(size_t)get(40));
 l->slot[1].active=0;return 1;
}
static unsigned char mapped[2*1024*1024] __attribute__((aligned(4096)));
static int valid_m(void *c,void *p,uint64_t b,uint64_t n){(void)c;return p==mapped&&b==0x400000&&n<=sizeof mapped;}
static void mapped_packet(void){
 const uint32_t n=0x1c651c; uint32_t hdr[4]={9,0,n,65536},out[4]={0};
 struct bm_rpc_arg a[4]={{hdr,0,16},{s.reply,0,n},{0,out,16},{0,s.input,65536}};
 struct bm_rpc_arg small[4]={a[0],{0},a[2],a[3]};
 struct bm_rpc_dma d={0,buf,0x100000,bm_rpc_packet_bytes(2,2,small),valid,sync_dma,sync_dma};
 struct bm_rpc_dma e={0,mapped,0x400000,(n+4095u)&~4095u,valid_m,sync_dma,sync_dma};
 struct bm_rpc_packet p;
 for(unsigned j=0;j<n;j++)s.reply[j]=(unsigned char)(j*29);
 assert(bm_rpc_pack_listener_mapped(&d,&e,1,2,0x31,a,&p));
 assert(d.bytes==0x11000&&get(16)==(uintptr_t)mapped&&get(24)==n&&get(112)==e.bus&&get(120)==e.bytes);
 assert(!memcmp(mapped,s.reply,n)&&mapped[e.bytes-1]==0);
 buf[p.offset[2]]=0x55;assert(bm_rpc_unpack(&d,&p,a)&&out[0]==0x55);
 out[0]=0;buf[112]^=1;assert(!bm_rpc_unpack(&d,&p,a)&&out[0]==0);buf[112]^=1;
 e.bytes-=4096;assert(!bm_rpc_pack_listener_mapped(&d,&e,1,2,0x31,a,&p));
 puts("PASS BM983-size mapped reverse packet, page descriptor, padding, output integrity");
}
int bm_link_begin_mapped(struct bm_link *l,const struct bm_link_io *i,const struct bm_rpc_call *c,const struct bm_rpc_dma *d,const struct bm_rpc_dma *e){
 (void)l;(void)i;(void)c;(void)d;(void)e;assert(0);return BM_DENIED;
}
static void mem_test(void){
 const struct bm_service_io io={.dma=allocate};const struct bm_link_io li={0};
 struct bm_link l={0};l.servicing=1;l.slot[0].active=1;l.last_context=1;
 s.io=&io;s.client=1;s.thread=2;
 s.mem_pending=1;s.mem_flags=0x1000;s.mem_len=0x200001;s.reply_len=24;
 expected_bus=0x108000000ULL;expected_len=0x201000;mode=4;
 memset(growth,0xa5,sizeof growth);
 assert(bm_reverse_mem_service(&s,&l,&li)==BM_OK&&!s.result&&s.mem_va==0x90000000&&s.mem_success==1&&s.growth_used==0x201000&&l.slot[0].active);
 uint64_t a,b;memcpy(&a,s.reply+8,8);memcpy(&b,s.reply+16,8);
 assert(!a&&b==0x90000000&&growth[0]==0&&growth[0x200fff]==0&&growth[0x201000]==0xa5);
 s.mem_pending=2;s.mem_len=0x200001;mode=7;
 assert(bm_reverse_mem_service(&s,&l,&li)==BM_OK&&!s.result&&!s.maps[0].live&&s.growth_used==0x201000);
 s.mem_pending=1;s.mem_len=4096;s.reply_len=24;expected_bus+=0x201000;expected_len=4096;next_va=0x91000000;mode=4;
 assert(bm_reverse_mem_service(&s,&l,&li)==BM_OK&&!s.result&&s.maps[1].live&&s.growth_used==0x202000);
 s.mem_pending=1;s.mem_len=4096;s.reply_len=24;expected_bus+=4096;mode=5;
 assert(bm_reverse_mem_service(&s,&l,&li)==BM_OK&&s.result==20&&s.mem_remote==9&&s.growth_used==0x203000);
 s.mem_pending=1;s.mem_len=BM_POOL_GROW_BYTES;s.reply_len=24;mode=4;
 assert(bm_reverse_mem_service(&s,&l,&li)==BM_OK&&s.result==20&&maps==3&&s.growth_used==0x203000);
 s.mem_pending=1;s.mem_len=4096;s.reply_len=24;expected_bus+=4096;mode=6;
 assert(bm_reverse_mem_service(&s,&l,&li)==BM_IO&&l.slot[1].active&&l.slot[0].active&&s.growth_used==0x204000);
 puts("PASS nested PD map/unmap real request ABI, zeroed disjoint slice, monotonic reservations, remote denial, exhaustion, timeout");
}
int main(void){
 mapped_packet();
 const struct bm_service_io io={.dma=allocate};const struct bm_link_io link_io={0};
 s.io=&io;s.client=1;s.thread=2;s.previous=81;struct bm_link l={0};
 l.servicing=1;l.slot[0].active=1;l.last_context=1;
 wanted=BM_REVERSE_FIRST+17;s.input[0]=0x99;
 assert(bm_reverse_fetch(&s,&l,&link_io,wanted)==BM_OK&&s.input[0]==0x99&&s.input[wanted-1]==0x6a&&l.slot[0].active);
 mode=1;assert(bm_reverse_fetch(&s,&l,&link_io,wanted)==BM_DRIFT);
 mode=2;assert(bm_reverse_fetch(&s,&l,&link_io,wanted)==BM_DRIFT);
 assert(bm_reverse_fetch(&s,&l,&link_io,BM_REVERSE_IN+1)==BM_DENIED&&started==3);
 l.slot[0].active=0;assert(bm_reverse_fetch(&s,&l,&link_io,wanted)==BM_DENIED);l.slot[0].active=1;
 mode=3;assert(bm_reverse_fetch(&s,&l,&link_io,wanted)==BM_IO&&l.slot[1].active);
 puts("PASS reverse method 7 tail, length and remote errors, pinned primary, failed slot retained; fixture only");
 mem_test();
}
