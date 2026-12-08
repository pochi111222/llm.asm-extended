#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/lifecycle.h"
#include "../04-uefi-loader/net/tcp_endpoint.h"
#include "../04-uefi-loader/net/http_runtime.h"
struct mock {unsigned id,cmd,bar,status,reads,writes,pciwrites;};
static unsigned pr(void *v,unsigned b,unsigned d,unsigned f,unsigned r){(void)b;(void)d;(void)f;struct mock *m=v;return r==0?m->id:r==4?m->cmd:r==16?m->bar:0;}
static void pw(void *v,unsigned b,unsigned d,unsigned f,unsigned r,unsigned short val){(void)b;(void)d;(void)f;(void)r;struct mock *m=v;m->pciwrites++;m->cmd=val;}
static unsigned mr(void *v,unsigned r){(void)r;struct mock *m=v;m->reads++;return m->status;}
static void mw(void *v,unsigned r,unsigned x){(void)r;(void)x;((struct mock*)v)->writes++;}
static void nic(void){struct mock m={.id=0x100e8086,.cmd=6,.bar=0xfe000000};struct pci_control p={&m,pr,pw,{0,0,0,0x100e,0xfe000000}};struct net_lifecycle l={.active=1,.dev={.ready=1,.io={&m,mr,mw,0}}};l.dma.pa=0x100000;
 assert(net_lifecycle_healthy(&l,&p)&&m.reads==1);m.bar+=0x20000;assert(!net_lifecycle_healthy(&l,&p)&&m.reads==1);m.bar-=0x20000;m.cmd=2;assert(!net_lifecycle_healthy(&l,&p)&&m.reads==1);m.cmd=6;m.status=~0U;assert(!net_lifecycle_healthy(&l,&p)&&m.reads==2);m.id=~0U;assert(!net_lifecycle_healthy(&l,&p)&&m.reads==2);net_lifecycle_abandon(&l,&p);assert(!l.active&&!l.dev.ready&&l.quarantined&&l.dma.pa==0x100000&&!m.writes&&!m.pciwrites);
 puts("PASS: PCI disappearance, BAR change, lost bus master, all-ones MMIO, no stale MMIO writes, DMA retention");}
static void tcp(void){struct tcp_endpoint e;struct net_session s={0};unsigned char mac[]={2,0,0,0,0,1},pm[]={2,0,0,0,0,2},peer[]={192,168,1,3},f[1514],r[1514];struct net_tcp_view v;
 s.state=NET_READY;s.source=2;s.cfg.web=1;s.cfg.port=8080;s.address=(struct dhcp_lease){.ip={192,168,1,2},.mask={255,255,255,0}};net_copy(s.mac,mac,6);assert(te_init(&e,1,2));assert(te_gate(&e,&s,1));e.arp.entry[0]=(struct net_arp_entry){.state=2,.deadline=10000};net_copy(e.arp.entry[0].ip,peer,4);net_copy(e.arp.entry[0].mac,pm,6);
 unsigned n=net_tcp_build(f,sizeof f,pm,mac,peer,s.address.ip,1234,8080,10,0,2,4096,0,0);assert(te_receive(&e,&s,2,f,n,r,sizeof r));assert(net_tcp_parse(r,60,&v)&&v.flags==18);unsigned seq=v.seq+1;assert(e.server.slot[0].incarnation==1);assert(te_receive(&e,&s,2,f,n,r,sizeof r)&&e.incarnation==1);
 n=net_tcp_build(f,sizeof f,pm,mac,peer,s.address.ip,1234,8080,11,seq,16,4096,0,0);assert(!te_receive(&e,&s,2,f,n,r,sizeof r));struct http_slot h={0};struct http_request q;assert(!http_slot_read(&h,&e.server,0,2,&q)&&http_slot_match(&h,e.server.slot));h.dispatched=1;
 assert(ts_abort(&e.server,0,r,sizeof r)&&net_tcp_parse(r,60,&v)&&v.flags==20&&v.seq==seq&&e.server.slot[0].phase==TS_FREE);
 n=net_tcp_build(f,sizeof f,pm,mac,peer,s.address.ip,1234,8080,10,0,2,4096,0,0);assert(te_receive(&e,&s,2,f,n,r,sizeof r)&&e.incarnation==2);n=net_tcp_build(f,sizeof f,pm,mac,peer,s.address.ip,1234,8080,11,seq,16,4096,0,0);assert(!te_receive(&e,&s,2,f,n,r,sizeof r));assert(!http_slot_match(&h,e.server.slot));assert(!http_slot_read(&h,&e.server,0,2,&q)&&!h.dispatched&&h.incarnation==2);
 puts("PASS: same-tuple same-time reuse invalidates HTTP state, retransmitted SYN preserves cookie, abort emits RST");}
static void fault(void){struct web_api a={0};assert(web_try_lock(&a));web_fault(&a);web_unlock(&a);assert(a.busy==2&&!web_try_lock(&a));puts("PASS: sticky AP fault cannot be unlocked or reacquired");}
int main(void){nic();tcp();fault();return 0;}
