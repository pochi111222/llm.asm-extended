#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/tcp_endpoint.h"
int main(void){
 struct tcp_endpoint e;struct net_session s={0};unsigned char mac[]={2,0,0,0,0,1},pm[]={2,0,0,0,0,2},peer[]={10,0,0,3},f[1514],r[1514],a[1514];struct net_tcp_view v;unsigned accepted;
 s.state=NET_READY;s.source=2;s.cfg.web=1;s.cfg.port=8080;s.address=(struct dhcp_lease){.ip={192,168,1,2},.mask={255,255,255,0},.gateway={192,168,1,1}};net_copy(s.mac,mac,6);assert(te_init(&e,1,2));
 unsigned n=net_tcp_build(f,sizeof f,pm,mac,peer,s.address.ip,1234,8080,10,0,2,4096,0,0);assert(!te_receive(&e,&s,0,f,n,r,sizeof r));assert(te_poll(&e,&s,0,r,sizeof r)==60);assert(net_equal(r+38,s.address.gateway,4));assert(net_arp_reply(r,60,pm,s.address.gateway,a,sizeof a));assert(!te_receive(&e,&s,1,a,60,r,sizeof r));assert(te_receive(&e,&s,2,f,n,r,sizeof r));assert(net_tcp_parse(r,60,&v)&&v.flags==18);unsigned seq=v.seq+1;
 n=net_tcp_build(f,sizeof f,pm,mac,peer,s.address.ip,1234,8080,11,seq,16,4096,0,0);assert(!te_receive(&e,&s,3,f,n,r,sizeof r));assert(e.server.slot[0].phase==TS_OPEN);
 unsigned char data[536]={0};assert(ts_write(&e.server,0,data,536,4,r,sizeof r,&accepted)&&accepted==536);assert(te_poll(&e,&s,1004,r,sizeof r));assert(e.server.slot[0].cwnd==268);
 n=net_tcp_build(f,sizeof f,pm,mac,peer,s.address.ip,1234,8080,11,seq+536,16,4096,0,0);assert(!te_receive(&e,&s,1005,f,n,r,sizeof r));assert(e.server.slot[0].cwnd>268&&e.server.slot[0].cwnd<=536);assert(ts_write(&e.server,0,data,536,1006,r,sizeof r,&accepted)&&accepted<536);
 s.state=NET_FAILED;assert(!te_poll(&e,&s,1007,r,sizeof r)&&!e.server.slot[0].phase&&!e.arp.entry[0].state);puts("PASS: routed ARP admission, TCP handshake, retransmission backoff, ACK recovery and session teardown");
}
