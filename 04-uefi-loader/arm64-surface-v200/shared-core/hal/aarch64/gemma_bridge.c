#include "gemma_bridge.h"
#include "numeric.h"
#include "../../numeric_backend.h"
typedef unsigned long long U;
static struct arm_q8_input prepared;
static unsigned is_fp16,compat,error;
void arm_gemma_mode(unsigned c){compat=!!c;error=0;prepared.k=0;is_fp16=1;}
int arm_gemma_ok(void){return !error;}
void matmul_set_fp16(unsigned f){is_fp16=!!f;}
void quantize_x_q8_0(const float *x,U k){
 if(!arm_q8_prepare(&prepared,x,k))error=1;
}
void matmul_q8_0_range(const void *w,const float *x,float *o,U k,U lo,U hi){
 if(error||prepared.k!=k||!k||hi<lo||hi>UINT64_MAX/(k+k/8)){error=1;return;}
 int ok=compat?num_compat_range(w,x,o,k,lo,hi,is_fp16):
  arm_q8_range(&prepared,w,hi*(k+k/32*(is_fp16?2:4)),o,hi,lo,hi,is_fp16);
 if(!ok)error=1;
}
void dequant_row_q8_0(const void *w,float *o,U k){
 if(k>ARM_Q8_MAX_K||!arm_q8_dequant(w,k+k/32*(is_fp16?2:4),o,k,is_fp16))error=1;
}
void gemma_diag(const char *s,const float *x,unsigned n,unsigned flag){(void)s;(void)x;(void)n;(void)flag;}
/* Freestanding math for Gemma's bounded domains. Range reduction in FP64
 * followed by Taylor polynomial, no libc and no x86 instructions.
 * exp required domains: attention [-87,0], GELU nonpositive, RoPE theta. */
static double arm_exp(double x){
 if(x!=x)return x;
 if(x<=-708.0)return 0;
 if(x>=709.0)return 8.218407461554972e307;
 double y=x*1.44269504088896340736;
 int n=(int)(y+(y>=0?0.5:-0.5));
 double r=x-(double)n*0.69314718055994530942;
 double term=1,s=1;
 for(unsigned i=1;i<=14;i++){term*=r/(double)i;s+=term;}
 union {uint64_t u;double f;} p;
 p.u=(uint64_t)(n+1023)<<52;
 return s*p.f;
}
float fast_expf_scalar(float x){
 if(x!=x)return x;
 if(x<=-104)return 0;
 if(x>=88.722839f)return num_f32(0x7f800000);
 return (float)arm_exp(x);
}
void init_rope_freqs(double *f,U hd,float theta){
 if(!hd||hd>4096||hd%2||(theta!=10000.0f&&theta!=1000000.0f)){error=1;return;}
 double ln=theta==10000.0f?9.210340371976182736:13.815510557964274104;
 for(U i=0;i<hd/2;i++)f[i]=arm_exp(-2.0*(double)i*ln/(double)hd);
}
static void sc(double x,float *s,float *c){
 /* Existing model positions <=2048, standard quadrant reduction. */
 if(!(x>=-4096&&x<=4096)){error=1;*s=0;*c=1;return;}
 double y=x*0.63661977236758134308;
 int q=(int)(y+(y>=0?0.5:-0.5));
 double r=x-q*1.57079632679489661923,z=r*r;
 double sn=r,cs=1,st=r,ct=1;
 for(unsigned i=1;i<=7;i++){
  st*=-z/((2.0*i)*(2.0*i+1));sn+=st;
  ct*=-z/((2.0*i-1)*(2.0*i));cs+=ct;
 }
 switch((unsigned)q&3){case 0:*s=(float)sn;*c=(float)cs;break;
  case 1:*s=(float)cs;*c=(float)-sn;break;
  case 2:*s=(float)-sn;*c=(float)-cs;break;
  default:*s=(float)-cs;*c=(float)sn;break;}
}
void compute_rope_cs(float *c,float *s,const double *f,U half,U pos){
 for(U i=0;i<half;i++)sc(f[i]*(double)pos,s+i,c+i);
}
/* ABI name retained for unchanged gemma_runtime.c; ARM executes portable
 * FP32 rotation, not AVX2. Compiler can optimize later. */
void rope_apply_avx2(float *v,const float *c,const float *s,U heads,U hd){
 for(U h=0;h<heads;h++)for(U i=0;i<hd/2;i++){
  U a=h*hd+i,b=a+hd/2;float x=v[a],y=v[b];
  v[a]=x*c[i]-y*s[i];v[b]=y*c[i]+x*s[i];
 }
}
static float absf(float x){return x<0?-x:x;}
unsigned arm_gemma_math_selftest(void){
 arm_gemma_mode(0);
 if(absf(fast_expf_scalar(-1)-0.3678794412f)>0.000001f||
    absf(fast_expf_scalar(-10)-0.00004539993f)>0.00000001f||
    fast_expf_scalar(0)!=1.0f)return 1;
 double f[128];float c[128],s[128];
 init_rope_freqs(f,256,10000);
 if(f[0]!=1.0||absf((float)f[64]-0.01f)>0.000001f)return 2;
 compute_rope_cs(c,s,f,128,8);
 if(absf(c[0]+0.1455000338f)>0.000001f||absf(s[0]-0.9893582466f)>0.000001f)return 3;
 return arm_gemma_ok()?0:4;
}
