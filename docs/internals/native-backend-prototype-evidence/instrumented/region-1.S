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
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1328]
  add x9, x9, #1
  str x9, [x19, #1328]
  b Lnb_backend_arm_1_p4_op
Lnb_backend_arm_1_p4_op: // original PC 4
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr w9, [x19, #532]
  cbnz w9, Lnb_backend_arm_1_p4_untaken
  ldr x9, [x19, #1336]
  add x9, x9, #1
  str x9, [x19, #1336]
  movz w9, #16
  str w9, [x19, #1280]
  movz w9, #0
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p4_untaken:
  ldr x9, [x19, #1336]
  add x9, x9, #1
  str x9, [x19, #1336]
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
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1344]
  add x9, x9, #1
  str x9, [x19, #1344]
  b Lnb_backend_arm_1_p6_op
Lnb_backend_arm_1_p6_op: // original PC 6
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr w9, [x19, #536]
  cbnz w9, Lnb_backend_arm_1_p6_untaken
  ldr x9, [x19, #1352]
  add x9, x9, #1
  str x9, [x19, #1352]
  b Lnb_backend_arm_1_p11_op
Lnb_backend_arm_1_p6_untaken:
  ldr x9, [x19, #1352]
  add x9, x9, #1
  str x9, [x19, #1352]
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
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1360]
  add x9, x9, #1
  str x9, [x19, #1360]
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
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1368]
  add x9, x9, #1
  str x9, [x19, #1368]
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
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1376]
  add x9, x9, #1
  str x9, [x19, #1376]
  b Lnb_backend_arm_1_p10_op
Lnb_backend_arm_1_p10_op: // original PC 10
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1384]
  add x9, x9, #1
  str x9, [x19, #1384]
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
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1392]
  add x9, x9, #1
  str x9, [x19, #1392]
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
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1400]
  add x9, x9, #1
  str x9, [x19, #1400]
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
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1408]
  add x9, x9, #1
  str x9, [x19, #1408]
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
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1416]
  add x9, x9, #1
  str x9, [x19, #1416]
  b Lnb_backend_arm_1_p15_op
Lnb_backend_arm_1_p15_op: // original PC 15
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1296]
  add x9, x9, #1
  str x9, [x19, #1296]
  mov w0, #1
  bl _bender_native_poll
  cbz w0, Lnb_backend_arm_1_p15_polled
  movz w9, #15
  str w9, [x19, #1280]
  movz w9, #2
  str w9, [x19, #1284]
  b Lnb_backend_arm_1_return
Lnb_backend_arm_1_p15_polled:
  ldr x9, [x19, #1424]
  add x9, x9, #1
  str x9, [x19, #1424]
  b Lnb_backend_arm_1_p3_op
Lnb_backend_arm_1_return:
  ldr x19, [sp, #16]
  ldp x29, x30, [sp], #32
  ret
