#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/hal/x86_64/cache_uc.h"
#define BAR 0xfc000000ULL
#define LEN 0x20000ULL
#define CHECK() cache_uc_check(&s,3,BAR,LEN)
int main(void){
 struct cache_snapshot s={0};s.bits=36;s.pat=0x0007040600070406ULL;s.def=0x806;s.count=2;
 unsigned types[]={0,1,4,5,6};
 for(unsigned i=0;i<5;i++){
  s.def=0x800|types[i];assert(CHECK()==CACHE_UC_OK);
  s.base[0]=BAR|types[i];s.mask[0]=0xffffe0800ULL;assert(CHECK()==CACHE_UC_OK);
  s.mask[0]=0;
 }
 s.def=0x806;s.base[0]=BAR|6;s.mask[0]=0xffffe0800ULL;
 s.base[1]=BAR|4;s.mask[1]=s.mask[0];assert(CHECK()==CACHE_UC_OK);
 s.base[1]=BAR|1;assert(CHECK()==CACHE_UC_OVERLAP);
 s.base[1]=BAR;assert(CHECK()==CACHE_UC_OK);
 s.base[1]=(BAR+LEN)|1;assert(CHECK()==CACHE_UC_OK);
 s.base[1]=BAR|2;assert(CHECK()==CACHE_UC_VARIABLE);
 s.mask[1]=0xffffd0800ULL;assert(CHECK()==CACHE_UC_VARIABLE);
 s.def=6;assert(CHECK()==CACHE_UC_OK); /* inactive variable registers */
 s.def=0x806;s.mask[1]=0;s.base[0]=(BAR+4096)|6;assert(CHECK()==CACHE_UC_VARIABLE);
 s.base[0]=BAR|6;s.pat|=7ULL<<24;assert(CHECK()==CACHE_UC_PAT); /* UC- is not strong UC */
 s.pat&=~(255ULL<<24);s.def=0x807;assert(CHECK()==CACHE_UC_DEFAULT);
 s.def=0x1806;assert(CHECK()==CACHE_UC_DEFAULT);s.def=0x806;
 assert(cache_uc_check(&s,3,0xfffff,1)==CACHE_UC_INPUT);
 assert(cache_uc_check(&s,3,(1ULL<<36)-4096,8192)==CACHE_UC_BOUNDS);
 s.bits=31;assert(CHECK()==CACHE_UC_INPUT);
 puts("PASS: STEP258b strong UC, disabled MTRRs, all defined types, WB/WT, conflicting overlap, UC-, malformed and bounds");
}
