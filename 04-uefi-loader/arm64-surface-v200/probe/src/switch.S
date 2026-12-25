/* Executes in the UEFI image until the branch to the independent ELF.
 * This small range alone is mapped RX in the new identity map.
 * x0=TTBR0 root, x1=stack top, x2=ELF entry, x3=handoff.
 * Keep MAIR and TTBR0 geometry; disable TTBR1 walks; no accesses through firmware stack after switching. */
.text
.p2align 2
.global ak_switch
.global ak_switch_end
ak_switch:
    msr daifset, #0xf
    msr spsel, #1
    mov sp, x1
    dsb ishst
    msr ttbr0_el1, x0
    mrs x4, tcr_el1
    orr x4, x4, #0x800000
    msr tcr_el1, x4
    isb
    tlbi vmalle1is
    dsb ish
    isb
    mov x0, x3
    br x2
ak_switch_end:
