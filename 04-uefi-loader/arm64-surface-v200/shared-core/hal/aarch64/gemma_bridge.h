#ifndef ARM_GEMMA_BRIDGE_H
#define ARM_GEMMA_BRIDGE_H
/* Sequential adapter for the existing GemmaRuntime ABI. Not SMP-safe.
 * FAST = ARM Q8xQ8 widening dot, COMPAT = existing reference projection. */
void arm_gemma_mode(unsigned compat);
int arm_gemma_ok(void);
unsigned arm_gemma_selftest(void);
unsigned arm_gemma_math_selftest(void);
float arm_gemma_fixture_error(void);
float fast_expf_scalar(float);
void init_rope_freqs(double *,unsigned long long,float);
void compute_rope_cs(float *,float *,const double *,unsigned long long,unsigned long long);
#endif
