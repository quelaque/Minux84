/* Linux84 boot blocks (sectors 0-1 of a 400K Macintosh floppy).
 * The Mac ROM loads these 1024 bytes and jumps to bbEntry (offset 2).
 * We copy ourselves to 0x7800, read the kernel from the floppy with the
 * ROM .Sony driver (_Read trap) into 0x8000 and jump to it.            */
        .text
        .globl bb
bb:     .ascii  "LK"                    /* bbID                         */
        bra.w   entry                   /* bbEntry                      */
        .word   0x0017                  /* bbVersion                    */
        .word   0                       /* bbPageFlags                  */
        .byte 6
        .ascii "System"
        .fill 9,1,0
        .byte 6
        .ascii "Finder"
        .fill 9,1,0
        .byte 7
        .ascii "MacsBug"
        .fill 8,1,0
        .byte 12
        .ascii "Disassembler"
        .fill 3,1,0
        .byte 13
        .ascii "StartUpScreen"
        .fill 2,1,0
        .byte 6
        .ascii "Finder"
        .fill 9,1,0
        .byte 14
        .ascii "Clipboard File"
        .fill 1,1,0
        .word   10                      /* bbCntFCBs                    */
        .word   20                      /* bbCntEvts                    */
        .long   0x00004300              /* bb128KSHeap                  */
        .long   0x00008000              /* bb256KSHeap                  */
        .long   0x00020000              /* bbSysHeapSize  (ends 0x8A)   */
entry:
        lea     bb(%pc),%a0
        movea.l #0x7800,%a1
        move.w  #255,%d0
1:      move.l  (%a0)+,(%a1)+
        dbra    %d0,1b
        jmp     0x7800+(stage2-bb)
stage2:
        lea     pb(%pc),%a0
        move.w  0x210,22(%a0)           /* ioVRefNum = BootDrive        */
        .short  0xA002                  /* _Read (synchronous)          */
        tst.w   %d0
        bne.s   fail
        jmp     0x8000
fail:   movea.l 0x824,%a0               /* ScrnBase: show error stripes */
        move.w  #2000,%d0
2:      move.l  #0xF0F0F0F0,(%a0)+
        dbra    %d0,2b
3:      bra.s   3b

        .even
pb:     .long 0                         /* qLink        0  */
        .word 0                         /* qType        4  */
        .word 0                         /* ioTrap       6  */
        .long 0                         /* ioCmdAddr    8  */
        .long 0                         /* ioCompletion 12 */
        .word 0                         /* ioResult     16 */
        .long 0                         /* ioNamePtr    18 */
        .word 1                         /* ioVRefNum    22 */
        .word -5                        /* ioRefNum     24 (.Sony) */
        .byte 0,0                       /* ioVersNum/Permssn */
        .long 0                         /* ioMisc       28 */
        .long 0x8000                    /* ioBuffer     32 */
        .long 0xDEADBEEF                /* ioReqCount   36 (patched) */
        .long 0                         /* ioActCount   40 */
        .word 1                         /* ioPosMode    44 fsFromStart */
        .long 1024                      /* ioPosOffset  46 */
