#ifndef NET_SESSION_H
#define NET_SESSION_H
#include "config_address.h"
#include "arp_cache.h"
/* BSP-owned nonblocking session. Caller drains RX before polling, supplies
 * monotonic milliseconds, and reports every failed frame transmission. */
enum net_session_state { NET_OFF, NET_ACQUIRE, NET_PROBING, NET_READY, NET_FAILED };
struct net_session { BootConfig cfg; struct dhcp_client dhcp; struct net_probe probe; struct dhcp_lease address; unsigned char mac[6]; enum net_session_state state; unsigned source; struct net_arp_cache renew_arp; unsigned long long retry_at; unsigned epoch; };
static inline int net_session_start(struct net_session *s,const BootConfig *cfg,const unsigned char mac[6],unsigned xid,unsigned long long now){
 if(!s||!cfg||!mac)return 0;
 *s=(struct net_session){0};s->cfg=*cfg;net_copy(s->mac,mac,6);
 if(!cfg->network)return 1;
 s->state=NET_ACQUIRE;
 if(cfg->dhcp&&!dhcp_client_start(&s->dhcp,mac,xid,now)){s->state=NET_FAILED;return 0;}
 return 1;
}
static inline void net_session_tx_failed(struct net_session *s){s->state=NET_FAILED;}
/* Lease loss invalidates the route immediately. Restart acquisition after a
 * short backoff, with a new xid; no stale TCP state survives the epoch. */
static inline void net_session_reacquire(struct net_session *s,unsigned long long now){
 unsigned xid=s->dhcp.rebind_xid?s->dhcp.rebind_xid:s->dhcp.xid;if(!++xid)xid=1;
 dhcp_client_start(&s->dhcp,s->mac,xid,now);s->retry_at=dhcp_deadline(now,1000);
 s->source=0;s->address=(struct dhcp_lease){0};s->renew_arp=(struct net_arp_cache){0};s->state=NET_ACQUIRE;s->epoch++;
}
static inline int net_session_live(struct net_session *s,unsigned long long now){
 if(s->state==NET_READY&&s->source==1&&(now>=s->dhcp.expiry||s->dhcp.state==DHCP_FAILED))net_session_reacquire(s,now);
 return s->state==NET_READY;
}
static inline unsigned net_session_poll(struct net_session *s,unsigned long long now,unsigned char *out,unsigned cap){
 if(!s||!out||cap<NET_FRAME_MAX)return 0;
 net_session_live(s,now);
 if(s->state==NET_ACQUIRE){
  if(now<s->retry_at)return 0;
  if(s->cfg.dhcp){unsigned n=dhcp_client_poll(&s->dhcp,now,out,cap);if(n)return n;
   if(s->dhcp.state==DHCP_CANDIDATE&&!net_address_valid(&s->dhcp.offer))s->dhcp.state=DHCP_FAILED;
   if(s->dhcp.state!=DHCP_CANDIDATE&&s->dhcp.state!=DHCP_FAILED)return 0;}
  s->source=net_config_candidate(&s->cfg,&s->dhcp,&s->address);
  if(!s->source){if(s->cfg.dhcp){net_session_reacquire(s,now);s->retry_at=dhcp_deadline(now,30000);}else s->state=NET_FAILED;return 0;}
  net_probe_start(&s->probe,s->mac,s->address.ip,now);s->state=NET_PROBING;
 }
 if(s->state==NET_PROBING){
  if(s->probe.conflict||(s->source==1&&now>=s->dhcp.expiry)){if(s->source==1)net_session_reacquire(s,now);else s->state=NET_FAILED;return 0;}
  if(net_probe_ready(&s->probe,now)){
   if(s->source==1&&!dhcp_client_confirm(&s->dhcp,now,1)){s->state=NET_FAILED;return 0;}
   s->state=NET_READY;return 0;
  }
  return net_probe_poll(&s->probe,now,out,cap);
 }
 if(s->state==NET_READY&&s->source==1){
  unsigned char hop[4],mac[6];const unsigned char *next=0;
  if(now>=s->dhcp.renew_at&&now<s->dhcp.rebind_at&&net_next_hop(&s->address,s->dhcp.offer.server,hop)){
   if(net_arp_resolve(&s->renew_arp,hop,now,mac)==1)next=mac;
   else {unsigned n=net_arp_poll(&s->renew_arp,s->mac,s->address.ip,now,out,cap);if(n)return n;}
  }
  return dhcp_maintenance_poll(&s->dhcp,now,next,out,cap);
 }
 return 0;
}
static inline unsigned net_session_receive(struct net_session *s,unsigned long long now,const unsigned char *in,unsigned n,unsigned char *out,unsigned cap){
 if(!s||!in)return 0;
 if(s->state==NET_ACQUIRE&&s->cfg.dhcp){dhcp_client_receive(&s->dhcp,now,in,n);return 0;}
 if(s->state==NET_PROBING){net_probe_receive(&s->probe,in,n);return 0;}
 if(!net_session_live(s,now))return 0;
 if(s->source==1){if(net_arp_accept(&s->renew_arp,s->mac,s->address.ip,now,in,n))return 0;int renewed=dhcp_rebind_receive(&s->dhcp,now,in,n);if(renewed<0){net_session_reacquire(s,now);return 0;}if(renewed>0){s->address=s->dhcp.offer;return 0;}}
 if(net_probe_receive(&s->probe,in,n)){if(s->source==1)net_session_reacquire(s,now);else s->state=NET_FAILED;return 0;}
 if(net_arp_reply(in,n,s->mac,s->address.ip,out,cap))return 60;
 return net_echo_reply(in,n,s->mac,s->address.ip,out,cap);
}
#endif
