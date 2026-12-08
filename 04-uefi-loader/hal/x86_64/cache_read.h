#ifndef HAL_X86_CACHE_READ_H
#define HAL_X86_CACHE_READ_H
#include "cache_uc.h"
#include "platform.h"
#include "cpu.h"
/* Read-only snapshot. Call on BSP with stable firmware cache configuration.
 * Callbacks permit host tests without executing privileged instructions. */
struct cache_reader {void (*cpuid)(unsigned,unsigned,unsigned*,unsigned*,unsigned*,unsigned*); cache_u64 (*msr)(unsigned);};
static inline int cache_read_snapshot(struct cache_reader r,struct cache_snapshot *s){
 unsigned a,b,c,d;
 if(!s||!r.cpuid||!r.msr)return 0;
 s->bits=0;s->count=0;
 r.cpuid(0,0,&a,&b,&c,&d);if(a<1)return 0;
 r.cpuid(1,0,&a,&b,&c,&d);if((d&((1U<<5)|(1U<<12)|(1U<<16)))!=((1U<<5)|(1U<<12)|(1U<<16)))return 0;
 r.cpuid(0x80000000U,0,&a,&b,&c,&d);if(a<0x80000008U)return 0;
 r.cpuid(0x80000008U,0,&a,&b,&c,&d);unsigned bits=a&255;if(bits<32||bits>52)return 0;
 unsigned count=(unsigned)(r.msr(0xfe)&255);
 s->pat=r.msr(0x277);s->def=r.msr(0x2ff);
 for(unsigned i=0;i<count;i++){s->base[i]=r.msr(0x200+2*i);s->mask[i]=r.msr(0x201+2*i);}
 s->count=count;s->bits=bits;return 1;
}
static inline int hal_cache_read_snapshot(struct cache_snapshot *s){return cache_read_snapshot((struct cache_reader){hal_cpuid,hal_read_msr},s);}
#endif
