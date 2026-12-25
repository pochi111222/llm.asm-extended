/* AAPCS64 / ARM64 UEFI ABI. Baseline Advanced SIMD (no optional SDOT, SVE).
 * Four signed widening products, each pair widened before accumulation.
 * All registers are caller-saved; no stack or global mutable state. */
.text
.p2align 2
.global arm_dot_i8_32
arm_dot_i8_32:
    ldp q0, q1, [x0]
    ldp q2, q3, [x1]
    movi v6.4s, #0
    smull v4.8h, v0.8b, v2.8b
    smull2 v5.8h, v0.16b, v2.16b
    sadalp v6.4s, v4.8h
    sadalp v6.4s, v5.8h
    smull v4.8h, v1.8b, v3.8b
    smull2 v5.8h, v1.16b, v3.16b
    sadalp v6.4s, v4.8h
    sadalp v6.4s, v5.8h
    addv s6, v6.4s
    fmov w0, s6
    ret
.p2align 2
.global arm_sqrt_f32
arm_sqrt_f32:
    fsqrt s0, s0
    ret
#if !defined(_WIN32)
.section .note.GNU-stack,"",%progbits
#endif
