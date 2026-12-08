#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../04-uefi-loader/hal/hal_mmu.h"
static unsigned char ram[64*4096] __attribute__((aligned(4096)));
static void *access_page(pm_addr p){return p<sizeof ram?ram+p:0;}
static unsigned flushes;
static void flush(pm_addr p){assert(p>=MMU_BASE);flushes++;}
int main(void){struct pm_state s;pm_init(&s);assert(pm_add(&s,8192,sizeof ram));
 struct mmu m={4096,&s,access_page,flush};pm_addr a,b,c,p;int w;
 assert(pm_alloc(&s,1,4096,&a));assert(pm_alloc(&s,1,4096,&b));assert(pm_alloc(&s,1,4096,&c));
 pm_addr before=pm_free_bytes(&s),v=MMU_BASE+0x1ff000;
 assert(mmu_map(&m,v,a,1));assert(mmu_map(&m,v+4096,c,0));
 assert(mmu_lookup(&m,v,&p,&w)&&p==a&&w);assert(mmu_lookup(&m,v+4096,&p,&w)&&p==c&&!w);
 assert(!mmu_map(&m,v,b,1));assert(!mmu_map(&m,0,b,1));assert(!mmu_map(&m,v+1,b,1));
 assert(mmu_unmap(&m,v,&p)&&p==a);assert(!mmu_lookup(&m,v,&p,&w));assert(!mmu_unmap(&m,v,&p));
 assert(mmu_unmap(&m,v+4096,&p)&&p==c);assert(pm_free_bytes(&s)==before);
 assert(mmu_map(&m,v,b,1));assert(mmu_unmap(&m,v,&p)&&p==b);assert(pm_free_bytes(&s)==before);
 puts("PASS: mapping, discontiguous frames, 2MiB boundary, flags, duplicate, unmap, table reuse");
 struct pm_state small;pm_init(&small);assert(pm_add(&small,8192,16384));m.pm=&small;
 assert(!mmu_map(&m,v,a,1));assert(pm_free_bytes(&small)==8192);assert(!mmu_lookup(&m,v,&p,&w));
 puts("PASS: intermediate table OOM rollback");return 0;}
