#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/session.h"
int main(void){
 struct net_session s; BootConfig c=config_defaults(); unsigned char mac[6]={2,1,2,3,4,5},peer[6]={2,2,3,4,5,6},f[NET_FRAME_MAX],r[NET_FRAME_MAX];
 assert(net_session_start(&s,&c,mac,1,0)&&s.state==NET_OFF);
 char cfg[]="[Network]\nEnabled=1\nDHCP=0\nIPAddress=192.168.1.250\nSubnetMask=255.255.255.0\n";
 assert(config_parse(cfg,&c));assert(net_session_start(&s,&c,mac,1,0));
 assert(net_session_poll(&s,0,f,sizeof f)==60&&s.state==NET_PROBING);
 assert(!net_session_receive(&s,0,f,60,r,sizeof r));
 assert(net_session_poll(&s,2000,f,sizeof f)==60);assert(net_session_poll(&s,4000,f,sizeof f)==60);
 assert(!net_session_poll(&s,6000,f,sizeof f)&&s.state==NET_READY);
 struct net_probe p;net_probe_start(&p,peer,s.address.ip,6000);assert(net_probe_poll(&p,6000,f,sizeof f)==60);
 assert(!net_session_receive(&s,6000,f,60,r,sizeof r)&&s.state==NET_FAILED);
 c.dhcp=1;assert(net_session_start(&s,&c,mac,1,0));
 assert(net_session_poll(&s,0,f,sizeof f));assert(net_session_poll(&s,1000,f,sizeof f));assert(net_session_poll(&s,3000,f,sizeof f));assert(net_session_poll(&s,7000,f,sizeof f));
 assert(net_session_poll(&s,15000,f,sizeof f)==60&&s.source==2);
 net_session_tx_failed(&s);assert(s.state==NET_FAILED);
 assert(net_session_start(&s,&c,mac,1,0));s.dhcp.state=DHCP_CANDIDATE;s.dhcp.offer=s.address;net_copy(s.dhcp.offer.ip,c.ip,4);net_copy(s.dhcp.offer.mask,c.mask,4);s.dhcp.expiry=10000;
 assert(net_session_poll(&s,0,f,sizeof f)==60&&s.source==1);assert(net_session_poll(&s,2000,f,sizeof f)==60);assert(net_session_poll(&s,4000,f,sizeof f)==60);assert(!net_session_poll(&s,6000,f,sizeof f)&&s.state==NET_READY);assert(!net_session_live(&s,10000)&&s.state==NET_ACQUIRE);
 puts("PASS: session fixed/DHCP candidate, fallback, probing, conflict, TX failure and expiry");
}
