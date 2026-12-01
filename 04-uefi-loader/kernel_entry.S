.text
.globl kernel_enter
kernel_enter:
    cli
    cld
    # Microsoft x64 ABI: RCX=CR3, RDX=stack top, R8=BootInfo
    movq %rcx, %cr3
    movq %rdx, %rsp
    andq $-16, %rsp
    subq $32, %rsp
    movq %r8, %rcx
    call kernel_main
1:  pause
    jmp 1b
