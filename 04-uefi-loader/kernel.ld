ENTRY(kernel_main)
PHDRS { kernel PT_LOAD FLAGS(7); }
SECTIONS {
 . = 0x2000000;
 .text : { *(.text .text.*) } :kernel
 .rodata : { *(.rodata .rodata.*) } :kernel
 .data : { *(.data .data.*) } :kernel
 .bss : { *(.bss .bss.*) *(COMMON) } :kernel
 kernel_end = .;
 /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
