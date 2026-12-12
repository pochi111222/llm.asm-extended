#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/cpu_features.h"
int main(void){
 struct cpu_caps c={.max_leaf=13,.ecx1=0x34001000U,.edx1=0x07000011U,.ebx7=32,.xstate=7,.xcr0=7,.osxsave=1};
 unsigned long long cr4=512|(1ULL<<18);
 assert(cpu_hardware(c)==CPU_FAST_REQUIRED&&cpu_fast_candidate(c)&&cpu_usable(c,0,cr4)==CPU_FAST_REQUIRED);
 for(unsigned i=0;i<32;i++){
  struct cpu_caps x=c;x.ecx1&=~(1U<<i);if(i==12||i==26||i==28||i==29)assert(!cpu_fast_candidate(x));
  x=c;x.edx1&=~(1U<<i);if(i==0||i==4||i==24||i==25||i==26)assert(!cpu_fast_candidate(x));
 }
 struct cpu_caps x=c;x.ebx7=0;assert(!cpu_fast_candidate(x));x=c;x.max_leaf=6;assert(!(cpu_hardware(x)&CPU_AVX2)&&!cpu_fast_candidate(x));x=c;x.max_leaf=0;assert(!cpu_hardware(x));
 for(unsigned i=0;i<7;i++){x=c;x.xstate=i;assert(!cpu_fast_candidate(x));x=c;x.xcr0=i;assert(!(cpu_usable(x,0,cr4)&CPU_AVX));}
 x=c;x.osxsave=0;assert(!(cpu_usable(x,0,cr4)&CPU_AVX));assert(!(cpu_usable(c,0,512)&CPU_AVX));assert(cpu_usable(c,4,cr4)==CPU_TSC);assert(cpu_usable(c,8,cr4)==CPU_TSC);assert(cpu_usable(c,0,0)==CPU_TSC);
 x=c;x.ecx1&=~(1U<<28);assert(!(cpu_usable(x,0,cr4)&(CPU_AVX2|CPU_FMA|CPU_F16C)));
 puts("PASS CPUID leaf limits, missing FAST bits, x87/TSC, XSAVE/XCR0, CR0/CR4, OSXSAVE gating");return 0;
}
