#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/tcp_endpoint.h"
#include "../04-uefi-loader/serial_queue.h"
static unsigned char mac[]={2,1,2,3,4,5},peer[]={2,6,7,8,9,10},bm[]={255,255,255,255,255,255},ip[]={192,168,1,42},server[]={192,168,1,1},broadcast[]={255,255,255,255};
static unsigned char f[NET_FRAME_MAX],out[NET_FRAME_MAX];
static unsigned ack(unsigned xid,unsigned type,unsigned last,unsigned t1,unsigned t2){
 unsigned char p[300]={0};p[0]=2;p[1]=1;p[2]=6;p[4]=xid>>24;p[5]=xid>>16;p[6]=xid>>8;p[7]=xid;net_copy(p+16,ip,4);p[19]=last;net_copy(p+28,mac,6);p[236]=99;p[237]=130;p[238]=83;p[239]=99;
 unsigned char opts[]={53,1,type,54,4,192,168,1,1,1,4,255,255,255,0,3,4,192,168,1,1,51,4,0,0,0,80,58,4,0,0,0,t1,59,4,0,0,0,t2,255};net_copy(p+240,opts,sizeof opts);
 return net_udp_build(f,sizeof f,peer,bm,server,broadcast,67,68,p,sizeof p);
}
static void dhcp(void){
 struct net_session s;BootConfig cfg=config_defaults();cfg.network=cfg.dhcp=cfg.web=1;assert(net_session_start(&s,&cfg,mac,123,0));unsigned n=net_session_poll(&s,0,out,sizeof out);assert(n);
 n=ack(123,2,42,20,60);net_session_receive(&s,1,f,n,out,sizeof out);assert(s.dhcp.state==DHCP_REQUEST);assert(net_session_poll(&s,1,out,sizeof out));
 n=ack(123,5,42,20,60);net_session_receive(&s,2,f,n,out,sizeof out);assert(s.dhcp.renew_at==20002&&s.dhcp.rebind_at==60002);for(unsigned i=0;i<3;i++)assert(net_session_poll(&s,2+i*2000,out,sizeof out)==60);assert(!net_session_poll(&s,6002,out,sizeof out)&&s.state==NET_READY);
 assert(!net_session_poll(&s,20001,out,sizeof out));assert(net_session_poll(&s,20002,out,sizeof out)==60);assert(net_arp_reply(out,60,peer,server,f,sizeof f));net_session_receive(&s,20003,f,60,out,sizeof out);
 struct net_udp_view v;n=net_session_poll(&s,20003,out,sizeof out);assert(n&&net_udp_parse(out,n,&v)&&net_equal(out,peer,6)&&net_equal(v.dst,server,4)&&net_equal(v.payload+12,ip,4));assert(dhcp_u32(v.payload+4)==124);
 /* Wrong xid ignored, then valid ACK extends timers. */
 n=ack(125,5,42,10,50);net_session_receive(&s,20004,f,n,out,sizeof out);assert(s.dhcp.expiry==80002);
 n=ack(124,5,42,10,50);net_session_receive(&s,20005,f,n,out,sizeof out);assert(s.dhcp.expiry==100005&&s.dhcp.renew_at==30005&&s.dhcp.rebind_at==70005);
 n=net_session_poll(&s,70005,out,sizeof out);assert(n&&net_udp_parse(out,n,&v)&&net_equal(out,bm,6)&&net_equal(v.dst,broadcast,4));
 struct tcp_endpoint e;assert(te_init(&e,1,2));assert(te_gate(&e,&s,70006));e.server.slot[0].phase=TS_OPEN;
 assert(!te_gate(&e,&s,100005)&&s.state==NET_ACQUIRE&&!e.server.slot[0].phase&&!s.address.ip[0]&&s.epoch==1);assert(!net_session_poll(&s,101004,out,sizeof out));n=net_session_poll(&s,101005,out,sizeof out);assert(n&&net_udp_parse(out,n,&v)&&dhcp_u32(v.payload+4)==126&&v.payload[242]==1);
 s.dhcp.offer.t1=70;s.dhcp.offer.t2=10;dhcp_set_lease(&s.dhcp,0,80);assert(s.dhcp.renew_at==40000&&s.dhcp.rebind_at==70000);
 puts("PASS: DHCP T1 ARP/unicast, server timers, stale xid, T2 broadcast, expiry invalidates TCP, reacquisition, invalid timers");
}
static void tcp(void){struct tcp_server t;ts_init(&t,ip,mac,8080);for(unsigned i=0;i<12;i++){
 unsigned port=1000+i;struct ts_slot *p=t.slot;*p=(struct ts_slot){.phase=TS_WAIT,.timer=120000};p->c.port=port;p->c.snd=101;p->c.rcv=51;net_copy(p->c.peer,server,4);net_copy(p->mac,peer,6);
 assert(!ts_poll(&t,10+i,out,sizeof out)&&p->phase==TS_FREE);
 unsigned n=net_tcp_build(f,sizeof f,peer,mac,server,ip,port,8080,50,101,17,4096,0,0);assert(ts_receive(&t,f,n,0,20+i,out,sizeof out));struct net_tcp_view v;assert(net_tcp_parse(out,60,&v)&&v.flags==16&&v.ack==51);
 n=net_tcp_build(f,sizeof f,peer,mac,server,ip,port,8080,60,0,2,4096,0,0);assert(!ts_receive(&t,f,n,99,30+i,out,sizeof out));
 }
 unsigned n=net_tcp_build(f,sizeof f,peer,mac,server,ip,2000,8080,60,0,2,4096,0,0);assert(ts_receive(&t,f,n,99,50,out,sizeof out)&&t.slot[0].phase==TS_SYN);
 for(unsigned i=0;i<TCP_CONN_COUNT;i++){t.slot[i].phase=TS_OPEN;t.slot[i].update=1;t.slot[i].timer=1000;t.slot[i].c.port=3000+i;net_copy(t.slot[i].c.peer,server,4);net_copy(t.slot[i].mac,peer,6);}t.cursor=0;
 for(unsigned i=0;i<TCP_CONN_COUNT;i++){assert(ts_poll(&t,100,out,sizeof out));struct net_tcp_view v;assert(net_tcp_parse(out,60,&v)&&v.dport==3000+i);}
 puts("PASS: TIME_WAIT tombstones, duplicate FIN ACK, old tuple blocked, fresh tuple admitted, round-robin poll");}
static void uart(void){struct serial_queue q={0};unsigned c;serial_queue_push(&q,'A',0);serial_queue_push(&q,'B',0);assert(serial_queue_pop(&q,&c)&&c=='A');assert(serial_queue_pop(&q,&c)&&c=='B');for(unsigned i=0;i<SERIAL_QUEUE_CAP;i++)serial_queue_push(&q,'x',0);serial_queue_push(&q,'y',0);assert(!serial_queue_pop(&q,&c));serial_queue_push(&q,'\r',0);assert(serial_queue_pop(&q,&c)&&c==SERIAL_QUEUE_ERROR);serial_queue_push(&q,'x',1);serial_queue_push(&q,'z',0);serial_queue_push(&q,'\n',0);serial_queue_push(&q,'q',0);assert(serial_queue_pop(&q,&c)&&c==SERIAL_QUEUE_ERROR);assert(serial_queue_pop(&q,&c)&&c=='q');assert(q.errors==2);puts("PASS: UART queue order, capacity, hardware error and damaged-line discard");}
int main(void){dhcp();tcp();uart();return 0;}
