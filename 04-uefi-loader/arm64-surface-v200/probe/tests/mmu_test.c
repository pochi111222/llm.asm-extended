#include "../src/mmu.h"
#include "../src/rpmh.h"
#include <assert.h>
#include <stdio.h>
static unsigned char table[AK_MMU_PAGES*4096] __attribute__((aligned(4096)));
int main(void){
 struct ak_mmu m;
 assert(ak_mmu_init(&m,(uintptr_t)table,AK_MMU_PAGES,16,0x4400ff));
 m.device=1;m.device_sh=2;
 assert(ak_map(&m,RSC_BASE,RSC_SPAN,AK_READ|AK_DEVICE));
 assert(ak_map(&m,QMP_BASE,QMP_SPAN,AK_READ|AK_DEVICE));
 assert(ak_map(&m,0x00408000,4096,AK_READ|AK_DEVICE));
 m.device=2;m.device_sh=2;
 assert(ak_map(&m,0xffe00000,0x200000,AK_READ|AK_DEVICE));
 uint64_t p=ak_lookup(&m,RSC_BASE);
 assert(p&(1ULL<<7));assert(p&(1ULL<<53));assert(((p>>2)&7)==1);
 p=ak_lookup(&m,0xfffff000);assert(p&(1ULL<<7));assert(((p>>2)&7)==2);
 assert(!ak_lookup(&m,0x400000));assert(!ak_map(&m,RSC_BASE,4096,AK_READ|AK_WRITE|AK_DEVICE));
 assert(!ak_map(&m,0x900000,4096,AK_READ|AK_WRITE|AK_EXEC));
 puts("PASS private RO NX device tables, normal NC SMEM, no W+X or remapping");
}
