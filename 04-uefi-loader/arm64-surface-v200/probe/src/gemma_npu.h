#ifndef BM_GEMMA_NPU_H
#define BM_GEMMA_NPU_H
#include "platform_hw.h"
struct bm_model_stats {unsigned attempted,committed,tiles,checked,bad,first_bad;unsigned prefill,decode;uint64_t cpu_ops;int error;uint32_t first_expected,first_observed;};
extern struct bm_model_stats bm_model_stats;
void bm_model_bind(struct bm_hw_compute *);
void bm_model_decode_phase(void);
#endif
