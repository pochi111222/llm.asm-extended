#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/hal/hal_mmu.h"
static unsigned char ram[64*4096] __attribute__((aligned(4096)));
static void *access_page(pm_addr p){return p<sizeof ram?ram+p:0;}
static void flush(pm_addr p){assert(p>=MMU_BASE&&p<MMIO_END);}
int main(void){static struct pm_state s;pm_init(&s);assert(pm_add(&s,8192,sizeof ram));
 struct mmu m={4096,&s,access_page,flush};pm_addr p=0x500000000ULL,q;int w;
 pm_addr before=pm_free_bytes(&s);
 assert(!mmu_map_device(&m,MMIO_BASE,0xfe000000));
 assert(!mmu_map_device(&m,MMU_BASE,p));assert(!mmu_map(&m,MMIO_BASE,p,1));
 assert(mmu_map_device(&m,MMIO_BASE,p));assert(!mmu_map_device(&m,MMIO_BASE,p));
 assert(mmu_lookup(&m,MMIO_BASE,&q,&w)&&q==p&&w);
 pm_addr *t=access_page(m.root);for(int shift=39;shift>=21;shift-=9)t=access_page(t[(MMIO_BASE>>shift)&511]&0x000ffffffffff000ULL);
 assert((t[0]&31)==27);assert(mmu_unmap(&m,MMIO_BASE,&q)&&q==p);assert(pm_free_bytes(&s)==before);
 assert(pm_add(&s,p,p+4096));assert(!mmu_map_device(&m,MMIO_BASE,p));
 puts("PASS: device VA separation, identity alias rejection, PCD/PWT, RAM rejection and table release");}
