#ifndef NET_HTTP_RUNTIME_H
#define NET_HTTP_RUNTIME_H
#include "tcp_server.h"
#include "inference.h"
/* One HTTP request per TCP connection; close-delimited SSE; all buffers
 * caller-owned. Slot identity is checked across polling and address changes. */
#define HTTP_RX_CAP (HTTP_HEADER_MAX+HTTP_BODY_MAX)
struct http_slot {unsigned live,iss,port,used,dispatched;unsigned char peer[4];unsigned long long since,incarnation;char request[HTTP_RX_CAP];};
static inline int http_slot_match(const struct http_slot *h,const struct ts_slot *p){return h->live&&(p->phase==TS_OPEN||p->phase==TS_PEER_FIN)&&h->incarnation==p->incarnation&&h->iss==p->c.iss&&h->port==p->c.port&&net_equal(h->peer,p->c.peer,4);}
/* Returns framing result; -408 timeout; -400 pipelined/trailing input.
 * The caller must dispatch at most once and close after responding. */
static inline int http_slot_read(struct http_slot *h,struct tcp_server *s,unsigned i,unsigned long long now,struct http_request *r){
 struct ts_slot *p=s->slot+i;
 if(p->phase!=TS_OPEN&&p->phase!=TS_PEER_FIN){h->live=0;return 0;}
 if(!http_slot_match(h,p)){h->live=1;h->incarnation=p->incarnation;h->iss=p->c.iss;h->port=p->c.port;net_copy(h->peer,p->c.peer,4);h->used=h->dispatched=0;h->since=now;}
 if(h->dispatched)return 0;
 h->used+=ts_read(s,i,(unsigned char*)h->request+h->used,HTTP_RX_CAP-h->used);
 int z=http_parse(h->request,h->used,r);
 if(z==1&&(r->consumed!=h->used||p->s.used))return -400;
 if(!z&&(p->phase==TS_PEER_FIN||h->used==HTTP_RX_CAP))return -400;
 if(!z&&now-h->since>=30000)return -408;
 return z;
}
static inline unsigned http_sse_header(char *out,unsigned cap){struct http_writer w={out,cap,0,0};http_str(&w,"HTTP/1.1 200 OK\r\nContent-Type: text/event-stream; charset=utf-8\r\nCache-Control: no-cache\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n\r\n");return w.failed?0:w.n;}
static inline void inference_sse_event(struct http_writer *w,const char *model,const char *s,unsigned n,const char *finish){
 http_str(w,"data: {\"id\":\"chatcmpl-local\",\"object\":\"chat.completion.chunk\",\"model\":");json_quote(w,model,web_len(model));http_str(w,",\"choices\":[{\"index\":0,\"delta\":{");if(!finish){http_str(w,"\"content\":");json_quote(w,s,n);}http_str(w,"},\"finish_reason\":");if(finish)json_quote(w,finish,web_len(finish));else http_str(w,"null");http_str(w,"}]}\n\n");
}
#endif
