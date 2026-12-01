/* Kernel entry at 0x8000. 0x8004 holds a pointer to the SDK API table. */
        .section .text.start,"ax"
        .globl _start
_start: bra.w   1f
        .long   l84_api_table
1:      lea     __bss_start,%a0
        lea     __bss_end,%a1
2:      cmpa.l  %a1,%a0
        bhs.s   3f
        clr.b   (%a0)+
        bra.s   2b
3:      jsr     main
4:      bra.s   4b
