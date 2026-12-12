#define _GNU_SOURCE
#include "gemma_runtime.h"
#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
typedef unsigned long long U;
static unsigned alloc_count;
static void *map(U n){void *p=mmap(NULL,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);assert(p!=MAP_FAILED);return p;}
static void *allocate(U n,U align){assert(align==64);alloc_count++;return map(n);}
static void *deny_allocate(U n,U align){assert(n&&align==64);return NULL;}
static void put32(unsigned char *p,unsigned off,uint32_t v){for(unsigned i=0;i<4;i++)p[off+i]=(unsigned char)(v>>(i*8));}
static void put64(unsigned char *p,unsigned off,U v){for(unsigned i=0;i<8;i++)p[off+i]=(unsigned char)(v>>(i*8));}
static U al(U n){return(n+63)&~63ULL;}
static unsigned char *model(unsigned d,unsigned h,unsigned n,unsigned q,unsigned k,unsigned v,U *size){
 unsigned ver=n==34?4:3;U t=ver==4?192:128,e=t+64,l=e+(U)v*(d+d/16);
 U s=(4ULL*d+512)*4; unsigned rows[]={q*256,k*256,k*256,d,h,h,d},cols[]={d,d,d,q*256,d,d,h};
 for(unsigned j=0;j<7;j++)s=al(s)+(U)rows[j]*(cols[j]+cols[j]/16);
 s=al(s);U f=l+s*n;*size=f+al(4ULL*d);
 unsigned char *b=map(*size);unsigned vals[]={0x4c4d5341,ver,d,h,n,q,k,256,v,2048,0x358637bd,0x49742400,1,106,0,7};
 for(unsigned i=0;i<16;i++)put32(b,4*i,vals[i]);
 put64(b,64,t);put64(b,72,e);put64(b,80,l);put64(b,88,s);put64(b,96,f);put64(b,104,*size);
 put32(b,112,2);put32(b,116,ver==4?1024:512);put32(b,120,0x461c4000);put32(b,124,6);
 if(ver==4)put32(b,128,0x41000000);
 put64(b,t,2);memcpy(b+t+8,"{}",2);return b;
}
/* Test doubles: no NASM or real weights exercised here. */
static U mm_k[8],mm_m[8];static unsigned mm_count;
void dequant_row_q8_0(const void *w,float *x,U k){(void)w;for(U i=0;i<k;i++)x[i]=0;}
void matmul_set_fp16(unsigned x){assert(x==1);}
void quantize_x_q8_0(const float *x,U k){(void)x;assert(k%32==0&&k<=16384);}
void matmul_q8_0_range(const void *w,const float *x,float *o,U k,U lo,U hi){(void)w;(void)x;assert(mm_count<8&&lo==0);mm_k[mm_count]=k;mm_m[mm_count++]=hi;for(U i=lo;i<hi;i++)o[i]=0;}
void gemma_diag(const char *s,const float *x,unsigned n,unsigned flag){(void)s;(void)x;(void)n;(void)flag;}
float fast_expf_scalar(float x){return expf(x);}
void init_rope_freqs(double *f,U hd,float theta){for(U i=0;i<hd/2;i++)f[i]=pow(theta,-2.0*(double)i/(double)hd);}
void compute_rope_cs(float *c,float *s,const double *f,U half,U pos){for(U i=0;i<half;i++){c[i]=(float)cos(f[i]*pos);s[i]=(float)sin(f[i]*pos);}}
void rope_apply_avx2(float *v,const float *c,const float *s,U heads,U hd){for(U h=0;h<heads;h++)for(U i=0;i<hd/2;i++){U a=h*hd+i,b=a+hd/2;float x=v[a],y=v[b];v[a]=x*c[i]-y*s[i];v[b]=y*c[i]+x*s[i];}}
struct att_job {GemmaRuntime *r;unsigned layer,pos,h;};
static void *att_worker(void *v){struct att_job *j=v;assert(gemma_attention_range(j->r,j->layer,j->pos,j->h,j->h+1));return 0;}
static void check_profile(unsigned d,unsigned h,unsigned n,unsigned q,unsigned k,unsigned v){
 U size;unsigned char *b=model(d,h,n,q,k,v,&size);GemmaRuntime r={0};
 GemmaRuntime denied={0};assert(!gemma_init_context(&denied,b,size,deny_allocate,2048)&&!denied.arena);
 unsigned ac=alloc_count;assert(gemma_init_context(&r,b,size,allocate,2048));assert(alloc_count==ac+1);
 assert(r.dim==d&&r.hidden==h&&r.layers==n&&r.q_heads==q&&r.kv_heads==k&&r.vocab==v);
 assert(r.kv_bytes==(U)n*2048*k*256*4);
 assert(r.sizes[5]==q*256*4&&r.sizes[6]==k*256*4&&r.sizes[12]==v*4);
 assert(gemma_embed(&r,v-1)&&!gemma_embed(&r,v));
 mm_count=0;assert(gemma_qkv(&r,n-1)&&gemma_o_proj(&r,n-1)&&gemma_finish(&r));
 assert(mm_count==5&&mm_m[0]==q*256&&mm_m[1]==k*256&&mm_m[2]==k*256&&mm_k[3]==q*256&&mm_m[4]==v);
 /* Distinct values in every KV head; q,k zero => uniform attention. */
 for(unsigned t=0;t<2;t++){for(unsigned head=0;head<k;head++)for(unsigned i=0;i<256;i++){r.key[head*256+i]=0;r.value[head*256+i]=(float)(head*10+t*2+1);}assert(gemma_cache_store(&r,n-1,t));}
 memset(r.q,0,q*256*4);assert(gemma_attention_range(&r,n-1,1,0,q));
 for(unsigned head=0;head<q;head++)for(unsigned i=0;i<256;i++)assert(r.attn[head*256+i]==(float)(head/(q/k)*10+2));
 /* Nonuniform K and Q: verify the grouped score as well as the V selection,
  * and dispatch the heads in two ranges (host, no AP concurrency). */
 for(unsigned t=0;t<2;t++){
  memset(r.key,0,k*256*4);memset(r.value,0,k*256*4);
  for(unsigned head=0;head<k;head++){r.key[head*256]=t?(float)(head+1)*16:0;r.value[head*256]=(float)(head*10+t*3);}
  assert(gemma_cache_store(&r,n-1,t));
 }
 for(unsigned head=0;head<q;head++){r.q[head*256]=(float)(head+1)/4;r.attn[head*256]=-999;}
 assert(gemma_attention_range(&r,n-1,1,0,q/2));assert(r.attn[q/2*256]==-999);
 assert(gemma_attention_range(&r,n-1,1,q/2,q));
 for(unsigned head=0;head<q;head++){
  unsigned kh=head/(q/k);float z=(float)(head+1)*(kh+1)/4;
  float expected=kh*10+3/(1+expf(-z));assert(fabsf(r.attn[head*256]-expected)<1e-5f);
 }
 assert(r.sizes[11]==(U)q*r.context*4);
 float expected_att[8*256];memcpy(expected_att,r.attn,q*256*4);
 pthread_t threads[8];struct att_job jobs[8];
 for(unsigned rep=0;rep<8;rep++){
  memset(r.attn,0,q*256*4);
  for(unsigned i=0;i<q;i++){jobs[i]=(struct att_job){&r,n-1,1,i};assert(!pthread_create(&threads[i],0,att_worker,&jobs[i]));}
  for(unsigned i=0;i<q;i++)assert(!pthread_join(threads[i],0));
  assert(!memcmp(expected_att,r.attn,q*256*4));
 }
 assert(!gemma_attention_range(&r,0,0,0,q+1));
 memset(r.q,0,q*256*4);memset(r.key,0,k*256*4);
 /* Local window excludes t=0; global attention includes it. */
 unsigned win=r.window;
 for(unsigned t=0;t<=win;t++){for(unsigned i=0;i<k*256;i++)r.value[i]=t==0?(float)(win+1):0;assert(gemma_cache_store(&r,0,t));assert(gemma_cache_store(&r,5,t));}
 assert(gemma_attention_range(&r,0,win,0,q));assert(r.attn[0]==0);
 assert(gemma_attention_range(&r,5,win,0,q));assert(fabsf(r.attn[0]-1)<1e-5f);
 /* RoPE angle for first frequency should be pos or pos/8. */
 for(unsigned layer=0;layer<=5;layer+=5){memset(r.q,0,q*256*4);memset(r.key,0,k*256*4);for(unsigned i=0;i<q;i++)r.q[i*256]=1;for(unsigned i=0;i<k;i++)r.key[i*256]=1;
 assert(gemma_rope(&r,layer,8));double angle=layer==5&&n==34?1:8;
 for(unsigned i=0;i<q;i++)assert(fabs(r.q[i*256]-cos(angle))<1e-6&&fabs(r.q[i*256+128]-sin(angle))<1e-6);
 for(unsigned i=0;i<k;i++)assert(fabs(r.key[i*256]-cos(angle))<1e-6&&fabs(r.key[i*256+128]-sin(angle))<1e-6);}
 ac=alloc_count;put32(b,24,k+1);assert(!gemma_init_context(&r,b,size,allocate,2048)&&alloc_count==ac);put32(b,24,k);
 if(n==34){put32(b,128,0x3f800000);assert(!gemma_init_context(&r,b,size,allocate,2048)&&alloc_count==ac);put32(b,128,0x41000000);b[132]=1;assert(!gemma_init_context(&r,b,size,allocate,2048)&&alloc_count==ac);b[132]=0;}
 assert(!gemma_init_context(&r,b,size-1,allocate,2048)&&alloc_count==ac);
 assert(!gemma_init_context(&r,b,size,allocate,513)&&alloc_count==ac);
 printf("PASS %u layers: layout, allocation, dispatch dimensions, GQA, concurrent head scratch, window, RoPE, malformed headers\n",n);
 munmap(r.arena,r.arena_bytes);munmap(b,size);
}
int main(void){check_profile(640,2048,18,4,1,262144);check_profile(1152,6912,26,4,1,262144);check_profile(2560,10240,34,8,4,262208);return 0;}
