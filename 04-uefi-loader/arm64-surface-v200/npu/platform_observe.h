#ifndef BM_PLATFORM_OBSERVE_H
#define BM_PLATFORM_OBSERVE_H
#include <stdint.h>
#define BM_APPS_SMMU UINT64_C(0x15000000)
#define BM_GICD UINT64_C(0x17000000)
typedef int (*bm_obs_read)(void *,uint64_t,uint32_t *);
typedef int (*bm_obs_field)(void *,const char *,uint64_t);
/* Read-only snapshots. No implication of ownership, usable DMA or IRQ. */
int bm_observe_smmu(void *,bm_obs_read,bm_obs_field);
int bm_observe_gicd(void *,bm_obs_read,bm_obs_field);
#endif
