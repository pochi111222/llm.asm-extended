#ifndef HAL_NUMERIC_MATH_H
#define HAL_NUMERIC_MATH_H
/* Preserve the original x86 sqrtss exactly; non-x86 hosted tests use libm.
 * This is not a freestanding ARM port. */
static inline float hal_numeric_sqrt(float x){
#if defined(__x86_64__) || defined(__i386__)
 float out;__asm__("sqrtss %1,%0":"=x"(out):"x"(x));return out;
#elif defined(__STDC_HOSTED__) && __STDC_HOSTED__
 return __builtin_sqrtf(x);
#else
#error "A freestanding numeric HAL is required for this architecture"
#endif
}
#endif
