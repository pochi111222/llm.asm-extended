#include "cdsp_boot.h"
#include "fastrpc_wire.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char mem[BM_SMEM_SIZE];
static uint32_t desc,tx,rx,smpr;
static unsigned writes,kicks,mode,owner;
static uint64_t clocktick;
static void w(uint32_t o,unsigned n,uint32_t v){for(unsigned i=0;i<n;i++)mem[o+i]=(unsigned char)(v>>(8*i));}
static uint32_t r(uint32_t o){return (uint32_t)mem[o]|(uint32_t)mem[o+1]<<8|(uint32_t)mem[o+2]<<16|(uint32_t)mem[o+3]<<24;}
static int rd(uint32_t o,void *p,size_t n){if(o>BM_SMEM_SIZE||n>BM_SMEM_SIZE-o)return 0;memcpy(p,mem+o,n);return 1;}
static int wr(void *ctx,uint32_t o,const void *p,size_t n){
 (void)ctx;assert((o==desc+4&&n==4)||(o==desc+8&&n==4)||(o>=tx&&o<=tx+16384&&n<=tx+16384-o));writes++;memcpy(mem+o,p,n);return 1;
}
static int syncio(void *ctx){(void)ctx;return 1;}
static unsigned delayed;
static int sync_delayed(void *ctx){
 (void)ctx;if(++delayed==3)w(rx-14,2,480);return 1;
}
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
  peer(0x10000,mode>=7?7:0,NULL);
  if(mode==7||mode==8||mode==9||mode==10||mode==11){
   if(mode==7||mode==9)peer(0x80002,sizeof("auxiliary-service"),"auxiliary-service");
   if(mode==11)peer(0x70002,sizeof("fastrpcglink-apps"),"fastrpcglink-apps");
   if(mode!=11)peer(0x10001,0,NULL);
   if(mode==7||mode==8)peer(0x70002,sizeof("fastrpcglink-apps"),"fastrpcglink-apps");
   if(mode==9)peer(0x70002,sizeof("fastrpcglink-cdsp"),"fastrpcglink-cdsp");
   if(mode==10)peer(0x70002,sizeof("fastrpcglink-apps"),"fastrpcglink-apps");
   if(mode==11)peer(0x10001,0,NULL);
   if(mode==10){uint32_t end=r(desc+12);mem[rx+end-32+8+3]=0;}
  }else peer(0x10001,mode==3?2:0,NULL);
 }else if(cmd==1){
  assert(r(tx+t)==0x10001);w(desc,4,h);
 }else if(cmd==2){
  const char *expected=mode==9?"fastrpcglink-cdsp":(mode==7||mode==8||mode==11)?"fastrpcglink-apps":"fastrpcglink-apps-dsp";
  assert(r(tx+t)==0x10002&&r(tx+t+4)==strlen(expected)+1);
  assert(!strcmp((char*)mem+tx+t+8,expected));w(desc,4,h);
  peer(0x10004,0,NULL);
  if(mode==4)peer(0x70002,5,"oops");
  else if(mode<7)peer(0x70002,sizeof("fastrpcglink-apps-dsp"),"fastrpcglink-apps-dsp");
 }else if(cmd==4){assert(r(tx+t)==0x70004);w(desc,4,h);}
 else assert(0);
 return 1;
}
static uint32_t item(uint32_t *pos,unsigned id,unsigned n){
 uint32_t a=*pos;w(a,2,0xa5a5);w(a+2,2,id);w(a+4,4,n);*pos+=16+n;return a+16;
}
static void fixture(void){
 memset(mem,0,sizeof mem);writes=kicks=mode=0;owner=1;clocktick=0;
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
/* Stub only for the new dispatcher boundary: no rerun of old PAS phases. */
static unsigned resets;
int64_t bm_pas_init_image(uint32_t id,uint64_t a){(void)id;(void)a;assert(0);return -1;}
int64_t bm_pas_mem_setup(uint32_t id,uint64_t a,uint64_t n){(void)id;(void)a;(void)n;assert(0);return -1;}
int64_t bm_pas_auth_reset(uint32_t id){assert(id==18);resets++;return 0;}
static int stub_publish(void *ctx,uint64_t a,uint64_t b,uint64_t n){(void)ctx;(void)a;(void)b;(void)n;assert(0);return BM_IO;}
static int stub_icc(void *ctx){(void)ctx;assert(0);return BM_IO;}
static int stub_rd(void *ctx,uint64_t a,uint32_t *v){(void)ctx;(void)a;(void)v;assert(0);return 0;}
static int stub_wr(void *ctx,uint64_t a,uint32_t v){(void)ctx;(void)a;(void)v;assert(0);return 0;}
static int irq(void *ctx){
 if(mode==5)w(smpr+36,4,2);
 if(mode==6){struct bm_cdsp *s=ctx;w(rx-14,2,480);
  return bm_ready_peer(&s->ready,rd,1)==BM_OK?BM_READY_PEER:BM_DRIFT;}
 return BM_OK;
}
static void dispatcher(struct bm_link_io *i){
 struct bm_firmware fw={.owned_base=0x50000000,.owned_bytes=BM_FW_BYTES,.cdsp={33554432,5084,1,14},.dtb={36864,4044,1,1}};
 struct bm_cdsp_backend b={.publish=stub_publish,.icc_enable=stub_icc,.ready_wait=irq,.smem_read=rd,.link_io=i,
  .io={0,stub_rd,stub_wr,now,1},.arc={{0x30000,8,8},{0x300a0,9,9},{0x30090,8,8},{0x300e0,3,3}}};
 fixture();resets=0;struct bm_cdsp s={.boot={.next=BM_BOOT_IMAGE_RESET},.fw=&fw,.backend=&b};
 assert(bm_cdsp_connect(&s,BM_G_ALL)==BM_DENIED&&!writes);
 assert(bm_cdsp_next(&s,BM_G_ALL)==BM_OK&&resets==1&&s.ready.armed);
 assert(bm_cdsp_next(&s,BM_G_ALL)==BM_DRIFT&&s.boot.failed&&!s.boot.done); /* IRQ callback alone does not pass */
 fixture();s=(struct bm_cdsp){.boot={.next=BM_BOOT_IMAGE_RESET},.fw=&fw,.backend=&b};mode=5;
 assert(bm_cdsp_next(&s,BM_G_ALL)==BM_OK&&bm_cdsp_next(&s,BM_G_ALL)==BM_OK&&s.boot.done&&s.ready.seen);
 assert(bm_cdsp_connect(&s,BM_G_ALL)==BM_OK&&s.link.connected);
 puts("PASS dispatcher requires fresh ready after reset and before GLINK");
 fixture();w(smpr-14,2,433);w(rx-14,2,481);
 s=(struct bm_cdsp){.boot={.next=BM_BOOT_IMAGE_RESET},.fw=&fw,.backend=&b};
 b.native_boot=1;b.ctx=&s;mode=6;
 assert(!bm_cdsp_next(&s,BM_G_ALL)&&s.ready.peer_armed);
 assert(!bm_cdsp_next(&s,BM_G_ALL)&&s.boot.done&&s.ready.peer_candidate&&!s.ready.seen);
 assert(!bm_cdsp_connect(&s,BM_G_ALL)&&s.link.connected&&s.link.peer_candidate);
 puts("PASS native dispatcher advances through alternate handshake without marking SMP2P READY");
}
static void peer_bootstrap(struct bm_link_io *i){
 struct bm_ready x={0};struct bm_link s={0};
 fixture();w(smpr-14,2,433);w(rx-14,2,481);
 assert(!bm_ready_arm(&x,rd)&&!bm_ready_arm_peer(&x,rd));
 assert(bm_ready_peer(&x,rd,1)==BM_READY_PENDING);
 w(rx-14,2,480);
 assert(bm_ready_peer(&x,rd,0)==BM_DENIED&&!writes);
 peer(0x10000,4,NULL);
 assert(bm_ready_peer(&x,rd,1)==BM_OK&&!x.seen&&x.peer_candidate&&x.peer_head==8&&!writes);
 assert(bm_link_wait_peer(&s,&x,i)==BM_OK);
 assert(bm_link_connect(&s,&x,i)==BM_OK&&s.connected&&s.peer_candidate&&!x.seen);
 fixture();w(smpr-14,2,433);x=(struct bm_ready){0};
 assert(!bm_ready_arm(&x,rd)&&bm_ready_arm_peer(&x,rd)==BM_DRIFT&&!writes);
 fixture();w(smpr-14,2,433);w(rx-14,2,481);x=(struct bm_ready){0};s=(struct bm_link){0};
 assert(!bm_ready_arm(&x,rd)&&!bm_ready_arm_peer(&x,rd));
 w(rx-14,2,480);peer(0x70002,0,NULL);
 assert(bm_ready_peer(&x,rd,1)==BM_DRIFT&&!x.peer_candidate&&!writes);
 fixture();w(smpr-14,2,433);w(rx-14,2,481);x=(struct bm_ready){0};s=(struct bm_link){0};
 assert(!bm_ready_arm(&x,rd)&&!bm_ready_arm_peer(&x,rd));
 w(rx-14,2,480);
 assert(!bm_ready_peer(&x,rd,1)&&!x.seen);
 w(smpr-14,2,432);w(smpr+36,4,3);
 assert(bm_link_connect(&s,&x,i)==BM_DENIED&&!writes);
 w(smpr-14,2,433);mode=1;
 assert(bm_link_connect(&s,&x,i)==BM_TIMEOUT&&s.failed&&!s.connected);
 puts("PASS fresh native peer bootstrap; no false READY, no notification, stale RX, unexpected initial record, fatal and timeout rejected");
}
static void remote_open_tests(struct bm_link_io *i){
 for(unsigned m=7;m<=11;m++){
  fixture();w(smpr-14,2,433);w(rx-14,2,481);struct bm_ready x={0};struct bm_link s={0};
  assert(!bm_ready_arm(&x,rd)&&!bm_ready_arm_peer(&x,rd));w(rx-14,2,480);
  assert(!bm_ready_peer(&x,rd,1));mode=m;
  int rc=bm_link_connect(&s,&x,i);
  if(m==10){assert(rc==BM_DRIFT&&s.failed&&!s.connected);continue;}
  assert(rc==BM_OK&&s.connected&&s.remote==7&&s.neg_flags==31);
  assert(s.channel_kind==(m==9?3:2)&&s.nunbound==(m==7||m==9?1u:0u));
  assert(!strcmp(s.last_open,m==9?"fastrpcglink-cdsp":"fastrpcglink-apps"));
  if(s.nunbound)assert(s.unbound[0]==8&&!strcmp(s.first_open,"auxiliary-service"));
 }
 puts("PASS native remote-driven exact 18-byte candidate OPEN, unrelated OPEN unbound, early OPEN reordered, malformed rejected");
}
int main(void){
 struct bm_link_io i={0,rd,wr,syncio,kick,live,now,100};
 fixture();struct bm_ready x={0};w(smpr+36,4,2);assert(bm_ready_arm(&x,rd)==BM_DRIFT&&x.failed);
 fixture();x=(struct bm_ready){0};assert(!bm_ready_arm(&x,rd));w(smpr+36,4,3);assert(bm_ready_check(&x,rd)==BM_DRIFT&&x.failed);
 fixture();x=ready();puts("PASS new ready edge condition / stale high and fatal rejected");
 struct bm_link s={0};owner=0;assert(bm_link_connect(&s,&x,&i)==BM_DENIED&&!writes);
 owner=1;w(desc+4,4,8);assert(bm_link_connect(&s,&x,&i)==BM_DRIFT&&!writes);w(desc+4,4,0);
 assert(bm_link_connect(&s,&x,&i)==BM_OK&&s.connected&&s.remote==7&&kicks==4);
 assert(r(desc)==r(desc+4)&&r(desc+8)==r(desc+12));
 puts("PASS GLINK v1 VERSION/ACK, bidirectional FastRPC OPEN/ACK, correct index ownership");
 fixture();x=ready();s=(struct bm_link){0};mode=1;
 assert(bm_link_connect(&s,&x,&i)==BM_TIMEOUT&&s.failed);unsigned count=writes;
 assert(bm_link_connect(&s,&x,&i)==BM_QUARANTINED&&writes==count);
 fixture();x=ready();s=(struct bm_link){0};mode=2;
 assert(bm_link_connect(&s,&x,&i)==BM_IO&&s.failed);
 fixture();x=ready();s=(struct bm_link){0};mode=3;
 assert(bm_link_connect(&s,&x,&i)==BM_DRIFT&&s.failed);
 fixture();x=ready();s=(struct bm_link){0};w(rx-14,2,481);
 assert(bm_link_connect(&s,&x,&i)==BM_DENIED&&!writes);
 fixture();x=ready();s=(struct bm_link){0};mode=4;
 assert(bm_link_connect(&s,&x,&i)==BM_DRIFT&&s.failed&&!s.connected);
 puts("PASS missing ownership/RX, dirty index, timeout, failed doorbell, unsupported negotiation/channel, quarantine");
 unsigned char request[BM_RPC_REQUEST],response[BM_RPC_RESPONSE]={0};
 struct bm_rpc_call call={.client=1,.thread=2,.handle=3,.scalars=4,.context=0x51,.bus=0x12345000,.bytes=4096};
 assert(bm_rpc_encode(&call,request)&&request[0]==1&&request[4]==2&&request[8]==0x51&&request[16]==3&&request[20]==4&&request[25]==0x50&&request[26]==0x34&&request[27]==0x12&&request[33]==0x10);
 call.bus++;assert(!bm_rpc_encode(&call,request));
 response[0]=0x51;response[8]=0xfb;response[9]=response[10]=response[11]=0xff;
 int32_t result=0;assert(bm_rpc_response(response,sizeof response,0x51,&result)&&result==-5);
 assert(!bm_rpc_response(response,sizeof response,0x61,&result)&&!bm_rpc_response(response,12,0x51,&result));
 puts("PASS FastRPC 40-byte request and 16-byte context-correlated response encoding");
 fixture();struct bm_ready_observation ob={0};
 mem[smpr+4]=0;assert(bm_ready_observe(rd,&ob)==BM_READY_PENDING&&!ob.present);
 mem[smpr+4]=1;w(smpr+14,2,0);assert(bm_ready_observe(rd,&ob)==BM_READY_PENDING&&!ob.present);
 w(smpr+14,2,1);w(smpr+36,4,2);assert(bm_ready_observe(rd,&ob)==BM_OK&&ob.present&&ob.state==2);
 w(smpr+36,4,3);assert(bm_ready_observe(rd,&ob)==BM_OK&&ob.state==3);
 mem[smpr+4]=2;assert(bm_ready_observe(rd,&ob)==BM_DRIFT);
 fixture();x=ready();s=(struct bm_link){0};w(rx-14,2,481);
 assert(bm_link_wait_peer(&s,&x,&i)==BM_TIMEOUT&&!writes&&!s.started);
 delayed=0;i.sync=sync_delayed;
 assert(bm_link_wait_peer(&s,&x,&i)==BM_OK&&s.peer_rx_size==16384&&!writes&&!s.started);
 i.sync=syncio;assert(bm_link_connect(&s,&x,&i)==BM_OK&&s.connected);
 fixture();x=ready();s=(struct bm_link){0};w(smpr+36,4,3);
 assert(bm_link_wait_peer(&s,&x,&i)==BM_DRIFT&&!writes);
 puts("PASS bounded peer publication wait, no writes until validated RX, fatal and malformed rejected");
 fixture();
 /* Independently bounded v12 global crash item, not a CDSP-private write. */
 uint32_t g=0x40000,toc=BM_SMEM_SIZE-4096;
 w(toc+8,4,2);w(toc+80,4,g);w(toc+84,4,0x10000);w(toc+92,2,0xfffe);w(toc+94,2,0xfffe);w(toc+96,4,64);
 memcpy(mem+g,"$PRT",4);w(g+4,2,0xfffe);w(g+6,2,0xfffe);w(g+8,4,0x10000);w(g+16,4,0x10000);
 uint32_t pos=g+32;uint32_t msg=item(&pos,601,64);memcpy(mem+msg,"DSP crashed",12);w(g+12,4,pos-g);
 struct bm_crash_reason cr={0};assert(bm_smem_crash(rd,&cr)==1&&cr.scan_ok&&cr.size==64&&cr.hash&&!strcmp(cr.text,"DSP CRASHED"));
 w(g+32,2,0);assert(bm_smem_crash(rd,&cr)==0&&!cr.scan_ok&&!writes);
 puts("PASS bounded global 601 crash evidence; invalid metadata rejected");
 dispatcher(&i);peer_bootstrap(&i);remote_open_tests(&i);
 puts("HOST SYNTHETIC PEER ONLY; PHYSICAL=NOT_RUN; FASTRPC_INVOKE=NOT_RUN");
}
