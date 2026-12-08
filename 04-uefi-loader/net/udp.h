#ifndef NET_UDP_H
#define NET_UDP_H
#include "ipv4.h"
struct net_udp_view {const unsigned char *src,*dst,*payload; unsigned sport,dport,length;};
static inline unsigned net_udp_sum(const unsigned char *ip,const unsigned char *udp,unsigned len){
 unsigned s=17+len;for(unsigned i=12;i<20;i+=2)s+=net_be16(ip+i);
 for(unsigned i=0;i+1<len;i+=2)s+=net_be16(udp+i);
 if(len&1)s+=(unsigned)udp[len-1]<<8;
 while(s>>16)s=(s&65535)+(s>>16);
 return (~s)&65535;
}
/* Ethernet IPv4 UDP, no options, fragmentation or VLAN. Caller filters destination. */
static inline int net_udp_parse(const unsigned char *f,unsigned n,struct net_udp_view *v){
 if(!f||!v||n<42||n>NET_FRAME_MAX||net_be16(f+12)!=0x800)return 0;
 const unsigned char *ip=f+14,*u=ip+20;unsigned total=net_be16(ip+2),len=net_be16(u+4);
 if(ip[0]!=0x45||ip[9]!=17||!ip[8]||net_checksum(ip,20)||(net_be16(ip+6)&0xbfff)||total<28||total>n-14||len<8||len!=total-20||!net_be16(u+2))return 0;
 if(net_be16(u+6)&&net_udp_sum(ip,u,len))return 0;
 *v=(struct net_udp_view){ip+12,ip+16,u+8,net_be16(u),net_be16(u+2),len-8};return 1;
}
static inline unsigned net_udp_build(unsigned char *f,unsigned cap,const unsigned char sm[6],const unsigned char dm[6],const unsigned char si[4],const unsigned char di[4],unsigned sp,unsigned dp,const unsigned char *data,unsigned n){
 if(!f||!sm||!dm||!si||!di||(!data&&n)||n>1472||sp>65535||!dp||dp>65535)return 0;
 unsigned frame=42+n,wire=frame<60?60:frame;if(cap<wire)return 0;
 for(unsigned i=0;i<wire;i++)f[i]=0;
 net_copy(f,dm,6);net_copy(f+6,sm,6);net_put16(f+12,0x800);
 unsigned char *ip=f+14,*u=ip+20;ip[0]=0x45;ip[8]=64;ip[9]=17;net_put16(ip+2,28+n);net_copy(ip+12,si,4);net_copy(ip+16,di,4);net_put16(ip+10,net_checksum(ip,20));
 net_put16(u,sp);net_put16(u+2,dp);net_put16(u+4,8+n);if(n)net_copy(u+8,data,n);unsigned sum=net_udp_sum(ip,u,8+n);net_put16(u+6,sum?sum:65535);return wire;
}
#endif
