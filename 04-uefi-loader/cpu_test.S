.text
.globl cpu_vector_test
cpu_vector_test:
    pxor %xmm0,%xmm0
    pcmpeqd %xmm0,%xmm0
    movd %xmm0,%eax
    cmp $-1,%eax
    jne fail
    vpcmpeqd %ymm0,%ymm0,%ymm0
    vpaddd %ymm0,%ymm0,%ymm1
    vextracti128 $1,%ymm1,%xmm2
    vmovd %xmm2,%eax
    cmp $-2,%eax
    jne fail
    mov $0x3c00,%eax
    vmovd %eax,%xmm0
    vcvtph2ps %xmm0,%xmm0
    vmovd %xmm0,%eax
    cmp $0x3f800000,%eax
    jne fail
    vfmadd231ss %xmm0,%xmm0,%xmm0
    vmovd %xmm0,%eax
    cmp $0x40000000,%eax
    jne fail
    mov $1,%eax
    vzeroupper
    ret
fail:
    xor %eax,%eax
    vzeroupper
    ret
