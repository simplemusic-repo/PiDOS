OUTPUT_FORMAT(elf32-i386)
SECTIONS { . = 0x100; .text : { *(.text.begin) *(.text .text.* .rodata*) } .data : { *(.data*) *(.bss*) *(COMMON) } /DISCARD/ : { *(.note*) *(.comment) *(.eh_frame*) } }
