/* Host-only replay bridge. Uses the unchanged bare-metal runtime and NASM kernels. */
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <immintrin.h>
#include "gemma_runtime.h"
static GemmaRuntime r;
static unsigned next_pos;
static int ready;
static void *alloc_host(unsigned long long n,unsigned long long a){
 void *p=NULL; if(posix_memalign(&p,(size_t)a,(size_t)n))return NULL; memset(p,0,(size_t)n);return p;
}
void gemma_diag(const char *name,const float *x,unsigned n,unsigned quant){(void)name;(void)x;(void)n;(void)quant;}
void host_close(void){free(r.arena);memset(&r,0,sizeof(r));ready=0;next_pos=0;}
int host_init(const void *model,unsigned long long bytes){host_close();ready=gemma_init(&r,model,bytes,alloc_host);return ready;}
int host_reset(void){if(!ready)return 0;memset(r.arena,0,(size_t)r.arena_bytes);next_pos=0;return 1;}
int host_step(unsigned token,unsigned pos,int finish,float *out){
 if(!ready||pos!=next_pos||pos>=GEMMA_CTX||!out)return 0;
 unsigned old=_mm_getcsr();_mm_setcsr(0x1f80);
 int ok=gemma_embed(&r,token);
 for(unsigned l=0;ok&&l<r.layers;l++)ok=gemma_forward_layer(&r,l,pos);
 if(ok&&finish){ok=gemma_finish(&r);if(ok)memcpy(out,r.logits,262144*sizeof(float));}
 _mm_setcsr(old);if(ok)next_pos++;return ok;
}
uint64_t host_hash(const void *data,size_t n){const unsigned char *p=data;uint64_t h=UINT64_C(14695981039346656037);for(size_t i=0;i<n;i++)h=(h^p[i])*UINT64_C(1099511628211);return h;}
