#include "model.h"
#include "../gemma_runtime.h"
#include "../gemma_chat.h"
#include "../hal/aarch64/gemma_bridge.h"
#include "../hal/aarch64/platform.h"
#ifndef BM_MODEL_GEN
#define BM_MODEL_GEN 4
#endif
#if BM_MODEL_GEN < 1 || BM_MODEL_GEN > 16
#error "generation count must be 1..16"
#endif
static GemmaRuntime r;
static GT gt;
static uint64_t arena,arena_bytes;
static int allocated;
static uint32_t ids[512],generated[BM_MODEL_GEN];
static unsigned char rendered[8192],text[8192];
static void *give(unsigned long long n,unsigned long long a){
 if(allocated||!n||n>arena_bytes||a!=64||arena%a)return 0;
 allocated=1;return (void *)(uintptr_t)arena;
}
static int finite(float f){
 union {float f;uint32_t u;} x;x.f=f;return (x.u&0x7f800000u)!=0x7f800000u;
}
static int step(uint32_t t,unsigned p){
 if(!gemma_embed(&r,t)||!arm_gemma_ok())return 0;
 for(unsigned l=0;l<r.layers;l++)if(!gemma_forward_layer(&r,l,p)||!arm_gemma_ok())return 0;
 return 1;
}
static uint32_t next(void){
 if(!gemma_finish(&r)||!arm_gemma_ok())return UINT32_MAX;
 uint32_t best=UINT32_MAX;float max=0;
 for(uint32_t i=0;i<r.vocab;i++){
  float v=r.logits[i];if(!finite(v))return UINT32_MAX;
  if(!gt_text_safe(&i,1,r.vocab))continue;
  if(best==UINT32_MAX||v>max){best=i;max=v;}
 }
 return best;
}
static void decimal(uint32_t n,void (*put)(char)){
 char tmp[10];unsigned z=0;do{tmp[z++]=(char)('0'+n%10);n/=10;}while(n);
 while(z)put(tmp[--z]);
}
int ak_model_infer(const struct ak_bootinfo *b,ak_msg_fn msg,ak_field_fn field,void (*put)(char)){
 if(!b->model_base||!b->model_bytes||b->model_bytes>AK_MODEL_LIMIT||
    b->model_pages!=ak_rounded(b->model_bytes)/AK_PAGE||
    !b->runtime_base||!b->tokenizer_base)return 0;
 const unsigned char *model=(const unsigned char *)(uintptr_t)b->model_base;
 uint64_t hash=ak_fnv64(model,b->model_bytes,AK_FNV_START);
 field("Kernel MODEL FNV1A64: ",hash);if(hash!=b->model_hash)return 0;
 msg("[PASS] ARM64 real model handoff checksum\n");
 struct workspace_plan plan;
 if(!ak_model_header(model,b->model_bytes,&plan)||plan.total>b->runtime_bytes)return 0;
 arena=b->runtime_base;arena_bytes=b->runtime_bytes;allocated=0;
 arm_gemma_mode(0);
 if(!gemma_init_context(&r,model,b->model_bytes,give,AK_CONTEXT)||!allocated)return 0;
 field("Gemma dim: ",r.dim);field("Gemma layers: ",r.layers);field("Gemma context: ",r.context);
 uint64_t len=ak_tok_len(model,b->model_bytes),need=ak_tok_bytes(len);
 if(!need||need>b->tokenizer_bytes||need!=gt_json_arena_bytes((size_t)len)||
    !gt_json_init_arena(&gt,model+136,(size_t)len,(void *)(uintptr_t)b->tokenizer_base,(size_t)b->tokenizer_bytes))return 0;
 msg("[PASS] ARM64 real Gemma runtime / tokenizer initialized\n");
 const unsigned char prompt[]="Hello";
 GTMessage m={0,prompt,sizeof prompt-1};
 int n=gt_chat_render(&m,1,1,rendered,sizeof rendered);
 if(n<0)return 0;
 n=gt_encode(&gt,rendered,(size_t)n,ids,512,0);
 if(n<=0||n+BM_MODEL_GEN>512||!gt_text_safe(ids,(size_t)n,r.vocab))return 0;
 msg("PROMPT_TOKENS:");for(int i=0;i<n;i++){if(i)put(',');decimal(ids[i],put);}msg("\n");
 field("Timer Hz: ",arm_timer_hz());uint64_t start=arm_ticks();
 for(int i=0;i<n;i++){
  if(!step(ids[i],(unsigned)i))return 0;
  field("Prefill completed position: ",(uint64_t)i);
 }
 uint32_t id=next();if(id==UINT32_MAX)return 0;
 field("Prefill ticks including first logits: ",arm_ticks()-start);
 unsigned g=0;start=arm_ticks();
 while(g<BM_MODEL_GEN){
  generated[g++]=id;field("Generated token: ",id);
  if(id==1||id==106||g==BM_MODEL_GEN)break;
  if(!step(id,(unsigned)n+g-1))return 0;
  id=next();if(id==UINT32_MAX)return 0;
 }
 field("Decode ticks after prefill: ",arm_ticks()-start);
 msg("GEN_TOKENS:");for(unsigned i=0;i<g;i++){if(i)put(',');decimal(generated[i],put);}msg("\n");
 int z=gt_decode(&gt,generated,g,text,sizeof text,1);
 if(z<0)return 0;
 msg("TEXT: ");for(int i=0;i<z;i++){unsigned char c=text[i];if(c==9||c==10||c>=32)put((char)c);else put('?');}msg("\n");
 msg("[PASS] ARM64 actual Gemma model forward and greedy decode\n");
 return 1;
}
