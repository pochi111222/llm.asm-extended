#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/tcp.h"
int main(void){unsigned char f[1514],mac[6]={2},ip[4]={192,168,1,2},dst[4]={192,168,1,3},data[1461]={1,2,3};struct net_tcp_view v;
 for(unsigned k=0;k<=1460;k++){unsigned n=net_tcp_build(f,sizeof f,mac,mac,ip,dst,8080,12345,0xffffffff,0x12345678,0x18,4096,data,k);assert(n&&net_tcp_parse(f,n,&v));assert(v.length==k&&v.seq==0xffffffff&&v.ack==0x12345678&&v.sport==8080&&v.dport==12345&&v.flags==0x18&&v.window==4096);if(k){f[54]^=1;assert(!net_tcp_parse(f,n,&v));}}
 unsigned n=net_tcp_build(f,sizeof f,mac,mac,ip,dst,8080,12345,1,0,2,4096,0,0);assert(n==60);assert(!net_tcp_parse(f,53,&v));f[46]=0x40;assert(!net_tcp_parse(f,n,&v));assert(!net_tcp_build(f,sizeof f,mac,mac,ip,dst,8080,12345,1,0,2,4096,data,1461));assert(!net_tcp_build(f,59,mac,mac,ip,dst,8080,12345,1,0,2,4096,0,0));unsigned char good[]={2,4,5,180,1,0},bad[]={2,5,1};assert(net_tcp_options_valid(good,sizeof good));assert(!net_tcp_options_valid(bad,sizeof bad));puts("PASS: TCP wire codec, 1461 payload lengths, checksum corruption, bounds and options");}
