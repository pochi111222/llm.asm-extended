#ifndef CPU_FEATURES_H
#define CPU_FEATURES_H
/* Architecture-neutral capability bits; raw x86 register interpretation is pure. */
enum cpu_feature { CPU_TSC=1, CPU_FXSR=2, CPU_SSE=4, CPU_SSE2=8, CPU_XSAVE=16,
 CPU_AVX=32, CPU_AVX2=64, CPU_FMA=128, CPU_F16C=256 };
#define CPU_FAST_REQUIRED 511U
struct cpu_caps { unsigned max_leaf, ecx1, edx1, ebx7, xstate, hardware, usable; unsigned long long xcr0; unsigned osxsave, executed; };
static inline unsigned cpu_hardware(struct cpu_caps c){
 if(c.max_leaf<1)return 0;
 unsigned f=0;
 if(c.edx1&1U<<4)f|=CPU_TSC;
 if(c.edx1&1U<<24)f|=CPU_FXSR;
 if(c.edx1&1U<<25)f|=CPU_SSE;
 if(c.edx1&1U<<26)f|=CPU_SSE2;
 if(c.ecx1&1U<<26)f|=CPU_XSAVE;
 if(c.ecx1&1U<<28)f|=CPU_AVX;
 if(c.ecx1&1U<<12)f|=CPU_FMA;
 if(c.ecx1&1U<<29)f|=CPU_F16C;
 if(c.max_leaf>=7&&(c.ebx7&32))f|=CPU_AVX2;
 return f;
}
static inline int cpu_fast_candidate(struct cpu_caps c){
 /* Retain the original x87 requirement and XSAVE leaf admission. */
 return c.max_leaf>=13&&(c.edx1&1)&&(cpu_hardware(c)&CPU_FAST_REQUIRED)==CPU_FAST_REQUIRED&&(c.xstate&7)==7;
}
static inline unsigned cpu_usable(struct cpu_caps c,unsigned long long cr0,unsigned long long cr4){
 unsigned f=cpu_hardware(c),u=f&CPU_TSC;
 if((cr0&12)||!(cr4&512)||!(f&CPU_FXSR))return u;
 u|=f&(CPU_FXSR|CPU_SSE|CPU_SSE2);
 if(c.max_leaf>=13&&c.osxsave&&(cr4&(1ULL<<18))&&(f&CPU_XSAVE)&&(c.xstate&7)==7&&(c.xcr0&7)==7){
  u|=CPU_XSAVE;
  if((f&(CPU_AVX|CPU_SSE|CPU_SSE2))==(CPU_AVX|CPU_SSE|CPU_SSE2))u|=f&(CPU_AVX|CPU_AVX2|CPU_FMA|CPU_F16C);
 }
 return u;
}
#endif
