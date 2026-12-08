#ifndef NET_TCP_CONN_H
#define NET_TCP_CONN_H
#include "tcp.h"
/* Passive-open control plane only. Caller supplies unpredictable ISN, time,
 * validated local destination and routing. No payload accepted in this step. */
enum tcp_state { TCP_FREE, TCP_SYN_RCVD, TCP_ESTABLISHED, TCP_CLOSE_WAIT, TCP_LAST_ACK };
struct tcp_conn { enum tcp_state state; unsigned char peer[4]; unsigned port,local,snd,rcv,iss; unsigned long long deadline; };
struct tcp_reply { unsigned seq,ack,flags; };
#define TCP_CONN_COUNT 4
struct tcp_table { struct tcp_conn slot[TCP_CONN_COUNT]; };
static inline void tcp_expire(struct tcp_table *t,unsigned long long now){for(unsigned i=0;i<TCP_CONN_COUNT;i++)if(t->slot[i].state && now>=t->slot[i].deadline)t->slot[i].state=TCP_FREE;}
/* Return 1 for reply, 0 for no reply. Caller must serialize and send replies.
 * Failed transmission is handled by expiry or peer retry. */
static inline int tcp_control(struct tcp_table *t,const struct net_tcp_view *v,unsigned listen,unsigned isn,unsigned long long now,struct tcp_reply *r){
 if(!t||!v||!r||!v->src||!listen||v->dport!=listen||!v->sport)return 0;
 tcp_expire(t,now);struct tcp_conn *c=0,*free=0;
 for(unsigned i=0;i<TCP_CONN_COUNT;i++){struct tcp_conn *p=&t->slot[i];if(!p->state){if(!free)free=p;continue;}if(p->port==v->sport&&p->local==listen&&net_tcp_u32(p->peer)==net_tcp_u32(v->src)){c=p;break;}}
 if(!c){if(!free||v->flags!=2||v->length)return 0;c=free;*c=(struct tcp_conn){0};net_copy(c->peer,v->src,4);c->port=v->sport;c->local=listen;c->iss=isn;c->snd=isn+1;c->rcv=v->seq+1;c->state=TCP_SYN_RCVD;c->deadline=now+15000;*r=(struct tcp_reply){isn,c->rcv,18};return 1;}
 if(v->flags&4){if(v->seq==c->rcv && !v->length)c->state=TCP_FREE;return 0;}
 if(c->state==TCP_SYN_RCVD&&v->flags==2&&!v->length&&v->seq+1==c->rcv){*r=(struct tcp_reply){c->iss,c->rcv,18};return 1;}
 if(v->seq!=c->rcv||v->ack!=c->snd||v->length)return 0;
 if(c->state==TCP_SYN_RCVD&&v->flags==16){c->state=TCP_ESTABLISHED;c->deadline=now+60000;return 0;}
 if(c->state==TCP_ESTABLISHED&&v->flags==17){c->rcv++;c->state=TCP_CLOSE_WAIT;c->deadline=now+15000;*r=(struct tcp_reply){c->snd,c->rcv,16};return 1;}
 if(c->state==TCP_LAST_ACK&&v->flags==16)c->state=TCP_FREE;
 return 0;
}
static inline int tcp_close(struct tcp_conn *c,unsigned long long now,struct tcp_reply *r){if(!c||!r||c->state!=TCP_CLOSE_WAIT)return 0;*r=(struct tcp_reply){c->snd++,c->rcv,17};c->state=TCP_LAST_ACK;c->deadline=now+15000;return 1;}
#endif
