.text
.global _start
_start:
 /* First observable marker before any stack access. */
 mov x9,#0x09000000
 mov w10,#65
 str w10,[x9]
 mov w10,#10
 str w10,[x9]
 mrs x11,CurrentEL
 lsr x11,x11,#2
 add w10,w11,#48
 str w10,[x9]
 mov w10,#10
 str w10,[x9]
 cmp x11,#1
 b.ne park
 msr daifset,#0xf
 msr spsel,#1
 ldr x0,=0x41000000
 mov sp,x0
 mov w10,#66
 str w10,[x9]
 mov w10,#10
 str w10,[x9]
 bl main
park:
 wfe
 b park
