#include <assert.h>
#include <cpuid.h>
#include <stdio.h>
#include "../04-uefi-loader/cpu_features.h"
extern unsigned cpu_vector_test(void);
int main(void){
 struct cpu_caps c={0};unsigned a,b,x,d;
 c.max_leaf=__get_cpuid_max(0,0);
 if(c.max_leaf<13)goto skip;
 __cpuid(1,a,b,x,d);c.ecx1=x;c.edx1=d;c.osxsave=!!(x&(1U<<27));
 __cpuid_count(7,0,a,b,x,d);c.ebx7=b;
 __cpuid_count(13,0,a,b,x,d);c.xstate=a;
 if(!cpu_fast_candidate(c)||!c.osxsave)goto skip;
 __asm__ volatile("xgetbv":"=a"(a),"=d"(d):"c"(0));c.xcr0=((unsigned long long)d<<32)|a;
 if((c.xcr0&7)!=7)goto skip;
 assert(cpu_vector_test());puts("PASS native user-mode SSE2/AVX2/FMA/F16C execution smoke");return 0;
 skip:puts("SKIP host lacks required x86 CPU/OS vector state");return 0;
}
