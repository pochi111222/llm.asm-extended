#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/udp.h"
int main(void){unsigned char f[1514],mac[6]={2},ip[4]={192,168,1,1},dst[4]={255,255,255,255},data[1472]={1,2,3};struct net_udp_view v;
for(unsigned n=0;n<=1472;n++){unsigned len=net_udp_build(f,sizeof f,mac,mac,ip,dst,68,67,data,n);assert(len&&net_udp_parse(f,len,&v)&&v.length==n&&v.sport==68&&v.dport==67&&net_equal(v.payload,data,n));if(n){f[42]^=1;assert(!net_udp_parse(f,len,&v));f[42]^=1;}assert(!net_udp_parse(f,41,&v));}assert(!net_udp_build(f,sizeof f,mac,mac,ip,dst,68,67,data,1473));puts("PASS: UDP lengths 0..1472, checksum, corruption and truncation");}
