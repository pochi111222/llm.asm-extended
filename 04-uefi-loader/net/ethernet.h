#ifndef NET_ETHERNET_H
#define NET_ETHERNET_H
#include "nic.h"
static inline unsigned net_be16(const unsigned char *p){return ((unsigned)p[0]<<8)|p[1];}
static inline void net_put16(unsigned char *p,unsigned n){p[0]=n>>8;p[1]=n;}
static inline int net_equal(const unsigned char *a,const unsigned char *b,unsigned n){while(n--)if(*a++!=*b++)return 0;return 1;}
static inline void net_copy(unsigned char *a,const unsigned char *b,unsigned n){while(n--)*a++=*b++;}
/* Stateless ARP responder; caller supplies configured IPv4 address in wire order.
 * Returns 1 for a reply, 0 for unrelated/malformed frames. No cache yet. */
static inline int net_arp_reply(const unsigned char *in,unsigned n,const unsigned char mac[6],const unsigned char ip[4],unsigned char *out,unsigned cap){
 static const unsigned char broadcast[6]={255,255,255,255,255,255};
 static const unsigned char zero[4]={0};
 if(!in||!mac||!ip||!out||n<42||n>NET_FRAME_MAX||cap<60||net_equal(ip,zero,4))return 0;
 if(!net_equal(in,mac,6)&&!net_equal(in,broadcast,6))return 0;
 if(net_be16(in+12)!=0x806||net_be16(in+14)!=1||net_be16(in+16)!=0x800||in[18]!=6||in[19]!=4||net_be16(in+20)!=1||!net_equal(in+38,ip,4)||!net_equal(in+6,in+22,6)||(in[6]&1))return 0;
 unsigned char peer[6],peerip[4];net_copy(peer,in+22,6);net_copy(peerip,in+28,4);
 for(unsigned i=0;i<60;i++)out[i]=0;
 net_copy(out,peer,6);net_copy(out+6,mac,6);net_put16(out+12,0x806);net_put16(out+14,1);net_put16(out+16,0x800);out[18]=6;out[19]=4;net_put16(out+20,2);net_copy(out+22,mac,6);net_copy(out+28,ip,4);net_copy(out+32,peer,6);net_copy(out+38,peerip,4);return 1;
}
#endif
