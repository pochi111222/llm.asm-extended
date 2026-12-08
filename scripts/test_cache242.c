#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/hal/x86_64/cache_read.h"
static unsigned features=(1<<5)|(1<<12)|(1<<16),width=48,reads,ext=0x80000008U;
static void cp(unsigned l,unsigned sub,unsigned*a,unsigned*b,unsigned*c,unsigned*d){(void)sub;*a=*b=*c=*d=0;if(l==0)*a=1;else if(l==1)*d=features;else if(l==0x80000000U)*a=ext;else if(l==0x80000008U)*a=width;}
static cache_u64 ms(unsigned i){reads++;switch(i){case 0xfe:return 2;case 0x277:return 0;case 0x2ff:return 0x806;case 0x200:case 0x201:case 0x202:case 0x203:return 0;default:assert(0);return 0;}}
int main(void){struct cache_snapshot s;struct cache_reader r={cp,ms};assert(cache_read_snapshot(r,&s)&&reads==7&&s.bits==48&&s.count==2);assert(cache_uc_range(&s,0,0xfe000000,0x20000));reads=0;features=0;assert(!cache_read_snapshot(r,&s)&&!reads&&!s.bits);features=(1<<5)|(1<<12)|(1<<16);width=53;assert(!cache_read_snapshot(r,&s)&&!reads);width=48;ext=0x80000001;assert(!cache_read_snapshot(r,&s)&&!reads);puts("PASS: CPUID gated cache snapshot, MSR indices, unsupported CPU rejection");}
