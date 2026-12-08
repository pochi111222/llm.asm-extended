#ifndef NET_TCP_H
#define NET_TCP_H
#include "ipv4.h"
/* Stateless TCP wire codec. Caller owns routing, sequence and connection policy. */
struct net_tcp_view {const unsigned char *src,*dst,*options,*payload; unsigned sport,dport,seq,ack,flags,window,options_len,length;};
static inline unsigned net_tcp_u32(const unsigned char *p){return ((unsigned)net_be16(p)<<16)|net_be16(p+2);}
static inline void net_tcp_put32(unsigned char *p,unsigned v){net_put16(p,v>>16);net_put16(p+2,v&65535);}
static inline unsigned net_tcp_sum(const unsigned char *ip,const unsigned char *t,unsigned n){
 unsigned s=6+n;for(unsigned i=12;i<20;i+=2)s+=net_be16(ip+i);
 for(unsigned i=0;i+1<n;i+=2)s+=net_be16(t+i);
 if(n&1)s+=(unsigned)t[n-1]<<8;
 while(s>>16)s=(s&65535)+(s>>16);
 return (~s)&65535;
}
static inline int net_tcp_options_valid(const unsigned char *p,unsigned n){
 for(unsigned i=0;i<n;){unsigned k=p[i++];if(!k)return 1;if(k==1)continue;if(i>=n)return 0;unsigned l=p[i++];if(l<2||l-2>n-i)return 0;i+=l-2;}return 1;
}
static inline int net_tcp_parse(const unsigned char *f,unsigned n,struct net_tcp_view *v){
 if(!f||!v||n<54||n>NET_FRAME_MAX||net_be16(f+12)!=0x800)return 0;
 const unsigned char *ip=f+14,*t=ip+20;unsigned total=net_be16(ip+2),h=(t[12]>>4)*4;
 if(ip[0]!=0x45||ip[9]!=6||!ip[8]||net_checksum(ip,20)||(net_be16(ip+6)&0xbfff)||total<40||total>n-14||h<20||h>total-20||(t[12]&15)||!net_be16(t)||!net_be16(t+2))return 0;
 if(net_tcp_sum(ip,t,total-20)||!net_tcp_options_valid(t+20,h-20))return 0;
 *v=(struct net_tcp_view){ip+12,ip+16,t+20,t+h,net_be16(t),net_be16(t+2),net_tcp_u32(t+4),net_tcp_u32(t+8),t[13],net_be16(t+14),h-20,total-20-h};return 1;
}
static inline unsigned net_tcp_build(unsigned char *f,unsigned cap,const unsigned char sm[6],const unsigned char dm[6],const unsigned char si[4],const unsigned char di[4],unsigned sp,unsigned dp,unsigned seq,unsigned ack,unsigned flags,unsigned window,const unsigned char *data,unsigned n){
 if(!f||!sm||!dm||!si||!di||(!data&&n)||n>1460||!sp||sp>65535||!dp||dp>65535||flags>255||window>65535)return 0;
 unsigned frame=54+n,wire=frame<60?60:frame;if(cap<wire)return 0;
 for(unsigned i=0;i<wire;i++)f[i]=0;
 net_copy(f,dm,6);net_copy(f+6,sm,6);net_put16(f+12,0x800);
 unsigned char *ip=f+14,*t=ip+20;ip[0]=0x45;ip[8]=64;ip[9]=6;net_put16(ip+2,40+n);net_put16(ip+6,0x4000);net_copy(ip+12,si,4);net_copy(ip+16,di,4);net_put16(ip+10,net_checksum(ip,20));
 net_put16(t,sp);net_put16(t+2,dp);net_tcp_put32(t+4,seq);net_tcp_put32(t+8,ack);t[12]=0x50;t[13]=flags;net_put16(t+14,window);if(n)net_copy(t+20,data,n);net_put16(t+16,net_tcp_sum(ip,t,20+n));return wire;
}
#endif
