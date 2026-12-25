#ifndef BM_SMEM_H
#define BM_SMEM_H
#include <stdint.h>
#include <stddef.h>
#define BM_SMEM_BASE UINT64_C(0xffe00000)
#define BM_SMEM_SIZE 0x200000u
typedef int (*bm_smem_read)(uint32_t,void *,size_t);
typedef int (*bm_smem_field)(const char *,uint64_t);
struct bm_item {uint32_t offset,size;};
struct bm_smem_layout {uint32_t offset,size,cacheline,uncached,cached; struct bm_item item[5]; struct bm_item crash;};
/* 1 valid partition, 0 absent/unsupported/malformed, -1 read/log failure.
 * Only APSS/CDSP private partition; no lock, allocation, or payload reads. */
int bm_smem_scan(bm_smem_read,bm_smem_field,struct bm_smem_layout *);
struct bm_crash_reason {uint32_t size,hash,scan_ok;char text[65];};
int bm_smem_crash(bm_smem_read,struct bm_crash_reason *);
int bm_smp2p(const void *,size_t,unsigned,unsigned,uint32_t *);
int bm_glink_ring(uint32_t,uint32_t,uint32_t,uint32_t *,uint32_t *);
int bm_smem_report(bm_smem_read,bm_smem_field,const struct bm_smem_layout *);
#endif
