#ifndef BM_ARM64_PLATFORM_H
#define BM_ARM64_PLATFORM_H
#include <stdint.h>
#define BM_MRS(fn,reg) static inline uint64_t fn(void){uint64_t x;__asm__ volatile("mrs %0, " #reg : "=r"(x));return x;}
BM_MRS(arm_current_el,CurrentEL)
BM_MRS(arm_midr,MIDR_EL1)
BM_MRS(arm_mpidr,MPIDR_EL1)
BM_MRS(arm_pfr0,ID_AA64PFR0_EL1)
BM_MRS(arm_isar0,ID_AA64ISAR0_EL1)
BM_MRS(arm_mmfr0,ID_AA64MMFR0_EL1)
BM_MRS(arm_timer_hz,CNTFRQ_EL0)
#undef BM_MRS
static inline uint64_t arm_ticks(void){uint64_t x;__asm__ volatile("isb; mrs %0, CNTVCT_EL0":"=r"(x)::"memory");return x;}
static inline void arm_idle(void){__asm__ volatile("wfe":::"memory");}
#endif
