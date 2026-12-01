/* Based on the BIOS SMP design: reserved 0x8000 SIPI page, private GDT. */
.section .rodata.ap,"a",@progbits
.globl ap_blob_start,ap_blob_end,ap_mail_cr3,ap_mail_stack,ap_mail_entry
.code16
ap_blob_start:
 cli
 cld
 xorw %ax,%ax
 movw %ax,%ds
 movw %ax,%es
 movw %ax,%ss
 lgdtl (0x8000+ap_gdtr-ap_blob_start)
 movl %cr0,%eax
 orl $1,%eax
 movl %eax,%cr0
 ljmpl $0x18,$(0x8000+ap_pm-ap_blob_start)
.code32
ap_pm:
 movw $0x10,%ax
 movw %ax,%ds
 movw %ax,%es
 movw %ax,%ss
 movl %cr4,%eax
 orl $0x620,%eax
 movl %eax,%cr4
 movl (0x8000+ap_mail_cr3-ap_blob_start),%eax
 movl %eax,%cr3
 movl $0xc0000080,%ecx
 rdmsr
 orl $0x100,%eax
 wrmsr
 movl %cr0,%eax
 andl $0xfffffff3,%eax
 orl $0x80000022,%eax
 movl %eax,%cr0
 ljmpl $8,$(0x8000+ap_lm-ap_blob_start)
.code64
ap_lm:
 movw $16,%ax
 movw %ax,%ds
 movw %ax,%es
 movw %ax,%ss
 movw %ax,%fs
 movw %ax,%gs
 movabs $(0x8000+ap_mail_stack-ap_blob_start),%rax
 movq (%rax),%rsp
 movabs $(0x8000+ap_mail_entry-ap_blob_start),%rax
 call *(%rax)
1: pause
 jmp 1b
.balign 8
ap_mail_cr3: .quad 0
ap_mail_stack: .quad 0
ap_mail_entry: .quad 0
ap_gdt: .quad 0,0x00af9a000000ffff,0x00cf92000000ffff,0x00cf9a000000ffff
ap_gdtr: .word 31
 .long 0x8000+ap_gdt-ap_blob_start
ap_blob_end:
