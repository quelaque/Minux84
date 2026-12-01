        .section .text.start,"ax"
        .globl _start
_start: lea     __bss_start,%a0
        lea     __bss_end,%a1
1:      cmpa.l  %a1,%a0
        bhs.s   2f
        clr.b   (%a0)+
        bra.s   1b
2:      jsr     main
3:      bra.s   3b
