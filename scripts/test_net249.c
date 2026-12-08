#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/session.h"
int main(void){
 struct dhcp_client c;unsigned char mac[6]={2,1,2,3,4,5},bm[6]={255,255,255,255,255,255},si[4]={192,168,1,1},di[4]={255,255,255,255},f[1514],p[300]={0};struct net_udp_view v;
 assert(dhcp_client_start(&c,mac,123,0));c.state=DHCP_BOUND;c.offer=(struct dhcp_lease){{192,168,1,42},{255,255,255,0},{192,168,1,1},{192,168,1,1},80,0,0};dhcp_set_lease(&c,0,80);
 assert(!dhcp_rebind_poll(&c,69999,f,sizeof f));unsigned n=dhcp_rebind_poll(&c,70000,f,sizeof f);assert(n&&net_udp_parse(f,n,&v)&&v.payload[242]==3&&v.payload[243]==55&&v.payload[15]==42);
 assert(!dhcp_rebind_poll(&c,70999,f,sizeof f));assert(dhcp_rebind_poll(&c,71000,f,sizeof f));
 p[0]=2;p[1]=1;p[2]=6;p[7]=124;p[16]=192;p[17]=168;p[18]=1;p[19]=42;net_copy(p+28,mac,6);p[236]=99;p[237]=130;p[238]=83;p[239]=99;
 unsigned char opts[]={53,1,5,54,4,192,168,1,1,1,4,255,255,255,0,3,4,192,168,1,1,51,4,0,0,0,80,255};net_copy(p+240,opts,sizeof opts);
 n=net_udp_build(f,sizeof f,mac,bm,si,di,67,68,p,sizeof p);assert(dhcp_rebind_receive(&c,72000,f,n)==1&&c.expiry==152000&&c.rebind_at==142000);
 assert(!dhcp_rebind_receive(&c,72001,f,n));assert(dhcp_rebind_poll(&c,142000,f,sizeof f));p[7]=125;p[19]=43;n=net_udp_build(f,sizeof f,mac,bm,si,di,67,68,p,sizeof p);assert(dhcp_rebind_receive(&c,143000,f,n)==-1&&c.state==DHCP_FAILED);
 puts("PASS: T2 rebind wire format, timing, ACK extension, stale reply and changed address rejection");
}
