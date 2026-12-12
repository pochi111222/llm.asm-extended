#ifndef HAL_X86_NUMERIC_FAST_H
#define HAL_X86_NUMERIC_FAST_H
/* Existing NASM SysV entry. Caller prepares activation quantization and scale format. */
extern void matmul_q8_0_range(const void*,const float*,float*,unsigned long long,unsigned long long,unsigned long long);
static inline int hal_numeric_fast_range(const void *w,const float *x,float *o,unsigned long long k,unsigned long long lo,unsigned long long hi){
 matmul_q8_0_range(w,x,o,k,lo,hi);return 1;
}
#endif
