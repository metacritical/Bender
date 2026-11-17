1000c288c: a9be7bfd stp	x29, x30, [sp, #-0x20]!
1000c2890: 910003fd mov	x29, sp
1000c2894: f9000bf3 str	x19, [sp, #0x10]
1000c2898: aa0003f3 mov	x19, x0
1000c289c: 14000001 b	0x1000c28a0 <_backend_arm_2+0x14>
1000c28a0: fd401660 ldr	d0, [x19, #0x28]
1000c28a4: fd400261 ldr	d1, [x19]
1000c28a8: 1e612000 fcmp	d0, d1
1000c28ac: 1a9f57e9 cset	w9, mi
1000c28b0: b9021a69 str	w9, [x19, #0x218]
1000c28b4: 52800049 mov	w9, #0x2                ; =2
1000c28b8: b9031a69 str	w9, [x19, #0x318]
1000c28bc: 52800029 mov	w9, #0x1                ; =1
1000c28c0: b9041a69 str	w9, [x19, #0x418]
1000c28c4: 14000001 b	0x1000c28c8 <_backend_arm_2+0x3c>
1000c28c8: b9421a69 ldr	w9, [x19, #0x218]
1000c28cc: 350000c9 cbnz	w9, 0x1000c28e4 <_backend_arm_2+0x58>
1000c28d0: 528001e9 mov	w9, #0xf                ; =15
1000c28d4: b9050269 str	w9, [x19, #0x500]
1000c28d8: 52800009 mov	w9, #0x0                ; =0
1000c28dc: b9050669 str	w9, [x19, #0x504]
1000c28e0: 14000075 b	0x1000c2ab4 <_backend_arm_2+0x228>
1000c28e4: 14000001 b	0x1000c28e8 <_backend_arm_2+0x5c>
1000c28e8: fd401660 ldr	d0, [x19, #0x28]
1000c28ec: fd400e61 ldr	d1, [x19, #0x18]
1000c28f0: 1e610800 fmul	d0, d0, d1
1000c28f4: 9e660009 fmov	x9, d0
1000c28f8: 9240f929 and	x9, x9, #0x7fffffffffffffff
1000c28fc: d2effe0a mov	x10, #0x7ff0000000000000 ; =9218868437227405312
1000c2900: eb0a013f cmp	x9, x10
1000c2904: 540000c3 b.lo	0x1000c291c <_backend_arm_2+0x90>
1000c2908: 528000a9 mov	w9, #0x5                ; =5
1000c290c: b9050269 str	w9, [x19, #0x500]
1000c2910: 52800029 mov	w9, #0x1                ; =1
1000c2914: b9050669 str	w9, [x19, #0x504]
1000c2918: 14000067 b	0x1000c2ab4 <_backend_arm_2+0x228>
1000c291c: fd001e60 str	d0, [x19, #0x38]
1000c2920: 52800029 mov	w9, #0x1                ; =1
1000c2924: b9031e69 str	w9, [x19, #0x31c]
1000c2928: 52800029 mov	w9, #0x1                ; =1
1000c292c: b9041e69 str	w9, [x19, #0x41c]
1000c2930: 14000001 b	0x1000c2934 <_backend_arm_2+0xa8>
1000c2934: fd401e60 ldr	d0, [x19, #0x38]
1000c2938: fd002260 str	d0, [x19, #0x40]
1000c293c: 52800029 mov	w9, #0x1                ; =1
1000c2940: b9032269 str	w9, [x19, #0x320]
1000c2944: 52800029 mov	w9, #0x1                ; =1
1000c2948: b9042269 str	w9, [x19, #0x420]
1000c294c: 14000001 b	0x1000c2950 <_backend_arm_2+0xc4>
1000c2950: fd401660 ldr	d0, [x19, #0x28]
1000c2954: fd400a61 ldr	d1, [x19, #0x10]
1000c2958: 1e612000 fcmp	d0, d1
1000c295c: 1a9f57e9 cset	w9, mi
1000c2960: b9022669 str	w9, [x19, #0x224]
1000c2964: 52800049 mov	w9, #0x2                ; =2
1000c2968: b9032669 str	w9, [x19, #0x324]
1000c296c: 52800029 mov	w9, #0x1                ; =1
1000c2970: b9042669 str	w9, [x19, #0x424]
1000c2974: 14000001 b	0x1000c2978 <_backend_arm_2+0xec>
1000c2978: b9422669 ldr	w9, [x19, #0x224]
1000c297c: 35000049 cbnz	w9, 0x1000c2984 <_backend_arm_2+0xf8>
1000c2980: 14000016 b	0x1000c29d8 <_backend_arm_2+0x14c>
1000c2984: 14000001 b	0x1000c2988 <_backend_arm_2+0xfc>
1000c2988: fd401260 ldr	d0, [x19, #0x20]
1000c298c: fd402261 ldr	d1, [x19, #0x40]
1000c2990: 1e612800 fadd	d0, d0, d1
1000c2994: 9e660009 fmov	x9, d0
1000c2998: 9240f929 and	x9, x9, #0x7fffffffffffffff
1000c299c: d2effe0a mov	x10, #0x7ff0000000000000 ; =9218868437227405312
1000c29a0: eb0a013f cmp	x9, x10
1000c29a4: 540000c3 b.lo	0x1000c29bc <_backend_arm_2+0x130>
1000c29a8: 52800129 mov	w9, #0x9                ; =9
1000c29ac: b9050269 str	w9, [x19, #0x500]
1000c29b0: 52800029 mov	w9, #0x1                ; =1
1000c29b4: b9050669 str	w9, [x19, #0x504]
1000c29b8: 1400003f b	0x1000c2ab4 <_backend_arm_2+0x228>
1000c29bc: fd001260 str	d0, [x19, #0x20]
1000c29c0: 52800029 mov	w9, #0x1                ; =1
1000c29c4: b9031269 str	w9, [x19, #0x310]
1000c29c8: 52800029 mov	w9, #0x1                ; =1
1000c29cc: b9041269 str	w9, [x19, #0x410]
1000c29d0: 14000001 b	0x1000c29d4 <_backend_arm_2+0x148>
1000c29d4: 14000014 b	0x1000c2a24 <_backend_arm_2+0x198>
1000c29d8: fd401260 ldr	d0, [x19, #0x20]
1000c29dc: fd402261 ldr	d1, [x19, #0x40]
1000c29e0: 1e613800 fsub	d0, d0, d1
1000c29e4: 9e660009 fmov	x9, d0
1000c29e8: 9240f929 and	x9, x9, #0x7fffffffffffffff
1000c29ec: d2effe0a mov	x10, #0x7ff0000000000000 ; =9218868437227405312
1000c29f0: eb0a013f cmp	x9, x10
1000c29f4: 540000c3 b.lo	0x1000c2a0c <_backend_arm_2+0x180>
1000c29f8: 52800169 mov	w9, #0xb                ; =11
1000c29fc: b9050269 str	w9, [x19, #0x500]
1000c2a00: 52800029 mov	w9, #0x1                ; =1
1000c2a04: b9050669 str	w9, [x19, #0x504]
1000c2a08: 1400002b b	0x1000c2ab4 <_backend_arm_2+0x228>
1000c2a0c: fd001260 str	d0, [x19, #0x20]
1000c2a10: 52800029 mov	w9, #0x1                ; =1
1000c2a14: b9031269 str	w9, [x19, #0x310]
1000c2a18: 52800029 mov	w9, #0x1                ; =1
1000c2a1c: b9041269 str	w9, [x19, #0x410]
1000c2a20: 14000001 b	0x1000c2a24 <_backend_arm_2+0x198>
1000c2a24: fd400660 ldr	d0, [x19, #0x8]
1000c2a28: fd000e60 str	d0, [x19, #0x18]
1000c2a2c: 52800029 mov	w9, #0x1                ; =1
1000c2a30: b9030e69 str	w9, [x19, #0x30c]
1000c2a34: 52800029 mov	w9, #0x1                ; =1
1000c2a38: b9040e69 str	w9, [x19, #0x40c]
1000c2a3c: 14000001 b	0x1000c2a40 <_backend_arm_2+0x1b4>
1000c2a40: fd401660 ldr	d0, [x19, #0x28]
1000c2a44: 52800029 mov	w9, #0x1                ; =1
1000c2a48: 1e620121 scvtf	d1, w9
1000c2a4c: 1e612800 fadd	d0, d0, d1
1000c2a50: 9e660009 fmov	x9, d0
1000c2a54: 9240f929 and	x9, x9, #0x7fffffffffffffff
1000c2a58: d2effe0a mov	x10, #0x7ff0000000000000 ; =9218868437227405312
1000c2a5c: eb0a013f cmp	x9, x10
1000c2a60: 540000c3 b.lo	0x1000c2a78 <_backend_arm_2+0x1ec>
1000c2a64: 528001a9 mov	w9, #0xd                ; =13
1000c2a68: b9050269 str	w9, [x19, #0x500]
1000c2a6c: 52800029 mov	w9, #0x1                ; =1
1000c2a70: b9050669 str	w9, [x19, #0x504]
1000c2a74: 14000010 b	0x1000c2ab4 <_backend_arm_2+0x228>
1000c2a78: fd001660 str	d0, [x19, #0x28]
1000c2a7c: 52800029 mov	w9, #0x1                ; =1
1000c2a80: b9031669 str	w9, [x19, #0x314]
1000c2a84: 52800029 mov	w9, #0x1                ; =1
1000c2a88: b9041669 str	w9, [x19, #0x414]
1000c2a8c: 14000001 b	0x1000c2a90 <_backend_arm_2+0x204>
1000c2a90: 52800020 mov	w0, #0x1                ; =1
1000c2a94: 9400150c bl	0x1000c7ec4 <_bender_native_poll>
1000c2a98: 340000c0 cbz	w0, 0x1000c2ab0 <_backend_arm_2+0x224>
1000c2a9c: 528001c9 mov	w9, #0xe                ; =14
1000c2aa0: b9050269 str	w9, [x19, #0x500]
1000c2aa4: 52800049 mov	w9, #0x2                ; =2
1000c2aa8: b9050669 str	w9, [x19, #0x504]
1000c2aac: 14000002 b	0x1000c2ab4 <_backend_arm_2+0x228>
1000c2ab0: 17ffff7c b	0x1000c28a0 <_backend_arm_2+0x14>
1000c2ab4: f9400bf3 ldr	x19, [sp, #0x10]
1000c2ab8: a8c27bfd ldp	x29, x30, [sp], #0x20
1000c2abc: d65f03c0 ret
