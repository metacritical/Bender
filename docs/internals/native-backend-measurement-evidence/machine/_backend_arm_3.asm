1000c2ac0: a9be7bfd stp	x29, x30, [sp, #-0x20]!
1000c2ac4: 910003fd mov	x29, sp
1000c2ac8: f9000bf3 str	x19, [sp, #0x10]
1000c2acc: aa0003f3 mov	x19, x0
1000c2ad0: 14000001 b	0x1000c2ad4 <_backend_arm_3+0x14>
1000c2ad4: fd401260 ldr	d0, [x19, #0x20]
1000c2ad8: fd400261 ldr	d1, [x19]
1000c2adc: 1e612000 fcmp	d0, d1
1000c2ae0: 1a9f57e9 cset	w9, mi
1000c2ae4: b9021a69 str	w9, [x19, #0x218]
1000c2ae8: 52800049 mov	w9, #0x2                ; =2
1000c2aec: b9031a69 str	w9, [x19, #0x318]
1000c2af0: 52800029 mov	w9, #0x1                ; =1
1000c2af4: b9041a69 str	w9, [x19, #0x418]
1000c2af8: 14000001 b	0x1000c2afc <_backend_arm_3+0x3c>
1000c2afc: b9421a69 ldr	w9, [x19, #0x218]
1000c2b00: 350000c9 cbnz	w9, 0x1000c2b18 <_backend_arm_3+0x58>
1000c2b04: 528001a9 mov	w9, #0xd                ; =13
1000c2b08: b9050269 str	w9, [x19, #0x500]
1000c2b0c: 52800009 mov	w9, #0x0                ; =0
1000c2b10: b9050669 str	w9, [x19, #0x504]
1000c2b14: 14000068 b	0x1000c2cb4 <_backend_arm_3+0x1f4>
1000c2b18: 14000001 b	0x1000c2b1c <_backend_arm_3+0x5c>
1000c2b1c: fd401260 ldr	d0, [x19, #0x20]
1000c2b20: 52800069 mov	w9, #0x3                ; =3
1000c2b24: 1e620121 scvtf	d1, w9
1000c2b28: 1e612000 fcmp	d0, d1
1000c2b2c: 1a9f57e9 cset	w9, mi
1000c2b30: b9021e69 str	w9, [x19, #0x21c]
1000c2b34: 52800049 mov	w9, #0x2                ; =2
1000c2b38: b9031e69 str	w9, [x19, #0x31c]
1000c2b3c: 52800029 mov	w9, #0x1                ; =1
1000c2b40: b9041e69 str	w9, [x19, #0x41c]
1000c2b44: 14000001 b	0x1000c2b48 <_backend_arm_3+0x88>
1000c2b48: b9421e69 ldr	w9, [x19, #0x21c]
1000c2b4c: 35000049 cbnz	w9, 0x1000c2b54 <_backend_arm_3+0x94>
1000c2b50: 14000029 b	0x1000c2bf4 <_backend_arm_3+0x134>
1000c2b54: 14000001 b	0x1000c2b58 <_backend_arm_3+0x98>
1000c2b58: fd401260 ldr	d0, [x19, #0x20]
1000c2b5c: fd400661 ldr	d1, [x19, #0x8]
1000c2b60: 1e610800 fmul	d0, d0, d1
1000c2b64: 9e660009 fmov	x9, d0
1000c2b68: 9240f929 and	x9, x9, #0x7fffffffffffffff
1000c2b6c: d2effe0a mov	x10, #0x7ff0000000000000 ; =9218868437227405312
1000c2b70: eb0a013f cmp	x9, x10
1000c2b74: 540000c3 b.lo	0x1000c2b8c <_backend_arm_3+0xcc>
1000c2b78: 528000e9 mov	w9, #0x7                ; =7
1000c2b7c: b9050269 str	w9, [x19, #0x500]
1000c2b80: 52800029 mov	w9, #0x1                ; =1
1000c2b84: b9050669 str	w9, [x19, #0x504]
1000c2b88: 1400004b b	0x1000c2cb4 <_backend_arm_3+0x1f4>
1000c2b8c: fd000e60 str	d0, [x19, #0x18]
1000c2b90: 52800029 mov	w9, #0x1                ; =1
1000c2b94: b9030e69 str	w9, [x19, #0x30c]
1000c2b98: 52800029 mov	w9, #0x1                ; =1
1000c2b9c: b9040e69 str	w9, [x19, #0x40c]
1000c2ba0: 14000001 b	0x1000c2ba4 <_backend_arm_3+0xe4>
1000c2ba4: fd401660 ldr	d0, [x19, #0x28]
1000c2ba8: fd401261 ldr	d1, [x19, #0x20]
1000c2bac: 1e612800 fadd	d0, d0, d1
1000c2bb0: 9e660009 fmov	x9, d0
1000c2bb4: 9240f929 and	x9, x9, #0x7fffffffffffffff
1000c2bb8: d2effe0a mov	x10, #0x7ff0000000000000 ; =9218868437227405312
1000c2bbc: eb0a013f cmp	x9, x10
1000c2bc0: 540000c3 b.lo	0x1000c2bd8 <_backend_arm_3+0x118>
1000c2bc4: 52800109 mov	w9, #0x8                ; =8
1000c2bc8: b9050269 str	w9, [x19, #0x500]
1000c2bcc: 52800029 mov	w9, #0x1                ; =1
1000c2bd0: b9050669 str	w9, [x19, #0x504]
1000c2bd4: 14000038 b	0x1000c2cb4 <_backend_arm_3+0x1f4>
1000c2bd8: fd001660 str	d0, [x19, #0x28]
1000c2bdc: 52800029 mov	w9, #0x1                ; =1
1000c2be0: b9031669 str	w9, [x19, #0x314]
1000c2be4: 52800029 mov	w9, #0x1                ; =1
1000c2be8: b9041669 str	w9, [x19, #0x414]
1000c2bec: 14000001 b	0x1000c2bf0 <_backend_arm_3+0x130>
1000c2bf0: 14000014 b	0x1000c2c40 <_backend_arm_3+0x180>
1000c2bf4: fd401660 ldr	d0, [x19, #0x28]
1000c2bf8: fd401261 ldr	d1, [x19, #0x20]
1000c2bfc: 1e613800 fsub	d0, d0, d1
1000c2c00: 9e660009 fmov	x9, d0
1000c2c04: 9240f929 and	x9, x9, #0x7fffffffffffffff
1000c2c08: d2effe0a mov	x10, #0x7ff0000000000000 ; =9218868437227405312
1000c2c0c: eb0a013f cmp	x9, x10
1000c2c10: 540000c3 b.lo	0x1000c2c28 <_backend_arm_3+0x168>
1000c2c14: 52800149 mov	w9, #0xa                ; =10
1000c2c18: b9050269 str	w9, [x19, #0x500]
1000c2c1c: 52800029 mov	w9, #0x1                ; =1
1000c2c20: b9050669 str	w9, [x19, #0x504]
1000c2c24: 14000024 b	0x1000c2cb4 <_backend_arm_3+0x1f4>
1000c2c28: fd001660 str	d0, [x19, #0x28]
1000c2c2c: 52800029 mov	w9, #0x1                ; =1
1000c2c30: b9031669 str	w9, [x19, #0x314]
1000c2c34: 52800029 mov	w9, #0x1                ; =1
1000c2c38: b9041669 str	w9, [x19, #0x414]
1000c2c3c: 14000001 b	0x1000c2c40 <_backend_arm_3+0x180>
1000c2c40: fd401260 ldr	d0, [x19, #0x20]
1000c2c44: 52800029 mov	w9, #0x1                ; =1
1000c2c48: 1e620121 scvtf	d1, w9
1000c2c4c: 1e612800 fadd	d0, d0, d1
1000c2c50: 9e660009 fmov	x9, d0
1000c2c54: 9240f929 and	x9, x9, #0x7fffffffffffffff
1000c2c58: d2effe0a mov	x10, #0x7ff0000000000000 ; =9218868437227405312
1000c2c5c: eb0a013f cmp	x9, x10
1000c2c60: 540000c3 b.lo	0x1000c2c78 <_backend_arm_3+0x1b8>
1000c2c64: 52800169 mov	w9, #0xb                ; =11
1000c2c68: b9050269 str	w9, [x19, #0x500]
1000c2c6c: 52800029 mov	w9, #0x1                ; =1
1000c2c70: b9050669 str	w9, [x19, #0x504]
1000c2c74: 14000010 b	0x1000c2cb4 <_backend_arm_3+0x1f4>
1000c2c78: fd001260 str	d0, [x19, #0x20]
1000c2c7c: 52800029 mov	w9, #0x1                ; =1
1000c2c80: b9031269 str	w9, [x19, #0x310]
1000c2c84: 52800029 mov	w9, #0x1                ; =1
1000c2c88: b9041269 str	w9, [x19, #0x410]
1000c2c8c: 14000001 b	0x1000c2c90 <_backend_arm_3+0x1d0>
1000c2c90: 52800020 mov	w0, #0x1                ; =1
1000c2c94: 9400148c bl	0x1000c7ec4 <_bender_native_poll>
1000c2c98: 340000c0 cbz	w0, 0x1000c2cb0 <_backend_arm_3+0x1f0>
1000c2c9c: 52800189 mov	w9, #0xc                ; =12
1000c2ca0: b9050269 str	w9, [x19, #0x500]
1000c2ca4: 52800049 mov	w9, #0x2                ; =2
1000c2ca8: b9050669 str	w9, [x19, #0x504]
1000c2cac: 14000002 b	0x1000c2cb4 <_backend_arm_3+0x1f4>
1000c2cb0: 17ffff89 b	0x1000c2ad4 <_backend_arm_3+0x14>
1000c2cb4: f9400bf3 ldr	x19, [sp, #0x10]
1000c2cb8: a8c27bfd ldp	x29, x30, [sp], #0x20
1000c2cbc: d65f03c0 ret
