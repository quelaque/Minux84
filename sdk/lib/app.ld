/* Apps are linked at 0 and relocated by the kernel when loaded. */
ENTRY(_start)
SECTIONS {
  . = 0;
  .text : { *(.text.start) *(.text*) *(.rodata*) }
  .data : { *(.data*) }
  . = ALIGN(4);
  __bss_start = .;
  .bss : { *(.bss*) *(COMMON) }
  . = ALIGN(4);
  __bss_end = .;
  ASSERT(__bss_end <= 0x4000, "Linux84 app is larger than 16 KB")
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
