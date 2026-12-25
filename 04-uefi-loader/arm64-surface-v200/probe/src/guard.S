/* COFF AArch64: temporary local vectors, only synchronous exceptions at an
 * exact permitted faulting instruction may recover. No firmware services
 * while vectors/interrupt masks are changed. No recovery for SError/hang. */
.text
.p2align 2
.macro ENTER faultreg
 sub sp,sp,#96
 stp x19,x30,[sp,#0]
 mrs x9,daif
 mrs x10,vbar_el1
 stp x9,x10,[sp,#16]
 mrs x9,elr_el1
 mrs x10,spsr_el1
 stp x9,x10,[sp,#32]
 mrs x9,esr_el1
 mrs x10,far_el1
 stp x9,x10,[sp,#48]
 str \faultreg,[sp,#64]
 msr daifset,#0xf
 adr x9,bm_vectors
 msr vbar_el1,x9
 isb
.endm
.macro LEAVE
 ldp x9,x10,[sp,#32]
 msr elr_el1,x9
 msr spsr_el1,x10
 ldp x9,x10,[sp,#48]
 msr esr_el1,x9
 msr far_el1,x10
 ldp x9,x10,[sp,#16]
 msr vbar_el1,x10
 isb
 ldp x19,x30,[sp,#0]
 add sp,sp,#96
 msr daif,x9
 ret
.endm
.global bm_guard_ready
bm_guard_ready:
 adr x9,bm_vectors
 tst x9,#2047
 cset w0,eq
 ret
.global bm_copy_guard
bm_copy_guard:
 ENTER x3
 cbz x2,copy_ok
copy_loop:
copy_fault_pc:
 ldrb w4,[x1],#1
copy_store_fault_pc:
 strb w4,[x0],#1
 subs x2,x2,#1
 b.ne copy_loop
copy_ok:
 mov x0,#0
 LEAVE
copy_failed:
 b guard_failed
/* Aligned single 32-bit load; the destination is caller-owned RAM. */
.global bm_read32_guard
bm_read32_guard:
 ENTER x2
read32_fault_pc:
 ldr w4,[x1]
 str w4,[x0]
 mov x0,#0
 LEAVE
read32_failed:
 b guard_failed
/* Single aligned device store; only a synchronous exception at this PC
 * may be recovered. Callers establish permissions and exclusive ownership. */
.global bm_write32_guard
bm_write32_guard:
 ENTER x2
write32_fault_pc:
 str w0,[x1]
 mov x0,#0
 LEAVE
.global bm_write64_guard
bm_write64_guard:
 ENTER x2
write64_fault_pc:
 str x0,[x1]
 mov x0,#0
 LEAVE
store_failed:
 b guard_failed
.global bm_smc_guard
bm_smc_guard:
 ENTER x1
 mov x19,x0
 ldp x0,x1,[x19]
 ldp x2,x3,[x19,#16]
 ldp x4,x5,[x19,#32]
 ldp x6,x7,[x19,#48]
smc_fault_pc:
 .inst 0x00000000 /* no real SMC in this kit */
 stp x0,x1,[x19]
 stp x2,x3,[x19,#16]
 str x6,[x19,#48]
 mov x0,#0
 LEAVE
smc_failed:
 b guard_failed
.global bm_pas_call_guard
bm_pas_call_guard:
 ENTER x1
 mov x19,x0
 ldp x0,x1,[x19]
 ldp x2,x3,[x19,#16]
 ldp x4,x5,[x19,#32]
 ldp x6,x7,[x19,#48]
pas_smc_fault_pc:
 smc #0
 stp x0,x1,[x19]
 stp x2,x3,[x19,#16]
 str x6,[x19,#48]
 mov x0,#0
 LEAVE
guard_failed:
 ldr x12,[sp,#64]
 stp x9,x10,[x12,#0]
 str x11,[x12,#16]
 mov x0,#1
 LEAVE
.p2align 11
bm_vectors:
 /* current EL SP0 sync; all other entries except SPx sync stop */
 b guard_sync
 .balign 128
 .rept 3
 b guard_stop
 .balign 128
 .endr
 b guard_sync
 .balign 128
 .rept 11
 b guard_stop
 .balign 128
 .endr
guard_sync:
 mrs x9,esr_el1
 mrs x10,far_el1
 mrs x11,elr_el1
 adr x12,copy_fault_pc
 cmp x11,x12
 b.eq copy_abort
 adr x12,copy_store_fault_pc
 cmp x11,x12
 b.ne check_read32
copy_abort:
 lsr x12,x9,#26
 cmp x12,#0x25
 b.ne guard_stop
 adr x12,copy_failed
 msr elr_el1,x12
 eret
check_read32:
 adr x12,read32_fault_pc
 cmp x11,x12
 b.ne check_store
 lsr x12,x9,#26
 cmp x12,#0x25
 b.ne guard_stop
 adr x12,read32_failed
 msr elr_el1,x12
 eret
check_store:
 adr x12,write32_fault_pc
 cmp x11,x12
 b.eq store_abort
 adr x12,write64_fault_pc
 cmp x11,x12
 b.ne check_smc
store_abort:
 lsr x12,x9,#26
 cmp x12,#0x25
 b.ne guard_stop
 tbz x9,#6,guard_stop
 adr x12,store_failed
 msr elr_el1,x12
 eret
check_smc:
 adr x12,smc_fault_pc
 cmp x11,x12
 b.eq smc_check
 adr x12,pas_smc_fault_pc
 cmp x11,x12
 b.ne guard_stop
smc_check:
 lsr x12,x9,#26
 cbz x12,smc_recover
 cmp x12,#0x17
 b.ne guard_stop
smc_recover:
 adr x12,smc_failed
 msr elr_el1,x12
 eret
guard_stop:
 msr daifset,#0xf
1: wfe
 b 1b
