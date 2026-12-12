#ifndef HAL_MMU_H
#define HAL_MMU_H
#include "../physical_memory.h"
/* Caller owns root and serializes operations. No active remote users allowed.
 * Table pages must be accessible through the supplied physical mapping. */
#define MMU_BASE 0x0000400000000000ULL
#define MMU_END  0x0000408000000000ULL
#define MMIO_BASE 0x0000408000000000ULL
#define MMIO_END  0x0000410000000000ULL
struct mmu {
 pm_addr root;
 struct pm_state *pm;
 void *(*access)(pm_addr);
 void (*invalidate)(pm_addr);
};
int mmu_map(struct mmu *,pm_addr va,pm_addr pa,int writable);
/* Separate VA window; caller must prove exclusive device ownership and UC type. */
/* Check existing identity mapping, PAT index 3, writable supervisor pages. */
int mmu_identity_device(struct mmu *,pm_addr base,pm_addr size);
int mmu_map_device(struct mmu *,pm_addr va,pm_addr pa);
int mmu_unmap(struct mmu *,pm_addr va,pm_addr *pa);
int mmu_lookup(struct mmu *,pm_addr va,pm_addr *pa,int *writable);
/* Set once at boot before any page table operations; default for legacy host tests. */
int x86_identity_set_limit(pm_addr limit);
void *x86_identity_access(pm_addr pa);
void x86_invalidate_local(pm_addr va);
#endif
