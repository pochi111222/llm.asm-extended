#ifndef GEMMA_RUNTIME_H
#define GEMMA_RUNTIME_H
/* STEP260 host prototype: v3 legacy and experimental v4 4B. */
#define GEMMA_LAYERS 18
#define GEMMA_CTX 2048
#define GEMMA_KV_BYTES (18ULL*2048*256*4)
typedef struct {
 const float *norm[6];
 const unsigned char *proj[7];
} GemmaLayer;
typedef struct {
 const unsigned char *embedding;
 const float *final_norm;
 GemmaLayer layer[34];
 unsigned dim,hidden,layers,context;
 unsigned q_heads,kv_heads,vocab,window;
 float global_rope_factor;
 unsigned long long sizes[13],kv_bytes;
 float embed_scale;
 float *k,*v,*x,*residual,*normed,*q,*key,*value,*attn,*gate,*up,*scores,*logits;
 unsigned long long arena_bytes;
 void *arena;
} GemmaRuntime;
int gemma_init_context(GemmaRuntime *,const void *,unsigned long long,void *(*)(unsigned long long,unsigned long long),unsigned);
int gemma_init(GemmaRuntime *r,const void *model,unsigned long long bytes,void *(*alloc)(unsigned long long,unsigned long long));
int gemma_embed(GemmaRuntime *r,unsigned token);
void gemma_rmsnorm(float *out,const float *x,const float *w,unsigned n);
int gemma_qkv(GemmaRuntime *r,unsigned layer);
int gemma_rope(GemmaRuntime *r,unsigned layer,unsigned pos);
int gemma_cache_store(GemmaRuntime *r,unsigned layer,unsigned pos);
int gemma_attention_range(GemmaRuntime *,unsigned,unsigned,unsigned,unsigned);
int gemma_attention(GemmaRuntime *r,unsigned layer,unsigned pos);
int gemma_o_proj(GemmaRuntime *r,unsigned layer);
float gemma_gelu(float x);
int gemma_post_attention(GemmaRuntime *r,unsigned layer);
int gemma_mlp_project(GemmaRuntime *r,unsigned layer);
void gemma_mlp_activate(GemmaRuntime *r);
int gemma_mlp_down(GemmaRuntime *r,unsigned layer);
int gemma_post_mlp(GemmaRuntime *r,unsigned layer);
int gemma_forward_layer(GemmaRuntime *,unsigned,unsigned);
int gemma_finish(GemmaRuntime *);
#endif
