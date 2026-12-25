#ifndef BM_ARM64_NUMERIC_H
#define BM_ARM64_NUMERIC_H
#include <stdint.h>
#define ARM_Q8_MAX_K 16384u
/* Caller-owned quantization context: one writer, read-only row dispatch.
 * ASMBIN uses split rows: K signed bytes then K/32 scales (FP16 or FP32).
 * This is ARM Q8xQ8 FAST research, not a bitwise clone of x86 AVX2 FAST. */
struct arm_q8_input {
    uint64_t k;
    int8_t q[ARM_Q8_MAX_K];
    float scale[ARM_Q8_MAX_K/32];
};
int arm_q8_prepare(struct arm_q8_input *, const float *, uint64_t k);
int arm_q8_range(const struct arm_q8_input *, const void *weights,
                 uint64_t weight_bytes, float *out, uint64_t out_count,
                 uint64_t first, uint64_t last, unsigned fp16);
int arm_q8_dequant(const void *row, uint64_t bytes, float *out,
                   uint64_t k, unsigned fp16);
int32_t arm_dot_i8_32(const int8_t *, const int8_t *);
float arm_sqrt_f32(float);
/* Returns 0 on success, nonzero test ID otherwise; no OS/libc required. */
unsigned arm_numeric_selftest(void);
#endif
