ENTRY(ak_entry)
PHDRS {
 text PT_LOAD FLAGS(5);
 ro PT_LOAD FLAGS(4);
 data PT_LOAD FLAGS(6);
}
SECTIONS {
 . = 0x1000;
 .text : { KEEP(*(.text.akentry)) *(.text .text.*) } :text
 . = ALIGN(4096);
 .rodata : { *(.rodata .rodata.*) } :ro
 . = ALIGN(4096);
 .data : { *(.data .data.*) } :data
 .got : { *(.got .got.* .got.plt) } :data
 ASSERT(SIZEOF(.got) == 0, "ARM kernel must not use an absolute GOT")
 .bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) } :data
 /DISCARD/ : { *(.comment) *(.eh_frame*) *(.note*) *(.llvm_addrsig) }
}
