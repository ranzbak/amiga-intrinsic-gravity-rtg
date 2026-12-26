SECTIONS {                                      /* the bench's registers are at $F100 */
  . = 0;
  .vec : { KEEP(*(.vectors)) }
  . = 0x10000;
  .text : { *(.text*) }
  .data : { *(.rodata*) *(.data*) }
  . = 0x40000;
  .bss (NOLOAD) : { *(.bss*) *(COMMON) }
  /DISCARD/ : { *(.comment) *(.note*) }
}
