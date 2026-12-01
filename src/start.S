/* Kernel entry (base+0). The boot loader relocates the kernel and jumps here
 * with the stack just below it.  base+4: SDK API table, base+8: disk offset
 * of the app directory (patched by mkdisk.py, not relocated).
 * The loader passes the 16K app area in d7 and the app section (directory
 * and apps, read from the disk) in d6.                                     */
        .section .text.start,"ax"
        .globl _start, l84_appdir_off, l84_appbase, l84_appstore
_start: bra.w   1f
        .long   l84_api_table
l84_appdir_off:
        .long   0
1:      lea     __bss_start,%a0
        lea     __bss_end,%a1
2:      cmpa.l  %a1,%a0
        bhs.s   3f
        clr.b   (%a0)+
        bra.s   2b
3:      move.l  %d7,l84_appbase
        move.l  %d6,l84_appstore
        jsr     main
4:      bra.s   4b

        .section .bss
        .even
l84_appbase:
        .space  4
l84_appstore:
        .space  4
