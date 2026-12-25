.section .text.akentry,"ax"
.p2align 2
.global ak_entry
ak_entry:
 adr x1,kernel_vectors
 msr vbar_el1,x1
 isb
 mrs x1,cpacr_el1
 orr x1,x1,#0x300000
 msr cpacr_el1,x1
 isb
 b kernel_main
.text
.p2align 11
kernel_vectors:
.rept 16
 b kernel_stop
 .balign 128
.endr
kernel_stop:
 msr daifset,#0xf
1: wfe
 b 1b
.section .note.GNU-stack,"",%progbits
