#ifndef NET_ARP_CACHE_H
#define NET_ARP_CACHE_H
#include "address.h"
/* BSP-only bounded resolver. Only solicited replies populate the cache. */
#define NET_ARP_SLOTS 4
struct net_arp_entry {unsigned char ip[4],mac[6]; unsigned state,tries; unsigned long long deadline;};
struct net_arp_cache {struct net_arp_entry entry[NET_ARP_SLOTS];};
static inline int net_next_hop(const struct dhcp_lease *a,const unsigned char *dst,unsigned char *hop){
 if(!net_address_valid(a)||!dhcp_ip_ok(dst))return 0;
 unsigned x=dhcp_u32(dst),l=dhcp_u32(a->ip),m=dhcp_u32(a->mask);
 if(x==l)return 0;
 if((x&m)==(l&m)){if(!(x&~m)||(x&~m)==~m)return 0;net_copy(hop,dst,4);return 1;}
 if(!dhcp_u32(a->gateway))return 0;
 net_copy(hop,a->gateway,4);return 1;
}
/* 1 resolved, 0 pending, -1 invalid/full/failed. */
static inline int net_arp_resolve(struct net_arp_cache *c,const unsigned char *hop,unsigned long long now,unsigned char *mac){
 if(!dhcp_ip_ok(hop))return -1;
 struct net_arp_entry *free=0;
 for(unsigned i=0;i<NET_ARP_SLOTS;i++){struct net_arp_entry *e=&c->entry[i];if(e->state>=2&&now>=e->deadline)e->state=0;if(!e->state){if(!free)free=e;continue;}if(net_equal(e->ip,hop,4)){if(e->state==2){net_copy(mac,e->mac,6);return 1;}return e->state==3?-1:0;}}
 if(!free)return -1;
 *free=(struct net_arp_entry){0};net_copy(free->ip,hop,4);free->state=1;free->deadline=now;return 0;
}
static inline unsigned net_arp_poll(struct net_arp_cache *c,const unsigned char *mac,const unsigned char *ip,unsigned long long now,unsigned char *f,unsigned cap){
 if(cap<60)return 0;
 for(unsigned i=0;i<NET_ARP_SLOTS;i++){struct net_arp_entry *e=&c->entry[i];if(e->state!=1||now<e->deadline)continue;if(e->tries==3){e->state=3;e->deadline=dhcp_deadline(now,5000);continue;}
 for(unsigned j=0;j<60;j++)f[j]=0;
 for(unsigned j=0;j<6;j++)f[j]=255;
 net_copy(f+6,mac,6);net_put16(f+12,0x806);net_put16(f+14,1);net_put16(f+16,0x800);f[18]=6;f[19]=4;net_put16(f+20,1);net_copy(f+22,mac,6);net_copy(f+28,ip,4);net_copy(f+38,e->ip,4);e->tries++;e->deadline=dhcp_deadline(now,1000);return 60;}
 return 0;
}
static inline int net_arp_accept(struct net_arp_cache *c,const unsigned char *mac,const unsigned char *ip,unsigned long long now,const unsigned char *f,unsigned n){
 static const unsigned char zero[6]={0};
 if(n<42||n>NET_FRAME_MAX||!net_equal(f,mac,6)||net_be16(f+12)!=0x806||net_be16(f+14)!=1||net_be16(f+16)!=0x800||f[18]!=6||f[19]!=4||net_be16(f+20)!=2||!net_equal(f+6,f+22,6)||(f[6]&1)||net_equal(f+6,zero,6)||!net_equal(f+32,mac,6)||!net_equal(f+38,ip,4))return 0;
 for(unsigned i=0;i<NET_ARP_SLOTS;i++){struct net_arp_entry *e=&c->entry[i];if(e->state==1&&e->tries&&net_equal(e->ip,f+28,4)){net_copy(e->mac,f+22,6);e->state=2;e->deadline=dhcp_deadline(now,60000);return 1;}}return 0;
}
#endif
