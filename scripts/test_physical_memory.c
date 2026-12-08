#include <assert.h>
#include <stdio.h>
#include "physical_memory.h"
int main(void){
 struct pm_state s;pm_addr a,b,c;pm_init(&s);
 assert(pm_add(&s,0x100000,0x110000));assert(pm_add(&s,0x100000000ULL,0x100010000ULL));
 assert(!pm_add(&s,0x100001,0x110000));assert(!pm_add(&s,0x101000,0x102000));
 pm_addr total=pm_free_bytes(&s);assert(total==0x20000);
 assert(pm_alloc(&s,1,4096,&a)&&a==0x100000000ULL);
 assert(pm_alloc(&s,2,16384,&b)&&b==0x100004000ULL);
 assert(!pm_release(&s,b,1));assert(!pm_release(&s,a+1,1));
 assert(pm_release(&s,a,1));assert(!pm_release(&s,a,1));assert(pm_release(&s,b,2));assert(pm_free_bytes(&s)==total&&s.nf==2);
 assert(pm_alloc(&s,16,4096,&a)&&a==0x100000000ULL);
 assert(pm_alloc(&s,16,4096,&b)&&b==0x100000);assert(!pm_alloc(&s,1,4096,&c));
 assert(!pm_alloc(&s,0,4096,&c));assert(!pm_alloc(&s,1,3,&c));assert(!pm_alloc(&s,~0ULL,4096,&c));
 assert(pm_release(&s,b,16));assert(pm_release(&s,a,16));assert(pm_free_bytes(&s)==total);
 puts("PASS: high priority, alignment, split/coalesce, exact release, double/invalid release, low fallback, OOM, overflow, accounting");
 return 0;
}
