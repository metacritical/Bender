// AI-authored generated offline ARM64 backend; original bytecode PCs.
.text
.p2align 2
.globl _backend_arm_5
_backend_arm_5:
  stp x29, x30, [sp, #-32]!
  mov x29, sp
  str x19, [sp, #16]
  mov x19, x0
  b Lnb_backend_arm_5_p0_op
Lnb_backend_arm_5_p0_op: // original PC 0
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
  b Lnb_backend_arm_5_p1_op
Lnb_backend_arm_5_p1_op: // original PC 1
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr w9, [x19, #544]
  cbnz w9, Lnb_backend_arm_5_p1_untaken
  ldr x9, [x19, #1312]
  add x9, x9, #1
  str x9, [x19, #1312]
  movz w9, #14
  str w9, [x19, #1280]
  movz w9, #0
  str w9, [x19, #1284]
  b Lnb_backend_arm_5_return
Lnb_backend_arm_5_p1_untaken:
  ldr x9, [x19, #1312]
  add x9, x9, #1
  str x9, [x19, #1312]
  b Lnb_backend_arm_5_p2_op
Lnb_backend_arm_5_p2_op: // original PC 2
  movz w9, #1
  str w9, [x19, #536]
  movz w9, #2
  str w9, [x19, #792]
  movz w9, #1
  str w9, [x19, #1048]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1320]
  add x9, x9, #1
  str x9, [x19, #1320]
  b Lnb_backend_arm_5_p3_op
Lnb_backend_arm_5_p3_op: // original PC 3
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  b Lnb_backend_arm_5_p3_untaken
  ldr x9, [x19, #1328]
  add x9, x9, #1
  str x9, [x19, #1328]
  b Lnb_backend_arm_5_p4_op
Lnb_backend_arm_5_p3_untaken:
  ldr x9, [x19, #1328]
  add x9, x9, #1
  str x9, [x19, #1328]
  b Lnb_backend_arm_5_p4_op
Lnb_backend_arm_5_p4_op: // original PC 4
  movz w9, #3
  str w9, [x19, #792]
  movz w9, #1
  str w9, [x19, #1048]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1336]
  add x9, x9, #1
  str x9, [x19, #1336]
  b Lnb_backend_arm_5_p5_op
Lnb_backend_arm_5_p5_op: // original PC 5
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  b Lnb_backend_arm_5_p5_untaken
  ldr x9, [x19, #1344]
  add x9, x9, #1
  str x9, [x19, #1344]
  b Lnb_backend_arm_5_p6_op
Lnb_backend_arm_5_p5_untaken:
  ldr x9, [x19, #1344]
  add x9, x9, #1
  str x9, [x19, #1344]
  b Lnb_backend_arm_5_p6_op
Lnb_backend_arm_5_p6_op: // original PC 6
  movz w9, #3
  str w9, [x19, #796]
  movz w9, #1
  str w9, [x19, #1052]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1352]
  add x9, x9, #1
  str x9, [x19, #1352]
  b Lnb_backend_arm_5_p7_op
Lnb_backend_arm_5_p7_op: // original PC 7
  movz w9, #3
  str w9, [x19, #796]
  movz w9, #1
  str w9, [x19, #1052]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1360]
  add x9, x9, #1
  str x9, [x19, #1360]
  b Lnb_backend_arm_5_p8_op
Lnb_backend_arm_5_p8_op: // original PC 8
  movz w9, #1
  str w9, [x19, #536]
  movz w9, #2
  str w9, [x19, #792]
  movz w9, #1
  str w9, [x19, #1048]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1368]
  add x9, x9, #1
  str x9, [x19, #1368]
  b Lnb_backend_arm_5_p9_op
Lnb_backend_arm_5_p9_op: // original PC 9
  ldr w9, [x19, #536]
  str w9, [x19, #540]
  movz w9, #2
  str w9, [x19, #796]
  movz w9, #1
  str w9, [x19, #1052]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1376]
  add x9, x9, #1
  str x9, [x19, #1376]
  b Lnb_backend_arm_5_p10_op
Lnb_backend_arm_5_p10_op: // original PC 10
  ldr d0, [x19, #16]
  ldr d1, [x19, #8]
  fadd d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_5_p10_finite
  movz w9, #10
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_5_return
Lnb_backend_arm_5_p10_finite:
  str d0, [x19, #16]
  movz w9, #1
  str w9, [x19, #776]
  movz w9, #1
  str w9, [x19, #1032]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1384]
  add x9, x9, #1
  str x9, [x19, #1384]
  b Lnb_backend_arm_5_p11_op
Lnb_backend_arm_5_p11_op: // original PC 11
  ldr d0, [x19, #24]
  movz w9, #1
  scvtf d1, w9
  fadd d0, d0, d1
  fmov x9, d0
  and x9, x9, #0x7fffffffffffffff
  movz x10, #0x7ff0, lsl #48
  cmp x9, x10
  b.lo Lnb_backend_arm_5_p11_finite
  movz w9, #11
  str w9, [x19, #1280]
  movz w9, #1
  str w9, [x19, #1284]
  b Lnb_backend_arm_5_return
Lnb_backend_arm_5_p11_finite:
  str d0, [x19, #24]
  movz w9, #1
  str w9, [x19, #780]
  movz w9, #1
  str w9, [x19, #1036]
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr x9, [x19, #1392]
  add x9, x9, #1
  str x9, [x19, #1392]
  b Lnb_backend_arm_5_p12_op
Lnb_backend_arm_5_p12_op: // original PC 12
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
  ldr x9, [x19, #1400]
  add x9, x9, #1
  str x9, [x19, #1400]
  b Lnb_backend_arm_5_p13_op
Lnb_backend_arm_5_p13_op: // original PC 13
  ldr x9, [x19, #1288]
  add x9, x9, #1
  str x9, [x19, #1288]
  ldr w9, [x19, #544]
  cbz w9, Lnb_backend_arm_5_p13_untaken
  ldr x9, [x19, #1296]
  add x9, x9, #1
  str x9, [x19, #1296]
  mov w0, #1
  bl _bender_native_poll
  cbz w0, Lnb_backend_arm_5_p13_polled
  movz w9, #13
  str w9, [x19, #1280]
  movz w9, #2
  str w9, [x19, #1284]
  b Lnb_backend_arm_5_return
Lnb_backend_arm_5_p13_polled:
  ldr x9, [x19, #1408]
  add x9, x9, #1
  str x9, [x19, #1408]
  b Lnb_backend_arm_5_p0_op
Lnb_backend_arm_5_p13_untaken:
  ldr x9, [x19, #1408]
  add x9, x9, #1
  str x9, [x19, #1408]
  movz w9, #14
  str w9, [x19, #1280]
  movz w9, #0
  str w9, [x19, #1284]
  b Lnb_backend_arm_5_return
Lnb_backend_arm_5_return:
  ldr x19, [sp, #16]
  ldp x29, x30, [sp], #32
  ret
