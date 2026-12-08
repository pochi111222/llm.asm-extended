#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/tcp_endpoint.h"
int main(void){unsigned char b[15];for(unsigned i=0;i<15;i++)b[i]=i;assert(te_hash(0x0706050403020100ULL,0x0f0e0d0c0b0a0908ULL,b,0)==0x726fdb47dd0e0e31ULL);assert(te_hash(0x0706050403020100ULL,0x0f0e0d0c0b0a0908ULL,b,15)==0xa129ca6149be45e5ULL);struct tcp_endpoint e;assert(!te_init(&e,0,0));assert(te_init(&e,1,2));struct dhcp_lease a={0};a.ip[0]=192;a.ip[1]=168;a.ip[2]=1;a.ip[3]=2;a.mask[0]=a.mask[1]=a.mask[2]=255;unsigned char peer[]={192,168,1,3},remote[]={10,0,0,1};assert(te_peer(&a,peer));assert(!te_peer(&a,remote));a.gateway[0]=192;a.gateway[1]=168;a.gateway[2]=1;a.gateway[3]=1;assert(te_peer(&a,remote));puts("PASS: SipHash reference vectors and passive next-hop admission");}
