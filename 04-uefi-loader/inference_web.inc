/* Real model adapters. Only the BSP calls these, holding the shared API lock.
 * Serial keeps its own transcript; web rebuilds KV from position zero. */
#include "net/inference.h"
static struct inference_backend backend;
static unsigned qserial_cache[2048],qserial_dirty;
static void network_pump(void);
static void network_service(void);
static void network_start(BOOTINFO *,const char *,int);
extern U tok_encode_bpe(const char *,U,unsigned *,U);
/* A sink receives one fragment per generated token (possibly empty until a
 * split UTF-8 character is complete). The staging area is bounded. */
struct model_output {struct inference_utf8 utf;char chunk[4096];unsigned n;inference_sink sink;void *ctx;};
static struct model_output mo;
static int model_collect(void *v,const char *p,unsigned n){struct model_output *o=v;if(n>sizeof(o->chunk)-o->n)return 0;for(unsigned i=0;i<n;i++)o->chunk[o->n++]=p[i];return 1;}
static void model_output_init(inference_sink sink,void *ctx){mo.n=0;mo.sink=sink;mo.ctx=ctx;mo.utf=(struct inference_utf8){.sink=model_collect,.ctx=&mo};}
static int model_output_send(int final){if(!inference_flush(&mo.utf,final))return 0;int ok=!mo.n||mo.sink(mo.ctx,mo.chunk,mo.n);mo.n=0;return ok;}
static unsigned web_ids[8192];
static GTMessage web_gm[CHAT_HISTORY_MAX];
static unsigned char web_render[16384],web_decoded[4096];
static int run_model(void *ctx,const struct chat_history *h,const char *text,unsigned limit,inference_sink sink,void *opaque,struct inference_result *result){
 int is_gemma=*(int*)ctx,n;unsigned pos=0,seq=runtime_config.context,count=0;int ok=0,stop=0;
 *result=(struct inference_result){0};
 if(is_gemma&&!model_ready)return 0;
 if(!sink||!h||!h->count||h->count>CHAT_HISTORY_MAX||!limit||limit>runtime_config.max_tokens)return 0;
 if(is_gemma){
  for(unsigned i=0;i<h->count;i++){const struct chat_message *m=h->msg+i;web_gm[i]=(GTMessage){m->role,(const unsigned char*)text+m->offset,m->length};}
  int r=gt_chat_render(web_gm,h->count,1,web_render,sizeof web_render);
  n=r<0?-1:gt_encode(&gt,web_render,r,web_ids,sizeof web_ids/sizeof *web_ids,0);
  if(n<=0||!gt_text_safe(web_ids,n,gemma.vocab))return 0;
 }else{
  n=qwen_history_tokens(h,text,web_ids,sizeof web_ids/sizeof *web_ids,tok_encode_bpe);
  if(n<=0)return 0;
  for(int i=0;i<n;i++)if(web_ids[i]>=C(VOCAB_SIZE))return 0;
 }
 if((unsigned)n>=seq-2)return 0;
 result->prompt_tokens=(unsigned)n;
 /* The serial transcript remains intact, but its KV prefix is no longer valid. */
 if(is_gemma)gpos=0;else qserial_dirty=1;
 if(!ap_set_awake(inference_cores)){web_fault(&shared_api);msg("[FAIL] Web AP wake; reboot required\r\n");return 0;}
 model_output_init(sink,opaque);
 for(;pos<(unsigned)n;pos++){
  if(is_gemma){if(!gstep(web_ids[pos],pos,pos+1==(unsigned)n))goto done;}
  else transformer_forward(web_ids[pos],pos,pos+1==(unsigned)n);
  network_pump();if(!sink(opaque,0,0))goto done;
 }
 while(count<limit&&pos+2<seq){
  unsigned next=is_gemma&&gemma.vocab==262208?gt_text_argmax(gemma.logits,gemma.vocab):(unsigned)argmax_f32(is_gemma?gemma.logits:(float*)C(BUF_LOGITS),is_gemma?gemma.vocab:C(VOCAB_SIZE));
  if(is_gemma?!gt_text_safe(&next,1,gemma.vocab):next>=C(VOCAB_SIZE))goto done;
  if(is_gemma?(next==1||next==106):(next==C(EOS_1)||next==C(EOS_2))){stop=1;break;}
  if(is_gemma){
   int bytes=gt_decode(&gt,&next,1,web_decoded,sizeof web_decoded,1);
   if(bytes<0||!inference_bytes(&mo.utf,web_decoded,(unsigned)bytes))goto done;
  }else{
   const unsigned *offs=(const unsigned*)C(TOK_OFFS_PTR);const unsigned char *bytes=(const unsigned char*)C(TOK_BYTES_PTR);
   if(offs[next+1]<offs[next]||!inference_bytes(&mo.utf,bytes+offs[next],offs[next+1]-offs[next]))goto done;
  }
  count++;if(!model_output_send(0))goto done;
  if(count==limit||pos+3>=seq){pos++;break;}
  if(is_gemma){if(!gstep(next,pos,1))goto done;}else transformer_forward(next,pos,1);
  pos++;network_pump();if(!sink(opaque,0,0))goto done;
 }
 ok=model_output_send(1);result->completion_tokens=count;result->length_stop=!stop;
 done: if(!ap_set_awake(1)){web_fault(&shared_api);msg("[FAIL] Web AP park; reboot required\r\n");ok=0;}return ok;
}
