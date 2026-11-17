// AI-authored generated offline ARM64 backend; original bytecode PCs.
.text
.p2align 2
.globl _backend_arm_4
_backend_arm_4:
  stp x29, x30, [sp, #-32]!
  mov x29, sp
  str x19, [sp, #16]
  mov x19, x0
  b Lnb_backend_arm_4_p0_op
Lnb_backend_arm_4_p0_op: // original PC 0
  ldr d0, [x19, #24]
  ldr d1, [x19, #0]
  fcmp d0, d1
  cset w9, mi
  str w9, [x19, #544]
  movz w9, #2
  str w9, [x19, #800]
  movz w9, #1
  str w9, [x19, #1056]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1304]
  add x9, x9, #1
  str x9, [x19, #1304]
  b Lnb_backend_arm_4_p1_op
Lnb_backend_arm_4_p1_op: // original PC 1
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr w9, [x19, #544]
  cbnz w9, Lnb_backend_arm_4_p1_untaken
  ldr x9, [x19, #1312]
  add x9, x9, #1
  str x9, [x19, #1312]
  movz w9, #10
  str w9, [x19, #1280]
  movz w9, #0
  str w9, [x19, #1284]
  b Lnb_backend_arm_4_return
Lnb_backend_arm_4_p1_untaken:
  ldr x9, [x19, #1312]
  add x9, x9, #1
  str x9, [x19, #1312]
  b Lnb_backend_arm_4_p2_op
Lnb_backend_arm_4_p2_op: // original PC 2
  ldr d0, [x19, #8]
  str d0, [x19, #48]
  movz w9, #1
  str w9, [x19, #792]
  movz w9, #1
  str w9, [x19, #1048]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1320]
  add x9, x9, #1
  str x9, [x19, #1320]
  b Lnb_backend_arm_4_p3_op
Lnb_backend_arm_4_p3_op: // original PC 3
  ldr d0, [x19, #48]
  str d0, [x19, #56]
  movz w9, #1
  str w9, [x19, #796]
  movz w9, #1
  str w9, [x19, #1052]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1328]
  add x9, x9, #1
  str x9, [x19, #1328]
  b Lnb_backend_arm_4_p4_op
Lnb_backend_arm_4_p4_op: // original PC 4
  ldr d0, [x19, #56]
  str d0, [x19, #56]
  movz w9, #1
  str w9, [x19, #796]
  movz w9, #1
  str w9, [x19, #1052]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1336]
  add x9, x9, #1
  str x9, [x19, #1336]
  b Lnb_backend_arm_4_p5_op
Lnb_backend_arm_4_p5_op: // original PC 5
  ldr d0, [x19, #56]
  str d0, [x19, #56]
  movz w9, #1
  str w9, [x19, #796]
  movz w9, #1
  str w9, [x19, #1052]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1344]
  add x9, x9, #1
  str x9, [x19, #1344]
  b Lnb_backend_arm_4_p6_op
Lnb_backend_arm_4_p6_op: // original PC 6
  ldr d0, [x19, #24]
  ldr d1, [x19, #56]
  fmul d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_4_p6_finite
  movz w9, #6
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_4_return
Lnb_backend_arm_4_p6_finite:
  str d0, [x19, #40]
  movz w9, #1
  str w9, [x19, #788]
  movz w9, #1
  str w9, [x19, #1044]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1352]
  add x9, x9, #1
  str x9, [x19, #1352]
  b Lnb_backend_arm_4_p7_op
Lnb_backend_arm_4_p7_op: // original PC 7
  ldr d0, [x19, #16]
  ldr d1, [x19, #40]
  fadd d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_4_p7_finite
  movz w9, #7
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_4_return
Lnb_backend_arm_4_p7_finite:
  str d0, [x19, #16]
  movz w9, #1
  str w9, [x19, #776]
  movz w9, #1
  str w9, [x19, #1032]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1360]
  add x9, x9, #1
  str x9, [x19, #1360]
  b Lnb_backend_arm_4_p8_op
Lnb_backend_arm_4_p8_op: // original PC 8
  ldr d0, [x19, #24]
  movz w9, #1
  scvtf d1, w9
  fadd d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_4_p8_finite
  movz w9, #8
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_4_return
Lnb_backend_arm_4_p8_finite:
  str d0, [x19, #24]
  movz w9, #1
  str w9, [x19, #780]
  movz w9, #1
  str w9, [x19, #1036]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1368]
  add x9, x9, #1
  str x9, [x19, #1368]
  b Lnb_backend_arm_4_p9_op
Lnb_backend_arm_4_p9_op: // original PC 9
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1296]
  add x9, x9, #1
  str x9, [x19, #1296]
  mov w0, #1
  bl _bender_native_poll
  cbz w0, Lnb_backend_arm_4_p9_polled
  movz w9, #9
  str w9, [x19, #1280]
  movz w9, #2
  str w9, [x19, #1284]
  b Lnb_backend_arm_4_return
Lnb_backend_arm_4_p9_polled:
  ldr x9, [x19, #1376]
  add x9, x9, #1
  str x9, [x19, #1376]
  b Lnb_backend_arm_4_p0_op
Lnb_backend_arm_4_return:
  ldr x19, [sp, #16]
  ldp x29, x30, [sp], #32
  ret
