#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/hal/x86_64/cache_uc.h"
int main(void){
 struct cache_snapshot s={0};s.bits=36;s.def=0x806;s.pat=6;s.count=1;
 assert(cache_uc_range(&s,1,0xfe000000,0x20000));assert(!cache_uc_range(&s,0,0xfe000000,0x20000));
 s.base[0]=0xfe000006;s.mask[0]=0xfffe00800ULL;assert(cache_uc_range(&s,1,0xfe000000,0x20000));
 s.base[0]&=~255ULL;assert(cache_uc_range(&s,1,0xfe000000,0x20000));assert(!cache_uc_range(&s,1,0xffffffffffULL,2));
 s.def=6;assert(cache_uc_range(&s,1,0xfe000000,0x20000));puts("PASS: PAT strong UC and defined MTRR snapshot admission");
}
