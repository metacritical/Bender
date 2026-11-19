; disassembly for GAME-MAIN
; Size: 2076 bytes. Origin: #x80053C0230                      ; GAME-MAIN
; 230:       7D0300F9         STR CFP, [CSP]
; 234:       AA0F40F9         LDR R0, [CFP, #24]
; 238:       CB0180D2         MOVZ R1, #14
; 23C:       297E80D2         MOVZ TMP, #1009
; 240:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-+
; 244:       B80B00F9         STR NFP, [CFP, #16]
; 248:       FD031BAA         MOV CFP, CSP
; 24C:       C0033FD6         BLR LR
; 250:       B80B40F9         LDR NFP, [CFP, #16]
; 254:       7D0300F9         STR CFP, [CSP]
; 258:       CB0080D2         MOVZ R1, #6
; 25C:       B6F6FF58         LDR LEXENV, #x80053C0130        ; #<SB-KERNEL:FDEFN SB-KERNEL:ASH-RIGHT>
; 260:       B80B00F9         STR NFP, [CFP, #16]
; 264:       DE9240F8         LDR LR, [LEXENV, #9]
; 268:       FD031BAA         MOV CFP, CSP
; 26C:       C0033FD6         BLR LR
; 270:       B80B40F9         LDR NFP, [CFP, #16]
; 274:       AA1300F9         STR R0, [CFP, #32]
; 278:       4C3980D2         MOVZ R2, #458
; 27C:       CB0780D2         MOVZ R1, #62
; 280:       0A0480D2         MOVZ R0, #32
; 284:       3EFAFF58         LDR LR, #x80053C01C8            ; SB-VM::ALLOCATE-VECTOR-ON-HEAP
; 288:       C0033FD6         BLR LR
; 28C:       EB030AAA         MOV R1, R0
; 290:       BB1700F9         STR CSP, [CFP, #40]
; 294:       693F0091         ADD TMP, CSP, #15
; 298:       29ED7C92         AND TMP, TMP, #18446744073709551600
; 29C:       3B410391         ADD CSP, TMP, #208
; 2A0:       2A0D0091         ADD R0, TMP, #3
; 2A4:       3E878CD2         MOVZ LR, #25657
; 2A8:       3E0100F9         STR LR, [TMP]
; 2AC:       ACF6FF58         LDR R2, #x80053C0180            ; #<SB-KERNEL:LAYOUT (ID=140) for SB-IMPL::STRING-OUTPUT-STREAM {8003031453}>
; 2B0:       4C5100F8         STR R2, [R0, #5]
; 2B4:       AA2300F9         STR R0, [CFP, #64]
; 2B8:       7D0300F9         STR CFP, [CSP]
; 2BC:       AA2340F9         LDR R0, [CFP, #64]
; 2C0:       4CE30091         ADD R2, NULL, #56               ; T
; 2C4:       B6F3FF58         LDR LEXENV, #x80053C0138        ; #<SB-KERNEL:FDEFN SB-IMPL::%INIT-STRING-OUTPUT-STREAM>
; 2C8:       B80B00F9         STR NFP, [CFP, #16]
; 2CC:       DE9240F8         LDR LR, [LEXENV, #9]
; 2D0:       FD031BAA         MOV CFP, CSP
; 2D4:       C0033FD6         BLR LR
; 2D8:       B80B40F9         LDR NFP, [CFP, #16]
; 2DC:       AA1F00F9         STR R0, [CFP, #56]
; 2E0:       AA1F40F9         LDR R0, [CFP, #56]
; 2E4:       AA1B00F9         STR R0, [CFP, #48]
; 2E8:       AA1F40F9         LDR R0, [CFP, #56]
; 2EC:       56D146F8         LDR LEXENV, [R0, #109]
; 2F0:       7D0300F9         STR CFP, [CSP]
; 2F4:       AA1B40F9         LDR R0, [CFP, #48]
; 2F8:       8BF4FF58         LDR R1, #x80053C0188            ; "P4
                                                              ; "
; 2FC:       0C0080D2         MOVZ R2, #0
; 300:       CD0080D2         MOVZ R3, #6
; 304:       170180D2         MOVZ NARGS, #8
; 308:       B80B00F9         STR NFP, [CFP, #16]
; 30C:       DED25FF8         LDR LR, [LEXENV, #-3]
; 310:       FD031BAA         MOV CFP, CSP
; 314:       C0033FD6         BLR LR
; 318:       B80B40F9         LDR NFP, [CFP, #16]
; 31C:       7D0300F9         STR CFP, [CSP]
; 320:       AA0F40F9         LDR R0, [CFP, #24]
; 324:       8B0280D2         MOVZ R1, #20
; 328:       AC1B40F9         LDR R2, [CFP, #48]
; 32C:       B6F0FF58         LDR LEXENV, #x80053C0140        ; #<SB-KERNEL:FDEFN SB-IMPL::%OUTPUT-INTEGER-IN-BASE>
; 330:       D70080D2         MOVZ NARGS, #6
; 334:       B80B00F9         STR NFP, [CFP, #16]
; 338:       DE9240F8         LDR LR, [LEXENV, #9]
; 33C:       FD031BAA         MOV CFP, CSP
; 340:       C0033FD6         BLR LR
; 344:       B80B40F9         LDR NFP, [CFP, #16]
; 348:       AA1F40F9         LDR R0, [CFP, #56]
; 34C:       56D145F8         LDR LEXENV, [R0, #93]
; 350:       7D0300F9         STR CFP, [CSP]
; 354:       AA1B40F9         LDR R0, [CFP, #48]
; 358:       2B0A84D2         MOVZ R1, #8273
; 35C:       970080D2         MOVZ NARGS, #4
; 360:       B80B00F9         STR NFP, [CFP, #16]
; 364:       DED25FF8         LDR LR, [LEXENV, #-3]
; 368:       FD031BAA         MOV CFP, CSP
; 36C:       C0033FD6         BLR LR
; 370:       B80B40F9         LDR NFP, [CFP, #16]
; 374:       7D0300F9         STR CFP, [CSP]
; 378:       AA0F40F9         LDR R0, [CFP, #24]
; 37C:       8B0280D2         MOVZ R1, #20
; 380:       AC1B40F9         LDR R2, [CFP, #48]
; 384:       F6EDFF58         LDR LEXENV, #x80053C0140        ; #<SB-KERNEL:FDEFN SB-IMPL::%OUTPUT-INTEGER-IN-BASE>
; 388:       D70080D2         MOVZ NARGS, #6
; 38C:       B80B00F9         STR NFP, [CFP, #16]
; 390:       DE9240F8         LDR LR, [LEXENV, #9]
; 394:       FD031BAA         MOV CFP, CSP
; 398:       C0033FD6         BLR LR
; 39C:       B80B40F9         LDR NFP, [CFP, #16]
; 3A0:       AA1F40F9         LDR R0, [CFP, #56]
; 3A4:       56D145F8         LDR LEXENV, [R0, #93]
; 3A8:       7D0300F9         STR CFP, [CSP]
; 3AC:       AA1B40F9         LDR R0, [CFP, #48]
; 3B0:       2B4A81D2         MOVZ R1, #2641
; 3B4:       970080D2         MOVZ NARGS, #4
; 3B8:       B80B00F9         STR NFP, [CFP, #16]
; 3BC:       DED25FF8         LDR LR, [LEXENV, #-3]
; 3C0:       FD031BAA         MOV CFP, CSP
; 3C4:       C0033FD6         BLR LR
; 3C8:       B80B40F9         LDR NFP, [CFP, #16]
; 3CC:       7D0300F9         STR CFP, [CSP]
; 3D0:       AA2340F9         LDR R0, [CFP, #64]
; 3D4:       B6EBFF58         LDR LEXENV, #x80053C0148        ; #<SB-KERNEL:FDEFN GET-OUTPUT-STREAM-STRING>
; 3D8:       570080D2         MOVZ NARGS, #2
; 3DC:       B80B00F9         STR NFP, [CFP, #16]
; 3E0:       DE9240F8         LDR LR, [LEXENV, #9]
; 3E4:       FD031BAA         MOV CFP, CSP
; 3E8:       C0033FD6         BLR LR
; 3EC:       B80B40F9         LDR NFP, [CFP, #16]
; 3F0:       BB1740F9         LDR CSP, [CFP, #40]
; 3F4:       EF030AAA         MOV R5, R0
; 3F8:       AF2300F9         STR R5, [CFP, #64]
; 3FC:       41915FF8         LDR NL1, [R0, #-7]
; 400:       A11B00F9         STR NL1, [CFP, #48]
; 404:       A11700F9         STR NL1, [CFP, #40]
; 408:       7D0300F9         STR CFP, [CSP]
; 40C:       AAAF41A9         LDP R0, R1, [CFP, #24]
; 410:       298680D2         MOVZ TMP, #1073
; 414:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-*
; 418:       B80B00F9         STR NFP, [CFP, #16]
; 41C:       FD031BAA         MOV CFP, CSP
; 420:       C0033FD6         BLR LR
; 424:       B80B40F9         LDR NFP, [CFP, #16]
; 428:       AF2340F9         LDR R5, [CFP, #64]
; 42C:       A11B40F9         LDR NL1, [CFP, #48]
; 430:       CA2E0037         TBNZ WR0, #0, L33
; 434:       400101AB         ADDS NL0, R0, NL1
; 438:       862E0054         BVS L33
; 43C:       1F4852F2         TST NL0, #18446673704965373953
; 440:       012E0054         BNE L32
; 444:       AF2300F9         STR R5, [CFP, #64]
; 448:       01380091         ADD NL1, NL0, #14
; 44C:       29FC4393         ASR TMP, NL1, #3
; 450:       2AF97F92         AND R0, TMP, #18446744073709551614
; 454:       4C2780D2         MOVZ R2, #314
; 458:       EB0300AA         MOV R1, NL0
; 45C:       7EEBFF58         LDR LR, #x80053C01C8            ; SB-VM::ALLOCATE-VECTOR-ON-HEAP
; 460:       C0033FD6         BLR LR
; 464:       AA1300F9         STR R0, [CFP, #32]
; 468:       BF1B00F9         STR ZR, [CFP, #48]
; 46C:       E0031BAA         MOV NL0, CSP
; 470:       7D8703F8         STR CFP, [CSP], #56
; 474:       4A0080D2         MOVZ R0, #2
; 478:       CBE8FF58         LDR R1, #x80053C0190            ; :OUTPUT
; 47C:       4CE30091         ADD R2, NULL, #56               ; T
; 480:       CDE8FF58         LDR R3, #x80053C0198            ; :ELEMENT-TYPE
; 484:       EEE8FF58         LDR R4, #x80053C01A0            ; '(UNSIGNED-BYTE 8)
; 488:       0E1000F9         STR R4, [NL0, #32]
; 48C:       EEE8FF58         LDR R4, #x80053C01A8            ; :BUFFERING
; 490:       0E1400F9         STR R4, [NL0, #40]
; 494:       EEE8FF58         LDR R4, #x80053C01B0            ; :FULL
; 498:       0E1800F9         STR R4, [NL0, #48]
; 49C:       B6E5FF58         LDR LEXENV, #x80053C0150        ; #<SB-KERNEL:FDEFN SB-SYS:MAKE-FD-STREAM>
; 4A0:       D70180D2         MOVZ NARGS, #14
; 4A4:       B80B00F9         STR NFP, [CFP, #16]
; 4A8:       DE9240F8         LDR LR, [LEXENV, #9]
; 4AC:       FD0300AA         MOV CFP, NL0
; 4B0:       C0033FD6         BLR LR
; 4B4:       3B039B9A         CSEL CSP, OCFP, CSP, EQ
; 4B8:       B80B40F9         LDR NFP, [CFP, #16]
; 4BC:       AF2340F9         LDR R5, [CFP, #64]
; 4C0:       EC030AAA         MOV R2, R0
; 4C4:       EB030CAA         MOV R1, R2
; 4C8:       810D4092         AND NL1, R2, #15
; 4CC:       3F0C00F1         CMP NL1, #3
; 4D0:       40290054         BEQ L31
; 4D4:       810D4092         AND NL1, R2, #15
; 4D8:       3F2C00F1         CMP NL1, #11
; 4DC:       41270054         BNE L29
; 4E0:       81515F38         LDRB WNL1, [R2, #-11]
; 4E4:       3FF400F1         CMP NL1, #61
; 4E8:       E1260054         BNE L29
; 4EC:       8AD140F8         LDR R0, [R2, #13]
; 4F0: L0:   405141F8         LDR NL0, [R0, #21]
; 4F4:       A02600B4         CBZ NL0, L30
; 4F8: L1:   40D140F8         LDR NL0, [R0, #13]
; 4FC:       00F87FD3         LSL NL0, NL0, #1
; 500:       20264036         TBZ WNL0, #8, L29
; 504:       AC1F00F9         STR R2, [CFP, #56]
; 508:       000080D2         MOVZ NL0, #0
; 50C:       18000014         B L4
; 510: L2:   E1115F38         LDRB WNL1, [R5, #-15]
; 514:       3F9403F1         CMP NL1, #229
; 518:       01250054         BNE L28
; 51C:       E905008B         ADD TMP, R5, NL0, LSL #1
; 520:       211140B8         LDR WNL1, [TMP, #1]
; 524: L3:   21F87FD3         LSL NL1, NL1, #1
; 528:       3FDC77F2         TST NL1, #18446744073709551105
; 52C:       41240054         BNE L27
; 530:       AA1340F9         LDR R0, [CFP, #32]
; 534:       42915FF8         LDR NL2, [R0, #-7]
; 538:       AA1340F9         LDR R0, [CFP, #32]
; 53C:       A31B40F9         LDR NL3, [CFP, #48]
; 540:       5F0003EB         CMP NL2, NL3
; 544:       69260054         BLS L34
; 548:       21FC4193         ASR NL1, NL1, #1
; 54C:       AA1340F9         LDR R0, [CFP, #32]
; 550:       A21B40F9         LDR NL2, [CFP, #48]
; 554:       4905828B         ADD TMP, R0, NL2, ASR #1
; 558:       21050039         STRB WNL1, [TMP, #1]
; 55C:       A11B40F9         LDR NL1, [CFP, #48]
; 560:       21080091         ADD NL1, NL1, #2
; 564:       A11B00F9         STR NL1, [CFP, #48]
; 568:       00080091         ADD NL0, NL0, #2
; 56C: L4:   A11740F9         LDR NL1, [CFP, #40]
; 570:       1F0001EB         CMP NL0, NL1
; 574:       EBFCFF54         BLT L2
; 578:       BF1700F9         STR ZR, [CFP, #40]
; 57C:       9A000014         B L18
; 580: L5:   AA1740F9         LDR R0, [CFP, #40]
; 584:       4A200037         TBNZ WR0, #0, L26
; 588:       A01740F9         LDR NL0, [CFP, #40]
; 58C:       00FC4193         ASR NL0, NL0, #1
; 590:       0000639E         UCVTF D0, NL0
; 594: L6:   0128601E         FADD D1, D0, D0
; 598:       AA0F40F9         LDR R0, [CFP, #24]
; 59C:       0A1E0037         TBNZ WR0, #0, L25
; 5A0:       AA0F40F9         LDR R0, [CFP, #24]
; 5A4:       40FD4193         ASR NL0, R0, #1
; 5A8:       0000639E         UCVTF D0, NL0
; 5AC: L7:   2018601E         FDIV D0, D1, D0
; 5B0:       01106E1E         FMOV D1, #1.0d0
; 5B4:       0038611E         FSUB D0, D0, D1
; 5B8:       000300FD         STR D0, [NFP]
; 5BC:       010080D2         MOVZ NL1, #0
; 5C0:       BF2300F9         STR ZR, [CFP, #64]
; 5C4:       0C0080D2         MOVZ R2, #0
; 5C8:       6D000014         B L16
; 5CC: L8:   CC1A0037         TBNZ WR2, #0, L24
; 5D0:       E0030CAA         MOV NL0, R2
; 5D4:       00FC4193         ASR NL0, NL0, #1
; 5D8:       0000639E         UCVTF D0, NL0
; 5DC: L9:   0128601E         FADD D1, D0, D0
; 5E0:       AA0F40F9         LDR R0, [CFP, #24]
; 5E4:       0A180037         TBNZ WR0, #0, L23
; 5E8:       AA0F40F9         LDR R0, [CFP, #24]
; 5EC:       40FD4193         ASR NL0, R0, #1
; 5F0:       0000639E         UCVTF D0, NL0
; 5F4: L10:  AC2700F9         STR R2, [CFP, #72]
; 5F8:       2018601E         FDIV D0, D1, D0
; 5FC:       01106F1E         FMOV D1, #1.5d0
; 600:       0038611E         FSUB D0, D0, D1
; 604:       E00301AA         MOV NL0, NL1
; 608:       00F87FD3         LSL NL0, NL0, #1
; 60C:       000700F9         STR NL0, [NFP, #8]
; 610:       7D0300F9         STR CFP, [CSP]
; 614:       010340FD         LDR D1, [NFP]
; 618:       BA2A00B9         STR WNULL, [THREAD, #40]        ; pseudo-atomic-bits
; 61C:       A97A47A9         LDP TMP, LR, [THREAD, #112]     ; mixed-tlab.{free-pointer, end-addr}
; 620:       2B410091         ADD R1, TMP, #16
; 624:       7F011EEB         CMP R1, LR
; 628:       881F0054         BHI L35
; 62C:       AB3A00F9         STR R1, [THREAD, #112]          ; mixed-tlab
; 630: L11:  2B3D0091         ADD R1, TMP, #15
; 634:       BE2380D2         MOVZ LR, #285
; 638:       3E0100F9         STR LR, [TMP]
; 63C:       61911FFC         STR D1, [R1, #-7]
; 640:       BF3A03D5         DMB ISHST
; 644:       BF2A00B9         STR WZR, [THREAD, #40]          ; pseudo-atomic-bits
; 648:       BE2E40B9         LDR WLR, [THREAD, #44]          ; pseudo-atomic-bits
; 64C:       5E0000B4         CBZ LR, L12
; 650:       200120D4         BRK #9                          ; Pending interrupt trap
; 654: L12:  BA2A00B9         STR WNULL, [THREAD, #40]        ; pseudo-atomic-bits
; 658:       A97A47A9         LDP TMP, LR, [THREAD, #112]     ; mixed-tlab.{free-pointer, end-addr}
; 65C:       2A410091         ADD R0, TMP, #16
; 660:       5F011EEB         CMP R0, LR
; 664:       281E0054         BHI L36
; 668:       AA3A00F9         STR R0, [THREAD, #112]          ; mixed-tlab
; 66C: L13:  2A3D0091         ADD R0, TMP, #15
; 670:       BE2380D2         MOVZ LR, #285
; 674:       3E0100F9         STR LR, [TMP]
; 678:       40911FFC         STR D0, [R0, #-7]
; 67C:       BF3A03D5         DMB ISHST
; 680:       BF2A00B9         STR WZR, [THREAD, #40]          ; pseudo-atomic-bits
; 684:       BE2E40B9         LDR WLR, [THREAD, #44]          ; pseudo-atomic-bits
; 688:       5E0000B4         CBZ LR, L14
; 68C:       200120D4         BRK #9                          ; Pending interrupt trap
; 690: L14:  56D6FF58         LDR LEXENV, #x80053C0158        ; #<SB-KERNEL:FDEFN MANDEL-ITER>
; 694:       970080D2         MOVZ NARGS, #4
; 698:       B80B00F9         STR NFP, [CFP, #16]
; 69C:       DE9240F8         LDR LR, [LEXENV, #9]
; 6A0:       FD031BAA         MOV CFP, CSP
; 6A4:       C0033FD6         BLR LR
; 6A8:       3B039B9A         CSEL CSP, OCFP, CSP, EQ
; 6AC:       B80B40F9         LDR NFP, [CFP, #16]
; 6B0:       7D0300F9         STR CFP, [CSP]
; 6B4:       8B0C80D2         MOVZ R1, #100
; 6B8:       299680D2         MOVZ TMP, #1201
; 6BC:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-=
; 6C0:       B80B00F9         STR NFP, [CFP, #16]
; 6C4:       FD031BAA         MOV CFP, CSP
; 6C8:       C0033FD6         BLR LR
; 6CC:       B80B40F9         LDR NFP, [CFP, #16]
; 6D0:       AC2740F9         LDR R2, [CFP, #72]
; 6D4:       5F017DF2         TST R0, #8
; 6D8:       400080D2         MOVZ NL0, #2
; 6DC:       E003809A         CSEL NL0, ZR, NL0, EQ
; 6E0:       010740F9         LDR NL1, [NFP, #8]
; 6E4:       000401AA         ORR NL0, NL0, NL1, LSL #1
; 6E8:       1FDC77F2         TST NL0, #18446744073709551105
; 6EC:       A10F0054         BNE L22
; 6F0:       01FC4193         ASR NL1, NL0, #1
; 6F4:       A02340F9         LDR NL0, [CFP, #64]
; 6F8:       000800B1         ADDS NL0, NL0, #2
; 6FC:       E6190054         BVS L37
; 700:       A02300F9         STR NL0, [CFP, #64]
; 704:       A02340F9         LDR NL0, [CFP, #64]
; 708:       1F4000F1         CMP NL0, #16
; 70C:       01020054         BNE L15
; 710:       AA1340F9         LDR R0, [CFP, #32]
; 714:       40915FF8         LDR NL0, [R0, #-7]
; 718:       AA1340F9         LDR R0, [CFP, #32]
; 71C:       A21B40F9         LDR NL2, [CFP, #48]
; 720:       1F0002EB         CMP NL0, NL2
; 724:       C9180054         BLS L38
; 728:       AA1340F9         LDR R0, [CFP, #32]
; 72C:       A01B40F9         LDR NL0, [CFP, #48]
; 730:       4905808B         ADD TMP, R0, NL0, ASR #1
; 734:       21050039         STRB WNL1, [TMP, #1]
; 738:       A01B40F9         LDR NL0, [CFP, #48]
; 73C:       00080091         ADD NL0, NL0, #2
; 740:       A01B00F9         STR NL0, [CFP, #48]
; 744:       010080D2         MOVZ NL1, #0
; 748:       BF2300F9         STR ZR, [CFP, #64]
; 74C: L15:  010700F9         STR NL1, [NFP, #8]
; 750:       EA030CAA         MOV R0, R2
; 754:       7D0300F9         STR CFP, [CSP]
; 758:       4B0080D2         MOVZ R1, #2
; 75C:       297E80D2         MOVZ TMP, #1009
; 760:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-+
; 764:       B80B00F9         STR NFP, [CFP, #16]
; 768:       FD031BAA         MOV CFP, CSP
; 76C:       C0033FD6         BLR LR
; 770:       B80B40F9         LDR NFP, [CFP, #16]
; 774:       010740F9         LDR NL1, [NFP, #8]
; 778:       EC030AAA         MOV R2, R0
; 77C: L16:  AC2700F9         STR R2, [CFP, #72]
; 780:       010700F9         STR NL1, [NFP, #8]
; 784:       EA030CAA         MOV R0, R2
; 788:       7D0300F9         STR CFP, [CSP]
; 78C:       AB0F40F9         LDR R1, [CFP, #24]
; 790:       298E80D2         MOVZ TMP, #1137
; 794:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-<
; 798:       B80B00F9         STR NFP, [CFP, #16]
; 79C:       FD031BAA         MOV CFP, CSP
; 7A0:       C0033FD6         BLR LR
; 7A4:       B80B40F9         LDR NFP, [CFP, #16]
; 7A8:       010740F9         LDR NL1, [NFP, #8]
; 7AC:       AC2740F9         LDR R2, [CFP, #72]
; 7B0:       EAF01F37         TBNZ WR0, #3, L8
; 7B4:       A02340F9         LDR NL0, [CFP, #64]
; 7B8:       C00500B5         CBNZ NL0, L19
; 7BC: L17:  AA1740F9         LDR R0, [CFP, #40]
; 7C0:       7D0300F9         STR CFP, [CSP]
; 7C4:       4B0080D2         MOVZ R1, #2
; 7C8:       297E80D2         MOVZ TMP, #1009
; 7CC:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-+
; 7D0:       B80B00F9         STR NFP, [CFP, #16]
; 7D4:       FD031BAA         MOV CFP, CSP
; 7D8:       C0033FD6         BLR LR
; 7DC:       B80B40F9         LDR NFP, [CFP, #16]
; 7E0:       AA1700F9         STR R0, [CFP, #40]
; 7E4: L18:  AA1740F9         LDR R0, [CFP, #40]
; 7E8:       7D0300F9         STR CFP, [CSP]
; 7EC:       AB0F40F9         LDR R1, [CFP, #24]
; 7F0:       298E80D2         MOVZ TMP, #1137
; 7F4:       5E6B69F8         LDR LR, [NULL, TMP]             ; SB-KERNEL:TWO-ARG-<
; 7F8:       B80B00F9         STR NFP, [CFP, #16]
; 7FC:       FD031BAA         MOV CFP, CSP
; 800:       C0033FD6         BLR LR
; 804:       B80B40F9         LDR NFP, [CFP, #16]
; 808:       CAEB1F37         TBNZ WR0, #3, L5
; 80C:       7D0300F9         STR CFP, [CSP]
; 810:       AA1340F9         LDR R0, [CFP, #32]
; 814:       AB1F40F9         LDR R1, [CFP, #56]
; 818:       56CAFF58         LDR LEXENV, #x80053C0160        ; #<SB-KERNEL:FDEFN WRITE-SEQUENCE>
; 81C:       970080D2         MOVZ NARGS, #4
; 820:       B80B00F9         STR NFP, [CFP, #16]
; 824:       DE9240F8         LDR LR, [LEXENV, #9]
; 828:       FD031BAA         MOV CFP, CSP
; 82C:       C0033FD6         BLR LR
; 830:       B80B40F9         LDR NFP, [CFP, #16]
; 834:       7D0300F9         STR CFP, [CSP]
; 838:       AA1F40F9         LDR R0, [CFP, #56]
; 83C:       76C9FF58         LDR LEXENV, #x80053C0168        ; #<SB-KERNEL:FDEFN FINISH-OUTPUT>
; 840:       570080D2         MOVZ NARGS, #2
; 844:       B80B00F9         STR NFP, [CFP, #16]
; 848:       DE9240F8         LDR LR, [LEXENV, #9]
; 84C:       FD031BAA         MOV CFP, CSP
; 850:       C0033FD6         BLR LR
; 854:       B80B40F9         LDR NFP, [CFP, #16]
; 858:       EA031AAA         MOV R0, NULL
; 85C:       1F830091         ADD NSP, NFP, #32
; 860:       FB031DAA         MOV CSP, CFP
; 864:       5F0300F1         CMP NULL, #0
; 868:       BD7B40A9         LDP CFP, LR, [CFP]
; 86C:       C0035FD6         RET
; 870: L19:  000280D2         MOVZ NL0, #16
; 874:       A22340F9         LDR NL2, [CFP, #64]
; 878:       000002CB         SUB NL0, NL0, NL2
; 87C:       00FC4193         ASR NL0, NL0, #1
; 880:       1F0000F1         CMP NL0, #0
; 884:       09A480DA         CSNEG TMP, NL0, NL0, GE
; 888:       3F0101F1         CMP TMP, #64
; 88C:       2220C99A         LSL NL2, NL1, TMP
; 890:       6000F8B6         TBZ NL0, #63, L20
; 894:       2224C99A         LSR NL2, NL1, TMP
; 898:       42309F9A         CSEL NL2, NL2, ZR, LO
; 89C: L20:  5FDC78F2         TST NL2, #18446744073709551360
; 8A0:       E1010054         BNE L21
; 8A4:       AA1340F9         LDR R0, [CFP, #32]
; 8A8:       41915FF8         LDR NL1, [R0, #-7]
; 8AC:       AA1340F9         LDR R0, [CFP, #32]
; 8B0:       A01B40F9         LDR NL0, [CFP, #48]
; 8B4:       3F0000EB         CMP NL1, NL0
; 8B8:       690C0054         BLS L39
; 8BC:       AA1340F9         LDR R0, [CFP, #32]
; 8C0:       A01B40F9         LDR NL0, [CFP, #48]
; 8C4:       4905808B         ADD TMP, R0, NL0, ASR #1
; 8C8:       22050039         STRB WNL2, [TMP, #1]
; 8CC:       A01B40F9         LDR NL0, [CFP, #48]
; 8D0:       00080091         ADD NL0, NL0, #2
; 8D4:       A01B00F9         STR NL0, [CFP, #48]
; 8D8:       B9FFFF17         B L17
; 8DC: L21:  E04D28D4         BRK #17007                      ; OBJECT-NOT-UNSIGNED-BYTE-8-ERROR
                                                              ; NL2
; 8E0: L22:  E00D20D4         BRK #111                        ; OBJECT-NOT-UNSIGNED-BYTE-8-ERROR
                                                              ; NL0
; 8E4: L23:  AC2700F9         STR R2, [CFP, #72]
; 8E8:       010B00FD         STR D1, [NFP, #16]
; 8EC:       010700F9         STR NL1, [NFP, #8]
; 8F0:       7D0300F9         STR CFP, [CSP]
; 8F4:       AA0F40F9         LDR R0, [CFP, #24]
; 8F8:       D6C3FF58         LDR LEXENV, #x80053C0170        ; #<SB-KERNEL:FDEFN SB-KERNEL:%DOUBLE-FLOAT>
; 8FC:       B80B00F9         STR NFP, [CFP, #16]
; 900:       DE9240F8         LDR LR, [LEXENV, #9]
; 904:       FD031BAA         MOV CFP, CSP
; 908:       C0033FD6         BLR LR
; 90C:       B80B40F9         LDR NFP, [CFP, #16]
; 910:       B80B40F9         LDR NFP, [CFP, #16]
; 914:       010740F9         LDR NL1, [NFP, #8]
; 918:       010B40FD         LDR D1, [NFP, #16]
; 91C:       AC2740F9         LDR R2, [CFP, #72]
; 920:       35FFFF17         B L10
; 924: L24:  AC2700F9         STR R2, [CFP, #72]
; 928:       010700F9         STR NL1, [NFP, #8]
; 92C:       7D0300F9         STR CFP, [CSP]
; 930:       EA030CAA         MOV R0, R2
; 934:       F6C1FF58         LDR LEXENV, #x80053C0170        ; #<SB-KERNEL:FDEFN SB-KERNEL:%DOUBLE-FLOAT>
; 938:       B80B00F9         STR NFP, [CFP, #16]
; 93C:       DE9240F8         LDR LR, [LEXENV, #9]
; 940:       FD031BAA         MOV CFP, CSP
; 944:       C0033FD6         BLR LR
; 948:       B80B40F9         LDR NFP, [CFP, #16]
; 94C:       B80B40F9         LDR NFP, [CFP, #16]
; 950:       010740F9         LDR NL1, [NFP, #8]
; 954:       AC2740F9         LDR R2, [CFP, #72]
; 958:       21FFFF17         B L9
; 95C: L25:  010300FD         STR D1, [NFP]
; 960:       7D0300F9         STR CFP, [CSP]
; 964:       AA0F40F9         LDR R0, [CFP, #24]
; 968:       56C0FF58         LDR LEXENV, #x80053C0170        ; #<SB-KERNEL:FDEFN SB-KERNEL:%DOUBLE-FLOAT>
; 96C:       B80B00F9         STR NFP, [CFP, #16]
; 970:       DE9240F8         LDR LR, [LEXENV, #9]
; 974:       FD031BAA         MOV CFP, CSP
; 978:       C0033FD6         BLR LR
; 97C:       B80B40F9         LDR NFP, [CFP, #16]
; 980:       B80B40F9         LDR NFP, [CFP, #16]
; 984:       010340FD         LDR D1, [NFP]
; 988:       09FFFF17         B L7
; 98C: L26:  7D0300F9         STR CFP, [CSP]
; 990:       AA1740F9         LDR R0, [CFP, #40]
; 994:       F6BEFF58         LDR LEXENV, #x80053C0170        ; #<SB-KERNEL:FDEFN SB-KERNEL:%DOUBLE-FLOAT>
; 998:       B80B00F9         STR NFP, [CFP, #16]
; 99C:       DE9240F8         LDR LR, [LEXENV, #9]
; 9A0:       FD031BAA         MOV CFP, CSP
; 9A4:       C0033FD6         BLR LR
; 9A8:       B80B40F9         LDR NFP, [CFP, #16]
; 9AC:       B80B40F9         LDR NFP, [CFP, #16]
; 9B0:       F9FEFF17         B L6
; 9B4: L27:  E02D20D4         BRK #367                        ; OBJECT-NOT-UNSIGNED-BYTE-8-ERROR
                                                              ; NL1
; 9B8: L28:  E905808B         ADD TMP, R5, NL0, ASR #1
; 9BC:       21054039         LDRB WNL1, [TMP, #1]
; 9C0:       D9FEFF17         B L3
; 9C4: L29:  209221D4         BRK #3217                       ; OBJECT-NOT-STREAM-ERROR
                                                              ; R2
; 9C8: L30:  ACBF03A9         STP R2, R5, [CFP, #56]
; 9CC:       7D0300F9         STR CFP, [CSP]
; 9D0:       EA030BAA         MOV R0, R1
; 9D4:       36BDFF58         LDR LEXENV, #x80053C0178        ; #<SB-KERNEL:FDEFN SB-KERNEL:UPDATE-OBJECT-LAYOUT>
; 9D8:       570080D2         MOVZ NARGS, #2
; 9DC:       B80B00F9         STR NFP, [CFP, #16]
; 9E0:       DE9240F8         LDR LR, [LEXENV, #9]
; 9E4:       FD031BAA         MOV CFP, CSP
; 9E8:       C0033FD6         BLR LR
; 9EC:       B80B40F9         LDR NFP, [CFP, #16]
; 9F0:       ACBF43A9         LDP R2, R5, [CFP, #56]
; 9F4:       C1FEFF17         B L1
; 9F8: L31:  8A5140F8         LDR R0, [R2, #5]
; 9FC:       BDFEFF17         B L0
; A00: L32:  801520D4         BRK #172                        ; OBJECT-NOT-INDEX-OR-LIST-ERROR
                                                              ; NL0
; A04:       E00120D4         BRK #15                         ; Invalid argument count trap
; A08: L33:  E04521D4         BRK #2607                       ; ADD-OVERFLOW2-ERROR
                                                              ; R0
; A0C:       04               BYTE #X04                       ; NL1
; A0D:       .ALIGN           4
; A10: L34:  604421D4         BRK #2595                       ; INVALID-VECTOR-INDEX-ERROR
                                                              ; R0
; A14:       0C               BYTE #X0C                       ; NL3
; A15:       .ALIGN           4
; A18: L35:  090280D2         MOVZ TMP, #16
; A1C:       ABBDFF58         LDR R1, #x80053C01D0            ; SB-VM::ALLOC-TRAMP
; A20:       60013FD6         BLR R1
; A24:       03FFFF17         B L11
; A28: L36:  090280D2         MOVZ TMP, #16
; A2C:       2ABDFF58         LDR R0, #x80053C01D0            ; SB-VM::ALLOC-TRAMP
; A30:       40013FD6         BLR R0
; A34:       0EFFFF17         B L13
; A38: L37:  A00520D4         BRK #45                         ; ADD-SUB-OVERFLOW-ERROR
                                                              ; NL0
; A3C: L38:  604421D4         BRK #2595                       ; INVALID-VECTOR-INDEX-ERROR
                                                              ; R0
; A40:       08               BYTE #X08                       ; NL2
; A41:       .ALIGN           4
; A44: L39:  604421D4         BRK #2595                       ; INVALID-VECTOR-INDEX-ERROR
                                                              ; R0
; A48:       00               BYTE #X00                       ; NL0
; A49:       .ALIGN           4
; disassembly for RECURRENCE-MAIN
; Size: 584 bytes. Origin: #x80053C0AE4                       ; RECURRENCE-MAIN
; AE4:       030080D2         MOVZ NL3, #0
; AE8:       020080D2         MOVZ NL2, #0
; AEC:       54000014         B L8
; AF0: L0:   E00302AA         MOV NL0, NL2
; AF4:       0000639E         UCVTF D0, NL0
; AF8:       0028601E         FADD D0, D0, D0
; AFC:       EA030CAA         MOV R0, R2
; B00:       40FD4193         ASR NL0, R0, #1
; B04:       0100639E         UCVTF D1, NL0
; B08:       0018611E         FDIV D0, D0, D1
; B0C:       01106E1E         FMOV D1, #1.0d0
; B10:       0238611E         FSUB D2, D0, D1
; B14:       010080D2         MOVZ NL1, #0
; B18:       42000014         B L7
; B1C: L1:   A30F00F9         STR NL3, [CFP, #24]
; B20:       010300F9         STR NL1, [NFP]
; B24:       020700FD         STR D2, [NFP, #8]
; B28:       AC1300F9         STR R2, [CFP, #32]
; B2C:       020B00F9         STR NL2, [NFP, #16]
; B30:       E00301AA         MOV NL0, NL1
; B34:       0000639E         UCVTF D0, NL0
; B38:       0028601E         FADD D0, D0, D0
; B3C:       EA030CAA         MOV R0, R2
; B40:       40FD4193         ASR NL0, R0, #1
; B44:       0100639E         UCVTF D1, NL0
; B48:       0018611E         FDIV D0, D0, D1
; B4C:       01106F1E         FMOV D1, #1.5d0
; B50:       0038611E         FSUB D0, D0, D1
; B54:       7D0300F9         STR CFP, [CSP]
; B58:       BA2A00B9         STR WNULL, [THREAD, #40]        ; pseudo-atomic-bits
; B5C:       A97A47A9         LDP TMP, LR, [THREAD, #112]     ; mixed-tlab.{free-pointer, end-addr}
; B60:       2B410091         ADD R1, TMP, #16
; B64:       7F011EEB         CMP R1, LR
; B68:       680B0054         BHI L10
; B6C:       AB3A00F9         STR R1, [THREAD, #112]          ; mixed-tlab
; B70: L2:   2B3D0091         ADD R1, TMP, #15
; B74:       BE2380D2         MOVZ LR, #285
; B78:       3E0100F9         STR LR, [TMP]
; B7C:       62911FFC         STR D2, [R1, #-7]
; B80:       BF3A03D5         DMB ISHST
; B84:       BF2A00B9         STR WZR, [THREAD, #40]          ; pseudo-atomic-bits
; B88:       BE2E40B9         LDR WLR, [THREAD, #44]          ; pseudo-atomic-bits
; B8C:       5E0000B4         CBZ LR, L3
; B90:       200120D4         BRK #9                          ; Pending interrupt trap
; B94: L3:   BA2A00B9         STR WNULL, [THREAD, #40]        ; pseudo-atomic-bits
; B98:       A97A47A9         LDP TMP, LR, [THREAD, #112]     ; mixed-tlab.{free-pointer, end-addr}
; B9C:       2A410091         ADD R0, TMP, #16
; BA0:       5F011EEB         CMP R0, LR
; BA4:       080A0054         BHI L11
; BA8:       AA3A00F9         STR R0, [THREAD, #112]          ; mixed-tlab
; BAC: L4:   2A3D0091         ADD R0, TMP, #15
; BB0:       BE2380D2         MOVZ LR, #285
; BB4:       3E0100F9         STR LR, [TMP]
; BB8:       40911FFC         STR D0, [R0, #-7]
; BBC:       BF3A03D5         DMB ISHST
; BC0:       BF2A00B9         STR WZR, [THREAD, #40]          ; pseudo-atomic-bits
; BC4:       BE2E40B9         LDR WLR, [THREAD, #44]          ; pseudo-atomic-bits
; BC8:       5E0000B4         CBZ LR, L5
; BCC:       200120D4         BRK #9                          ; Pending interrupt trap
; BD0: L5:   96F5FF58         LDR LEXENV, #x80053C0A80        ; #<SB-KERNEL:FDEFN MANDEL-ITER>
; BD4:       970080D2         MOVZ NARGS, #4
; BD8:       B80B00F9         STR NFP, [CFP, #16]
; BDC:       DE9240F8         LDR LR, [LEXENV, #9]
; BE0:       FD031BAA         MOV CFP, CSP
; BE4:       C0033FD6         BLR LR
; BE8:       3B039B9A         CSEL CSP, OCFP, CSP, EQ
; BEC:       B80B40F9         LDR NFP, [CFP, #16]
; BF0:       020B40F9         LDR NL2, [NFP, #16]
; BF4:       AC1340F9         LDR R2, [CFP, #32]
; BF8:       020740FD         LDR D2, [NFP, #8]
; BFC:       010340F9         LDR NL1, [NFP]
; C00:       A30F40F9         LDR NL3, [CFP, #24]
; C04:       CA070037         TBNZ WR0, #0, L13
; C08:       400103AB         ADDS NL0, R0, NL3
; C0C:       46070054         BVS L12
; C10: L6:   E30300AA         MOV NL3, NL0
; C14:       E00301AA         MOV NL0, NL1
; C18:       00040091         ADD NL0, NL0, #1
; C1C:       E10300AA         MOV NL1, NL0
; C20: L7:   EA030CAA         MOV R0, R2
; C24:       20F87FD3         LSL NL0, NL1, #1
; C28:       1F000AEB         CMP NL0, R0
; C2C:       8BF7FF54         BLT L1
; C30:       E00302AA         MOV NL0, NL2
; C34:       00040091         ADD NL0, NL0, #1
; C38:       E20300AA         MOV NL2, NL0
; C3C: L8:   40F87FD3         LSL NL0, NL2, #1
; C40:       1F000CEB         CMP NL0, R2
; C44:       6BF5FF54         BLT L0
; C48:       E20303AA         MOV NL2, NL3
; C4C:       AE1A42F9         LDR R4, [THREAD, #1072]         ; tls: *STANDARD-OUTPUT*
; C50:       6E00F8B6         TBZ R4, #63, L9
; C54:       EAF1FF58         LDR R0, #x80053C0A90            ; '*STANDARD-OUTPUT*
; C58:       4E1140F8         LDR R4, [R0, #1]
; C5C: L9:   AE0F00F9         STR R4, [CFP, #24]
; C60:       7D0300F9         STR CFP, [CSP]
; C64:       EA0302AA         MOV R0, NL2
; C68:       8B0280D2         MOVZ R1, #20
; C6C:       EC030EAA         MOV R2, R4
; C70:       D6F0FF58         LDR LEXENV, #x80053C0A88        ; #<SB-KERNEL:FDEFN SB-IMPL::%OUTPUT-INTEGER-IN-BASE>
; C74:       D70080D2         MOVZ NARGS, #6
; C78:       B80B00F9         STR NFP, [CFP, #16]
; C7C:       DE9240F8         LDR LR, [LEXENV, #9]
; C80:       FD031BAA         MOV CFP, CSP
; C84:       C0033FD6         BLR LR
; C88:       B80B40F9         LDR NFP, [CFP, #16]
; C8C:       AE0F40F9         LDR R4, [CFP, #24]
; C90:       7D0300F9         STR CFP, [CSP]
; C94:       2A4A81D2         MOVZ R0, #2641
; C98:       EB030EAA         MOV R1, R4
; C9C:       29BE80D2         MOVZ TMP, #1521
; CA0:       5E6B69F8         LDR LR, [NULL, TMP]             ; WRITE-CHAR
; CA4:       970080D2         MOVZ NARGS, #4
; CA8:       B80B00F9         STR NFP, [CFP, #16]
; CAC:       FD031BAA         MOV CFP, CSP
; CB0:       C0033FD6         BLR LR
; CB4:       B80B40F9         LDR NFP, [CFP, #16]
; CB8:       EA031AAA         MOV R0, NULL
; CBC:       1F830091         ADD NSP, NFP, #32
; CC0:       FB031DAA         MOV CSP, CFP
; CC4:       5F0300F1         CMP NULL, #0
; CC8:       BD7B40A9         LDP CFP, LR, [CFP]
; CCC:       C0035FD6         RET
; CD0:       E00120D4         BRK #15                         ; Invalid argument count trap
; CD4: L10:  090280D2         MOVZ TMP, #16
; CD8:       8BEEFF58         LDR R1, #x80053C0AA8            ; SB-VM::ALLOC-TRAMP
; CDC:       60013FD6         BLR R1
; CE0:       A4FFFF17         B L2
; CE4: L11:  090280D2         MOVZ TMP, #16
; CE8:       0AEEFF58         LDR R0, #x80053C0AA8            ; SB-VM::ALLOC-TRAMP
; CEC:       40013FD6         BLR R0
; CF0:       AFFFFF17         B L4
; CF4: L12:  E04521D4         BRK #2607                       ; ADD-OVERFLOW2-ERROR
                                                              ; R0
; CF8:       0C               BYTE #X0C                       ; NL3
; CF9:       .ALIGN           4
; CFC: L13:  490D4092         AND TMP, R0, #15
; D00:       3F3D00F1         CMP TMP, #15
; D04:       81FFFF54         BNE L12
; D08:       49115FF8         LDR TMP, [R0, #-15]
; D0C:       3F4504F1         CMP TMP, #273
; D10:       21FFFF54         BNE L12
; D14:       49915FF8         LDR TMP, [R0, #-7]
; D18:       290583AB         ADDS TMP, TMP, NL3, ASR #1
; D1C:       C6FEFF54         BVS L12
; D20:       200109AB         ADDS NL0, TMP, TMP
; D24:       86FEFF54         BVS L12
; D28:       BAFFFF17         B L6
