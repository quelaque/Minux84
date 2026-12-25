/* Kernel entry (base+0). The boot loader relocates the kernel and jumps here
 * with the stack just below it. The header is not relocated except +4:
 *   +4  SDK API table
 *   +8  disk offset of the files' data area (patched by mkdisk.py)
 *   +12 size of the data area (read by mkdisk.py)
 *   +16 disk offset of the app section (patched by mkdisk.py)
 * The loader passes the 16K app area in d7, the app directory (read from
 * the disk) in d6 and the files' data area in d5.                          */
        .section .text.start,"ax"
        .globl _start, m84_dataoff, m84_datasize, m84_appsoff
        .globl m84_appbase, m84_appstore, m84_datastore, m84_rom_io
_start: bra.w   1f
        .long   m84_api_table
m84_dataoff:
        .long   0
m84_datasize:
        .long   0x3000                  /* 12K: header, 48 file nodes, data pool */
m84_appsoff:
        .long   0
1:      lea     __bss_start,%a0
        lea     __bss_end,%a1
2:      cmpa.l  %a1,%a0
        bhs.s   3f
        clr.b   (%a0)+
        bra.s   2b
3:      move.l  %d7,m84_appbase
        move.l  %d6,m84_appstore
        move.l  %d5,m84_datastore
        jsr     main
4:      bra.s   4b

/* int m84_rom_io(int write, void *pb): _Read or _Write through the ROM's
 * .Sony driver. The caller has handed the interrupts back to the ROM.     */
m84_rom_io:
        movem.l %d2-%d7/%a2-%a6,-(%sp)
        movea.l 52(%sp),%a0
        tst.l   48(%sp)
        bne.s   1f
        .short  0xA002                  /* _Read                              */
        bra.s   2f
1:      .short  0xA003                  /* _Write                             */
2:      ext.l   %d0
        movem.l (%sp)+,%d2-%d7/%a2-%a6
        rts

        .section .bss
        .even
m84_appbase:
        .space  4
m84_appstore:
        .space  4
m84_datastore:
        .space  4
