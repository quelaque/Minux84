/* Linux84 boot blocks (blocks 0-1 of the floppy).
 *
 * The Mac ROM mounts the disk's (MFS) volume, reads these 1024 bytes and,
 * because the high byte of bbVersion is 0x44, calls bbEntry (offset 2).
 * We place the kernel just below the screen, out of the way of the ROM's
 * low memory and system heap:
 *
 *   [stack][loader 1K][kernel image + relocs + bss][16K app area][512 gap][screen]
 *
 * The kernel blob is read with the ROM .Sony driver, relocated, and called.
 * mkdisk.py patches KOFF/KLEN/KREL/KMEM.                                     */
        .text

bb:     .ascii  "LK"                    /* bbID                               */
        bra.w   entry                   /* bbEntry                            */
        .word   0x4417                  /* bbVersion: 0x44 = run boot code    */
        .word   0                       /* bbPageFlags                        */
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
        .word   10                      /* bbCntFCBs                          */
        .word   20                      /* bbCntEvts                          */
        .long   0x00004300              /* bb128KSHeap                        */
        .long   0x00008000              /* bb256KSHeap                        */
        .long   0x00020000              /* bbSysHeapSize       (ends 0x8A)    */
entry:
        movea.l 0x824,%a2               /* ScrnBase                           */
        suba.l  #0x4200,%a2             /* minus app area and gap             */
        suba.l  kmem(%pc),%a2           /* minus kernel memory                */
        move.l  %a2,%d0
        andi.w  #0xFF00,%d0             /* base: 256-byte aligned             */
        movea.l %d0,%a2
        lea     -1024(%a2),%a3          /* loader copy goes below the kernel  */
        lea     bb(%pc),%a0
        movea.l %a3,%a1
        move.w  #255,%d0
1:      move.l  (%a0)+,(%a1)+
        dbra    %d0,1b
        movea.l %a3,%sp                 /* stack grows down from the loader   */
        jmp     stage2-bb(%a3)
stage2:
        moveq   #3,%d6                  /* four tries                         */
retry:  lea     pb(%pc),%a0
        move.w  0x210,22(%a0)           /* ioVRefNum = BootDrive              */
        move.w  #-5,24(%a0)             /* ioRefNum  = .Sony                  */
        move.l  %a2,32(%a0)             /* ioBuffer  = base                   */
        move.l  klen(%pc),%d0
        move.l  krel(%pc),%d1
        lsl.l   #2,%d1
        add.l   %d1,%d0
        addi.l  #511,%d0
        andi.w  #0xFE00,%d0
        move.l  %d0,36(%a0)             /* ioReqCount                         */
        move.w  #1,44(%a0)              /* ioPosMode = fsFromStart            */
        move.l  koff(%pc),46(%a0)       /* ioPosOffset                        */
        .short  0xA002                  /* _Read                              */
        tst.w   %d0
        beq.s   ok
        dbra    %d6,retry
        bra.s   fail
ok:     movea.l %a2,%a0
        adda.l  klen(%pc),%a0           /* reloc table follows the image      */
        move.l  krel(%pc),%d2
        move.l  %a2,%d3
        bra.s   3f
2:      move.l  (%a0)+,%d1
        add.l   %d3,0(%a2,%d1.l)
3:      subq.l  #1,%d2
        bpl.s   2b
        jmp     (%a2)
fail:   movea.l 0x824,%a0               /* read error: stripes at the top     */
        move.w  #(64*24/4)-1,%d0
4:      move.l  #0xFF00FF00,(%a0)+
        dbra    %d0,4b
5:      bra.s   5b

        .even
koff:   .ascii  "KOFF"                  /* disk offset of the kernel blob     */
klen:   .ascii  "KLEN"                  /* image bytes                        */
krel:   .ascii  "KREL"                  /* number of relocations              */
kmem:   .ascii  "KMEM"                  /* memory needed (image+bss, rounded) */
pb:     .space  50                      /* IOParam block                      */
