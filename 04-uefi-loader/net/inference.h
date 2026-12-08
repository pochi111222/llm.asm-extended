#ifndef NET_INFERENCE_H
#define NET_INFERENCE_H
#include "web_api.h"
/* Common BSP inference contract. Sink consumes complete UTF-8 fragments;
 * zero means disconnected or output limit. No runtime allocation. */
/* A zero-length fragment is a progress/cancellation checkpoint. */
typedef int (*inference_sink)(void *,const char *,unsigned);
struct inference_result {unsigned prompt_tokens,completion_tokens; int length_stop;};
struct inference_backend {void *ctx; int (*run)(void *,const struct chat_history *,const char *,unsigned,inference_sink,void *,struct inference_result *);};
/* Token output may split a UTF-8 code point across model tokens. Retain the
 * incomplete suffix, and replace malformed bytes without emitting invalid JSON. */
struct inference_utf8 {unsigned char tail[4];unsigned used;inference_sink sink;void *ctx;};
static inline int inference_flush(struct inference_utf8 *u,int final){
 while(u->used){unsigned c=u->tail[0],n=c<128?1:c>=194&&c<=223?2:c>=224&&c<=239?3:c>=240&&c<=244?4:0;
  if(n&&u->used<n&&!final)return 1;
  unsigned k=n&&n<=u->used?json_utf8(u->tail,n):0;
  if(!k){if(!u->sink(u->ctx,"\xef\xbf\xbd",3))return 0;k=1;}
  else if(c&&!u->sink(u->ctx,(const char*)u->tail,k))return 0;
  for(unsigned i=k;i<u->used;i++)u->tail[i-k]=u->tail[i];u->used-=k;
 }return 1;
}
static inline int inference_bytes(struct inference_utf8 *u,const unsigned char *p,unsigned n){for(unsigned i=0;i<n;i++){u->tail[u->used++]=p[i];if(!inference_flush(u,0))return 0;}return 1;}
/* Qwen uses the same BPE and exact special IDs as tok_build_chat_prompt.
 * Encode ordinary content separately so literal role markers aren't promoted. */
typedef unsigned long long (*qwen_encode_fn)(const char *,unsigned long long,unsigned *,unsigned long long);
static inline int qwen_history_tokens(const struct chat_history *h,const char *text,unsigned *out,unsigned cap,qwen_encode_fn encode){
 unsigned n=0; if(!h||!h->count||h->count>CHAT_HISTORY_MAX||!encode)return -1;
 for(unsigned i=0;i<h->count;i++){
  const struct chat_message *m=h->msg+i; if(m->role>2||m->offset>h->used||m->length>h->used-m->offset||cap-n<5||m->length>cap-n-5)return -1;
  out[n++]=151644;
  if(m->role==2){if(cap-n<6)return -1;unsigned long long k=encode("system",6,out+n,cap-n);if(!k||k>cap-n-3)return -1;n+=(unsigned)k;}
  else out[n++]=m->role?77091:872;
  if(cap-n<3||m->length>cap-n-3)return -1;
  out[n++]=198;
  unsigned long long k=encode(text+m->offset,m->length,out+n,cap-n-2);if(k>cap-n-2||(!k&&m->length))return -1;n+=(unsigned)k;
  out[n++]=151645;out[n++]=198;
 }
 if(cap-n<7)return -1;
 out[n++]=151644;out[n++]=77091;out[n++]=198;out[n++]=151667;out[n++]=271;out[n++]=151668;out[n++]=271;
 return (int)n;
}
#endif
