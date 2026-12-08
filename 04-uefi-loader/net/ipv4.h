#ifndef NET_IPV4_H
#define NET_IPV4_H
#include "ethernet.h"
static inline unsigned net_checksum(const unsigned char *p,unsigned n){unsigned s=0;while(n>=2){s+=net_be16(p);p+=2;n-=2;}if(n)s+=(unsigned)*p<<8;while(s>>16)s=(s&65535)+(s>>16);return (~s)&65535;}
/* IPv4 echo only, no options or fragmentation; distinct input/output buffers. */
static inline unsigned net_echo_reply(const unsigned char *in,unsigned n,const unsigned char mac[6],const unsigned char ip[4],unsigned char *out,unsigned cap){
 if(!in||!out||in==out||!mac||!ip||n<42||n>NET_FRAME_MAX||!net_equal(in,mac,6)||(in[6]&1)||net_be16(in+12)!=0x800)return 0;
 const unsigned char *h=in+14;unsigned len=net_be16(h+2);
 if(h[0]!=0x45||len<28||len>n-14||h[8]==0||h[9]!=1||(net_be16(h+6)&0xbfff)||net_checksum(h,20)||!net_equal(h+16,ip,4)||h[12]==0||h[12]==127||h[12]>=224)return 0;
 const unsigned char *q=h+20;unsigned size=len-20,frame=len+14;if(q[0]!=8||q[1]||net_checksum(q,size)||cap<(frame<60?60:frame))return 0;
 net_copy(out,in+6,6);net_copy(out+6,mac,6);net_put16(out+12,0x800);net_copy(out+14,h,len);
 unsigned char *r=out+14;r[8]=64;net_put16(r+4,0);net_put16(r+6,0);net_copy(r+12,ip,4);net_copy(r+16,h+12,4);net_put16(r+10,0);net_put16(r+10,net_checksum(r,20));r[20]=0;net_put16(r+22,0);net_put16(r+22,net_checksum(r+20,size));while(frame<60)out[frame++]=0;return frame;
}
#endif
