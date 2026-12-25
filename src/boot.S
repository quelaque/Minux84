/* Minux84 boot blocks (blocks 0-1 of the floppy).
 *
 * The Mac ROM mounts the disk's (MFS) volume, reads these 1024 bytes and,
 * because the high byte of bbVersion is 0x44, calls bbEntry (offset 2).
 * Following the Mac convention, everything goes just below BufPtr (the top
 * of memory the ROM has not reserved), above the ROM's system heap:
 *
 *   [stack][data area][app section][loader 1K][kernel + relocs + bss][16K app area][512] BufPtr
 *
 * The app section (app directory + apps) and the data area that holds the
 * user's files are read too. After start-up the kernel masks interrupts and
 * drives the hardware itself; it wakes the ROM again only to save files.
 *
 * The 512 bytes below BufPtr are left alone: the ROM stack frame that called us.
 *
 * BufPtr is then lowered to the loader, so nothing else claims that memory.
 * The loader installs handlers for the CPU error vectors: instead of a Sad Mac
 * a crash shows the stage, the kernel base, all registers, some ROM pointers
 * and the exception frame in hex. The kernel updates the stage (base-16).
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
        clr.w   0x144                   /* SysEvtMask = 0: the ROM's interrupt
                                           handlers post no events (there is
                                           no event queue: we replaced the
                                           code that would make one)          */
        movea.l 0x10C,%a2               /* BufPtr: top of free memory         */
        move.l  %a2,%d7
        andi.w  #0xFF00,%d7
        subi.l  #0x4200,%d7             /* d7 = app area (16K), 512 bytes free */
        movea.l %d7,%a2
        suba.l  kmem(%pc),%a2           /* minus kernel memory                */
        move.l  %a2,%d0
        andi.w  #0xFF00,%d0             /* base: 256-byte aligned             */
        movea.l %d0,%a2
        lea     -1024(%a2),%a3          /* loader copy goes below the kernel  */
        lea     bb(%pc),%a0
        movea.l %a3,%a1
        cmpa.l  %a0,%a1                 /* copy backwards if dest > src       */
        bls.s   2f
        lea     1024(%a0),%a0
        lea     1024(%a1),%a1
        move.w  #255,%d0
1:      move.l  -(%a0),-(%a1)
        dbra    %d0,1b
        bra.s   3f
2:      move.w  #255,%d0
4:      move.l  (%a0)+,(%a1)+
        dbra    %d0,4b
3:      movea.l %a3,%a4
        suba.l  alen(%pc),%a4           /* app section goes below the loader  */
        movea.l %a4,%a5
        suba.l  dlen(%pc),%a5           /* the files' data area below that    */
        movea.l %a5,%sp                 /* stack grows down from there        */
        jmp     stage2-bb(%a3)
stage2:
        lea     kbase(%pc),%a0
        move.l  %a2,(%a0)
        move.l  0x10C,4(%a0)            /* remember the original BufPtr       */
        move.l  %a5,0x10C               /* BufPtr: reserve everything above   */
        lea     vec(%pc),%a0            /* crash handlers for vectors 2-8, 11 */
        lea     8,%a1
        moveq   #6,%d0
5:      move.l  %a0,(%a1)+
        addq.l  #6,%a0                  /* each entry: move.w #n,-(sp); bra   */
        dbra    %d0,5b
        move.l  %a0,44
        moveq   #2,%d0                  /* stage 2: loader running            */
        bsr     setstage
        movea.l 0x2A6,%a0               /* SysZone; bkLim = end of sys heap   */
        move.l  (%a0),%d0
        addi.l  #0x0C00,%d0             /* keep 3K of stack above it          */
        cmp.l   %a5,%d0
        bls.s   memok
        moveq   #0x0E,%d0               /* stage E: not enough memory         */
        bsr     setstage
        bra     panicx
memok:  movea.l %a2,%a1                 /* kernel blob -> base                */
        move.l  krel(%pc),%d0
        add.l   %d0,%d0                 /* 2 bytes per relocation             */
        add.l   klen(%pc),%d0
        move.l  koff(%pc),%d1
        bsr.s   rd
        movea.l %a4,%a1                 /* app section -> below the loader    */
        move.l  alen(%pc),%d0
        beq.s   1f
        move.l  aoff(%pc),%d1
        bsr.s   rd
1:      movea.l %a5,%a1                 /* files' data area -> below that     */
        move.l  dlen(%pc),%d0
        beq.s   ok
        move.l  doff(%pc),%d1
        bsr.s   rd
ok:     moveq   #3,%d0                  /* stage 3: relocating                */
        bsr.w   setstage
        movea.l %a2,%a0
        adda.l  klen(%pc),%a0           /* reloc table follows the image      */
        move.l  krel(%pc),%d2
        move.l  %a2,%d3
        bra.s   7f
6:      moveq   #0,%d1
        move.w  (%a0)+,%d1              /* offset / 2                         */
        add.l   %d1,%d1
        add.l   %d3,0(%a2,%d1.l)
7:      subq.l  #1,%d2
        bpl.s   6b
        moveq   #4,%d0                  /* stage 4: kernel running            */
        bsr.s   setstage
        move.l  %a4,%d6                 /* d6 = app section, d7 = app area    */
        move.l  %a5,%d5                 /* d5 = files' data area              */
        jmp     (%a2)

/* _Read d0 bytes (rounded up to 512) at disk offset d1 into a1, 4 tries */
rd:     addi.l  #511,%d0
        andi.w  #0xFE00,%d0
        moveq   #3,%d6
8:      lea     pb(%pc),%a0
        move.w  0x210,22(%a0)           /* ioVRefNum = BootDrive              */
        move.w  #-5,24(%a0)             /* ioRefNum  = .Sony                  */
        move.l  %a1,32(%a0)             /* ioBuffer                           */
        move.l  %d0,36(%a0)             /* ioReqCount                         */
        move.w  #1,44(%a0)              /* ioPosMode = fsFromStart            */
        move.l  %d1,46(%a0)             /* ioPosOffset                        */
        movem.l %d0-%d1/%a1,-(%sp)
        .short  0xA002                  /* _Read                              */
        movem.l (%sp)+,%d0-%d1/%a1      /* (movem leaves the flags alone)     */
        tst.w   16(%a0)                 /* ioResult                           */
        beq.s   9f
        dbra    %d6,8b
        move.w  16(%a0),%d0             /* stage = 0xD000xxxx: disk error     */
        andi.l  #0xFFFF,%d0
        ori.l   #0xD0000000,%d0
        bsr.s   setstage
        bra     panicx
9:      rts

setstage:
        lea     stage(%pc),%a0
        move.l  %d0,(%a0)
        rts

/* crash screen: clear the screen, print "stage kbase", then the stack */
vec:    move.w  #2,-(%sp)
        bra.s   panic
        move.w  #3,-(%sp)
        bra.s   panic
        move.w  #4,-(%sp)
        bra.s   panic
        move.w  #5,-(%sp)
        bra.s   panic
        move.w  #6,-(%sp)
        bra.s   panic
        move.w  #7,-(%sp)
        bra.s   panic
        move.w  #8,-(%sp)
        bra.s   panic
        move.w  #11,-(%sp)
        bra.s   panic
panicx: clr.w   -(%sp)
panic:  ori.w   #0x0700,%sr
        movem.l %d0-%d7/%a0-%a6,-(%sp)  /* 15 registers, then vector + frame  */
        movea.l %sp,%a5
        movea.l 0x824,%a1
        move.w  #(64*342/4)-1,%d0
1:      clr.l   (%a1)+
        dbra    %d0,1b
        moveq   #16,%d6                 /* line y                             */
        bsr.s   nl
        move.l  stage(%pc),%d0
        bsr.s   p8
        move.l  kbase(%pc),%d0
        bsr.s   p8
        move.l  obufp(%pc),%d0          /* original BufPtr                    */
        bsr.s   p8
        move.l  0x2A6,%d0               /* SysZone                            */
        bsr.s   p8
        movea.l 0x2A6,%a0               /* end of the system heap (bkLim)     */
        move.l  (%a0),%d0
        bsr.s   p8
        move.l  0x134,%d0               /* SonyVars                           */
        bsr.s   p8
        moveq   #1,%d5                  /* 2 lines: d0-d6, then d7 a0-a5      */
2:      bsr.s   nl
        moveq   #6,%d4
3:      move.l  (%a5)+,%d0
        bsr.s   p8
        dbra    %d4,3b
        dbra    %d5,2b
        bsr.s   nl                      /* a6, vector, then 8 frame words     */
        move.l  (%a5)+,%d0
        bsr.s   p8
        moveq   #8,%d5
4:      move.w  (%a5)+,%d0
        swap    %d0
        moveq   #4,%d1
        bsr.s   phex
        addq.l  #1,%a1
        dbra    %d5,4b
5:      bra.s   5b
nl:     addi.w  #12,%d6                 /* next text line at y = d6           */
        movea.l 0x824,%a1
        move.w  %d6,%d0
        lsl.w   #6,%d0
        adda.w  %d0,%a1
        addq.l  #2,%a1
        rts
p8:     moveq   #8,%d1
        bsr.s   phex
        addq.l  #1,%a1
        rts
phex:   subq.w  #1,%d1                  /* d0: value (high digits first)      */
4:      rol.l   #4,%d0
        move.w  %d0,%d2
        andi.w  #15,%d2
        lsl.w   #3,%d2
        lea     hexg(%pc),%a0
        adda.w  %d2,%a0
        movea.l %a1,%a4
        moveq   #7,%d3
5:      move.b  (%a0)+,(%a4)
        lea     64(%a4),%a4
        dbra    %d3,5b
        addq.l  #1,%a1
        dbra    %d1,4b
        rts

        .even
koff:   .ascii  "KOFF"                  /* disk offset of the kernel blob     */
klen:   .ascii  "KLEN"                  /* image bytes                        */
krel:   .ascii  "KREL"                  /* number of relocations              */
kmem:   .ascii  "KMEM"                  /* memory needed (image+bss, rounded) */
aoff:   .ascii  "AOFF"                  /* disk offset of the app section     */
alen:   .ascii  "ALEN"                  /* its length (multiple of 512)       */
doff:   .ascii  "DOFF"                  /* disk offset of the files' data area */
dlen:   .ascii  "DLEN"                  /* its length (multiple of 512)       */
pb:     .space  50                      /* IOParam block                      */
hexg:
#include "hexfont.inc"
        .org    1008                    /* fixed: the kernel finds these at   */
stage:  .long   1                       /* base-16 (stage), base-12 (kbase)   */
kbase:  .long   0
obufp:  .long   0
        .long   0
