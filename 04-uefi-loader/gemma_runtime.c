#include "gemma_runtime.h"
#include "workspace_plan.h"
#include "hal/numeric_math.h"
typedef unsigned long long U;
static U rd64(const unsigned char *p){U v=0;for(unsigned i=0;i<8;i++)v|=(U)p[i]<<(8*i);return v;}
static unsigned rd32(const unsigned char *p){unsigned v=0;for(unsigned i=0;i<4;i++)v|=(unsigned)p[i]<<(8*i);return v;}
static U align64(U x){return (x+63)&~63ULL;}
/* Host prototype; v4 layout still needs integration into the UEFI/kernel path. */
int gemma_init_context(GemmaRuntime *r,const void *model,U bytes,void *(*alloc)(U,U),unsigned context){
 const unsigned char *b=model;
 if(!r||!b||!alloc||bytes<128||context<512||context>GEMMA_CTX||context%16)return 0;
 U e=rd64(b+72),l=rd64(b+80),s=rd64(b+88),f=rd64(b+96);
 unsigned d=rd32(b+8),h=rd32(b+12),n=rd32(b+16);
 unsigned version=rd32(b+4),a=rd32(b+20),k=rd32(b+24),v=rd32(b+32);
 unsigned window=rd32(b+116),header=128;float factor=1.0f;
 if(version==3){
  if(!((d==640&&h==2048&&n==18)||(d==1152&&h==6912&&n==26))||a!=4||k!=1||v!=262144||window!=512)return 0;
 }else if(version==4){
  header=192;factor=8.0f;
  if(bytes<header||d!=2560||h!=10240||n!=34||a!=8||k!=4||v!=262208||window!=1024||rd32(b+128)!=0x41000000)return 0;
  for(unsigned i=132;i<header;i++)if(b[i])return 0;
 }else return 0;
 if(rd32(b)!=0x4c4d5341||rd32(b+28)!=256||rd32(b+36)!=2048||rd32(b+40)!=0x358637bd||rd32(b+44)!=0x49742400||rd32(b+48)!=1||rd32(b+52)!=106||rd32(b+56)!=0||rd32(b+60)!=7||rd64(b+104)!=bytes||rd32(b+112)!=2||rd32(b+120)!=0x461c4000||rd32(b+124)!=6)return 0;
 U t=rd64(b+64);
 if(((e|l|f|s|bytes)&63)||t!=header||e<=t||e-t<8||e>=l||l>=f||f>=bytes||!s||s>(f-l)/n||l-e!=(U)v*(d+d/16)||f-l!=n*s||bytes-f!=align64(4ULL*d))return 0;
 U toklen=rd64(b+t);if(!toklen||toklen>e-t-8||e-t-8-toklen>=64||b[t+8]!='{')return 0;
 for(U i=t+8+toklen;i<e;i++)if(b[i])return 0;
 r->dim=d;r->hidden=h;r->layers=n;r->context=context;
 r->q_heads=a;r->kv_heads=k;r->vocab=v;r->window=window;r->global_rope_factor=factor;
 struct workspace_plan plan;
 if(!ws_gemma(d,h,n,a,k,v,context,&plan))return 0;
 r->kv_bytes=plan.kv_bytes;
 r->embed_scale=hal_numeric_sqrt((float)d);
 r->embedding=b+e;r->final_norm=(const float*)(b+f);
 const unsigned nd[]={d,256,256,d,d,d};
 const unsigned rows[]={a*256,k*256,k*256,d,h,h,d};
 const unsigned cols[]={d,d,d,a*256,d,d,h};
 U expected=0;
 for(unsigned j=0;j<6;j++)expected+=4ULL*nd[j];
 for(unsigned j=0;j<7;j++)expected=align64(expected)+(U)rows[j]*(cols[j]+cols[j]/16);
 if(align64(expected)!=s)return 0;
 for(unsigned i=0;i<n;i++){
  U start=l+i*s,p=start;
  for(unsigned j=0;j<6;j++){r->layer[i].norm[j]=(const float*)(b+p);p+=4ULL*nd[j];}
  for(unsigned j=0;j<7;j++){p=align64(p);r->layer[i].proj[j]=b+p;p+=(U)rows[j]*(cols[j]+cols[j]/16);}
  if(align64(p)!=start+s)return 0;
 }
 /* Full-position FP32 KV cache, then aligned scratch vectors. */
 float **slots[]={&r->k,&r->v,&r->x,&r->residual,&r->normed,&r->q,&r->key,&r->value,&r->attn,&r->gate,&r->up,&r->scores,&r->logits};
 for(unsigned i=0;i<13;i++)r->sizes[i]=plan.sizes[i];
 r->arena_bytes=plan.total;r->arena=alloc(r->arena_bytes,64);if(!r->arena)return 0;
 for(unsigned i=0;i<13;i++)*slots[i]=(float*)((unsigned char*)r->arena+plan.offsets[i]);
 return 1;
}

int gemma_init(GemmaRuntime *r,const void *model,U bytes,void *(*alloc)(U,U)){return gemma_init_context(r,model,bytes,alloc,GEMMA_CTX);}

/* Reuse the original FP16-scale Q8_0 decoder. */
extern void dequant_row_q8_0(const void *,float *,U);
extern void matmul_set_fp16(unsigned);
int gemma_embed(GemmaRuntime *r,unsigned token){
 if(!r||token>=r->vocab)return 0;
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
 root=hal_numeric_sqrt(mean);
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
 gemma_matmul_dispatch(l->proj[0],r->normed,r->q,r->dim,r->q_heads*256);
 gemma_matmul_dispatch(l->proj[1],r->normed,r->key,r->dim,r->kv_heads*256);
 gemma_matmul_dispatch(l->proj[2],r->normed,r->value,r->dim,r->kv_heads*256);
 return 1;
}
/* Q/K must be normalized before calling; rotation is in place. */
int gemma_rope(GemmaRuntime *r,unsigned layer,unsigned pos){
 if(!r||layer>=r->layers||pos>=r->context)return 0;
 double freq[128];float c[128],s[128];
 init_rope_freqs(freq,256,(layer%6==5)?1000000.0f:10000.0f);
 if(layer%6==5 && r->global_rope_factor!=1.0f)
  for(unsigned i=0;i<128;i++)freq[i]/=(double)r->global_rope_factor;
 compute_rope_cs(c,s,freq,128,pos);
 rope_apply_avx2(r->q,c,s,r->q_heads,256);
 rope_apply_avx2(r->key,c,s,r->kv_heads,256);
 return 1;
}

/* Full-position cache: [layer][position][KV head][head dimension]. */
int gemma_cache_store(GemmaRuntime *r,unsigned layer,unsigned pos){
 if(!r||layer>=r->layers||pos>=r->context)return 0;
 U width=(U)r->kv_heads*256;
 U off=((U)layer*r->context+pos)*width;
 for(unsigned d=0;d<width;d++){r->k[off+d]=r->key[d];r->v[off+d]=r->value[d];}
 return 1;
}
extern float fast_expf_scalar(float);
int gemma_attention_range(GemmaRuntime *r,unsigned layer,unsigned pos,unsigned h0,unsigned h1){
 if(!r||layer>=r->layers||pos>=r->context)return 0;
 if(h0>h1||h1>r->q_heads)return 0;
 if(!r->scores||r->sizes[11]!=(U)r->q_heads*r->context*4)return 0;
 unsigned start=(layer%6!=5 && pos>=r->window)?pos-r->window+1:0;
 U width=(U)r->kv_heads*256;
 const float *kb=r->k+(U)layer*r->context*width,*vb=r->v+(U)layer*r->context*width;
 for(unsigned h=h0;h<h1;h++){
  float *scores=r->scores+(U)h*r->context;
  unsigned kh=h/(r->q_heads/r->kv_heads);
  const float *k=kb+kh*256,*v=vb+kh*256;
  const float *q=r->q+h*256;float *out=r->attn+h*256;
  float peak=-3.402823466e38f;
  for(unsigned t=start;t<=pos;t++){
   float sum=0;for(unsigned d=0;d<256;d++)sum+=q[d]*k[t*width+d];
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
   for(unsigned d=0;d<256;d++)out[d]+=a*v[t*width+d];
  }
 }
 return 1;
}
int gemma_attention(GemmaRuntime *r,unsigned layer,unsigned pos){
#ifdef GEMMA_SMP
 return gemma_attention_dispatch(r,layer,pos);
#else
 return gemma_attention_range(r,layer,pos,0,r->q_heads);
#endif
}
int gemma_o_proj(GemmaRuntime *r,unsigned layer){
 if(!r||layer>=r->layers)return 0;
 matmul_set_fp16(1);quantize_x_q8_0(r->attn,r->q_heads*256);gemma_diag("ATTN",r->attn,r->q_heads*256,1);
 gemma_matmul_dispatch(r->layer[layer].proj[3],r->attn,r->residual,r->q_heads*256,r->dim);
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
 gemma_diag("RAWQ",r->q,r->q_heads*256,0);gemma_diag("RAWK",r->key,r->kv_heads*256,0);gemma_diag("RAWV",r->value,r->kv_heads*256,0);
 for(unsigned h=0;h<r->q_heads;h++)gemma_rmsnorm(r->q+h*256,r->q+h*256,r->layer[l].norm[1],256);
 for(unsigned h=0;h<r->kv_heads;h++)gemma_rmsnorm(r->key+h*256,r->key+h*256,r->layer[l].norm[2],256);
 if(!gemma_rope(r,l,pos)||!gemma_cache_store(r,l,pos)||!gemma_attention(r,l,pos)||!gemma_o_proj(r,l)||!gemma_post_attention(r,l)||!gemma_mlp_project(r,l))return 0;
 gemma_mlp_activate(r);
 return gemma_mlp_down(r,l)&&gemma_post_mlp(r,l);
}
int gemma_finish(GemmaRuntime *r){
 if(!r)return 0;
 gemma_rmsnorm(r->normed,r->x,r->final_norm,r->dim);
 matmul_set_fp16(1);quantize_x_q8_0(r->normed,r->dim);
 gemma_matmul_dispatch(r->embedding,r->normed,r->logits,r->dim,r->vocab);
 return 1;
}
