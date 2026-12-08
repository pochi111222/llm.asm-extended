#ifndef MEMORY_MANAGER_H
#define MEMORY_MANAGER_H
#include "hal/hal_mmu.h"
/* BSP-only, with all other CPUs excluded from the managed address space.
 * No concurrent page walks, allocation or release. */
#define VM_CAP 64
#define VM_CHUNKS 64
struct vm_record { pm_addr base, pages, bytes; unsigned count; struct pm_range chunks[VM_CHUNKS]; };
struct vm_manager { struct mmu *mmu; struct pm_state virtual_ranges; struct vm_record records[VM_CAP]; int failed; };
int vm_init(struct vm_manager *,struct mmu *);
int vm_alloc(struct vm_manager *,pm_addr bytes,pm_addr align,pm_addr *out);
int vm_release(struct vm_manager *,pm_addr base,pm_addr bytes);
#endif
