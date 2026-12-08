#ifndef NET_TCP_ENDPOINT_H
#define NET_TCP_ENDPOINT_H
#include "tcp_server.h"
#include "arp_cache.h"
/* SipHash-2-4 over IPv4 four-tuple. Secret must come from platform entropy;
 * no predictable fallback. Millisecond clock contributes to ISN progression. */
struct tcp_endpoint {struct tcp_server server; struct net_arp_cache arp; struct dhcp_lease route; unsigned long long k0,k1,incarnation; unsigned ready;};
static inline unsigned long long te_rot(unsigned long long x,unsigned n){return (x<<n)|(x>>(64-n));}
static inline void te_round(unsigned long long *v){v[0]+=v[1];v[1]=te_rot(v[1],13)^v[0];v[0]=te_rot(v[0],32);v[2]+=v[3];v[3]=te_rot(v[3],16)^v[2];v[0]+=v[3];v[3]=te_rot(v[3],21)^v[0];v[2]+=v[1];v[1]=te_rot(v[1],17)^v[2];v[2]=te_rot(v[2],32);}
static inline unsigned long long te_hash(unsigned long long k0,unsigned long long k1,const unsigned char *b,unsigned n){unsigned long long v[4]={k0^0x736f6d6570736575ULL,k1^0x646f72616e646f6dULL,k0^0x6c7967656e657261ULL,k1^0x7465646279746573ULL};unsigned i=0;for(;n-i>=8;i+=8){unsigned long long m=0;for(unsigned j=0;j<8;j++)m|=(unsigned long long)b[i+j]<<(8*j);v[3]^=m;te_round(v);te_round(v);v[0]^=m;}unsigned long long m=(unsigned long long)n<<56;for(unsigned j=0;i+j<n;j++)m|=(unsigned long long)b[i+j]<<(8*j);v[3]^=m;te_round(v);te_round(v);v[0]^=m;v[2]^=255;for(unsigned j=0;j<4;j++)te_round(v);return v[0]^v[1]^v[2]^v[3];}
static inline int te_init(struct tcp_endpoint *e,unsigned long long k0,unsigned long long k1){*e=(struct tcp_endpoint){0};e->k0=k0;e->k1=k1;return e->ready=!!(k0|k1);}
static inline unsigned te_isn(struct tcp_endpoint *e,const struct net_tcp_view *v,unsigned long long now){unsigned char b[12];net_copy(b,v->src,4);net_copy(b+4,v->dst,4);net_put16(b+8,v->sport);net_put16(b+10,v->dport);return (unsigned)te_hash(e->k0,e->k1,b,12)+(unsigned)(now*250);}
/* Passive reply path only: validate source address and require gateway for
 * off-subnet peers. Ethernet source MAC is the observed next hop. */
static inline int te_peer(const struct dhcp_lease *a,const unsigned char *ip){unsigned x=dhcp_u32(ip),l=dhcp_u32(a->ip),m=dhcp_u32(a->mask);if(!dhcp_ip_ok(ip)||x==l)return 0;if((x&m)==(l&m))return (x&~m)&&((x&~m)!=~m);return dhcp_u32(a->gateway)!=0;}
/* Resolve before admitting a SYN. Client retransmits while ARP is pending.
 * Existing connections retain their verified next-hop MAC until expiry. */
static inline int te_gate(struct tcp_endpoint *e,struct net_session *s,unsigned long long now){
 if(!e->ready||!ts_session_gate(&e->server,s,now)){e->arp=(struct net_arp_cache){0};return 0;}
 if(!net_equal(e->route.ip,s->address.ip,4)||!net_equal(e->route.mask,s->address.mask,4)||!net_equal(e->route.gateway,s->address.gateway,4)){e->arp=(struct net_arp_cache){0};e->route=s->address;ts_init(&e->server,s->address.ip,s->mac,s->cfg.port);}
 return 1;
}
static inline unsigned te_receive(struct tcp_endpoint *e,struct net_session *s,unsigned long long now,const unsigned char *in,unsigned n,unsigned char *out,unsigned cap){
 unsigned z=net_session_receive(s,now,in,n,out,cap);if(!te_gate(e,s,now)||z)return z;
 if(net_arp_accept(&e->arp,s->mac,s->address.ip,now,in,n))return 0;
 struct net_tcp_view v;unsigned char hop[4],mac[6];if(!net_tcp_parse(in,n,&v)||!net_equal(in,s->mac,6)||!net_equal(v.dst,s->address.ip,4)||v.dport!=e->server.port||!net_next_hop(&s->address,v.src,hop))return 0;
 if(ts_wait_find(&e->server,&v,now))return ts_receive(&e->server,in,n,0,now,out,cap);
 for(unsigned i=0;i<TCP_CONN_COUNT;i++){struct ts_slot *p=&e->server.slot[i];if(p->phase&&p->c.port==v.sport&&net_equal(p->c.peer,v.src,4))return ts_receive(&e->server,in,n,te_isn(e,&v,now),now,out,cap);}
 if(v.flags!=2||v.length||net_arp_resolve(&e->arp,hop,now,mac)!=1||!net_equal(mac,in+6,6))return 0;
 unsigned result=ts_receive(&e->server,in,n,te_isn(e,&v,now),now,out,cap);
 /* New tuple, not retransmitted SYN. Cookie persists across route changes. */
 if(result)for(unsigned i=0;i<TCP_CONN_COUNT;i++){
  struct ts_slot *p=e->server.slot+i;
  if(p->phase==TS_SYN&&p->c.port==v.sport&&net_equal(p->c.peer,v.src,4)){
   if(!++e->incarnation)++e->incarnation;
   p->incarnation=e->incarnation;break;
  }
 }
 return result;
}
static inline unsigned te_poll(struct tcp_endpoint *e,struct net_session *s,unsigned long long now,unsigned char *out,unsigned cap){unsigned z=net_session_poll(s,now,out,cap);if(!te_gate(e,s,now)||z)return z;z=net_arp_poll(&e->arp,s->mac,s->address.ip,now,out,cap);return z?z:ts_poll(&e->server,now,out,cap);}
#endif
