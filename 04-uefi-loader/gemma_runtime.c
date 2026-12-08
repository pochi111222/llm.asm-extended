#include "gemma_runtime.h"
typedef unsigned long long U;
static U rd64(const unsigned char *p){U v=0;for(unsigned i=0;i<8;i++)v|=(U)p[i]<<(8*i);return v;}
static unsigned rd32(const unsigned char *p){return (unsigned)rd64(p)&0xffffffffu;}
static U align64(U x){return (x+63)&~63ULL;}
/* Caller must first validate the complete v3 header with gemma_layout. */
int gemma_init_context(GemmaRuntime *r,const void *model,U bytes,void *(*alloc)(U,U),unsigned context){
 const unsigned char *b=model;
 if(!r||!b||!alloc||bytes<128||context<512||context>GEMMA_CTX||context%16)return 0;
 U e=rd64(b+72),l=rd64(b+80),s=rd64(b+88),f=rd64(b+96);
 unsigned d=rd32(b+8),h=rd32(b+12),n=rd32(b+16);
 if(!((d==640&&h==2048&&n==18)||(d==1152&&h==6912&&n==26)))return 0;
 if(rd32(b)!=0x4c4d5341||rd32(b+4)!=3||rd32(b+20)!=4||rd32(b+24)!=1||rd32(b+28)!=256||rd32(b+32)!=262144||rd32(b+36)!=2048||rd32(b+60)!=7||rd64(b+104)!=bytes)return 0;
 if(((e|l|f|s|bytes)&63)||e<128||e>=l||l>=f||f>=bytes||!s||s>(f-l)/n||l-e!=262144ULL*(d+d/16)||f-l!=n*s||bytes-f!=align64(4ULL*d))return 0;
 r->dim=d;r->hidden=h;r->layers=n;r->context=context;r->kv_bytes=(U)n*context*256*4;
 float df=(float)d; __asm__("sqrtss %1,%0":"=x"(r->embed_scale):"x"(df));
 r->embedding=b+e;r->final_norm=(const float*)(b+f);
 const unsigned nd[]={d,256,256,d,d,d};
 const unsigned rows[]={1024,256,256,d,h,h,d};
 const unsigned cols[]={d,d,d,1024,d,d,h};
 for(unsigned i=0;i<n;i++){
  U start=l+i*s,p=start;
  for(unsigned j=0;j<6;j++){r->layer[i].norm[j]=(const float*)(b+p);p+=4ULL*nd[j];}
  for(unsigned j=0;j<7;j++){p=align64(p);r->layer[i].proj[j]=b+p;p+=(U)rows[j]*(cols[j]+cols[j]/16);}
  if(align64(p)!=start+s)return 0;
 }
 /* Full-position FP32 KV cache, then aligned scratch vectors. */
 float **slots[]={&r->k,&r->v,&r->x,&r->residual,&r->normed,&r->q,&r->key,&r->value,&r->attn,&r->gate,&r->up,&r->scores,&r->logits};
 const U sizes[]={r->kv_bytes,r->kv_bytes,d*4,d*4,d*4,1024*4,256*4,256*4,1024*4,h*4,h*4,context*4,262144*4};
 for(unsigned i=0;i<13;i++)r->sizes[i]=sizes[i];
 U total=0;for(unsigned i=0;i<13;i++)total=align64(total)+sizes[i]+128;
 r->arena_bytes=align64(total);r->arena=alloc(r->arena_bytes,64);if(!r->arena)return 0;
 U p=0;for(unsigned i=0;i<13;i++){p=align64(p);*slots[i]=(float*)((unsigned char*)r->arena+p+64);p+=sizes[i]+128;}
 return 1;
}

int gemma_init(GemmaRuntime *r,const void *model,U bytes,void *(*alloc)(U,U)){return gemma_init_context(r,model,bytes,alloc,GEMMA_CTX);}

/* Reuse the original FP16-scale Q8_0 decoder. */
extern void dequant_row_q8_0(const void *,float *,U);
extern void matmul_set_fp16(unsigned);
int gemma_embed(GemmaRuntime *r,unsigned token){
 if(!r||token>=262144)return 0;
 matmul_set_fp16(1);
 dequant_row_q8_0(r->embedding+(U)token*(r->dim+r->dim/16),r->x,r->dim);
 for(unsigned i=0;i<r->dim;i++)r->x[i]*=r->embed_scale;
 return 1;
}
/* Gemma raw RMS weights are offsets from one. */
void gemma_rmsnorm(float *out,const float *x,const float *w,unsigned n){
 float sum=0,root;
 for(unsigned i=0;i<n;i++)sum+=x[i]*x[i];
 float mean=sum/(float)n+1e-6f;
 __asm__("sqrtss %1,%0":"=x"(root):"x"(mean));
 float inv=1.0f/root;
 for(unsigned i=0;i<n;i++)out[i]=(x[i]*inv)*(1.0f+w[i]);
}

extern void quantize_x_q8_0(const float *,U);
extern void matmul_q8_0_range(const void *,const float *,float *,U,U,U);
extern void init_rope_freqs(double *,U,float);
extern void compute_rope_cs(float *,float *,const double *,U,U);
extern void rope_apply_avx2(float *,const float *,const float *,U,U);
#ifdef GEMMA_SMP
extern void gemma_matmul_dispatch(const void *,const float *,float *,U,U);
extern int gemma_attention_dispatch(GemmaRuntime *,unsigned,unsigned);
#else
static void gemma_matmul_dispatch(const void *w,const float *x,float *o,U k,U m){matmul_q8_0_range(w,x,o,k,0,m);}
#endif
extern void gemma_diag(const char *,const float *,unsigned,unsigned);
int gemma_qkv(GemmaRuntime *r,unsigned layer){
 if(!r||layer>=r->layers)return 0;
 GemmaLayer *l=&r->layer[layer];
 matmul_set_fp16(1);
 quantize_x_q8_0(r->normed,r->dim);
 gemma_diag("QKV",r->normed,r->dim,1);
 gemma_matmul_dispatch(l->proj[0],r->normed,r->q,r->dim,1024);
 gemma_matmul_dispatch(l->proj[1],r->normed,r->key,r->dim,256);
 gemma_matmul_dispatch(l->proj[2],r->normed,r->value,r->dim,256);
 return 1;
}
/* Q/K must be normalized before calling; rotation is in place. */
int gemma_rope(GemmaRuntime *r,unsigned layer,unsigned pos){
 if(!r||layer>=r->layers||pos>=r->context)return 0;
 double freq[128];float c[128],s[128];
 init_rope_freqs(freq,256,(layer%6==5)?1000000.0f:10000.0f);
 compute_rope_cs(c,s,freq,128,pos);
 rope_apply_avx2(r->q,c,s,4,256);
 rope_apply_avx2(r->key,c,s,1,256);
 return 1;
}

/* Full-position cache: [layer][position][head dimension]. */
int gemma_cache_store(GemmaRuntime *r,unsigned layer,unsigned pos){
 if(!r||layer>=r->layers||pos>=r->context)return 0;
 U off=((U)layer*r->context+pos)*256;
 for(unsigned d=0;d<256;d++){r->k[off+d]=r->key[d];r->v[off+d]=r->value[d];}
 return 1;
}
extern float fast_expf_scalar(float);
int gemma_attention_range(GemmaRuntime *r,unsigned layer,unsigned pos,unsigned h0,unsigned h1){
 if(!r||layer>=r->layers||pos>=r->context)return 0;
 if(h0>h1||h1>4)return 0;
 float scores[GEMMA_CTX];
 unsigned start=(layer%6!=5 && pos>=512)?pos-511:0;
 const float *k=r->k+(U)layer*r->context*256,*v=r->v+(U)layer*r->context*256;
 for(unsigned h=h0;h<h1;h++){
  const float *q=r->q+h*256;float *out=r->attn+h*256;
  float peak=-3.402823466e38f;
  for(unsigned t=start;t<=pos;t++){
   float sum=0;for(unsigned d=0;d<256;d++)sum+=q[d]*k[t*256+d];
   float z=sum*0.0625f;scores[t]=z;if(z>peak)peak=z;
  }
  float total=0;for(unsigned t=start;t<=pos;t++){
   float z=scores[t]-peak;float e=z < -87.0f?0.0f:fast_expf_scalar(z);
   scores[t]=e;total+=e;
  }
  if(!(total>=1.0f))return 0;
  for(unsigned d=0;d<256;d++)out[d]=0;
  for(unsigned t=start;t<=pos;t++){
   float a=scores[t]/total;
   for(unsigned d=0;d<256;d++)out[d]+=a*v[t*256+d];
  }
 }
 return 1;
}
int gemma_attention(GemmaRuntime *r,unsigned layer,unsigned pos){
#ifdef GEMMA_SMP
 return gemma_attention_dispatch(r,layer,pos);
#else
 return gemma_attention_range(r,layer,pos,0,4);
#endif
}
int gemma_o_proj(GemmaRuntime *r,unsigned layer){
 if(!r||layer>=r->layers)return 0;
 matmul_set_fp16(1);quantize_x_q8_0(r->attn,1024);gemma_diag("ATTN",r->attn,1024,1);
 gemma_matmul_dispatch(r->layer[layer].proj[3],r->attn,r->residual,1024,r->dim);
 return 1;
}

/* O projection is in residual; x still holds the layer input. */
int gemma_post_attention(GemmaRuntime *r,unsigned layer){
 if(!r||layer>=r->layers)return 0;
 gemma_rmsnorm(r->normed,r->residual,r->layer[layer].norm[3],r->dim);
 for(unsigned i=0;i<r->dim;i++)r->x[i]+=r->normed[i];
 gemma_rmsnorm(r->normed,r->x,r->layer[layer].norm[4],r->dim);
 return 1;
}
/* Stable tanh approximation via exp(-2*abs(z)); saturate tails. */
float gemma_gelu(float x){
 if(x>=10.0f)return x;
 if(x<=-10.0f)return 0.0f;
 float z=0.7978845608028654f*(x+0.044715f*x*x*x);
 float e=fast_expf_scalar(-2.0f*(z<0?-z:z));
 return z<0?x*e/(1.0f+e):x/(1.0f+e);
}
int gemma_mlp_project(GemmaRuntime *r,unsigned layer){
 if(!r||layer>=r->layers)return 0;
 matmul_set_fp16(1);quantize_x_q8_0(r->normed,r->dim);gemma_diag("MLP",r->normed,r->dim,1);
 gemma_matmul_dispatch(r->layer[layer].proj[4],r->normed,r->gate,r->dim,r->hidden);
 gemma_matmul_dispatch(r->layer[layer].proj[5],r->normed,r->up,r->dim,r->hidden);
 return 1;
}
void gemma_mlp_activate(GemmaRuntime *r){
 for(unsigned i=0;i<r->hidden;i++)r->gate[i]=gemma_gelu(r->gate[i])*r->up[i];
}
int gemma_mlp_down(GemmaRuntime *r,unsigned layer){
 if(!r||layer>=r->layers)return 0;
 matmul_set_fp16(1);quantize_x_q8_0(r->gate,r->hidden);gemma_diag("DOWN",r->gate,r->hidden,1);
 gemma_matmul_dispatch(r->layer[layer].proj[6],r->gate,r->residual,r->hidden,r->dim);
 return 1;
}
int gemma_post_mlp(GemmaRuntime *r,unsigned layer){
 if(!r||layer>=r->layers)return 0;
 gemma_rmsnorm(r->normed,r->residual,r->layer[layer].norm[5],r->dim);
 for(unsigned i=0;i<r->dim;i++)r->x[i]+=r->normed[i];
 return 1;
}
/* Sequential caller owns cache positions; pos=0 starts a new sequence. */
int gemma_forward_layer(GemmaRuntime *r,unsigned l,unsigned pos){
 if(!r||l>=r->layers||pos>=r->context)return 0;
 gemma_rmsnorm(r->normed,r->x,r->layer[l].norm[0],r->dim);
 if(!gemma_qkv(r,l))return 0;
 gemma_diag("RAWQ",r->q,1024,0);gemma_diag("RAWK",r->key,256,0);gemma_diag("RAWV",r->value,256,0);
 for(unsigned h=0;h<4;h++)gemma_rmsnorm(r->q+h*256,r->q+h*256,r->layer[l].norm[1],256);
 gemma_rmsnorm(r->key,r->key,r->layer[l].norm[2],256);
 if(!gemma_rope(r,l,pos)||!gemma_cache_store(r,l,pos)||!gemma_attention(r,l,pos)||!gemma_o_proj(r,l)||!gemma_post_attention(r,l)||!gemma_mlp_project(r,l))return 0;
 gemma_mlp_activate(r);
 return gemma_mlp_down(r,l)&&gemma_post_mlp(r,l);
}
int gemma_finish(GemmaRuntime *r){
 if(!r)return 0;
 gemma_rmsnorm(r->normed,r->x,r->final_norm,r->dim);
 matmul_set_fp16(1);quantize_x_q8_0(r->normed,r->dim);
 gemma_matmul_dispatch(r->embedding,r->normed,r->logits,r->dim,262144);
 return 1;
}
