#define main original_sequence_test
#include "rpc_sequence_test.c"
#undef main
static _Alignas(4096) unsigned char second[4096];
static unsigned sync2to,sync2from,posted,acks;
static int valid2(void *o,void *cpu,uint64_t bus,uint64_t bytes){
 (void)o;return lease_ok&&cpu==second&&bus==dma_bus+4096&&bytes==4096;
}
static int to2(void *o){(void)o;sync2to++;return 1;}
static int from2(void *o){(void)o;sync2from++;return 1;}
static void reply2(uint32_t intent,uint32_t ctx,int32_t result){
 uint32_t at=r(desc+12);w(rx+at,4,0x70009);w(rx+at+4,4,intent);
 w(rx+at+8,4,16);w(rx+at+12,4,0);w(rx+at+16,4,ctx);w(rx+at+20,4,0);
 w(rx+at+24,4,(uint32_t)result);w(rx+at+28,4,0);w(desc+12,4,at+32);
}
static int kick2(void *o){
 uint32_t t=r(desc),h=r(desc+4);if(t==h)return 1;
 unsigned cmd=r(tx+t)&65535;if(cmd<=4)return kick(o);
 if(cmd==5){local_ad++;assert(r(tx+t+12)==local_ad);w(desc,4,h);}
 else if(cmd==7){w(desc,4,h);peer(0x70008,1,NULL);
  uint32_t at=r(desc+12);w(rx+at,4,0x70005);w(rx+at+4,4,1);
  w(rx+at+8,4,64);w(rx+at+12,4,7);w(desc+12,4,at+16);
 }else if(cmd==9){
  assert(r(tx+t+4)==7);uint32_t c=r(tx+t+24);
  assert(c==0x51+16*posted);posted++;w(desc,4,h);
  peer(0x7000e,7,NULL); /* remote intent reusable only after TX_DONE */
  if(posted==2&&mode==22){reply2(1,0x51,0);reply2(2,0x61,-9);}
  else if(posted==2)reply2(1,mode==21?0x91:0x61,-9); /* reply uses OTHER local intent */
 }else if(cmd==6){acks++;w(desc,4,h);}
 else assert(0);
 return 1;
}
static void scenario(unsigned how){
 struct bm_link_io io={0,rd,wr,syncio,kick2,live,now,100};
 struct bm_rpc_dma d={0,dma,dma_bus,4096,valid,to_device,from_device};
 struct bm_rpc_dma e={0,second,dma_bus+4096,4096,valid2,to2,from2};
 struct bm_link s=open_link(&io,0);mode=how;
 posted=acks=sync2to=sync2from=0;
 struct bm_rpc_call a={1,2,3,0x10100,0x51,d.bus,d.bytes};
 struct bm_rpc_call b={1,3,4,0x10100,0x61,e.bus,e.bytes};
 assert(bm_link_begin(&s,&io,0,&a,&d,1)==BM_OK);
 struct bm_rpc_call alias=b;alias.bus=d.bus;
 assert(bm_link_begin(&s,&io,1,&alias,&d,0)==BM_DENIED);
 int32_t out=123;assert(bm_link_invoke(&s,&io,&b,&e,&out)==BM_DENIED);
 for(unsigned j=0;j<20&&!s.slot[0].txdone;j++)assert(bm_link_pump(&s,&io)==BM_OK);
 assert(s.slot[0].txdone&&!s.slot[0].reply&&posted==1);
 clocktick+=1000; /* listener can remain awaiting response */
 assert(bm_link_pump(&s,&io)==BM_OK);
 assert(bm_link_begin(&s,&io,1,&b,&e,0)==BM_OK);
 for(unsigned j=0;j<20;j++){
  int rc=bm_link_pump(&s,&io);
  if(how==21&&rc){assert(rc==BM_DRIFT&&s.failed);break;}
  assert(rc==BM_OK);if(s.slot[1].ready)break;
 }
 if(how==21){assert(s.failed&&!sync2from&&!from_count&&bm_link_take(&s,&io,1,&out)==BM_QUARANTINED);return;}
 assert(s.slot[1].ready&&!s.slot[0].ready&&sync2from==1&&!from_count&&acks==1);
 assert(bm_link_take(&s,&io,1,&out)==1&&out==-9&&!s.complete);
 assert(bm_link_take(&s,&io,0,&out)==0);
 reply2(2,0x51,0);
 for(unsigned j=0;j<5&&!s.slot[0].ready;j++)assert(bm_link_pump(&s,&io)==BM_OK);
 assert(bm_link_take(&s,&io,0,&out)==1&&out==0&&s.complete&&s.completed_calls==2&&from_count==1&&acks==2);
 assert(bm_link_begin(&s,&io,0,&a,&d,0)==BM_DENIED);
}
static unsigned serviced;
static int service(void *o,struct bm_link *s,const struct bm_link_io *i){
 struct bm_rpc_dma *d=o;int32_t rr=-1;
 assert(s->servicing&&bm_link_take(s,i,1,&rr)==1&&rr==0);
 struct bm_rpc_call a={1,2,3,0x10100,0x71,d->bus,d->bytes};
 assert(bm_link_invoke(s,i,&a,d,&rr)==BM_DENIED); /* no recursion */
 serviced++;
 return bm_link_begin(s,i,1,&a,d,1);
}
static void wrapper(void){
 struct bm_link_io io={0,rd,wr,syncio,kick2,live,now,100};
 struct bm_rpc_dma d={0,dma,dma_bus,4096,valid,to_device,from_device};
 struct bm_rpc_dma e={0,second,dma_bus+4096,4096,valid2,to2,from2};
 struct bm_link s=open_link(&io,0);mode=22;
 posted=acks=sync2to=sync2from=serviced=0;
 s.service=service;s.service_ctx=&d;
 struct bm_rpc_call a={1,2,3,0x10100,0x51,d.bus,d.bytes};
 struct bm_rpc_call b={1,3,4,0x10100,0x61,e.bus,e.bytes};
 assert(bm_link_begin(&s,&io,1,&a,&d,1)==BM_OK);
 for(unsigned j=0;j<20&&!s.slot[1].txdone;j++)assert(bm_link_pump(&s,&io)==BM_OK);
 int32_t out=123;
 assert(bm_link_invoke(&s,&io,&b,&e,&out)==BM_OK&&out==-9&&serviced==1);
 assert(s.slot[1].active&&s.slot[1].held&&s.slot[1].call.context==0x71&&!s.complete);
 puts("PASS synchronous primary invokes service hook and rearms listener; no recursive call");
}
static void deadline_scope(void){
 struct bm_link_io io={0,rd,wr,syncio,kick2,live,now,100};
 struct bm_rpc_dma d={0,dma,dma_bus,4096,valid,to_device,from_device};
 for(unsigned j=0;j<4;j++){
  struct bm_link s=open_link(&io,0);
  s.peer_candidate=1;s.service=service;s.service_ctx=&d;
  struct bm_rpc_call a={1,2,j==2?9u:8u,0x02020200,0x51,d.bus,d.bytes};
  assert(bm_link_begin(&s,&io,0,&a,&d,0)==BM_OK);
  s.slot[0].sent=s.slot[0].txdone=j!=1;
  clocktick=s.slot[0].start+100;
  if(j==0||j==3){
   assert(bm_link_pump(&s,&io)==BM_OK);
   if(j==3){s.slot[0].progress=s.slot[0].start+2399;clocktick=s.slot[0].start+2400;}
   else clocktick=s.slot[0].start+400;
  }
  assert(bm_link_pump(&s,&io)==BM_TIMEOUT&&s.failed&&s.timeout_slot==1&&s.timeout_context==0x51);
 }
 puts("PASS pump timeout scope: open1 ACK only, ordinary/unacked unchanged, hard cap");
}
static _Alignas(4096) unsigned char third[4096];
static unsigned third_ok=1,third_sync;
static int valid3(void *o,void *cpu,uint64_t bus,uint64_t bytes){
 (void)o;return third_ok&&cpu==third&&bus==dma_bus+8192&&bytes==4096;
}
static int to3(void *o){(void)o;third_sync++;return 1;}
static void mapped_lease(unsigned lose){
 struct bm_link_io io={0,rd,wr,syncio,kick2,live,now,100};
 struct bm_rpc_dma d={0,dma,dma_bus,4096,valid,to_device,from_device};
 struct bm_rpc_dma e={0,third,dma_bus+8192,4096,valid3,to3,from2};
 struct bm_link s=open_link(&io,0);posted=acks=third_sync=0;third_ok=1;
 struct bm_rpc_call a={1,2,7,0x06020200,0x51,d.bus,d.bytes};
 assert(bm_link_begin_mapped(&s,&io,&a,&d,&d)==BM_DENIED);
 assert(bm_link_begin_mapped(&s,&io,&a,&d,&e)==BM_OK&&third_sync==1);
 for(unsigned j=0;j<20&&!s.slot[1].txdone;j++)assert(bm_link_pump(&s,&io)==BM_OK);
 assert(s.slot[1].txdone&&s.slot[1].extra.bytes==4096);
 struct bm_rpc_call b={1,2,8,0x02020200,0x61,e.bus,e.bytes};
 assert(bm_link_begin(&s,&io,0,&b,&e,0)==BM_DENIED);
 if(lose){third_ok=0;assert(bm_link_pump(&s,&io)==BM_DENIED&&s.failed&&s.slot[1].extra.bytes==4096);return;}
 reply2(1,0x51,0);
 for(unsigned j=0;j<20&&!s.slot[1].ready;j++)assert(bm_link_pump(&s,&io)==BM_OK);
 int32_t rr=1;assert(bm_link_take(&s,&io,1,&rr)==1&&!rr&&!s.slot[1].active&&!s.slot[1].extra.bytes);
}
int main(void){
 mapped_lease(0);mapped_lease(1);
 puts("PASS mapped reverse DMA held until matching response, stale lease quarantined");
 scenario(20);puts("PASS held listener + primary, disjoint DMA, reversed responses, arbitrary valid RX intent, RX_DONE_W_REUSE");
 scenario(21);puts("PASS unknown context quarantines both requests before DMA completion/output");
 wrapper();
 deadline_scope();
 assert(!bm_link_open_expired(100,0,0,100)); /* normal budget exceeded */
 assert(!bm_link_open_expired(399,0,0,100));
 assert(bm_link_open_expired(400,0,0,100));
 assert(!bm_link_open_expired(2399,0,2300,100));
 assert(bm_link_open_expired(2400,0,2399,100));
 assert(bm_link_open_expired(5,1,6,100));
 assert(bm_link_open_expired(5,2,1,100));
 assert(bm_link_open_expired(0,0,0,0));
 puts("PASS bounded open1 idle/absolute timeout and invalid clocks");
 puts("SYNTHETIC PEER ONLY; PHYSICAL=NOT_RUN; NPU=NOT_RUN");
}
