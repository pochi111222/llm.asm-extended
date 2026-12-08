#ifndef NET_TCP_SERVER_H
#define NET_TCP_SERVER_H
#include "tcp_stream.h"
#include "session.h"
/* Single BSP, one outstanding segment per connection. Caller provides fresh
 * unpredictable ISNs and monotonic time; frames must be transmitted promptly.
 * Return-path MAC learned from accepted SYN (including gateway for routed peers).
 * No active open, SACK, window scaling or out-of-order queue. */
enum ts_phase { TS_FREE, TS_SYN, TS_OPEN, TS_PEER_FIN, TS_FIN1, TS_FIN2, TS_CLOSING, TS_LAST, TS_WAIT };
struct ts_slot { unsigned long long incarnation; struct tcp_conn c; struct tcp_stream s; enum ts_phase phase; unsigned char mac[6]; unsigned mss, retries, update, persist, cwnd; unsigned long long persist_at; unsigned long long timer; };
/* Keep closed tuples separate from expensive stream buffers. A full tombstone
 * table leaves the slot in TIME_WAIT (fail closed, never evict early). */
#define TS_WAIT_COUNT 512U
struct ts_wait {unsigned port,snd,rcv;unsigned char peer[4],mac[6];unsigned long long timer;};
struct tcp_server { unsigned long long admission_full; struct ts_slot slot[TCP_CONN_COUNT]; struct ts_wait wait[TS_WAIT_COUNT]; unsigned char ip[4],mac[6]; unsigned port,cursor; };
static inline void ts_init(struct tcp_server *t,const unsigned char *ip,const unsigned char *mac,unsigned port){*t=(struct tcp_server){0};net_copy(t->ip,ip,4);net_copy(t->mac,mac,6);t->port=port;}
static inline unsigned ts_emit(struct tcp_server *t,struct ts_slot *p,struct tcp_reply r,const unsigned char *data,unsigned n,unsigned char *out,unsigned cap){unsigned z=net_tcp_build(out,cap,t->mac,p->mac,t->ip,p->c.peer,t->port,p->c.port,r.seq,r.ack,r.flags,tcp_stream_window(&p->s),data,n);if(z&&r.flags==18){unsigned char *ip=out+14,*h=ip+20;h[12]=0x60;h[20]=2;h[21]=4;net_put16(h+22,536);net_put16(ip+2,44);net_put16(ip+10,0);net_put16(ip+10,net_checksum(ip,20));net_put16(h+16,0);net_put16(h+16,net_tcp_sum(ip,h,24));}return z;}
static inline unsigned ts_ack(struct tcp_server *t,struct ts_slot *p,unsigned char *out,unsigned cap){return ts_emit(t,p,(struct tcp_reply){p->c.snd,p->c.rcv,16},0,0,out,cap);}
static inline unsigned ts_mss(const struct net_tcp_view *v){unsigned m=536;for(unsigned i=0;i<v->options_len;){unsigned k=v->options[i++];if(!k)break;if(k==1)continue;unsigned l=v->options[i++];if(k==2&&l==4){unsigned x=net_be16(v->options+i);if(x&&x<m)m=x;}i+=l-2;}return m;}
static inline struct ts_wait *ts_wait_find(struct tcp_server *t,const struct net_tcp_view *v,unsigned long long now){
 for(unsigned i=0;i<TS_WAIT_COUNT;i++){struct ts_wait *w=t->wait+i;if(w->port&&now>=w->timer)w->port=0;if(w->port==v->sport&&w->port&&net_equal(w->peer,v->src,4))return w;}return 0;
}
static inline void ts_wait_collect(struct tcp_server *t,unsigned long long now){
 for(unsigned i=0;i<TCP_CONN_COUNT;i++){struct ts_slot *p=t->slot+i;if(p->phase!=TS_WAIT)continue;if(now>=p->timer){p->phase=TS_FREE;continue;}
  for(unsigned j=0;j<TS_WAIT_COUNT;j++){struct ts_wait *w=t->wait+j;if(w->port&&now<w->timer)continue;*w=(struct ts_wait){.port=p->c.port,.snd=p->c.snd,.rcv=p->c.rcv,.timer=p->timer};net_copy(w->peer,p->c.peer,4);net_copy(w->mac,p->mac,6);p->phase=TS_FREE;break;}
 }
}
static inline unsigned ts_receive(struct tcp_server *t,const unsigned char *in,unsigned n,unsigned isn,unsigned long long now,unsigned char *out,unsigned cap){
 struct net_tcp_view v;if(cap<NET_FRAME_MAX||!net_tcp_parse(in,n,&v)||!net_equal(in,t->mac,6)||(in[6]&1)||!net_equal(v.dst,t->ip,4)||v.dport!=t->port)return 0;
 struct ts_wait *w=ts_wait_find(t,&v,now);
 if(w){if(net_equal(w->mac,in+6,6)&&(v.flags&1)&&!(v.flags&6)&&v.seq+v.length+1==w->rcv){w->timer=dhcp_deadline(now,120000);return net_tcp_build(out,cap,t->mac,w->mac,t->ip,w->peer,t->port,w->port,w->snd,w->rcv,16,0,0,0);}return 0;}
 struct ts_slot *p=0,*free=0;for(unsigned i=0;i<TCP_CONN_COUNT;i++){struct ts_slot *q=&t->slot[i];if(!q->phase){if(!free)free=q;}else if(q->c.port==v.sport&&net_equal(q->c.peer,v.src,4)){p=q;break;}}
 if(!p){if(v.flags!=2||v.length)return 0;if(!free){t->admission_full++;return 0;}p=free;*p=(struct ts_slot){0};p->phase=TS_SYN;p->c.state=TCP_ESTABLISHED;p->c.port=v.sport;p->c.iss=isn;p->c.snd=isn+1;p->c.rcv=v.seq+1;net_copy(p->c.peer,v.src,4);net_copy(p->mac,in+6,6);p->mss=ts_mss(&v);p->cwnd=p->mss;p->s.peer_window=v.window;p->timer=now+1000;return ts_emit(t,p,(struct tcp_reply){isn,p->c.rcv,18},0,0,out,cap);}
 if(!net_equal(p->mac,in+6,6))return 0;
 if(v.flags&4){if(v.seq==p->c.rcv&&p->phase!=TS_WAIT)p->phase=TS_FREE;return 0;}
 if(p->phase==TS_SYN){if(v.flags==2&&v.seq+1==p->c.rcv)return ts_emit(t,p,(struct tcp_reply){p->c.iss,p->c.rcv,18},0,0,out,cap);if(!(v.flags&16)||v.ack!=p->c.snd||v.seq!=p->c.rcv||(v.flags&~25U))return 0;p->phase=TS_OPEN;p->timer=now+120000;}
 if(p->phase==TS_WAIT){if((v.flags&1)&&!(v.flags&6)&&v.seq+v.length+1==p->c.rcv){p->timer=now+120000;return ts_ack(t,p,out,cap);}return 0;}
 if(!(v.flags&16)||(v.flags&~25U))return 0;
 if(v.seq!=p->c.rcv)return ts_ack(t,p,out,cap);
 unsigned base=p->s.pending?p->s.tx_seq:p->c.snd;if(p->phase==TS_FIN1||p->phase==TS_CLOSING||p->phase==TS_LAST)base=p->c.snd-1;
 if(v.ack-base>p->c.snd-base)return ts_ack(t,p,out,cap);
 if(p->phase==TS_LAST&&v.ack==p->c.snd){p->phase=TS_FREE;return 0;}
 if(p->phase==TS_CLOSING&&v.ack==p->c.snd){p->phase=TS_WAIT;p->timer=now+120000;return 0;}
 if(p->phase==TS_FIN1&&v.ack==p->c.snd){p->phase=TS_FIN2;p->timer=now+120000;}
 if(p->phase==TS_OPEN||p->phase==TS_PEER_FIN||p->phase==TS_FIN2){struct tcp_reply r;struct net_tcp_view w=v;w.flags&=~1U;if(p->phase==TS_PEER_FIN&&v.length)return ts_ack(t,p,out,cap);unsigned old=p->c.rcv, pending=p->s.pending;int reply=tcp_stream_receive(&p->c,&p->s,&w,now,&r);if(pending&&!p->s.pending&&p->cwnd<p->mss){unsigned inc=p->mss/4+1;p->cwnd+=inc;if(p->cwnd>p->mss)p->cwnd=p->mss;}if(p->phase==TS_OPEN||p->phase==TS_PEER_FIN)p->timer=now+120000;if((v.flags&1)&&p->phase!=TS_PEER_FIN&&p->c.rcv-old==v.length){p->c.rcv++;p->phase=p->phase==TS_FIN2?TS_WAIT:TS_PEER_FIN;p->timer=now+120000;return ts_ack(t,p,out,cap);}if(p->persist&&p->s.peer_window){p->persist=0;p->s.retry_at=now;p->s.retries=0;}if(reply)return ts_ack(t,p,out,cap);}
 else if(p->phase==TS_FIN1&&(v.flags&1)&&!v.length){p->c.rcv++;p->phase=TS_CLOSING;return ts_ack(t,p,out,cap);}
 return 0;
}
static inline unsigned ts_read(struct tcp_server *t,unsigned i,unsigned char *out,unsigned n){if(i>=TCP_CONN_COUNT)return 0;struct ts_slot *p=&t->slot[i];if(p->phase!=TS_OPEN&&p->phase!=TS_PEER_FIN)return 0;unsigned r=tcp_stream_read(&p->s,out,n);if(r)p->update=1;return r;}
static inline unsigned ts_write(struct tcp_server *t,unsigned i,const unsigned char *data,unsigned n,unsigned long long now,unsigned char *out,unsigned cap,unsigned *accepted){*accepted=0;if(i>=TCP_CONN_COUNT||cap<NET_FRAME_MAX)return 0;struct ts_slot *p=&t->slot[i];if(p->phase!=TS_OPEN&&p->phase!=TS_PEER_FIN)return 0;struct tcp_reply r;if(n>p->mss)n=p->mss;if(n>p->cwnd)n=p->cwnd;if(n&&data&&!p->s.pending&&!p->s.peer_window){p->persist=1;p->persist_at=now+1000;p->s.tx[0]=data[0];p->s.pending=1;p->s.tx_seq=p->c.snd++;p->s.retries=0;p->s.retry_at=now+1000;*accepted=1;return 0;}if(p->s.pending)return 0;p->persist=0;*accepted=tcp_stream_send(&p->c,&p->s,data,n,now,&r);return *accepted?ts_emit(t,p,r,p->s.tx,*accepted,out,cap):0;}
/* Abort a truncated HTTP response instead of advertising a clean EOF.
 * Caller must first check the connection incarnation. */
static inline unsigned ts_abort(struct tcp_server *t,unsigned i,unsigned char *out,unsigned cap){
 if(i>=TCP_CONN_COUNT||cap<NET_FRAME_MAX)return 0;
 struct ts_slot *p=t->slot+i;
 if(p->phase!=TS_OPEN&&p->phase!=TS_PEER_FIN)return 0;
 unsigned seq=p->s.pending?p->s.tx_seq:p->c.snd;
 unsigned n=ts_emit(t,p,(struct tcp_reply){seq,p->c.rcv,20},0,0,out,cap);
 p->phase=TS_FREE;return n;
}
static inline unsigned ts_close(struct tcp_server *t,unsigned i,unsigned long long now,unsigned char *out,unsigned cap){if(i>=TCP_CONN_COUNT||cap<NET_FRAME_MAX)return 0;struct ts_slot *p=&t->slot[i];if((p->phase!=TS_OPEN&&p->phase!=TS_PEER_FIN)||p->s.pending)return 0;p->phase=p->phase==TS_OPEN?TS_FIN1:TS_LAST;p->retries=0;p->timer=now+1000;return ts_emit(t,p,(struct tcp_reply){p->c.snd++,p->c.rcv,17},0,0,out,cap);}
static inline unsigned ts_poll(struct tcp_server *t,unsigned long long now,unsigned char *out,unsigned cap){if(cap<NET_FRAME_MAX)return 0;ts_wait_collect(t,now);unsigned start=t->cursor;for(unsigned j=0;j<TCP_CONN_COUNT;j++){unsigned i=(start+j)%TCP_CONN_COUNT;struct ts_slot *p=&t->slot[i];t->cursor=(i+1)%TCP_CONN_COUNT;if(!p->phase)continue;if(p->phase==TS_OPEN||p->phase==TS_PEER_FIN){struct tcp_reply r;if(p->persist&&p->s.pending&&!p->s.peer_window){if(now>=p->timer){p->phase=TS_FREE;continue;}if(now>=p->persist_at){p->persist_at=now+5000;return ts_emit(t,p,(struct tcp_reply){p->s.tx_seq,p->c.rcv,24},p->s.tx,1,out,cap);}continue;}p->persist=0;int n=tcp_stream_retry(&p->c,&p->s,now,&r);if(n<0){p->phase=TS_FREE;continue;}if(n){p->cwnd=p->cwnd>1?p->cwnd/2:1;return ts_emit(t,p,r,p->s.tx,(unsigned)n,out,cap);}if(now>=p->timer){p->phase=TS_FREE;continue;}if(p->update){p->update=0;return ts_ack(t,p,out,cap);}if(now>=p->timer)p->phase=TS_FREE;continue;}if(now<p->timer)continue;if(p->phase==TS_SYN||p->phase==TS_FIN1||p->phase==TS_CLOSING||p->phase==TS_LAST){if(p->retries==4){p->phase=TS_FREE;continue;}p->timer=now+(1000ULL<<++p->retries);return ts_emit(t,p,(struct tcp_reply){p->c.snd-1,p->c.rcv,p->phase==TS_SYN?18U:17U},0,0,out,cap);}p->phase=TS_FREE;}return 0;}
/* Session gate: discard connections whenever address is no longer usable. */
static inline int ts_session_gate(struct tcp_server *t,struct net_session *s,unsigned long long now){if(!s->cfg.web||!net_session_live(s,now)){for(unsigned i=0;i<TCP_CONN_COUNT;i++)t->slot[i].phase=TS_FREE;for(unsigned i=0;i<TS_WAIT_COUNT;i++)t->wait[i].port=0;return 0;}if(!net_equal(t->ip,s->address.ip,4)||!net_equal(t->mac,s->mac,6)||t->port!=s->cfg.port){ts_init(t,s->address.ip,s->mac,s->cfg.port);}return 1;}
#endif
