/* Kernel entry (base+0). The boot loader relocates the kernel and jumps here
 * with the stack just below it.  base+4: SDK API table, base+8: disk offset
 * of the app directory (patched by mkdisk.py, not relocated).            */
        .section .text.start,"ax"
        .globl _start, l84_appdir_off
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
3:      jsr     main
4:      bra.s   4b
