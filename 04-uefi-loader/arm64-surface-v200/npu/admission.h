#ifndef BM_NPU_ADMISSION_H
#define BM_NPU_ADMISSION_H
#include <stdint.h>
#include <stddef.h>
#define BM_NPU_RANGES 4u
/* These are reference addresses, never permission to access them. */
struct bm_npu_range { uint64_t base,size; };
extern const struct bm_npu_range bm_npu_ranges[BM_NPU_RANGES];
/* R=all EfiReservedMemoryType, O=other descriptor types, M=missing, X=malformed. */
void bm_npu_map(const void *map,size_t n,size_t stride,uint32_t version,char out[BM_NPU_RANGES]);
int bm_npu_alloc_disjoint(uint64_t base,uint64_t pages);
struct bm_cmd_resource { uint32_t address; uint16_t slave,version,aux_length; size_t aux_offset; };
/* 0 success, -1 malformed/inconsistent DB, -2 not found. No memory accesses outside blob. */
int bm_cmd_lookup(const void *blob,size_t n,const char *id,struct bm_cmd_resource *out);
int bm_cmd_levels(const void *blob,size_t n,const struct bm_cmd_resource *r,uint16_t out[16],unsigned *count);
#endif
