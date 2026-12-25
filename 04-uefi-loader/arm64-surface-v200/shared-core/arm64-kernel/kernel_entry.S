.section .text.akentry,"ax"
.p2align 2
.global ak_entry
ak_entry:
    adrp x1, ak_vectors
    add x1, x1, :lo12:ak_vectors
    msr vbar_el1, x1
    isb
    b ak_kernel_main
.text
.p2align 11
.global ak_vectors
ak_vectors:
    /* 16 entries, 128 bytes per entry; current EL/SPx synchronous at 0x200. */
    .rept 4
    b ak_exception_fatal
    .balign 128
    .endr
    b ak_sync
    .balign 128
    .rept 11
    b ak_exception_fatal
    .balign 128
    .endr
ak_sync:
    sub sp, sp, #32
    stp x0, x1, [sp]
    stp x2, x3, [sp,#16]
    mrs x0, esr_el1
    lsr x1,x0,#26
    cmp x1,#0x3c
    b.ne ak_exception_fatal
    and x1,x0,#0xffff
    cmp x1,#0x42
    b.ne ak_exception_fatal
    mrs x0, elr_el1
    adr x1, ak_break_site
    cmp x0,x1
    b.ne ak_exception_fatal
    adr x0, ak_break_resume
    msr elr_el1,x0
    ldp x2,x3,[sp,#16]
    ldp x0,x1,[sp]
    add sp,sp,#32
    eret
ak_exception_fatal:
    msr daifset,#0xf
    mrs x0,esr_el1
    mrs x1,elr_el1
    mrs x2,far_el1
    b ak_kernel_fault
.p2align 2
.global ak_break_test
ak_break_test:
ak_break_site:
    brk #0x42
ak_break_resume:
    mov w0,#1
    ret
.section .note.GNU-stack,"",%progbits
