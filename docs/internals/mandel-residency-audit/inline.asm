; disassembly for GAME-MAIN
; Size: 1940 bytes. Origin: #x80053C0210                      ; GAME-MAIN
; 210:       7D0300F9         STR CFP, [CSP]
; 214:       AA0F40F9         LDR R0, [CFP, #24]
; 218:       CB0180D2         MOVZ R1, #14
; 21C:       297E80D2         MOVZ TMP, #1009
; 220:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-+
; 224:       B80B00F9         STR NFP, [CFP, #16]
; 228:       FD031BAA         MOV CFP, CSP
; 22C:       C0033FD6         BLR LR
; 230:       B80B40F9         LDR NFP, [CFP, #16]
; 234:       7D0300F9         STR CFP, [CSP]
; 238:       CB0080D2         MOVZ R1, #6
; 23C:       B6F7FF58         LDR LEXENV, #x80053C0130        ; #<SB-KERNEL:FDEFN SB-KERNEL:ASH-RIGHT>
; 240:       B80B00F9         STR NFP, [CFP, #16]
; 244:       DE9240F8         LDR LR, [LEXENV, #9]
; 248:       FD031BAA         MOV CFP, CSP
; 24C:       C0033FD6         BLR LR
; 250:       B80B40F9         LDR NFP, [CFP, #16]
; 254:       AA1300F9         STR R0, [CFP, #32]
; 258:       4C3980D2         MOVZ R2, #458
; 25C:       CB0780D2         MOVZ R1, #62
; 260:       0A0480D2         MOVZ R0, #32
; 264:       BEFAFF58         LDR LR, #x80053C01B8            ; SB-VM::ALLOCATE-VECTOR-ON-HEAP
; 268:       C0033FD6         BLR LR
; 26C:       EB030AAA         MOV R1, R0
; 270:       BB1700F9         STR CSP, [CFP, #40]
; 274:       693F0091         ADD TMP, CSP, #15
; 278:       29ED7C92         AND TMP, TMP, #18446744073709551600
; 27C:       3B410391         ADD CSP, TMP, #208
; 280:       2A0D0091         ADD R0, TMP, #3
; 284:       3E878CD2         MOVZ LR, #25657
; 288:       3E0100F9         STR LR, [TMP]
; 28C:       6CF7FF58         LDR R2, #x80053C0178            ; #<SB-KERNEL:LAYOUT (ID=140) for SB-IMPL::STRING-OUTPUT-STREAM {8003031453}>
; 290:       4C5100F8         STR R2, [R0, #5]
; 294:       AA2300F9         STR R0, [CFP, #64]
; 298:       7D0300F9         STR CFP, [CSP]
; 29C:       AA2340F9         LDR R0, [CFP, #64]
; 2A0:       4CE30091         ADD R2, NULL, #56               ; T
; 2A4:       B6F4FF58         LDR LEXENV, #x80053C0138        ; #<SB-KERNEL:FDEFN SB-IMPL::%INIT-STRING-OUTPUT-STREAM>
; 2A8:       B80B00F9         STR NFP, [CFP, #16]
; 2AC:       DE9240F8         LDR LR, [LEXENV, #9]
; 2B0:       FD031BAA         MOV CFP, CSP
; 2B4:       C0033FD6         BLR LR
; 2B8:       B80B40F9         LDR NFP, [CFP, #16]
; 2BC:       AA1F00F9         STR R0, [CFP, #56]
; 2C0:       AA1F40F9         LDR R0, [CFP, #56]
; 2C4:       AA1B00F9         STR R0, [CFP, #48]
; 2C8:       AA1F40F9         LDR R0, [CFP, #56]
; 2CC:       56D146F8         LDR LEXENV, [R0, #109]
; 2D0:       7D0300F9         STR CFP, [CSP]
; 2D4:       AA1B40F9         LDR R0, [CFP, #48]
; 2D8:       4BF5FF58         LDR R1, #x80053C0180            ; "P4
                                                              ; "
; 2DC:       0C0080D2         MOVZ R2, #0
; 2E0:       CD0080D2         MOVZ R3, #6
; 2E4:       170180D2         MOVZ NARGS, #8
; 2E8:       B80B00F9         STR NFP, [CFP, #16]
; 2EC:       DED25FF8         LDR LR, [LEXENV, #-3]
; 2F0:       FD031BAA         MOV CFP, CSP
; 2F4:       C0033FD6         BLR LR
; 2F8:       B80B40F9         LDR NFP, [CFP, #16]
; 2FC:       7D0300F9         STR CFP, [CSP]
; 300:       AA0F40F9         LDR R0, [CFP, #24]
; 304:       8B0280D2         MOVZ R1, #20
; 308:       AC1B40F9         LDR R2, [CFP, #48]
; 30C:       B6F1FF58         LDR LEXENV, #x80053C0140        ; #<SB-KERNEL:FDEFN SB-IMPL::%OUTPUT-INTEGER-IN-BASE>
; 310:       D70080D2         MOVZ NARGS, #6
; 314:       B80B00F9         STR NFP, [CFP, #16]
; 318:       DE9240F8         LDR LR, [LEXENV, #9]
; 31C:       FD031BAA         MOV CFP, CSP
; 320:       C0033FD6         BLR LR
; 324:       B80B40F9         LDR NFP, [CFP, #16]
; 328:       AA1F40F9         LDR R0, [CFP, #56]
; 32C:       56D145F8         LDR LEXENV, [R0, #93]
; 330:       7D0300F9         STR CFP, [CSP]
; 334:       AA1B40F9         LDR R0, [CFP, #48]
; 338:       2B0A84D2         MOVZ R1, #8273
; 33C:       970080D2         MOVZ NARGS, #4
; 340:       B80B00F9         STR NFP, [CFP, #16]
; 344:       DED25FF8         LDR LR, [LEXENV, #-3]
; 348:       FD031BAA         MOV CFP, CSP
; 34C:       C0033FD6         BLR LR
; 350:       B80B40F9         LDR NFP, [CFP, #16]
; 354:       7D0300F9         STR CFP, [CSP]
; 358:       AA0F40F9         LDR R0, [CFP, #24]
; 35C:       8B0280D2         MOVZ R1, #20
; 360:       AC1B40F9         LDR R2, [CFP, #48]
; 364:       F6EEFF58         LDR LEXENV, #x80053C0140        ; #<SB-KERNEL:FDEFN SB-IMPL::%OUTPUT-INTEGER-IN-BASE>
; 368:       D70080D2         MOVZ NARGS, #6
; 36C:       B80B00F9         STR NFP, [CFP, #16]
; 370:       DE9240F8         LDR LR, [LEXENV, #9]
; 374:       FD031BAA         MOV CFP, CSP
; 378:       C0033FD6         BLR LR
; 37C:       B80B40F9         LDR NFP, [CFP, #16]
; 380:       AA1F40F9         LDR R0, [CFP, #56]
; 384:       56D145F8         LDR LEXENV, [R0, #93]
; 388:       7D0300F9         STR CFP, [CSP]
; 38C:       AA1B40F9         LDR R0, [CFP, #48]
; 390:       2B4A81D2         MOVZ R1, #2641
; 394:       970080D2         MOVZ NARGS, #4
; 398:       B80B00F9         STR NFP, [CFP, #16]
; 39C:       DED25FF8         LDR LR, [LEXENV, #-3]
; 3A0:       FD031BAA         MOV CFP, CSP
; 3A4:       C0033FD6         BLR LR
; 3A8:       B80B40F9         LDR NFP, [CFP, #16]
; 3AC:       7D0300F9         STR CFP, [CSP]
; 3B0:       AA2340F9         LDR R0, [CFP, #64]
; 3B4:       B6ECFF58         LDR LEXENV, #x80053C0148        ; #<SB-KERNEL:FDEFN GET-OUTPUT-STREAM-STRING>
; 3B8:       570080D2         MOVZ NARGS, #2
; 3BC:       B80B00F9         STR NFP, [CFP, #16]
; 3C0:       DE9240F8         LDR LR, [LEXENV, #9]
; 3C4:       FD031BAA         MOV CFP, CSP
; 3C8:       C0033FD6         BLR LR
; 3CC:       B80B40F9         LDR NFP, [CFP, #16]
; 3D0:       BB1740F9         LDR CSP, [CFP, #40]
; 3D4:       EF030AAA         MOV R5, R0
; 3D8:       AF1F00F9         STR R5, [CFP, #56]
; 3DC:       41915FF8         LDR NL1, [R0, #-7]
; 3E0:       A11B00F9         STR NL1, [CFP, #48]
; 3E4:       A11700F9         STR NL1, [CFP, #40]
; 3E8:       7D0300F9         STR CFP, [CSP]
; 3EC:       AAAF41A9         LDP R0, R1, [CFP, #24]
; 3F0:       298680D2         MOVZ TMP, #1073
; 3F4:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-*
; 3F8:       B80B00F9         STR NFP, [CFP, #16]
; 3FC:       FD031BAA         MOV CFP, CSP
; 400:       C0033FD6         BLR LR
; 404:       B80B40F9         LDR NFP, [CFP, #16]
; 408:       A13F43A9         LDP NL1, R5, [CFP, #48]
; 40C:       AA2B0037         TBNZ WR0, #0, L32
; 410:       400101AB         ADDS NL0, R0, NL1
; 414:       662B0054         BVS L32
; 418:       1F4852F2         TST NL0, #18446673704965373953
; 41C:       E12A0054         BNE L31
; 420:       AF1F00F9         STR R5, [CFP, #56]
; 424:       01380091         ADD NL1, NL0, #14
; 428:       29FC4393         ASR TMP, NL1, #3
; 42C:       2AF97F92         AND R0, TMP, #18446744073709551614
; 430:       4C2780D2         MOVZ R2, #314
; 434:       EB0300AA         MOV R1, NL0
; 438:       1EECFF58         LDR LR, #x80053C01B8            ; SB-VM::ALLOCATE-VECTOR-ON-HEAP
; 43C:       C0033FD6         BLR LR
; 440:       AA1300F9         STR R0, [CFP, #32]
; 444:       030080D2         MOVZ NL3, #0
; 448:       A32300F9         STR NL3, [CFP, #64]
; 44C:       E0031BAA         MOV NL0, CSP
; 450:       7D8703F8         STR CFP, [CSP], #56
; 454:       4A0080D2         MOVZ R0, #2
; 458:       8BE9FF58         LDR R1, #x80053C0188            ; :OUTPUT
; 45C:       4CE30091         ADD R2, NULL, #56               ; T
; 460:       8DE9FF58         LDR R3, #x80053C0190            ; :ELEMENT-TYPE
; 464:       AEE9FF58         LDR R4, #x80053C0198            ; '(UNSIGNED-BYTE 8)
; 468:       0E1000F9         STR R4, [NL0, #32]
; 46C:       AEE9FF58         LDR R4, #x80053C01A0            ; :BUFFERING
; 470:       0E1400F9         STR R4, [NL0, #40]
; 474:       AEE9FF58         LDR R4, #x80053C01A8            ; :FULL
; 478:       0E1800F9         STR R4, [NL0, #48]
; 47C:       B6E6FF58         LDR LEXENV, #x80053C0150        ; #<SB-KERNEL:FDEFN SB-SYS:MAKE-FD-STREAM>
; 480:       D70180D2         MOVZ NARGS, #14
; 484:       B80B00F9         STR NFP, [CFP, #16]
; 488:       DE9240F8         LDR LR, [LEXENV, #9]
; 48C:       FD0300AA         MOV CFP, NL0
; 490:       C0033FD6         BLR LR
; 494:       3B039B9A         CSEL CSP, OCFP, CSP, EQ
; 498:       B80B40F9         LDR NFP, [CFP, #16]
; 49C:       AF8F43A9         LDP R5, NL3, [CFP, #56]
; 4A0:       EC030AAA         MOV R2, R0
; 4A4:       EB030CAA         MOV R1, R2
; 4A8:       810D4092         AND NL1, R2, #15
; 4AC:       3F0C00F1         CMP NL1, #3
; 4B0:       00260054         BEQ L30
; 4B4:       810D4092         AND NL1, R2, #15
; 4B8:       3F2C00F1         CMP NL1, #11
; 4BC:       C1230054         BNE L28
; 4C0:       81515F38         LDRB WNL1, [R2, #-11]
; 4C4:       3FF400F1         CMP NL1, #61
; 4C8:       61230054         BNE L28
; 4CC:       8AD140F8         LDR R0, [R2, #13]
; 4D0: L0:   405141F8         LDR NL0, [R0, #21]
; 4D4:       202300B4         CBZ NL0, L29
; 4D8: L1:   40D140F8         LDR NL0, [R0, #13]
; 4DC:       00F87FD3         LSL NL0, NL0, #1
; 4E0:       A0224036         TBZ WNL0, #8, L28
; 4E4:       AC1B00F9         STR R2, [CFP, #48]
; 4E8:       000080D2         MOVZ NL0, #0
; 4EC:       15000014         B L4
; 4F0: L2:   E1115F38         LDRB WNL1, [R5, #-15]
; 4F4:       3F9403F1         CMP NL1, #229
; 4F8:       81210054         BNE L27
; 4FC:       E905008B         ADD TMP, R5, NL0, LSL #1
; 500:       211140B8         LDR WNL1, [TMP, #1]
; 504: L3:   21F87FD3         LSL NL1, NL1, #1
; 508:       3FDC77F2         TST NL1, #18446744073709551105
; 50C:       C1200054         BNE L26
; 510:       AA1340F9         LDR R0, [CFP, #32]
; 514:       42915FF8         LDR NL2, [R0, #-7]
; 518:       AA1340F9         LDR R0, [CFP, #32]
; 51C:       5F0003EB         CMP NL2, NL3
; 520:       49230054         BLS L33
; 524:       21FC4193         ASR NL1, NL1, #1
; 528:       AA1340F9         LDR R0, [CFP, #32]
; 52C:       4905838B         ADD TMP, R0, NL3, ASR #1
; 530:       21050039         STRB WNL1, [TMP, #1]
; 534:       61080091         ADD NL1, NL3, #2
; 538:       E30301AA         MOV NL3, NL1
; 53C:       00080091         ADD NL0, NL0, #2
; 540: L4:   A11740F9         LDR NL1, [CFP, #40]
; 544:       1F0001EB         CMP NL0, NL1
; 548:       4BFDFF54         BLT L2
; 54C:       BF1700F9         STR ZR, [CFP, #40]
; 550:       7B000014         B L17
; 554: L5:   AA1740F9         LDR R0, [CFP, #40]
; 558:       EA1C0037         TBNZ WR0, #0, L25
; 55C:       A01740F9         LDR NL0, [CFP, #40]
; 560:       00FC4193         ASR NL0, NL0, #1
; 564:       0000639E         UCVTF D0, NL0
; 568: L6:   0128601E         FADD D1, D0, D0
; 56C:       AA0F40F9         LDR R0, [CFP, #24]
; 570:       6A1A0037         TBNZ WR0, #0, L24
; 574:       AA0F40F9         LDR R0, [CFP, #24]
; 578:       40FD4193         ASR NL0, R0, #1
; 57C:       0000639E         UCVTF D0, NL0
; 580: L7:   2018601E         FDIV D0, D1, D0
; 584:       01106E1E         FMOV D1, #1.0d0
; 588:       0038611E         FSUB D0, D0, D1
; 58C:       000300FD         STR D0, [NFP]
; 590:       010080D2         MOVZ NL1, #0
; 594:       020080D2         MOVZ NL2, #0
; 598:       0C0080D2         MOVZ R2, #0
; 59C:       4B000014         B L15
; 5A0: L8:   EC160037         TBNZ WR2, #0, L23
; 5A4:       E0030CAA         MOV NL0, R2
; 5A8:       00FC4193         ASR NL0, NL0, #1
; 5AC:       0000639E         UCVTF D0, NL0
; 5B0: L9:   0128601E         FADD D1, D0, D0
; 5B4:       AA0F40F9         LDR R0, [CFP, #24]
; 5B8:       EA130037         TBNZ WR0, #0, L22
; 5BC:       AA0F40F9         LDR R0, [CFP, #24]
; 5C0:       40FD4193         ASR NL0, R0, #1
; 5C4:       0000639E         UCVTF D0, NL0
; 5C8: L10:  2018601E         FDIV D0, D1, D0
; 5CC:       01106F1E         FMOV D1, #1.5d0
; 5D0:       0438611E         FSUB D4, D0, D1
; 5D4:       E00301AA         MOV NL0, NL1
; 5D8:       01F87FD3         LSL NL1, NL0, #1
; 5DC:       E003679E         FMOV D0, ZR
; 5E0:       E103679E         FMOV D1, ZR
; 5E4:       000080D2         MOVZ NL0, #0
; 5E8:       10000014         B L12
; 5EC: L11:  2208611E         FMUL D2, D1, D1
; 5F0:       0308601E         FMUL D3, D0, D0
; 5F4:       2008601E         FMUL D0, D1, D0
; 5F8:       0028601E         FADD D0, D0, D0
; 5FC:       010340FD         LDR D1, [NFP]
; 600:       0028611E         FADD D0, D0, D1
; 604:       4138631E         FSUB D1, D2, D3
; 608:       2128641E         FADD D1, D1, D4
; 60C:       2208611E         FMUL D2, D1, D1
; 610:       0308601E         FMUL D3, D0, D0
; 614:       4228631E         FADD D2, D2, D3
; 618:       0310621E         FMOV D3, #4.0d0
; 61C:       5020631E         FCMPE D2, D3
; 620:       8C000054         BGT L13
; 624:       00080091         ADD NL0, NL0, #2
; 628: L12:  1F9001F1         CMP NL0, #100
; 62C:       01FEFF54         BNE L11
; 630: L13:  1F9001F1         CMP NL0, #100
; 634:       400080D2         MOVZ NL0, #2
; 638:       00009F9A         CSEL NL0, NL0, ZR, EQ
; 63C:       000401AA         ORR NL0, NL0, NL1, LSL #1
; 640:       1FDC77F2         TST NL0, #18446744073709551105
; 644:       610F0054         BNE L21
; 648:       01FC4193         ASR NL1, NL0, #1
; 64C:       400800B1         ADDS NL0, NL2, #2
; 650:       061A0054         BVS L34
; 654:       E20300AA         MOV NL2, NL0
; 658:       5F4000F1         CMP NL2, #16
; 65C:       A1010054         BNE L14
; 660:       AA1340F9         LDR R0, [CFP, #32]
; 664:       40915FF8         LDR NL0, [R0, #-7]
; 668:       AA1340F9         LDR R0, [CFP, #32]
; 66C:       1F0003EB         CMP NL0, NL3
; 670:       29190054         BLS L35
; 674:       AA1340F9         LDR R0, [CFP, #32]
; 678:       4905838B         ADD TMP, R0, NL3, ASR #1
; 67C:       21050039         STRB WNL1, [TMP, #1]
; 680:       60080091         ADD NL0, NL3, #2
; 684:       E30300AA         MOV NL3, NL0
; 688:       010080D2         MOVZ NL1, #0
; 68C:       020080D2         MOVZ NL2, #0
; 690: L14:  A30B04A9         STP NL3, NL2, [CFP, #64]
; 694:       010700F9         STR NL1, [NFP, #8]
; 698:       EA030CAA         MOV R0, R2
; 69C:       7D0300F9         STR CFP, [CSP]
; 6A0:       4B0080D2         MOVZ R1, #2
; 6A4:       297E80D2         MOVZ TMP, #1009
; 6A8:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-+
; 6AC:       B80B00F9         STR NFP, [CFP, #16]
; 6B0:       FD031BAA         MOV CFP, CSP
; 6B4:       C0033FD6         BLR LR
; 6B8:       B80B40F9         LDR NFP, [CFP, #16]
; 6BC:       010740F9         LDR NL1, [NFP, #8]
; 6C0:       A30B44A9         LDP NL3, NL2, [CFP, #64]
; 6C4:       EC030AAA         MOV R2, R0
; 6C8: L15:  AC1F00F9         STR R2, [CFP, #56]
; 6CC:       010700F9         STR NL1, [NFP, #8]
; 6D0:       A30B04A9         STP NL3, NL2, [CFP, #64]
; 6D4:       EA030CAA         MOV R0, R2
; 6D8:       7D0300F9         STR CFP, [CSP]
; 6DC:       AB0F40F9         LDR R1, [CFP, #24]
; 6E0:       298E80D2         MOVZ TMP, #1137
; 6E4:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-<
; 6E8:       B80B00F9         STR NFP, [CFP, #16]
; 6EC:       FD031BAA         MOV CFP, CSP
; 6F0:       C0033FD6         BLR LR
; 6F4:       B80B40F9         LDR NFP, [CFP, #16]
; 6F8:       A30B44A9         LDP NL3, NL2, [CFP, #64]
; 6FC:       010740F9         LDR NL1, [NFP, #8]
; 700:       AC1F40F9         LDR R2, [CFP, #56]
; 704:       EAF41F37         TBNZ WR0, #3, L8
; 708:       420600B5         CBNZ NL2, L18
; 70C: L16:  A32300F9         STR NL3, [CFP, #64]
; 710:       AA1740F9         LDR R0, [CFP, #40]
; 714:       7D0300F9         STR CFP, [CSP]
; 718:       4B0080D2         MOVZ R1, #2
; 71C:       297E80D2         MOVZ TMP, #1009
; 720:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-+
; 724:       B80B00F9         STR NFP, [CFP, #16]
; 728:       FD031BAA         MOV CFP, CSP
; 72C:       C0033FD6         BLR LR
; 730:       B80B40F9         LDR NFP, [CFP, #16]
; 734:       A32340F9         LDR NL3, [CFP, #64]
; 738:       AA1700F9         STR R0, [CFP, #40]
; 73C: L17:  A32300F9         STR NL3, [CFP, #64]
; 740:       AA1740F9         LDR R0, [CFP, #40]
; 744:       7D0300F9         STR CFP, [CSP]
; 748:       AB0F40F9         LDR R1, [CFP, #24]
; 74C:       298E80D2         MOVZ TMP, #1137
; 750:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-<
; 754:       B80B00F9         STR NFP, [CFP, #16]
; 758:       FD031BAA         MOV CFP, CSP
; 75C:       C0033FD6         BLR LR
; 760:       B80B40F9         LDR NFP, [CFP, #16]
; 764:       A32340F9         LDR NL3, [CFP, #64]
; 768:       6AEF1F37         TBNZ WR0, #3, L5
; 76C:       7D0300F9         STR CFP, [CSP]
; 770:       AA1340F9         LDR R0, [CFP, #32]
; 774:       AB1B40F9         LDR R1, [CFP, #48]
; 778:       16CFFF58         LDR LEXENV, #x80053C0158        ; #<SB-KERNEL:FDEFN WRITE-SEQUENCE>
; 77C:       970080D2         MOVZ NARGS, #4
; 780:       B80B00F9         STR NFP, [CFP, #16]
; 784:       DE9240F8         LDR LR, [LEXENV, #9]
; 788:       FD031BAA         MOV CFP, CSP
; 78C:       C0033FD6         BLR LR
; 790:       B80B40F9         LDR NFP, [CFP, #16]
; 794:       7D0300F9         STR CFP, [CSP]
; 798:       AA1B40F9         LDR R0, [CFP, #48]
; 79C:       36CEFF58         LDR LEXENV, #x80053C0160        ; #<SB-KERNEL:FDEFN FINISH-OUTPUT>
; 7A0:       570080D2         MOVZ NARGS, #2
; 7A4:       B80B00F9         STR NFP, [CFP, #16]
; 7A8:       DE9240F8         LDR LR, [LEXENV, #9]
; 7AC:       FD031BAA         MOV CFP, CSP
; 7B0:       C0033FD6         BLR LR
; 7B4:       B80B40F9         LDR NFP, [CFP, #16]
; 7B8:       EA031AAA         MOV R0, NULL
; 7BC:       1F830091         ADD NSP, NFP, #32
; 7C0:       FB031DAA         MOV CSP, CFP
; 7C4:       5F0300F1         CMP NULL, #0
; 7C8:       BD7B40A9         LDP CFP, LR, [CFP]
; 7CC:       C0035FD6         RET
; 7D0: L18:  000280D2         MOVZ NL0, #16
; 7D4:       000002CB         SUB NL0, NL0, NL2
; 7D8:       00FC4193         ASR NL0, NL0, #1
; 7DC:       1F0000F1         CMP NL0, #0
; 7E0:       09A480DA         CSNEG TMP, NL0, NL0, GE
; 7E4:       3F0101F1         CMP TMP, #64
; 7E8:       2220C99A         LSL NL2, NL1, TMP
; 7EC:       6000F8B6         TBZ NL0, #63, L19
; 7F0:       2224C99A         LSR NL2, NL1, TMP
; 7F4:       42309F9A         CSEL NL2, NL2, ZR, LO
; 7F8: L19:  5FDC78F2         TST NL2, #18446744073709551360
; 7FC:       81010054         BNE L20
; 800:       AA1340F9         LDR R0, [CFP, #32]
; 804:       41915FF8         LDR NL1, [R0, #-7]
; 808:       AA1340F9         LDR R0, [CFP, #32]
; 80C:       3F0003EB         CMP NL1, NL3
; 810:       690C0054         BLS L36
; 814:       AA1340F9         LDR R0, [CFP, #32]
; 818:       4905838B         ADD TMP, R0, NL3, ASR #1
; 81C:       22050039         STRB WNL2, [TMP, #1]
; 820:       60080091         ADD NL0, NL3, #2
; 824:       E30300AA         MOV NL3, NL0
; 828:       B9FFFF17         B L16
; 82C: L20:  E04D28D4         BRK #17007                      ; OBJECT-NOT-UNSIGNED-BYTE-8-ERROR
                                                              ; NL2
; 830: L21:  E00D20D4         BRK #111                        ; OBJECT-NOT-UNSIGNED-BYTE-8-ERROR
                                                              ; NL0
; 834: L22:  AC8F03A9         STP R2, NL3, [CFP, #56]
; 838:       A22700F9         STR NL2, [CFP, #72]
; 83C:       010B00FD         STR D1, [NFP, #16]
; 840:       010700F9         STR NL1, [NFP, #8]
; 844:       7D0300F9         STR CFP, [CSP]
; 848:       AA0F40F9         LDR R0, [CFP, #24]
; 84C:       F6C8FF58         LDR LEXENV, #x80053C0168        ; #<SB-KERNEL:FDEFN SB-KERNEL:%DOUBLE-FLOAT>
; 850:       B80B00F9         STR NFP, [CFP, #16]
; 854:       DE9240F8         LDR LR, [LEXENV, #9]
; 858:       FD031BAA         MOV CFP, CSP
; 85C:       C0033FD6         BLR LR
; 860:       B80B40F9         LDR NFP, [CFP, #16]
; 864:       B80B40F9         LDR NFP, [CFP, #16]
; 868:       010740F9         LDR NL1, [NFP, #8]
; 86C:       010B40FD         LDR D1, [NFP, #16]
; 870:       A22740F9         LDR NL2, [CFP, #72]
; 874:       AC8F43A9         LDP R2, NL3, [CFP, #56]
; 878:       54FFFF17         B L10
; 87C: L23:  AC8F03A9         STP R2, NL3, [CFP, #56]
; 880:       A22700F9         STR NL2, [CFP, #72]
; 884:       010700F9         STR NL1, [NFP, #8]
; 888:       7D0300F9         STR CFP, [CSP]
; 88C:       EA030CAA         MOV R0, R2
; 890:       D6C6FF58         LDR LEXENV, #x80053C0168        ; #<SB-KERNEL:FDEFN SB-KERNEL:%DOUBLE-FLOAT>
; 894:       B80B00F9         STR NFP, [CFP, #16]
; 898:       DE9240F8         LDR LR, [LEXENV, #9]
; 89C:       FD031BAA         MOV CFP, CSP
; 8A0:       C0033FD6         BLR LR
; 8A4:       B80B40F9         LDR NFP, [CFP, #16]
; 8A8:       B80B40F9         LDR NFP, [CFP, #16]
; 8AC:       010740F9         LDR NL1, [NFP, #8]
; 8B0:       A30B44A9         LDP NL3, NL2, [CFP, #64]
; 8B4:       AC1F40F9         LDR R2, [CFP, #56]
; 8B8:       3EFFFF17         B L9
; 8BC: L24:  A32300F9         STR NL3, [CFP, #64]
; 8C0:       010300FD         STR D1, [NFP]
; 8C4:       7D0300F9         STR CFP, [CSP]
; 8C8:       AA0F40F9         LDR R0, [CFP, #24]
; 8CC:       F6C4FF58         LDR LEXENV, #x80053C0168        ; #<SB-KERNEL:FDEFN SB-KERNEL:%DOUBLE-FLOAT>
; 8D0:       B80B00F9         STR NFP, [CFP, #16]
; 8D4:       DE9240F8         LDR LR, [LEXENV, #9]
; 8D8:       FD031BAA         MOV CFP, CSP
; 8DC:       C0033FD6         BLR LR
; 8E0:       B80B40F9         LDR NFP, [CFP, #16]
; 8E4:       B80B40F9         LDR NFP, [CFP, #16]
; 8E8:       010340FD         LDR D1, [NFP]
; 8EC:       A32340F9         LDR NL3, [CFP, #64]
; 8F0:       24FFFF17         B L7
; 8F4: L25:  A32300F9         STR NL3, [CFP, #64]
; 8F8:       7D0300F9         STR CFP, [CSP]
; 8FC:       AA1740F9         LDR R0, [CFP, #40]
; 900:       56C3FF58         LDR LEXENV, #x80053C0168        ; #<SB-KERNEL:FDEFN SB-KERNEL:%DOUBLE-FLOAT>
; 904:       B80B00F9         STR NFP, [CFP, #16]
; 908:       DE9240F8         LDR LR, [LEXENV, #9]
; 90C:       FD031BAA         MOV CFP, CSP
; 910:       C0033FD6         BLR LR
; 914:       B80B40F9         LDR NFP, [CFP, #16]
; 918:       B80B40F9         LDR NFP, [CFP, #16]
; 91C:       A32340F9         LDR NL3, [CFP, #64]
; 920:       12FFFF17         B L6
; 924: L26:  E02D20D4         BRK #367                        ; OBJECT-NOT-UNSIGNED-BYTE-8-ERROR
                                                              ; NL1
; 928: L27:  E905808B         ADD TMP, R5, NL0, ASR #1
; 92C:       21054039         LDRB WNL1, [TMP, #1]
; 930:       F5FEFF17         B L3
; 934: L28:  209221D4         BRK #3217                       ; OBJECT-NOT-STREAM-ERROR
                                                              ; R2
; 938: L29:  AF8F03A9         STP R5, NL3, [CFP, #56]
; 93C:       AC1B00F9         STR R2, [CFP, #48]
; 940:       7D0300F9         STR CFP, [CSP]
; 944:       EA030BAA         MOV R0, R1
; 948:       56C1FF58         LDR LEXENV, #x80053C0170        ; #<SB-KERNEL:FDEFN SB-KERNEL:UPDATE-OBJECT-LAYOUT>
; 94C:       570080D2         MOVZ NARGS, #2
; 950:       B80B00F9         STR NFP, [CFP, #16]
; 954:       DE9240F8         LDR LR, [LEXENV, #9]
; 958:       FD031BAA         MOV CFP, CSP
; 95C:       C0033FD6         BLR LR
; 960:       B80B40F9         LDR NFP, [CFP, #16]
; 964:       AC1B40F9         LDR R2, [CFP, #48]
; 968:       AF8F43A9         LDP R5, NL3, [CFP, #56]
; 96C:       DBFEFF17         B L1
; 970: L30:  8A5140F8         LDR R0, [R2, #5]
; 974:       D7FEFF17         B L0
; 978: L31:  801520D4         BRK #172                        ; OBJECT-NOT-INDEX-OR-LIST-ERROR
                                                              ; NL0
; 97C:       E00120D4         BRK #15                         ; Invalid argument count trap
; 980: L32:  E04521D4         BRK #2607                       ; ADD-OVERFLOW2-ERROR
                                                              ; R0
; 984:       04               BYTE #X04                       ; NL1
; 985:       .ALIGN           4
; 988: L33:  604421D4         BRK #2595                       ; INVALID-VECTOR-INDEX-ERROR
                                                              ; R0
; 98C:       0C               BYTE #X0C                       ; NL3
; 98D:       .ALIGN           4
; 990: L34:  A00520D4         BRK #45                         ; ADD-SUB-OVERFLOW-ERROR
                                                              ; NL0
; 994: L35:  604421D4         BRK #2595                       ; INVALID-VECTOR-INDEX-ERROR
                                                              ; R0
; 998:       0C               BYTE #X0C                       ; NL3
; 999:       .ALIGN           4
; 99C: L36:  604421D4         BRK #2595                       ; INVALID-VECTOR-INDEX-ERROR
                                                              ; R0
; 9A0:       0C               BYTE #X0C                       ; NL3
; 9A1:       .ALIGN           4
; disassembly for RECURRENCE-MAIN
; Size: 344 bytes. Origin: #x80053C0A18                       ; RECURRENCE-MAIN
; A18:       020080D2         MOVZ NL2, #0
; A1C:       040080D2         MOVZ NL4, #0
; A20:       33000014         B L6
; A24: L0:   E00304AA         MOV NL0, NL4
; A28:       0000639E         UCVTF D0, NL0
; A2C:       0028601E         FADD D0, D0, D0
; A30:       E0030AAA         MOV NL0, R0
; A34:       00FC4193         ASR NL0, NL0, #1
; A38:       0100639E         UCVTF D1, NL0
; A3C:       0018611E         FDIV D0, D0, D1
; A40:       01106E1E         FMOV D1, #1.0d0
; A44:       0538611E         FSUB D5, D0, D1
; A48:       010080D2         MOVZ NL1, #0
; A4C:       21000014         B L5
; A50: L1:   E00301AA         MOV NL0, NL1
; A54:       0000639E         UCVTF D0, NL0
; A58:       0028601E         FADD D0, D0, D0
; A5C:       E0030AAA         MOV NL0, R0
; A60:       00FC4193         ASR NL0, NL0, #1
; A64:       0100639E         UCVTF D1, NL0
; A68:       0018611E         FDIV D0, D0, D1
; A6C:       01106F1E         FMOV D1, #1.5d0
; A70:       0438611E         FSUB D4, D0, D1
; A74:       E003679E         FMOV D0, ZR
; A78:       E103679E         FMOV D1, ZR
; A7C:       000080D2         MOVZ NL0, #0
; A80:       0F000014         B L3
; A84: L2:   2208611E         FMUL D2, D1, D1
; A88:       0308601E         FMUL D3, D0, D0
; A8C:       2008601E         FMUL D0, D1, D0
; A90:       0028601E         FADD D0, D0, D0
; A94:       0028651E         FADD D0, D0, D5
; A98:       4138631E         FSUB D1, D2, D3
; A9C:       2128641E         FADD D1, D1, D4
; AA0:       2208611E         FMUL D2, D1, D1
; AA4:       0308601E         FMUL D3, D0, D0
; AA8:       4228631E         FADD D2, D2, D3
; AAC:       0310621E         FMOV D3, #4.0d0
; AB0:       5020631E         FCMPE D2, D3
; AB4:       8C000054         BGT L4
; AB8:       00080091         ADD NL0, NL0, #2
; ABC: L3:   1F9001F1         CMP NL0, #100
; AC0:       21FEFF54         BNE L2
; AC4: L4:   020002AB         ADDS NL2, NL0, NL2
; AC8:       26050054         BVS L8
; ACC:       21040091         ADD NL1, NL1, #1
; AD0: L5:   E0030AAA         MOV NL0, R0
; AD4:       23F87FD3         LSL NL3, NL1, #1
; AD8:       7F0000EB         CMP NL3, NL0
; ADC:       ABFBFF54         BLT L1
; AE0:       E00304AA         MOV NL0, NL4
; AE4:       00040091         ADD NL0, NL0, #1
; AE8:       E40300AA         MOV NL4, NL0
; AEC: L6:   80F87FD3         LSL NL0, NL4, #1
; AF0:       1F000AEB         CMP NL0, R0
; AF4:       8BF9FF54         BLT L0
; AF8:       AE1A42F9         LDR R4, [THREAD, #1072]         ; tls: *STANDARD-OUTPUT*
; AFC:       6E00F8B6         TBZ R4, #63, L7
; B00:       CAF6FF58         LDR R0, #x80053C09D8            ; '*STANDARD-OUTPUT*
; B04:       4E1140F8         LDR R4, [R0, #1]
; B08: L7:   AE0F00F9         STR R4, [CFP, #24]
; B0C:       7D0300F9         STR CFP, [CSP]
; B10:       EA0302AA         MOV R0, NL2
; B14:       8B0280D2         MOVZ R1, #20
; B18:       EC030EAA         MOV R2, R4
; B1C:       B6F5FF58         LDR LEXENV, #x80053C09D0        ; #<SB-KERNEL:FDEFN SB-IMPL::%OUTPUT-INTEGER-IN-BASE>
; B20:       D70080D2         MOVZ NARGS, #6
; B24:       DE9240F8         LDR LR, [LEXENV, #9]
; B28:       FD031BAA         MOV CFP, CSP
; B2C:       C0033FD6         BLR LR
; B30:       AE0F40F9         LDR R4, [CFP, #24]
; B34:       7D0300F9         STR CFP, [CSP]
; B38:       2A4A81D2         MOVZ R0, #2641
; B3C:       EB030EAA         MOV R1, R4
; B40:       29BE80D2         MOVZ TMP, #1521
; B44:       5E6B69F8         LDR LR, [NULL, TMP]             ; WRITE-CHAR
; B48:       970080D2         MOVZ NARGS, #4
; B4C:       FD031BAA         MOV CFP, CSP
; B50:       C0033FD6         BLR LR
; B54:       EA031AAA         MOV R0, NULL
; B58:       FB031DAA         MOV CSP, CFP
; B5C:       5F0300F1         CMP NULL, #0
; B60:       BD7B40A9         LDP CFP, LR, [CFP]
; B64:       C0035FD6         RET
; B68:       E00120D4         BRK #15                         ; Invalid argument count trap
; B6C: L8:   A04520D4         BRK #557                        ; ADD-SUB-OVERFLOW-ERROR
                                                              ; NL2
