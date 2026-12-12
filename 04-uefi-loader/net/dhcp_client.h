#ifndef NET_DHCP_CLIENT_H
#define NET_DHCP_CLIENT_H
#include "dhcp.h"
/* Caller supplies monotonic milliseconds and a fresh nonzero xid per acquisition.
 * No blocking or hardware access. Candidate must pass external ARP conflict check. */
enum dhcp_state { DHCP_SELECT, DHCP_REQUEST, DHCP_CANDIDATE, DHCP_BOUND, DHCP_FAILED };
struct dhcp_client { enum dhcp_state state; unsigned xid, attempts, rebind_xid, rebind_attempts,renew_broadcast; unsigned char mac[6]; struct dhcp_lease offer; unsigned long long next, expiry, renew_at, rebind_at, rebind_next; };
static inline unsigned long long dhcp_deadline(unsigned long long now,unsigned long long delta){return delta>~0ULL-now?~0ULL:now+delta;}
static inline void dhcp_set_lease(struct dhcp_client *c,unsigned long long now,unsigned seconds){
 unsigned long long ms=(unsigned long long)seconds*1000;
 /* Honor valid server timers; invalid/missing combinations use RFC defaults.
  * Millisecond defaults also handle short leases without rounding to zero. */
 unsigned long long t1=c->offer.t1?(unsigned long long)c->offer.t1*1000:ms/2;
 unsigned long long t2=c->offer.t2?(unsigned long long)c->offer.t2*1000:ms*7/8;
 if(!t1||t1>=t2||t2>=ms){t1=ms/2;t2=ms*7/8;}
 c->expiry=dhcp_deadline(now,ms);c->renew_at=dhcp_deadline(now,t1);c->rebind_at=dhcp_deadline(now,t2);c->rebind_xid=0;c->rebind_attempts=0;c->renew_broadcast=0;
}
static inline int dhcp_client_start(struct dhcp_client *c,const unsigned char mac[6],unsigned xid,unsigned long long now){
 if(!c||!mac||!xid)return 0;
 *c=(struct dhcp_client){0};c->xid=xid;net_copy(c->mac,mac,6);c->next=now;return 1;
}
/* At most four attempts per phase, with 1/2/4/8 second waits. */
static inline unsigned dhcp_client_poll(struct dhcp_client *c,unsigned long long now,unsigned char *f,unsigned cap){
 if(!c)return 0;
 if((c->state==DHCP_BOUND||c->state==DHCP_CANDIDATE)&&now>=c->expiry)c->state=DHCP_FAILED;
 if((c->state!=DHCP_SELECT&&c->state!=DHCP_REQUEST)||now<c->next)return 0;
 if(c->attempts==4){c->state=DHCP_FAILED;return 0;}
 unsigned n=dhcp_build(f,cap,c->mac,c->xid,c->state==DHCP_REQUEST?&c->offer:0);
 c->next=dhcp_deadline(now,1000ULL<<c->attempts++);return n;
}
static inline int dhcp_client_receive(struct dhcp_client *c,unsigned long long now,const unsigned char *f,unsigned n){
 struct dhcp_lease l={0};
 if(!c||!c->attempts||(c->state!=DHCP_SELECT&&c->state!=DHCP_REQUEST))return 0;
 if(c->attempts==4&&now>=c->next){c->state=DHCP_FAILED;return 0;}
 int t=dhcp_parse(f,n,c->mac,c->xid,&l);
 if(c->state==DHCP_SELECT&&t==2){c->offer=l;c->state=DHCP_REQUEST;c->attempts=0;c->next=now;return 1;}
 if(c->state!=DHCP_REQUEST||(t!=5&&t!=6)||!net_equal(l.server,c->offer.server,4))return 0;
 if(t==6){c->state=DHCP_FAILED;return 1;}
 if(!net_equal(l.ip,c->offer.ip,4))return 0;
 c->offer=l;dhcp_set_lease(c,now,l.lease);c->state=DHCP_CANDIDATE;return 1;
}
static inline int dhcp_client_confirm(struct dhcp_client *c,unsigned long long now,int conflict_free){
 if(!c||c->state!=DHCP_CANDIDATE)return 0;
 c->state=conflict_free&&now<c->expiry?DHCP_BOUND:DHCP_FAILED;return c->state==DHCP_BOUND;
}
/* T1 unicast uses a resolved next-hop MAC; T2 broadcasts even when ARP
 * failed. Keep one transaction ID across T1/T2, retry at bounded intervals. */
static inline unsigned dhcp_maintenance_poll(struct dhcp_client *c,unsigned long long now,const unsigned char *next_mac,unsigned char *f,unsigned cap){
 if(c->state!=DHCP_BOUND||now>=c->expiry||now<c->renew_at)return 0;
 int broadcast=now>=c->rebind_at;
 if(!broadcast&&!next_mac)return 0;
 if(!c->rebind_xid){c->rebind_xid=c->xid+1;if(!c->rebind_xid)c->rebind_xid=1;c->rebind_next=now;}
 if(broadcast&&!c->renew_broadcast){c->renew_broadcast=1;c->rebind_attempts=0;c->rebind_next=now;}
 if(now<c->rebind_next)return 0;
 unsigned n=dhcp_renew_build(f,cap,c->mac,c->rebind_xid,&c->offer,broadcast?0:next_mac);
 if(n){unsigned shift=c->rebind_attempts<3?c->rebind_attempts++:3;c->rebind_next=dhcp_deadline(now,1000ULL<<shift);}
 return n;
}
static inline unsigned dhcp_rebind_poll(struct dhcp_client *c,unsigned long long now,unsigned char *f,unsigned cap){return dhcp_maintenance_poll(c,now,0,f,cap);}
static inline int dhcp_rebind_receive(struct dhcp_client *c,unsigned long long now,const unsigned char *f,unsigned n){
 struct dhcp_lease l={0};
 if(c->state!=DHCP_BOUND||!c->rebind_xid||!c->rebind_attempts||now>=c->expiry)return 0;
 int t=dhcp_parse(f,n,c->mac,c->rebind_xid,&l);
 if(!t||(!c->renew_broadcast&&!net_equal(l.server,c->offer.server,4)))return 0;
 if(t==6){c->state=DHCP_FAILED;return -1;}
 if(t!=5)return 0;
 if(!net_equal(l.ip,c->offer.ip,4)||!net_equal(l.mask,c->offer.mask,4)||!net_equal(l.gateway,c->offer.gateway,4)){c->state=DHCP_FAILED;return -1;}
 c->xid=c->rebind_xid;c->offer=l;dhcp_set_lease(c,now,l.lease);return 1;
}
#endif
