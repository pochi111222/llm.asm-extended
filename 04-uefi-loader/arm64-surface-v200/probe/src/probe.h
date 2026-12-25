#ifndef BM671_PROBE_H
#define BM671_PROBE_H
#include <stdint.h>
#include <stddef.h>
struct fault { uint64_t esr,far,pc; };
int bm_guard_ready(void);
int bm_copy_guard(void *dst,const void *src,size_t n,struct fault *fault);
int bm_read32_guard(uint32_t *dst,const volatile uint32_t *src,struct fault *fault);
int bm_write32_guard(uint32_t value,volatile uint32_t *dst,struct fault *fault);
int bm_write64_guard(uint64_t value,volatile uint64_t *dst,struct fault *fault);
int bm_pas_call_guard(uint64_t regs[8],struct fault *fault);
int bm_smc_guard(uint64_t regs[8],struct fault *fault);
#endif
