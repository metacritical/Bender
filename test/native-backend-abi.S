// AI-authored ABI-only fixture for offline native backend differential tests.
// int nb_abi_canary(void (*fn)(State *), State *state, int (*poll)(int));
// Seeds all callee-saved scalar registers and the ABI-preserved low64 of v8..15.
// A malformed SP/FP can crash rather than return false: either is test failure.
.text
.p2align 2
.globl _nb_abi_canary

// Distinct repeated halfwords make every preserved bit observable.
.macro NB_ABI_CONSTANT reg, value
  movz \reg, #\value
  movk \reg, #\value, lsl #16
  movk \reg, #\value, lsl #32
  movk \reg, #\value, lsl #48
.endm

.macro NB_ABI_CHECK_GPR reg, value
  NB_ABI_CONSTANT x9, \value
  cmp \reg, x9
  b.ne Lnb_abi_failure
.endm

.macro NB_ABI_CHECK_FP reg, value
  NB_ABI_CONSTANT x9, \value
  fmov x10, \reg
  cmp x10, x9
  b.ne Lnb_abi_failure
.endm

_nb_abi_canary:
  stp x29, x30, [sp, #-192]!
  mov x29, sp
  stp x19, x20, [sp, #16]
  stp x21, x22, [sp, #32]
  stp x23, x24, [sp, #48]
  stp x25, x26, [sp, #64]
  stp x27, x28, [sp, #80]
  stp d8, d9, [sp, #96]
  stp d10, d11, [sp, #112]
  stp d12, d13, [sp, #128]
  stp d14, d15, [sp, #144]
  stp x0, x1, [sp, #160]
  str x2, [sp, #176]

  NB_ABI_CONSTANT x19, 0x1919
  NB_ABI_CONSTANT x20, 0x2020
  NB_ABI_CONSTANT x21, 0x2121
  NB_ABI_CONSTANT x22, 0x2222
  NB_ABI_CONSTANT x23, 0x2323
  NB_ABI_CONSTANT x24, 0x2424
  NB_ABI_CONSTANT x25, 0x2525
  NB_ABI_CONSTANT x26, 0x2626
  NB_ABI_CONSTANT x27, 0x2727
  NB_ABI_CONSTANT x28, 0x2828
  NB_ABI_CONSTANT x9, 0x0808
  fmov d8, x9
  NB_ABI_CONSTANT x9, 0x0909
  fmov d9, x9
  NB_ABI_CONSTANT x9, 0x1010
  fmov d10, x9
  NB_ABI_CONSTANT x9, 0x1111
  fmov d11, x9
  NB_ABI_CONSTANT x9, 0x1212
  fmov d12, x9
  NB_ABI_CONSTANT x9, 0x1313
  fmov d13, x9
  NB_ABI_CONSTANT x9, 0x1414
  fmov d14, x9
  NB_ABI_CONSTANT x9, 0x1515
  fmov d15, x9

  // fn/state are stack-resident, not hidden in a seeded register.
  ldr x16, [sp, #160]
  ldr x0, [sp, #168]
  ldr x1, [sp, #176] // Optional second argument for the raw-word backend.
  blr x16

  mov x9, sp
  tst x9, #15
  b.ne Lnb_abi_failure
  cmp x29, x9
  b.ne Lnb_abi_failure
  NB_ABI_CHECK_GPR x19, 0x1919
  NB_ABI_CHECK_GPR x20, 0x2020
  NB_ABI_CHECK_GPR x21, 0x2121
  NB_ABI_CHECK_GPR x22, 0x2222
  NB_ABI_CHECK_GPR x23, 0x2323
  NB_ABI_CHECK_GPR x24, 0x2424
  NB_ABI_CHECK_GPR x25, 0x2525
  NB_ABI_CHECK_GPR x26, 0x2626
  NB_ABI_CHECK_GPR x27, 0x2727
  NB_ABI_CHECK_GPR x28, 0x2828
  NB_ABI_CHECK_FP d8, 0x0808
  NB_ABI_CHECK_FP d9, 0x0909
  NB_ABI_CHECK_FP d10, 0x1010
  NB_ABI_CHECK_FP d11, 0x1111
  NB_ABI_CHECK_FP d12, 0x1212
  NB_ABI_CHECK_FP d13, 0x1313
  NB_ABI_CHECK_FP d14, 0x1414
  NB_ABI_CHECK_FP d15, 0x1515
  mov w0, #1
  b Lnb_abi_restore
Lnb_abi_failure:
  mov w0, #0
Lnb_abi_restore:
  ldp x19, x20, [sp, #16]
  ldp x21, x22, [sp, #32]
  ldp x23, x24, [sp, #48]
  ldp x25, x26, [sp, #64]
  ldp x27, x28, [sp, #80]
  ldp d8, d9, [sp, #96]
  ldp d10, d11, [sp, #112]
  ldp d12, d13, [sp, #128]
  ldp d14, d15, [sp, #144]
  ldp x29, x30, [sp], #192
  ret

.purgem NB_ABI_CONSTANT
.purgem NB_ABI_CHECK_GPR
.purgem NB_ABI_CHECK_FP
