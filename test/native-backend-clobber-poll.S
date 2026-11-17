// AI-authored ABI-only stress shim, never a timing substitute.
// int nb_clobber_poll(int ticks): call the real poll and preserve its w0 result,
// then destroy caller-save GPRs, condition flags and full caller-save vectors.
// Also destroy only the unpreserved upper64 of v8..15; their low64 survives.
// x18, callee-save GPRs, FPCR and FPSR are never written by this shim.
.text
.p2align 2
.globl _nb_clobber_poll
_nb_clobber_poll:
  stp x29, x30, [sp, #-16]!
  mov x29, sp
  bl _bender_native_poll

  // Do not touch w0: it is the actual real-poll result returned to the region.
  mov x1, #0x0101
  mov x2, #0x0202
  mov x3, #0x0303
  mov x4, #0x0404
  mov x5, #0x0505
  mov x6, #0x0606
  mov x7, #0x0707
  mov x8, #0x0808
  mov x9, #0x0909
  mov x10, #0x1010
  mov x11, #0x1111
  mov x12, #0x1212
  mov x13, #0x1313
  mov x14, #0x1414
  mov x15, #0x1515
  mov x16, #0x1616
  mov x17, #0x1717

  // Lane insertion leaves the required low64 of each d8..d15 unchanged.
  mov v8.d[1], x9
  mov v9.d[1], x9
  mov v10.d[1], x9
  mov v11.d[1], x9
  mov v12.d[1], x9
  mov v13.d[1], x9
  mov v14.d[1], x9
  mov v15.d[1], x9
  movi v0.16b, #0x80
  movi v1.16b, #0x81
  movi v2.16b, #0x82
  movi v3.16b, #0x83
  movi v4.16b, #0x84
  movi v5.16b, #0x85
  movi v6.16b, #0x86
  movi v7.16b, #0x87
  movi v16.16b, #0x90
  movi v17.16b, #0x91
  movi v18.16b, #0x92
  movi v19.16b, #0x93
  movi v20.16b, #0x94
  movi v21.16b, #0x95
  movi v22.16b, #0x96
  movi v23.16b, #0x97
  movi v24.16b, #0x98
  movi v25.16b, #0x99
  movi v26.16b, #0x9a
  movi v27.16b, #0x9b
  movi v28.16b, #0x9c
  movi v29.16b, #0x9d
  movi v30.16b, #0x9e
  movi v31.16b, #0x9f

  // Explicit NZCV overwrite, retaining x1's final clobber pattern.
  mov x1, #0xa0000000
  msr NZCV, x1
  mov x1, #0x0101
  ldp x29, x30, [sp], #16
  ret
