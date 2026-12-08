#ifndef NET_DHCP_H
#define NET_DHCP_H
#include "udp.h"
struct dhcp_lease {unsigned char ip[4],mask[4],gateway[4],server[4]; unsigned lease,t1,t2;};
static inline unsigned dhcp_u32(const unsigned char *p){return ((unsigned)p[0]<<24)|((unsigned)p[1]<<16)|((unsigned)p[2]<<8)|p[3];}
static inline int dhcp_ip_ok(const unsigned char *p){return p[0]&&p[0]!=127&&p[0]<224;}
/* Build DISCOVER or selecting REQUEST. xid is supplied by caller. */
static inline unsigned dhcp_build(unsigned char *f,unsigned cap,const unsigned char mac[6],unsigned xid,const struct dhcp_lease *offer){
 unsigned char p[300]={0},zero[4]={0},broadcast[4]={255,255,255,255},bm[6]={255,255,255,255,255,255};
 if(!xid||!mac||(offer&&(!dhcp_ip_ok(offer->ip)||!dhcp_ip_ok(offer->server))))return 0;
 p[0]=1;p[1]=1;p[2]=6;p[4]=xid>>24;p[5]=xid>>16;p[6]=xid>>8;p[7]=xid;p[10]=128;net_copy(p+28,mac,6);
 p[236]=99;p[237]=130;p[238]=83;p[239]=99;unsigned i=240;
 p[i++]=53;p[i++]=1;p[i++]=offer?3:1;
 if(offer){p[i++]=50;p[i++]=4;net_copy(p+i,offer->ip,4);i+=4;p[i++]=54;p[i++]=4;net_copy(p+i,offer->server,4);i+=4;}
 p[i++]=55;p[i++]=5;p[i++]=1;p[i++]=3;p[i++]=51;p[i++]=58;p[i++]=59;p[i]=255;
 return net_udp_build(f,cap,mac,bm,zero,broadcast,68,67,p,sizeof p);
}
/* Broadcast REBINDING request: ciaddr set, no requested-IP/server options. */
static inline unsigned dhcp_renew_build(unsigned char *f,unsigned cap,const unsigned char mac[6],unsigned xid,const struct dhcp_lease *l,const unsigned char *next_mac){
 unsigned char p[300]={0},bm[6]={255,255,255,255,255,255},dst[4]={255,255,255,255};
 if(!mac||!xid||!l||!dhcp_ip_ok(l->ip))return 0;
 p[0]=1;p[1]=1;p[2]=6;p[4]=xid>>24;p[5]=xid>>16;p[6]=xid>>8;p[7]=xid;
 net_copy(p+12,l->ip,4);net_copy(p+28,mac,6);
 p[236]=99;p[237]=130;p[238]=83;p[239]=99;
 p[240]=53;p[241]=1;p[242]=3;p[243]=55;p[244]=5;p[245]=1;p[246]=3;p[247]=51;p[248]=58;p[249]=59;p[250]=255;
 return net_udp_build(f,cap,mac,next_mac?next_mac:bm,l->ip,next_mac?l->server:dst,68,67,p,sizeof p);
}
static inline unsigned dhcp_rebind_build(unsigned char *f,unsigned cap,const unsigned char mac[6],unsigned xid,const struct dhcp_lease *l){return dhcp_renew_build(f,cap,mac,xid,l,0);}
/* Return OFFER=2, ACK=5, NAK=6, or 0. No option overload. */
static inline int dhcp_parse(const unsigned char *f,unsigned n,const unsigned char mac[6],unsigned xid,struct dhcp_lease *out){
 struct net_udp_view v;struct dhcp_lease l={0};unsigned char bm[6]={255,255,255,255,255,255};
 if(!mac||!out||!xid||!net_udp_parse(f,n,&v)||v.sport!=67||v.dport!=68||v.length<241||(!net_equal(f,mac,6)&&!net_equal(f,bm,6)))return 0;
 const unsigned char *p=v.payload;if(p[0]!=2||p[1]!=1||p[2]!=6||dhcp_u32(p+4)!=xid||!net_equal(p+28,mac,6)||dhcp_u32(p+236)!=0x63825363U)return 0;
 net_copy(l.ip,p+16,4);unsigned seen=0,type=0,end=0;
 for(unsigned i=240;i<v.length;){unsigned k=p[i++];if(!k)continue;if(k==255){end=1;break;}if(i==v.length)return 0;unsigned z=p[i++];if(z>v.length-i)return 0;unsigned bit=0;
 switch(k){case 53:bit=1;if(z!=1)return 0;type=p[i];break;case 54:bit=2;if(z!=4)return 0;net_copy(l.server,p+i,4);break;case 1:bit=4;if(z!=4)return 0;net_copy(l.mask,p+i,4);break;case 3:bit=8;if(!z||z%4)return 0;net_copy(l.gateway,p+i,4);break;case 51:bit=16;if(z!=4)return 0;l.lease=dhcp_u32(p+i);break;case 58:bit=32;if(z!=4)return 0;l.t1=dhcp_u32(p+i);break;case 59:bit=64;if(z!=4)return 0;l.t2=dhcp_u32(p+i);break;case 52:return 0;default:break;}
 if(seen&bit)return 0;
 seen|=bit;i+=z;}
 if(!end||(seen&3)!=3||!dhcp_ip_ok(l.server))return 0;
 if(type!=6){unsigned m=dhcp_u32(l.mask),inv=~m;if((type!=2&&type!=5)||!dhcp_ip_ok(l.ip)||(seen&21)!=21||!m||(inv&(inv+1))||!l.lease)return 0;}
 *out=l;return (int)type;
}
#endif
