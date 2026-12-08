#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/address.h"
int main(void){
 struct dhcp_lease a={.ip={192,168,1,42},.mask={255,255,255,0},.gateway={192,168,1,1}},out;
 struct dhcp_client c={.state=DHCP_SELECT};assert(net_address_valid(&a));assert(!net_address_candidate(&c,&a,1,&out));c.state=DHCP_FAILED;assert(net_address_candidate(&c,&a,1,&out)==2);assert(net_address_candidate(0,&a,0,&out)==2);
 c.state=DHCP_CANDIDATE;c.offer=a;assert(net_address_candidate(&c,&a,1,&out)==1);
 a.ip[3]=255;assert(!net_address_valid(&a));a.ip[3]=42;a.gateway[2]=2;assert(!net_address_valid(&a));a.gateway[2]=1;a.mask[3]=5;assert(!net_address_valid(&a));a.mask[3]=0;
 unsigned char mac[6]={2,1,2,3,4,5},peer[6]={2,2,2,3,4,5},f[60],g[60];struct net_probe p,q;
 net_probe_start(&p,mac,a.ip,0);assert(net_probe_poll(&p,0,f,60)==60);assert(!net_probe_receive(&p,f,60));assert(!net_probe_poll(&p,1999,f,60));assert(net_probe_poll(&p,2000,f,60));assert(net_probe_poll(&p,4000,f,60));assert(!net_probe_ready(&p,5999));assert(net_probe_ready(&p,6000));
 net_probe_start(&q,peer,a.ip,0);assert(net_probe_poll(&q,0,g,60));assert(net_probe_receive(&p,g,60));assert(!net_probe_ready(&p,6000));
 net_probe_start(&p,mac,a.ip,0);assert(net_probe_poll(&p,0,f,60));assert(net_arp_reply(f,60,peer,a.ip,g,60));assert(net_probe_receive(&p,g,60));
 puts("PASS: address validation, fixed fallback selection, ARP probe timing and conflicts");
}
