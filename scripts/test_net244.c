#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/dhcp.h"
int main(void){unsigned char f[1514],p[300]={0},mac[6]={2,1,2,3,4,5},bm[6]={255,255,255,255,255,255},si[4]={192,168,1,1},di[4]={255,255,255,255};struct net_udp_view v;struct dhcp_lease l;
 unsigned n=dhcp_build(f,sizeof f,mac,123,0);assert(n&&net_udp_parse(f,n,&v)&&v.sport==68&&v.dport==67&&v.payload[242]==1);
 p[0]=2;p[1]=1;p[2]=6;p[7]=123;p[16]=192;p[17]=168;p[18]=1;p[19]=42;net_copy(p+28,mac,6);p[236]=99;p[237]=130;p[238]=83;p[239]=99;
 unsigned char opts[]={53,1,2,54,4,192,168,1,1,1,4,255,255,255,0,3,4,192,168,1,1,51,4,0,0,14,16,255};net_copy(p+240,opts,sizeof opts);
 n=net_udp_build(f,sizeof f,mac,bm,si,di,67,68,p,sizeof p);assert(dhcp_parse(f,n,mac,123,&l)==2&&l.ip[3]==42&&l.lease==3600);assert(!dhcp_parse(f,n,mac,124,&l));
 n=dhcp_build(f,sizeof f,mac,123,&l);assert(n&&net_udp_parse(f,n,&v)&&v.payload[242]==3&&v.payload[244]==4);
 p[242]=5;n=net_udp_build(f,sizeof f,mac,bm,si,di,67,68,p,sizeof p);assert(dhcp_parse(f,n,mac,123,&l)==5);
 p[242]=6;n=net_udp_build(f,sizeof f,mac,bm,si,di,67,68,p,sizeof p);assert(dhcp_parse(f,n,mac,123,&l)==6);
 p[242]=5;p[244]=255;n=net_udp_build(f,sizeof f,mac,bm,si,di,67,68,p,sizeof p);assert(!dhcp_parse(f,n,mac,123,&l));
 puts("PASS: DHCP discover/request, offer/ack/nak, xid and malformed options");}
