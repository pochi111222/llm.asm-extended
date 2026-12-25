#ifndef BM_SMMU_CR_POLICY_H
#define BM_SMMU_CR_POLICY_H
#include <stdint.h>
/* BM831/BM891: 0x2b0406; BM896: 0x2a0406.
 * ARM IHI 0062D.c CR0.MTCFG[20] selects the bypass memory-attribute
 * override; MemAttr[19:16] is inactive when MTCFG=0.
 * No global write. Compare all other bits except fault-report enables.
 * Reject MTCFG=1, CLIENTPD, EXID and unrecognized control changes. */
#define BM_NATIVE_CR_BASE UINT32_C(0x2b0406)
#define BM_NATIVE_CR_REPORT_BITS UINT32_C(0x36)
#define BM_NATIVE_CR_INACTIVE_MEMATTR UINT32_C(0xf0000)
#define BM_NATIVE_CR_MTCFG UINT32_C(0x100000)
#define BM_NATIVE_CR_VARIABLE (BM_NATIVE_CR_REPORT_BITS|BM_NATIVE_CR_INACTIVE_MEMATTR)
static inline int bm_cr_native_ok(uint32_t v){
 return !(v&(BM_NATIVE_CR_MTCFG|UINT32_C(9)))&&
  ((v^BM_NATIVE_CR_BASE)&~BM_NATIVE_CR_VARIABLE)==0;
}
static inline int bm_cr_native_same(uint32_t a,uint32_t b){
 return bm_cr_native_ok(a)&&bm_cr_native_ok(b)&&((a^b)&~BM_NATIVE_CR_VARIABLE)==0;
}
#endif
