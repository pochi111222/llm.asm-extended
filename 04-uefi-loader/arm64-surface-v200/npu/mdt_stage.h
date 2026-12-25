#ifndef BM_MDT_STAGE_H
#define BM_MDT_STAGE_H
#include <stdint.h>
#include <stddef.h>
struct bm_mdt_info {uint64_t span,metadata;uint32_t reloc,segments;};
/* Serial boot-context only; uses private static planner workspace. */
int bm_mdt_stage_info(const unsigned char *,size_t,uint64_t,unsigned char *,
                      size_t,unsigned char *,size_t,struct bm_mdt_info *);
int bm_mdt_stage(const unsigned char *,size_t,uint64_t,unsigned char *,
                 size_t,unsigned char *,size_t,size_t *);
#endif
