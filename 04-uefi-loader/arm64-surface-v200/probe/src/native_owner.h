#ifndef BM_NATIVE_OWNER_H
#define BM_NATIVE_OWNER_H
#include "platform_hw.h"
/* Cold standalone OS takes over its own APSS driver namespace. This is an
 * explicit experimental OS policy, NOT a grant read from Qualcomm firmware.
 * No inference of a previous effective RPMh vote from idle/history registers. */
struct bm_native_owner {
 const struct handoff *h;struct bm_platform_hw *hw;
 struct bm_platform_authority authority;unsigned active,stage;struct bm_native_diag selection;
 uint32_t smem_scan_ok,smem_item_mask,smem_free,smem_plan_count,smem_plan_bytes;
 uint64_t check_addr;uint32_t check_expected,check_actual,check_read_ok,check_failed_mask;
};
int bm_native_open(struct bm_native_owner *,const struct handoff *,struct bm_platform_hw *);
#endif
