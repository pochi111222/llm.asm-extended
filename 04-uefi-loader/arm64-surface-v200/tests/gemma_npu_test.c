#include "gemma_npu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef unsigned long long U;
void __wrap_matmul_q8_0_range(const void *,const float *,float *,U,U,U);
int __wrap_arm_gemma_ok(void);
static int mode,calls,cpu;
void bm_model_progress(unsigned a,unsigned b){(void)a;(void)b;}
static uint32_t raw(float f){union{uint32_t u;float f;}v={.f=f};return v.u;}
static float val(uint32_t u){union{uint32_t u;float f;}v={.u=u};return v.f;}
static float unhalf(uint16_t u){union{_Float16 f;uint16_t u;}h={.u=u};return (float)h.f;}
int __real_arm_gemma_ok(void){return 1;}
void __real_matmul_q8_0_range(const void *w,const float *x,float *o,U k,U lo,U hi){(void)w;(void)x;(void)k;(void)lo;(void)hi;cpu++;o[0]=123;}
static int dma(void *c,enum bm_pool_slice s,uint64_t n,struct bm_rpc_dma *d){(void)c;(void)s;(void)n;(void)d;return BM_OK;}
int bm_htp_model_tile(struct bm_htp_session *s,struct bm_rpc_process *pd,struct bm_link *l,const struct bm_link_io *i,const struct bm_rpc_dma *p,const struct bm_rpc_dma *pool,const struct bm_htp_binding *b,const struct bm_htp_hooks *h,uint32_t th,const uint16_t *w,const uint32_t *x,uint32_t *y){
 (void)s;(void)pd;(void)i;(void)p;(void)pool;(void)b;(void)h;(void)th;calls++;l->last_context++;
 if(mode==2)return BM_IO;
 for(unsigned r=0;r<256;r++){double sum=0;for(unsigned k=0;k<512;k++)sum+=(double)unhalf(w[r*512+k])*val(x[k]);y[r]=raw((float)sum);}
 if(mode==1)y[0]=raw(100000.0f);
 return BM_OK;
}
int main(void){
 static struct bm_cdsp state;static struct bm_platform_hw hw;static struct bm_hw_compute c;
 static unsigned char weights[1024*680];static float x[640],out[1024];
 hw.state=&state;c.hw=&hw;c.io.dma=dma;state.link.last_context=155;
 for(unsigned r=0;r<1024;r++){unsigned char *p=weights+r*680;for(unsigned j=0;j<640;j++)p[j]=(unsigned char)((int)((r+j)%7)-3);
 for(unsigned j=0;j<20;j++){p[640+2*j]=0;p[641+2*j]=0x38;}}
 for(unsigned j=0;j<640;j++)x[j]=(float)((int)(j%5)-2);
 for(mode=0;mode<4;mode++){
  calls=cpu=0;bm_model_bind(&c);
  state.link.last_context=mode==3?249:155;for(unsigned j=0;j<1024;j++)out[j]=999;
  __wrap_matmul_q8_0_range(weights,x,out,640,0,1024);
  if(!mode){
   assert(bm_model_stats.committed==1&&calls==8&&bm_model_stats.checked==2048&&__wrap_arm_gemma_ok());
   for(unsigned r=0;r<1024;r++){float ref=0;for(unsigned j=0;j<640;j++)ref+=((int)((r+j)%7)-3)*0.5f*x[j];assert(out[r]==ref);}
   __wrap_matmul_q8_0_range(weights+1,x,out,640,0,1024);assert(cpu==1&&out[0]==123);
   for(unsigned j=0;j<4;j++)__wrap_matmul_q8_0_range(weights,x,out,640,0,1024);
   assert(bm_model_stats.prefill==4&&calls==32&&cpu==2);
   bm_model_decode_phase();
   for(unsigned j=0;j<7;j++)__wrap_matmul_q8_0_range(weights,x,out,640,0,1024);
   assert(bm_model_stats.decode==6&&bm_model_stats.committed==10&&calls==80&&cpu==3&&bm_model_stats.checked==20480&&state.link.last_context==235);
   bm_model_bind(0);__wrap_matmul_q8_0_range(weights,x,out,640,0,1024);
   assert(cpu==4&&!bm_model_stats.committed);
  }else{assert(!bm_model_stats.committed&&!__wrap_arm_gemma_ok()&&!cpu&&out[0]==999);assert(calls==(mode==3?0:1));}
 }
 puts("PASS 4 prefill + 6 decode first-Q NPU projections; 80 tiles; CPU scope, corrupt result, transport, budget STOP (mocked tile only)");
}
