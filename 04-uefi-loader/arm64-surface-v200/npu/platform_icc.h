#ifndef BM_PLATFORM_ICC_H
#define BM_PLATFORM_ICC_H
#include "icc.h"
#include "rpmh.h"
/* Call only before EBS, after proven memory-map admission and identity
 * normal-memory translation checks for all 32 Command DB pages.
 * This adapter makes read-only guarded copies; it does not own a controller. */
int bm_platform_icc(int reserved_map,int identity_normal,
                    void *ctx,bm_icc_field report);
struct bm_platform_snapshot {
 struct bm_icc_snapshot icc;
 struct bm_vote arc[4];
 uint32_t icc_ok,arc_ok;
};
/* Success means a stable DB capture; icc_ok/arc_ok are independent. */
int bm_platform_icc_snapshot(int reserved_map,int identity_normal,
                    void *ctx,bm_icc_field report,struct bm_platform_snapshot *out);
#endif
