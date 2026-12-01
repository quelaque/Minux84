ENTRY(_start)
SECTIONS {
  . = 0x8000;
  .text : { *(.text.start) *(.text*) *(.rodata*) }
  .data : { *(.data*) }
  . = ALIGN(4);
  __bss_start = .;
  .bss : { *(.bss*) *(COMMON) }
  . = ALIGN(4);
  __bss_end = .;
  ASSERT(__bss_end <= 0x14000, "kernel overlaps the app area")
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
