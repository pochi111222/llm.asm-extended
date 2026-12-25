#include "cdsp_boot.h"
#include "fastrpc_wire.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char mem[BM_SMEM_SIZE];
static uint32_t desc,tx,rx,smpr;
static unsigned writes,kicks,mode,owner;
static unsigned lease_ok,to_count,from_count,request_count,local_ad,rx_done;
static _Alignas(4096) unsigned char dma[4096];
static uint64_t dma_bus=0x112345000ULL;
static uint64_t clocktick;
static void w(uint32_t o,unsigned n,uint32_t v){for(unsigned i=0;i<n;i++)mem[o+i]=(unsigned char)(v>>(8*i));}
static uint32_t r(uint32_t o){return (uint32_t)mem[o]|(uint32_t)mem[o+1]<<8|(uint32_t)mem[o+2]<<16|(uint32_t)mem[o+3]<<24;}
static int rd(uint32_t o,void *p,size_t n){if(o>BM_SMEM_SIZE||n>BM_SMEM_SIZE-o)return 0;memcpy(p,mem+o,n);return 1;}
static int wr(void *ctx,uint32_t o,const void *p,size_t n){
 (void)ctx;assert((o==desc+4&&n==4)||(o==desc+8&&n==4)||(o>=tx&&o<=tx+16384&&n<=tx+16384-o));writes++;memcpy(mem+o,p,n);return 1;
}
static int syncio(void *ctx){(void)ctx;return 1;}
static int live(void *ctx){(void)ctx;return owner;}
static uint64_t now(void *ctx){(void)ctx;return clocktick++;}
static void peer(uint32_t cmd,uint32_t p,const char *name){
 uint32_t h=r(desc+12),n=8;
 w(rx+h,4,cmd);w(rx+h+4,4,p);
 if(name){memcpy(mem+rx+h+8,name,strlen(name)+1);n=(8+(uint32_t)strlen(name)+1+7)&~7u;}
 w(desc+12,4,h+n);
}
static int kick(void *ctx){
 (void)ctx;kicks++;uint32_t t=r(desc),h=r(desc+4);
 if(mode==2)return 0;
 if(t==h)return 1;
 unsigned cmd=r(tx+t)&65535;
 if(cmd==0){
  assert(r(tx+t)==0x10000&&r(tx+t+4)==0);w(desc,4,h);
  if(mode==1)return 1; /* no reply */
  peer(0x10000,0,NULL);peer(0x10001,mode==3?2:0,NULL);
 }else if(cmd==1){
  assert(r(tx+t)==0x10001);w(desc,4,h);
 }else if(cmd==2){
  assert(r(tx+t)==0x10002&&r(tx+t+4)==sizeof("fastrpcglink-apps-dsp"));
  assert(!strcmp((char*)mem+tx+t+8,"fastrpcglink-apps-dsp"));w(desc,4,h);
  peer(0x10004,0,NULL);
  if(mode==4)peer(0x70002,5,"oops");
  else peer(0x70002,sizeof("fastrpcglink-apps-dsp"),"fastrpcglink-apps-dsp");
 }else if(cmd==4){assert(r(tx+t)==0x70004);w(desc,4,h);
  if(mode==6){uint32_t at=r(desc+12);w(rx+at,4,0x70005);w(rx+at+4,4,1);w(rx+at+8,4,64);w(rx+at+12,4,7);w(desc+12,4,at+16);}
 }else if(cmd==5){
  assert(r(tx+t)==0x10005&&r(tx+t+4)==1&&r(tx+t+8)==16&&r(tx+t+12)==1);
  local_ad++;w(desc,4,h);
 }else if(cmd==7){
  assert(r(tx+t)==0x10007&&r(tx+t+4)==40);w(desc,4,h);
  uint32_t at=r(desc+12);
  /* Test granted ACK and intent advertisement. */
  peer(0x70008,mode==8?0:1,NULL);
  if(mode!=8){at=r(desc+12);w(rx+at,4,0x70005);w(rx+at+4,4,1);w(rx+at+8,4,64);w(rx+at+12,4,7);w(desc+12,4,at+16);}
 }else if(cmd==9){
  assert(local_ad==1&&to_count==1);
  assert(r(tx+t)==0x10009&&r(tx+t+4)==7&&r(tx+t+8)==40&&r(tx+t+12)==0);
  assert(r(tx+t+16)==0&&r(tx+t+20)==1&&r(tx+t+24)==0x50&&r(tx+t+32)==2&&r(tx+t+36)==0x10100);
  assert(r(tx+t+40)==(uint32_t)dma_bus&&r(tx+t+44)==1&&r(tx+t+48)==4096);
  request_count++;w(desc,4,h);
  if(mode==7)return 1; /* no completion; DMA still pinned */
  peer(0x70006,7,NULL);
  uint32_t at=r(desc+12);w(rx+at,4,0x70009);w(rx+at+4,4,1);w(rx+at+8,4,16);
  w(rx+at+12,4,0);w(rx+at+16,4,mode==9?0x60:0x50);w(rx+at+20,4,0);
  w(rx+at+24,4,mode==10?0xfffffffb:0);w(rx+at+28,4,0);w(desc+12,4,at+32);
  dma[640]=42;dma[644]=99; /* synthetic DSP capability outputs */
 }else if(cmd==6){
  assert(r(tx+t)==0x10006&&r(tx+t+4)==1);rx_done++;w(desc,4,h);
 } else assert(0);
 return 1;
}
static uint32_t item(uint32_t *pos,unsigned id,unsigned n){
 uint32_t a=*pos;w(a,2,0xa5a5);w(a+2,2,id);w(a+4,4,n);*pos+=16+n;return a+16;
}
static void fixture(void){
 memset(mem,0,sizeof mem);writes=kicks=mode=0;owner=1;clocktick=0;
 lease_ok=1;to_count=from_count=request_count=local_ad=rx_done=0;
 w(92,4,12u<<16);w(192,4,1);
 uint32_t t=BM_SMEM_SIZE-4096;
 memcpy(mem+t,"$TOC",4);w(t+4,4,1);w(t+8,4,1);
 w(t+32,4,0x1000);w(t+36,4,0x20000);w(t+46,2,5);w(t+48,4,64);
 memcpy(mem+0x1000,"$PRT",4);w(0x1006,2,5);w(0x1008,4,0x20000);
 uint32_t p=0x1020;
 smpr=item(&p,432,344);w(smpr,4,0x504d5324);mem[smpr+4]=1;w(smpr+8,2,5);
 w(smpr+12,2,16);w(smpr+14,2,1);memcpy(mem+smpr+20,"slave-kernel",13);
 desc=item(&p,478,32);tx=item(&p,479,16384);rx=item(&p,480,16384);
 w(0x100c,4,p-0x1000);w(0x1010,4,0x20000);
}
static struct bm_ready ready(void){
 struct bm_ready x={0};assert(bm_ready_arm(&x,rd)==BM_OK);w(smpr+36,4,2);assert(bm_ready_check(&x,rd)==BM_OK);return x;
}

static int valid(void *ctx,void *cpu,uint64_t bus,uint64_t bytes){
 (void)ctx;return lease_ok&&cpu==dma&&bus==dma_bus&&bytes==4096;
}
static int to_device(void *ctx){(void)ctx;to_count++;return 1;}
static int from_device(void *ctx){(void)ctx;from_count++;return 1;}
static uint64_t get(const unsigned char *p,unsigned n){uint64_t v=0;for(unsigned j=0;j<n;j++)v|=(uint64_t)p[j]<<(8*j);return v;}
static struct bm_link open_link(const struct bm_link_io *i,unsigned how){
 fixture();mode=how;struct bm_ready x=ready();struct bm_link s={0};
 assert(bm_link_connect(&s,&x,i)==BM_OK);return s;
}
int64_t bm_pas_init_image(uint32_t id,uint64_t pa){(void)id;(void)pa;assert(0);return -1;}
int64_t bm_pas_mem_setup(uint32_t id,uint64_t pa,uint64_t n){(void)id;(void)pa;(void)n;assert(0);return -1;}
int64_t bm_pas_auth_reset(uint32_t id){(void)id;assert(0);return -1;}
int main(void){
 struct bm_link_io i={0,rd,wr,syncio,kick,live,now,100};
 struct bm_rpc_dma d={0,dma,dma_bus,4096,valid,to_device,from_device};
 struct bm_rpc_call call;struct bm_link s;int32_t ret=-999;uint32_t attrs[256];
 s=open_link(&i,6);assert(bm_rpc_capability_prepare(&d,1,0x50,&call));
 assert(call.handle==2&&call.scalars==0x10100&&call.context==0x50&&call.client==0);
 assert(get(dma,8)==(uintptr_t)dma+512&&get(dma+8,8)==4&&get(dma+16,8)==(uintptr_t)dma+640&&get(dma+24,8)==1020);
 assert(get(dma+32,4)==1&&get(dma+40,4)==1&&get(dma+44,4)==1);
 assert(get(dma+48,8)==dma_bus&&get(dma+56,8)==4096&&get(dma+64,8)==dma_bus&&get(dma+512,4)==255);
 unsigned count=writes;lease_ok=0;assert(bm_link_invoke(&s,&i,&call,&d,&ret)==BM_DENIED&&writes==count&&!to_count);lease_ok=1;
 assert(bm_link_invoke(&s,&i,&call,&d,&ret)==BM_OK&&s.complete&&ret==0&&rx_done==1&&request_count==1&&from_count==1);
 assert(bm_rpc_capability_result(&d,attrs)&&attrs[0]==0&&attrs[1]==42&&attrs[2]==99);
 assert(bm_link_invoke(&s,&i,&call,&d,&ret)==BM_DENIED);
 puts("PASS capability inline ABI, DMA lease denial, preadvertised intent and matched reply/RX_DONE");
 s=open_link(&i,0);assert(bm_rpc_capability_prepare(&d,1,0x50,&call));
 assert(bm_link_invoke(&s,&i,&call,&d,&ret)==BM_OK&&s.complete&&from_count==1);
 puts("PASS intent request/grant, one TX_DATA and RX completion");
 for(unsigned how=7;how<=9;how++){
  s=open_link(&i,how);assert(bm_rpc_capability_prepare(&d,1,0x50,&call));
  ret=-999;int rc=bm_link_invoke(&s,&i,&call,&d,&ret);
  assert((rc==BM_TIMEOUT||rc==BM_DRIFT)&&s.failed&&!s.complete&&!from_count&&ret==-999);
  count=writes;assert(bm_link_invoke(&s,&i,&call,&d,&ret)==BM_QUARANTINED&&writes==count);
 }
 puts("PASS timeout/intent rejection/wrong context: no output, no retry, buffer remains pinned");
 s=open_link(&i,10);assert(bm_rpc_capability_prepare(&d,1,0x50,&call));
 assert(bm_link_invoke(&s,&i,&call,&d,&ret)==BM_OK&&s.complete&&ret==-5);
 puts("PASS transport success distinguished from DSP service failure");
 struct bm_cdsp_backend backend={.link_io=&i};
 struct bm_cdsp cd={.boot={.done=1},.backend=&backend,.link=open_link(&i,0)};
 count=writes;assert(bm_cdsp_capability(&cd,BM_G_EBS,&d,1,0x50,attrs,&ret)==BM_DENIED&&writes==count);
 assert(bm_cdsp_capability(&cd,BM_G_ALL,&d,1,0x50,attrs,&ret)==BM_OK&&ret==0&&attrs[1]==42);
 cd=(struct bm_cdsp){.boot={.done=1},.backend=&backend,.link=open_link(&i,10)};
 attrs[1]=123;assert(bm_cdsp_capability(&cd,BM_G_ALL,&d,1,0x50,attrs,&ret)==BM_IO&&ret==-5&&attrs[1]==123&&cd.boot.failed);
 puts("PASS dispatcher gates and capability output accepted only on matched successful service response");
 puts("SYNTHETIC PEER / DMA ONLY; PHYSICAL=NOT_RUN; NPU=NOT_RUN");
}
