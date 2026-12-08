#ifndef HAL_X86_CPU_H
#define HAL_X86_CPU_H
/* Privileged x86 operations. Always inline stack snapshots at the caller. */
#define HAL_INLINE static inline __attribute__((always_inline))
typedef unsigned long long hal_u64;
HAL_INLINE hal_u64 hal_cr2(void){hal_u64 v;__asm__ volatile("mov %%cr2,%0":"=r"(v));return v;}
HAL_INLINE void hal_control_read(hal_u64 *a,hal_u64 *b){__asm__ volatile("mov %%cr0,%0; mov %%cr4,%1":"=r"(*a),"=r"(*b));}
HAL_INLINE void hal_simd_enable(hal_u64 a,hal_u64 b){a=(a&~12ULL)|2|32;b|=(1ULL<<9)|(1ULL<<10)|(1ULL<<18);__asm__ volatile("mov %0,%%cr0; mov %1,%%cr4"::"r"(a),"r"(b):"memory");__asm__ volatile("xsetbv"::"a"(7),"d"(0),"c"(0):"memory");}
HAL_INLINE hal_u64 hal_xcr0(void){unsigned a,d;__asm__ volatile("xgetbv":"=a"(a),"=d"(d):"c"(0));return ((hal_u64)d<<32)|a;}
HAL_INLINE void hal_fp_reset(void){unsigned v=0x1f80;__asm__ volatile("fninit; ldmxcsr %0"::"m"(v):"memory");}
HAL_INLINE unsigned hal_mxcsr(void){unsigned v;__asm__ volatile("stmxcsr %0":"=m"(v));return v;}
HAL_INLINE hal_u64 hal_stack_pointer(void){hal_u64 v;__asm__ volatile("mov %%rsp,%0":"=r"(v));return v;}
HAL_INLINE void hal_execution_state(hal_u64 *cr3,hal_u64 *rsp){__asm__ volatile("mov %%cr3,%0; mov %%rsp,%1":"=r"(*cr3),"=r"(*rsp));}
HAL_INLINE void hal_irq_sleep(void){__asm__ volatile("sti; hlt; cli":::"memory");}
HAL_INLINE void hal_halt(void){__asm__ volatile("cli; hlt":::"memory");}
HAL_INLINE hal_u64 hal_read_msr(unsigned index){unsigned a,d;__asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(index));return ((hal_u64)d<<32)|a;}
HAL_INLINE void hal_irq_disable(void){__asm__ volatile("cli":::"memory");}
#undef HAL_INLINE
#endif
