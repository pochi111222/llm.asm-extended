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
  peer(0x10000,(mode==11||mode==12)?7:0,NULL);peer(0x10001,mode==3?2:0,NULL);
  if(mode==11||mode==12)peer(0x70002,sizeof("fastrpcglink-apps"),"fastrpcglink-apps");
 }else if(cmd==1){
  assert(r(tx+t)==0x10001);w(desc,4,h);
 }else if(cmd==2){
  const char *expected=(mode==11||mode==12)?"fastrpcglink-apps":"fastrpcglink-apps-dsp";
  assert(r(tx+t)==0x10002&&r(tx+t+4)==strlen(expected)+1);
  assert(!strcmp((char*)mem+tx+t+8,expected));w(desc,4,h);
  peer(0x10004,0,NULL);
  if(mode==4)peer(0x70002,5,"oops");
  else if(mode!=11&&mode!=12)peer(0x70002,sizeof("fastrpcglink-apps-dsp"),"fastrpcglink-apps-dsp");
  if(mode==11||mode==12){
   /* Another remote device announcement after FastRPC OPEN. It is not
    * bound or acknowledged. Then batch of 100 remote intents. */
   peer(0x80002,sizeof("auxiliary-service"),"auxiliary-service");
   uint32_t at=r(desc+12);
   if(mode==12){
    /* BM951-like passive INTENT from a different channel, then a
     * valid zero-ID intent on selected FastRPC channel. */
    w(rx+at,4,0x30005);w(rx+at+4,4,1);w(rx+at+8,4,64);w(rx+at+12,4,99);
    at+=16;w(desc+12,4,at);
    w(rx+at,4,0x80005);w(rx+at+4,4,1);w(rx+at+8,4,128);w(rx+at+12,4,55);
    at+=16;w(desc+12,4,at);
    w(rx+at,4,0x70005);w(rx+at+4,4,1);w(rx+at+8,4,64);w(rx+at+12,4,0);
    w(desc+12,4,at+16);return 1;
   }
   w(rx+at,4,0x70005);w(rx+at+4,4,100);
   for(unsigned j=0;j<100;j++){w(rx+at+8+8*j,4,j?128:64);w(rx+at+12+8*j,4,7+j);}
   w(desc+12,4,at+808);
  }
 }else if(cmd==4){assert(r(tx+t)==0x70004);w(desc,4,h);
  if(mode==6){uint32_t at=r(desc+12);w(rx+at,4,0x70005);w(rx+at+4,4,1);w(rx+at+8,4,64);w(rx+at+12,4,7);w(desc+12,4,at+16);}
 }else if(cmd==5){
  assert(r(tx+t)==0x10005&&r(tx+t+4)==1&&r(tx+t+8)==(mem[smpr-14]==(433&255)?24u:16u)&&r(tx+t+12)==local_ad+1);
  local_ad++;w(desc,4,h);
 }else if(cmd==7){
  assert(r(tx+t)==0x10007&&r(tx+t+4)==40);w(desc,4,h);
  uint32_t at=r(desc+12);
  /* Test granted ACK and intent advertisement. */
  peer(0x70008,mode==8?0:1,NULL);
  if(mode!=8){at=r(desc+12);w(rx+at,4,0x70005);w(rx+at+4,4,1);w(rx+at+8,4,64);w(rx+at+12,4,7);w(desc+12,4,at+16);}
 }else if(cmd==9){
  assert(local_ad==request_count+1&&to_count==request_count+1);
  assert(r(tx+t)==0x10009&&r(tx+t+4)==(mode==12?0u:7u)&&r(tx+t+8)==40&&r(tx+t+12)==0);
  assert(r(tx+t+16)==0&&r(tx+t+20)==1&&r(tx+t+24)==0x50+16*request_count&&r(tx+t+32)==2&&r(tx+t+36)==0x10100);
  assert(r(tx+t+40)==(uint32_t)dma_bus&&r(tx+t+44)==1&&r(tx+t+48)==4096);
  request_count++;w(desc,4,h);
  if(mode==7)return 1; /* no completion; DMA still pinned */
  peer(0x70006,mode==12?0:7,NULL);
  uint32_t at=r(desc+12);w(rx+at,4,0x70009);w(rx+at+4,4,local_ad);w(rx+at+8,4,16);
  w(rx+at+12,4,0);w(rx+at+16,4,mode==9?0x60:0x50+16*(request_count-1));w(rx+at+20,4,0);
  w(rx+at+24,4,mode==10?0xfffffffb:0);w(rx+at+28,4,0);w(desc+12,4,at+32);
  dma[640]=42;dma[644]=99; /* synthetic DSP capability outputs */
 }else if(cmd==6){
  assert(r(tx+t)==0x10006&&r(tx+t+4)==local_ad);rx_done++;w(desc,4,h);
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
/* Real BM959 pattern: selected remote intent 0, TX once, peer asks
 * for 24 bytes even though one RX intent was already advertised. */
static unsigned v2_mode,v2_ack;
static void response_v2(uint32_t iid,uint32_t flag,uint32_t version,uint32_t context){
 uint32_t at=r(desc+12);
 w(rx+at,4,0x70009);w(rx+at+4,4,iid);w(rx+at+8,4,24);w(rx+at+12,4,0);
 w(rx+at+16,4,context);w(rx+at+20,4,0);w(rx+at+24,4,0);
 w(rx+at+28,4,flag);w(rx+at+32,4,17);w(rx+at+36,4,version);
 w(desc+12,4,at+40);
}
static int kick_v2(void *o){
 uint32_t t=r(desc),h=r(desc+4);if(t==h)return 1;
 unsigned cmd=r(tx+t)&65535;
 if(cmd<=4||cmd==5)return kick(o);
 if(cmd==9){
  assert(r(tx+t)==0x10009&&r(tx+t+4)==0&&r(tx+t+8)==40&&r(tx+t+24)==0x50);
  assert(local_ad==1&&to_count==1);request_count++;w(desc,4,h);
  peer(0x70006,0,NULL);peer(0x70007,24,NULL);
 }else if(cmd==8){
  assert(r(tx+t)==0x10008&&r(tx+t+4)==1&&local_ad==2);
  v2_ack++;w(desc,4,h);
  response_v2(2,v2_mode==1||v2_mode==4?1:v2_mode==2?2:v2_mode==5?5:0,
              v2_mode==3?99:2,v2_mode==6?0x60:0x50);
 }else if(cmd==6){
  assert(r(tx+t)==0x10006);uint32_t iid=r(tx+t+4);rx_done++;w(desc,4,h);
  if(iid==2&&(v2_mode==1||v2_mode==2)){
   assert(!from_count);response_v2(1,3,2,0x50);
  }
 }else assert(0);
 return 1;
}
static void v2_cases(void){
 struct bm_link_io i={0,rd,wr,syncio,kick_v2,live,now,100};
 struct bm_rpc_dma d={0,dma,dma_bus,4096,valid,to_device,from_device};
 for(unsigned how=0;how<=6;how++){
  fixture();w(smpr-14,2,433);w(rx-14,2,481);struct bm_ready alt={0};
  assert(!bm_ready_arm(&alt,rd)&&!bm_ready_arm_peer(&alt,rd));w(rx-14,2,480);
  assert(!bm_ready_peer(&alt,rd,1));mode=12;v2_mode=how;v2_ack=0;
  struct bm_link s={0};assert(!bm_link_connect(&s,&alt,&i));
  struct bm_rpc_call call;assert(bm_rpc_capability_prepare(&d,1,0x50,&call));
  int32_t rr=-999;int rc=bm_link_invoke(&s,&i,&call,&d,&rr);
  assert(request_count==1&&v2_ack==1&&s.rx_grants==1&&s.rx_req_size==24&&s.tx_requests==1);
  if(how<3){
   assert(!rc&&rr==0&&from_count==1&&s.completed_calls==1&&s.complete);
   assert(s.response_size==24&&s.response_version==2&&s.response_flags==(how?3u:0u));
   assert(s.early_count==(how?1u:0u)&&rx_done==(how?2u:1u));
  }else{
   assert(rc==(how==4?BM_TIMEOUT:BM_DRIFT)&&s.failed&&!s.completed_calls&&!from_count&&rr==-999);
   assert(s.early_count==(how==4?1u:0u));
  }
 }
 puts("PASS BM959 24-byte intent request with existing intent; V2 normal/early/hint/final, no DMA on early-only timeout, wrong version/flag/context rejected");
}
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
 assert(bm_rpc_capability_prepare(&d,1,0x60,&call));
 assert(bm_link_invoke(&s,&i,&call,&d,&ret)==BM_OK&&s.complete&&ret==0&&s.completed_calls==2&&rx_done==2&&request_count==2&&from_count==2&&s.nintents==0);
 count=writes;assert(bm_link_invoke(&s,&i,&call,&d,&ret)==BM_DENIED&&writes==count);
 assert(bm_rpc_capability_prepare(&d,1,0x70,&call));mode=7;ret=-999;
 assert(bm_link_invoke(&s,&i,&call,&d,&ret)==BM_TIMEOUT&&s.failed&&!s.complete&&s.completed_calls==2&&from_count==2&&ret==-999);
 count=writes;assert(bm_link_invoke(&s,&i,&call,&d,&ret)==BM_QUARANTINED&&writes==count);
 puts("PASS sequential distinct contexts/local intents, fresh remote intent, no reuse, third-request timeout quarantine");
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
 /* Same capability dispatcher, alternate peer path, then a newly
  * published fatal state must stop the next invocation without writes. */
 fixture();w(smpr-14,2,433);w(rx-14,2,481);
 struct bm_ready alt={0};assert(!bm_ready_arm(&alt,rd)&&!bm_ready_arm_peer(&alt,rd));
 w(rx-14,2,480);assert(!bm_ready_peer(&alt,rd,1)&&!alt.seen);
 s=(struct bm_link){0};assert(!bm_link_connect(&s,&alt,&i));
 cd=(struct bm_cdsp){.boot={.done=1},.backend=&backend,.link=s};
 assert(!bm_cdsp_capability(&cd,BM_G_ALL,&d,1,0x50,attrs,&ret)&&ret==0&&attrs[1]==42);
 assert(bm_rpc_capability_prepare(&d,1,0x60,&call));
 w(smpr-14,2,432);w(smpr+36,4,3);
 count=writes;assert(bm_link_invoke(&cd.link,&i,&call,&d,&ret)==BM_DRIFT&&cd.link.failed&&writes==count);
 puts("PASS alternate peer capability response validated; late fatal forbids next TX");
 fixture();w(smpr-14,2,433);w(rx-14,2,481);alt=(struct bm_ready){0};
 assert(!bm_ready_arm(&alt,rd)&&!bm_ready_arm_peer(&alt,rd));w(rx-14,2,480);
 assert(!bm_ready_peer(&alt,rd,1));mode=11;s=(struct bm_link){0};
 assert(!bm_link_connect(&s,&alt,&i)&&s.channel_kind==2&&s.connected);
 cd=(struct bm_cdsp){.boot={.done=1},.backend=&backend,.link=s};
 assert(!bm_cdsp_capability(&cd,BM_G_ALL,&d,1,0x50,attrs,&ret)&&ret==0&&attrs[1]==42);
 assert(cd.link.nunbound==1&&cd.link.nintents==99);
 puts("PASS remote-first 18-byte channel, late unbound OPEN and 100-intent batch, actual capability ABI fixture");
 fixture();w(smpr-14,2,433);w(rx-14,2,481);alt=(struct bm_ready){0};
 assert(!bm_ready_arm(&alt,rd)&&!bm_ready_arm_peer(&alt,rd));w(rx-14,2,480);
 assert(!bm_ready_peer(&alt,rd,1));mode=12;s=(struct bm_link){0};
 assert(!bm_link_connect(&s,&alt,&i)&&s.channel_kind==2&&s.connected);
 cd=(struct bm_cdsp){.boot={.done=1},.backend=&backend,.link=s};
 assert(!bm_cdsp_capability(&cd,BM_G_ALL,&d,1,0x50,attrs,&ret)&&ret==0&&attrs[1]==42);
 assert(cd.link.foreign_count==2&&cd.link.foreign_id==8&&cd.link.tx_requests==1&&cd.link.completed_calls==1&&cd.link.nintents==0);
 puts("PASS passive foreign INTENT ignored, zero remote intent ID used and completed");
 /* A foreign payload cannot be consumed, acknowledged, or written to DMA. */
 assert(bm_rpc_capability_prepare(&d,1,0x60,&call));
 assert(!bm_link_begin(&cd.link,&i,0,&call,&d,0));
 uint32_t at=r(desc+12),tail=r(desc+8);
 w(rx+at,4,0x30009);w(rx+at+4,4,2);w(rx+at+8,4,16);w(rx+at+12,4,0);w(desc+12,4,at+32);
 count=writes;assert(bm_link_pump(&cd.link,&i)==BM_DRIFT&&cd.link.fail_line&&r(desc+8)==tail&&writes==count&&from_count==1);
 puts("PASS foreign TX_DATA quarantines without RX tail advance or DMA completion");
 v2_cases();
 puts("SYNTHETIC PEER / DMA ONLY; PHYSICAL=NOT_RUN; NPU=NOT_RUN");
 return 0;
}
