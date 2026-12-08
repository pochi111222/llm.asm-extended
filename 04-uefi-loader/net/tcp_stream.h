#ifndef NET_TCP_STREAM_H
#define NET_TCP_STREAM_H
#include "tcp_conn.h"
/* In-order receive and one outstanding send segment. Caller serializes access,
 * binds/reset stream storage on every connection allocation, and sends replies. */
#define TCP_STREAM_RX 4096U
#define TCP_STREAM_TX 536U
struct tcp_stream { unsigned char rx[TCP_STREAM_RX],tx[TCP_STREAM_TX]; unsigned used,pending,tx_seq,retries,peer_window; unsigned long long retry_at; };
static inline void tcp_stream_reset(struct tcp_stream *s){*s=(struct tcp_stream){0};}
static inline unsigned tcp_stream_window(const struct tcp_stream *s){return TCP_STREAM_RX-s->used;}
static inline unsigned tcp_stream_read(struct tcp_stream *s,unsigned char *out,unsigned n){if(!out)return 0;if(n>s->used)n=s->used;net_copy(out,s->rx,n);for(unsigned i=n;i<s->used;i++)s->rx[i-n]=s->rx[i];s->used-=n;return n;}
/* Established data only; FIN/SYN/RST remain control-plane responsibilities. */
static inline int tcp_stream_receive(struct tcp_conn *c,struct tcp_stream *s,const struct net_tcp_view *v,unsigned long long now,struct tcp_reply *r){
 if(!c||!s||!v||!r||c->state!=TCP_ESTABLISHED||(v->flags&~24U)||!(v->flags&16)||(!v->payload&&v->length))return 0;
 *r=(struct tcp_reply){c->snd,c->rcv,16};
 if(v->seq!=c->rcv)return 1;
 unsigned base=s->pending?s->tx_seq:c->snd;
 if(v->ack-base>c->snd-base)return 1;
 if(s->pending&&v->ack!=base){unsigned n=v->ack-base;for(unsigned i=n;i<s->pending;i++)s->tx[i-n]=s->tx[i];s->pending-=n;s->tx_seq=v->ack;s->retries=0;s->retry_at=now+1000;}
 s->peer_window=v->window;c->deadline=now+60000;
 if(!v->length)return 0;
 if(v->length>tcp_stream_window(s))return 1;
 net_copy(s->rx+s->used,v->payload,v->length);s->used+=v->length;c->rcv+=v->length;r->ack=c->rcv;return 1;
}
static inline unsigned tcp_stream_send(struct tcp_conn *c,struct tcp_stream *s,const unsigned char *data,unsigned n,unsigned long long now,struct tcp_reply *r){
 if(!c||!s||!data||!r||c->state!=TCP_ESTABLISHED||s->pending)return 0;
 if(n>TCP_STREAM_TX)n=TCP_STREAM_TX;
 if(n>s->peer_window)n=s->peer_window;
 if(!n)return 0;
 net_copy(s->tx,data,n);s->pending=n;s->tx_seq=c->snd;s->retries=0;s->retry_at=now+1000;c->snd+=n;*r=(struct tcp_reply){s->tx_seq,c->rcv,24};return n;
}
/* Return payload length to resend; -1 means abort after bounded retries. */
static inline int tcp_stream_retry(struct tcp_conn *c,struct tcp_stream *s,unsigned long long now,struct tcp_reply *r){
 if(!c||!s||!r||c->state!=TCP_ESTABLISHED||!s->pending||now<s->retry_at)return 0;
 if(s->retries==4){c->state=TCP_FREE;tcp_stream_reset(s);return -1;}
 s->retries++;s->retry_at=now+(1000ULL<<s->retries);*r=(struct tcp_reply){s->tx_seq,c->rcv,24};return (int)s->pending;
}
#endif
