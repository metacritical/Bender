// AI-authored generated offline ARM64 backend; original bytecode PCs.
.text
.p2align 2
.globl _backend_arm_1
_backend_arm_1:
  stp x29, x30, [sp, #-32]!
  mov x29, sp
  str x19, [sp, #16]
  mov x19, x0
  b Lnb_backend_arm_1_p3_op
Lnb_backend_arm_1_p3_op: // original PC 3
  ldr d0, [x19, #24]
  ldr d1, [x19, #0]
  fcmp d0, d1
  cset w9, mi
  str w9, [x19, #532]
  movz w9, #2
  str w9, [x19, #788]
  movz w9, #1
  str w9, [x19, #1044]
  b Lnb_backend_arm_1_p4_op
Lnb_backend_arm_1_p4_op: // original PC 4
  ldr w9, [x19, #532]
  cbnz w9, Lnb_backend_arm_1_p4_untaken
  movz w9, #16
  str w9, [x19, #1280]
  movz w9, #0
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p4_untaken:
  b Lnb_backend_arm_1_p5_op
Lnb_backend_arm_1_p5_op: // original PC 5
  ldr d0, [x19, #24]
  movz w9, #3
  scvtf d1, w9
  fcmp d0, d1
  cset w9, mi
  str w9, [x19, #536]
  movz w9, #2
  str w9, [x19, #792]
  movz w9, #1
  str w9, [x19, #1048]
  b Lnb_backend_arm_1_p6_op
Lnb_backend_arm_1_p6_op: // original PC 6
  ldr w9, [x19, #536]
  cbnz w9, Lnb_backend_arm_1_p6_untaken
  b Lnb_backend_arm_1_p11_op
Lnb_backend_arm_1_p6_untaken:
  b Lnb_backend_arm_1_p7_op
Lnb_backend_arm_1_p7_op: // original PC 7
  ldr d0, [x19, #24]
  ldr d1, [x19, #8]
  fmul d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_1_p7_finite
  movz w9, #7
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p7_finite:
  str d0, [x19, #56]
  movz w9, #1
  str w9, [x19, #796]
  movz w9, #1
  str w9, [x19, #1052]
  b Lnb_backend_arm_1_p8_op
Lnb_backend_arm_1_p8_op: // original PC 8
  ldr d0, [x19, #32]
  ldr d1, [x19, #56]
  fadd d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_1_p8_finite
  movz w9, #8
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p8_finite:
  str d0, [x19, #32]
  movz w9, #1
  str w9, [x19, #784]
  movz w9, #1
  str w9, [x19, #1040]
  b Lnb_backend_arm_1_p9_op
Lnb_backend_arm_1_p9_op: // original PC 9
  ldr d0, [x19, #16]
  ldr d1, [x19, #24]
  fadd d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_1_p9_finite
  movz w9, #9
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p9_finite:
  str d0, [x19, #16]
  movz w9, #1
  str w9, [x19, #776]
  movz w9, #1
  str w9, [x19, #1032]
  b Lnb_backend_arm_1_p10_op
Lnb_backend_arm_1_p10_op: // original PC 10
  b Lnb_backend_arm_1_p14_op
Lnb_backend_arm_1_p11_op: // original PC 11
  ldr d0, [x19, #24]
  ldr d1, [x19, #8]
  fmul d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_1_p11_finite
  movz w9, #11
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p11_finite:
  str d0, [x19, #56]
  movz w9, #1
  str w9, [x19, #796]
  movz w9, #1
  str w9, [x19, #1052]
  b Lnb_backend_arm_1_p12_op
Lnb_backend_arm_1_p12_op: // original PC 12
  ldr d0, [x19, #32]
  ldr d1, [x19, #56]
  fsub d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_1_p12_finite
  movz w9, #12
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p12_finite:
  str d0, [x19, #32]
  movz w9, #1
  str w9, [x19, #784]
  movz w9, #1
  str w9, [x19, #1040]
  b Lnb_backend_arm_1_p13_op
Lnb_backend_arm_1_p13_op: // original PC 13
  ldr d0, [x19, #16]
  ldr d1, [x19, #24]
  fsub d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_1_p13_finite
  movz w9, #13
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p13_finite:
  str d0, [x19, #16]
  movz w9, #1
  str w9, [x19, #776]
  movz w9, #1
  str w9, [x19, #1032]
  b Lnb_backend_arm_1_p14_op
Lnb_backend_arm_1_p14_op: // original PC 14
  ldr d0, [x19, #24]
  movz w9, #1
  scvtf d1, w9
  fadd d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_1_p14_finite
  movz w9, #14
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p14_finite:
  str d0, [x19, #24]
  movz w9, #1
  str w9, [x19, #780]
  movz w9, #1
  str w9, [x19, #1036]
  b Lnb_backend_arm_1_p15_op
Lnb_backend_arm_1_p15_op: // original PC 15
  mov w0, #1
  bl _bender_native_poll
  cbz w0, Lnb_backend_arm_1_p15_polled
  movz w9, #15
  str w9, [x19, #1280]
  movz w9, #2
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p15_polled:
  b Lnb_backend_arm_1_p3_op
Lnb_backend_arm_1_return:
  ldr x19, [sp, #16]
  ldp x29, x30, [sp], #32
  ret
