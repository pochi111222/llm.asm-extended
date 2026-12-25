#include "gemma_npu.h"
#include "hal/aarch64/numeric.h"
typedef unsigned long long U;
struct bm_model_stats bm_model_stats;
static struct bm_hw_compute *active;
static const void *first_q;
static unsigned decoding;
extern void bm_model_progress(unsigned,unsigned);
static uint16_t weights[256*512];
static uint32_t activation[512],result[256];
static float deq[ARM_Q8_MAX_K],partial[1024];
static double ref[256],abs_sum[256];
static float val(uint32_t u){union{uint32_t u;float f;}v={.u=u};return v.f;}
static uint32_t raw(float f){union{uint32_t u;float f;}v={.f=f};return v.u;}
static double ab(double x){return x<0?-x:x;}
static int finite32(float x){return (raw(x)&0x7f800000u)!=0x7f800000u;}
static uint16_t half(float x){union{_Float16 f;uint16_t u;}h={.f=(_Float16)x};return h.u;}
static float unhalf(uint16_t u){union{_Float16 f;uint16_t u;}h={.u=u};return (float)h.f;}
void bm_model_bind(struct bm_hw_compute *c){active=c;first_q=0;decoding=0;bm_model_stats=(struct bm_model_stats){0};bm_model_stats.first_bad=UINT32_MAX;}
void bm_model_decode_phase(void){decoding=1;}
extern void __real_matmul_q8_0_range(const void *,const float *,float *,U,U,U);
extern int __real_arm_gemma_ok(void);
int __wrap_arm_gemma_ok(void){return !bm_model_stats.error&&__real_arm_gemma_ok();}
void __wrap_matmul_q8_0_range(const void *w,const float *x,float *out,U k,U lo,U hi){
 if(bm_model_stats.error)return;
 /* Gemma 270M, first layer Q only: identify its immutable weight pointer
  * from the first dispatch, then revisit across prefill and decode. */
 if(active&&!first_q){
  if(!w||!x||!out||lo||hi!=1024||k!=640){bm_model_stats.error=-101;return;}
  first_q=w;
 }
 if(!active||w!=first_q||(decoding?bm_model_stats.decode>=6:bm_model_stats.prefill>=4)){
  bm_model_stats.cpu_ops++;__real_matmul_q8_0_range(w,x,out,k,lo,hi);return;
 }
 if(!w||!x||!out||lo||hi!=1024||k!=640){bm_model_stats.error=-101;return;}
 bm_model_stats.attempted++;
 struct bm_hw_compute *c=active;struct bm_rpc_dma packet,pool;
 if(c->io.dma(c->io.ctx,BM_POOL_PACKET,4096,&packet)!=BM_OK||
    c->io.dma(c->io.ctx,BM_POOL_SERVICE,BM_HTP_POOL_BYTES,&pool)!=BM_OK){
  bm_model_stats.error=-102;return;
 }
 unsigned tiles=(unsigned)((k+511)/512)*4;
 if(c->hw->state->link.last_context+tiles>=250){bm_model_stats.error=-103;return;}
 for(unsigned m=0;m<1024;m++)partial[m]=0;
 for(unsigned m=0;m<1024;m+=256)for(unsigned k0=0;k0<k;k0+=512){
  unsigned n=(unsigned)(k-k0);if(n>512)n=512;
  for(unsigned j=0;j<512;j++){float a=j<n?x[k0+j]:0;if(!finite32(a)){bm_model_stats.error=-104;return;}activation[j]=raw(a);}
  for(unsigned r=0;r<256;r++){
   uint64_t stride=k+k/16;
   if(!arm_q8_dequant((const unsigned char *)w+(m+r)*stride,stride,deq,k,1)){bm_model_stats.error=-105;return;}
   ref[r]=0;abs_sum[r]=0;
   for(unsigned j=0;j<512;j++){
    uint16_t q=half(j<n?deq[k0+j]:0);weights[r*512+j]=q;
    float f=unhalf(q);if(!finite32(f)){bm_model_stats.error=-106;return;}
    double p=(double)f*(double)val(activation[j]);ref[r]+=p;abs_sum[r]+=ab(p);
   }
  }
  bm_model_progress(bm_model_stats.tiles,tiles);
  int rc=bm_htp_model_tile(&c->session.htp,&c->session.pd,&c->hw->state->link,&c->hw->link,&packet,&pool,
    &c->session.binding,&c->hooks,2,weights,activation,result);
  if(rc){bm_model_stats.error=rc;return;}
  bm_model_stats.tiles++;
  for(unsigned r=0;r<256;r++){
   float f=val(result[r]);bm_model_stats.checked++;
   /* Independent FP64 reference of the same FP16 weights and FP32 activations.
    * Scale-aware tolerance for F16/HVX rounding, not bitwise FAST-Q8 equivalence. */
   if(!finite32(f)||ab((double)f-ref[r])>0.001+0.001*abs_sum[r]){
    if(!bm_model_stats.bad){bm_model_stats.first_bad=m+r;bm_model_stats.first_expected=raw((float)ref[r]);bm_model_stats.first_observed=result[r];}
    bm_model_stats.bad++;
   }
   partial[m+r]+=f;
  }
  if(bm_model_stats.bad){bm_model_stats.error=-107;return;}
 }
 for(unsigned r=0;r<1024;r++)if(!finite32(partial[r])){bm_model_stats.error=-108;return;}
 for(unsigned r=0;r<1024;r++)out[r]=partial[r];
 bm_model_stats.committed++;
 if(decoding)bm_model_stats.decode++;else bm_model_stats.prefill++;
}
