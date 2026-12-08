#ifndef HAL_X86_ENTROPY_H
#define HAL_X86_ENTROPY_H
#include "platform.h"
/* No time-based fallback. CPUID gates instruction execution. */
static inline int hal_entropy_word(unsigned long long *v,int seed){for(unsigned i=0;i<64;i++){unsigned char ok;unsigned long long x;if(seed)__asm__ volatile("rdseed %0; setc %1":"=r"(x),"=qm"(ok)::"cc");else __asm__ volatile("rdrand %0; setc %1":"=r"(x),"=qm"(ok)::"cc");if(ok){*v=x;return 1;}hal_idle();}return 0;}
static inline int hal_entropy128(unsigned long long *k0,unsigned long long *k1){unsigned a,b,c,d;*k0=*k1=0;hal_cpuid(0,0,&a,&b,&c,&d);unsigned max=a;if(max<1)return 0;hal_cpuid(1,0,&a,&b,&c,&d);int rand=!!(c&(1U<<30)),seed=0;if(max>=7){hal_cpuid(7,0,&a,&b,&c,&d);seed=!!(b&(1U<<18));}unsigned long long x,y;if((seed&&hal_entropy_word(&x,1)&&hal_entropy_word(&y,1))||(rand&&hal_entropy_word(&x,0)&&hal_entropy_word(&y,0))){if(x|y){*k0=x;*k1=y;return 1;}}return 0;}
#endif
