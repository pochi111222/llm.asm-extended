#ifndef BM_NATIVE_SMMU_H
#define BM_NATIVE_SMMU_H
#include "smmu_attach.h"
#include "smmu_cr_policy.h"
#define BM_NATIVE_SMMU_BASE UINT64_C(0x15000000)
#define BM_NATIVE_SMMU_SIZE UINT64_C(0x100000)
#define BM_NATIVE_PROFILE UINT32_C(0x584e5055)
struct bm_native_plan {uint32_t profile,id0,id1,id2,cr,initial_sctlr;struct bm_smmu_grant grant;uint64_t cb;};
typedef int (*bm_native_read)(void *,uint64_t,uint32_t *);
/* Select an unused nonsecure stream slot, context bank and ASID without
 * modifying firmware mappings. This is allocation under the explicit OS
 * takeover policy, not evidence that blank registers confer ownership. */
/* Fault-report/interrupt-enable bits may vary between boots; no global
 * configuration is changed. CLIENTPD and EXID remain prohibited. */
enum bm_native_reason {BM_NS_OK=0,BM_NS_READ=1,BM_NS_ID=2,BM_NS_CR=3,BM_NS_GEOMETRY=4,
 BM_NS_TARGET=5,BM_NS_S2CR=6,BM_NS_SLOT=7,BM_NS_BANK=8,BM_NS_ASID=9};
struct bm_native_diag {
 uint32_t reason,id0,id1,id2,cr,index,value,valid_streams,free_slots,disabled_banks,free_banks,active_banks;
 uint64_t address;
};
int bm_native_cr_ok(uint32_t);
int bm_native_cr_same(uint32_t,uint32_t);
int bm_native_select_report(void *,bm_native_read,struct bm_native_plan *,struct bm_native_diag *);
int bm_native_select(void *,bm_native_read,struct bm_native_plan *);
int bm_native_same(const struct bm_native_plan *,const struct bm_native_plan *);
int bm_native_access(const struct bm_native_plan *,uint64_t,size_t,int);
#endif
