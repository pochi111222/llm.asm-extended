#ifndef NET_ADDRESS_H
#define NET_ADDRESS_H
#include "dhcp_client.h"
/* Conservative Ethernet IPv4 host configuration: /1 through /30. */
static inline int net_address_valid(const struct dhcp_lease *a){
 if(!a||!dhcp_ip_ok(a->ip))return 0;
 unsigned ip=dhcp_u32(a->ip),m=dhcp_u32(a->mask),h=~m,g=dhcp_u32(a->gateway);
 if(!m||h<3||(h&(h+1))||!(ip&h)||(ip&h)==h)return 0;
 return !g||(dhcp_ip_ok(a->gateway)&&g!=ip&&(g&m)==(ip&m)&&(g&h)&&(g&h)!=h);
}
struct net_probe {unsigned char mac[6],ip[4]; unsigned sent,conflict; unsigned long long next;};
static inline void net_probe_start(struct net_probe *p,const unsigned char mac[6],const unsigned char ip[4],unsigned long long now){
 *p=(struct net_probe){0};net_copy(p->mac,mac,6);net_copy(p->ip,ip,4);p->next=now;
}
/* Caller transmits returned frame; if transmission fails, abort candidate. */
static inline unsigned net_probe_poll(struct net_probe *p,unsigned long long now,unsigned char *f,unsigned cap){
 if(p->conflict||p->sent>=3||now<p->next||!f||cap<60)return 0;
 for(unsigned i=0;i<60;i++)f[i]=0;
 for(unsigned i=0;i<6;i++)f[i]=255;
 net_copy(f+6,p->mac,6);net_put16(f+12,0x806);net_put16(f+14,1);net_put16(f+16,0x800);f[18]=6;f[19]=4;net_put16(f+20,1);net_copy(f+22,p->mac,6);net_copy(f+38,p->ip,4);
 p->sent++;p->next=dhcp_deadline(now,2000);return 60;
}
static inline int net_probe_receive(struct net_probe *p,const unsigned char *f,unsigned n){
 static const unsigned char zero[4]={0};
 if(!f||n<42||n>NET_FRAME_MAX||net_be16(f+12)!=0x806||net_be16(f+14)!=1||net_be16(f+16)!=0x800||f[18]!=6||f[19]!=4||!net_equal(f+6,f+22,6)||(f[6]&1)||net_equal(f+22,p->mac,6))return 0;
 unsigned op=net_be16(f+20);if(op!=1&&op!=2)return 0;
 if(net_equal(f+28,p->ip,4)||(op==1&&net_equal(f+28,zero,4)&&net_equal(f+38,p->ip,4)))p->conflict=1;
 return p->conflict;
}
static inline int net_probe_ready(const struct net_probe *p,unsigned long long now){return !p->conflict&&p->sent==3&&now>=p->next;}
/* Fixed fallback is explicit, never invent an address. Both sources need probing. */
static inline int net_address_candidate(const struct dhcp_client *c,const struct dhcp_lease *fixed,int dhcp_enabled,struct dhcp_lease *out){
 if(!out)return 0;
 if(dhcp_enabled){if(!c)return 0;if(c->state==DHCP_CANDIDATE&&net_address_valid(&c->offer)){*out=c->offer;return 1;}if(c->state!=DHCP_FAILED)return 0;}
 if(!net_address_valid(fixed))return 0;
 *out=*fixed;out->lease=0;return 2;
}
#endif
