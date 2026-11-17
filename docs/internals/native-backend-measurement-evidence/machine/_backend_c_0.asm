1000c0b24: d10203ff sub	sp, sp, #0x80
1000c0b28: 6d013bef stp	d15, d14, [sp, #0x10]
1000c0b2c: 6d0233ed stp	d13, d12, [sp, #0x20]
1000c0b30: 6d032beb stp	d11, d10, [sp, #0x30]
1000c0b34: 6d0423e9 stp	d9, d8, [sp, #0x40]
1000c0b38: a90557f6 stp	x22, x21, [sp, #0x50]
1000c0b3c: a9064ff4 stp	x20, x19, [sp, #0x60]
1000c0b40: a9077bfd stp	x29, x30, [sp, #0x70]
1000c0b44: 9101c3fd add	x29, sp, #0x70
1000c0b48: aa0003f3 mov	x19, x0
1000c0b4c: 52800054 mov	w20, #0x2               ; =2
1000c0b50: 52800035 mov	w21, #0x1               ; =1
1000c0b54: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0b58: fd452d08 ldr	d8, [x8, #0xa58]
1000c0b5c: 1e611009 fmov	d9, #3.00000000
1000c0b60: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0b64: fd453d00 ldr	d0, [x8, #0xa78]
1000c0b68: fd0007e0 str	d0, [sp, #0x8]
1000c0b6c: 92f00216 mov	x22, #0x7fefffffffffffff ; =9218868437227405311
1000c0b70: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0b74: fd45450b ldr	d11, [x8, #0xa88]
1000c0b78: 1e6e100c fmov	d12, #1.00000000
1000c0b7c: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0b80: fd45410d ldr	d13, [x8, #0xa80]
1000c0b84: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0b88: fd45390e ldr	d14, [x8, #0xa70]
1000c0b8c: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0b90: fd45310f ldr	d15, [x8, #0xa60]
1000c0b94: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0b98: fd45350a ldr	d10, [x8, #0xa68]
1000c0b9c: fd400e60 ldr	d0, [x19, #0x18]
1000c0ba0: fd400261 ldr	d1, [x19]
1000c0ba4: 1e612000 fcmp	d0, d1
1000c0ba8: 1a9f57e8 cset	w8, mi
1000c0bac: b9021268 str	w8, [x19, #0x210]
1000c0bb0: b9031274 str	w20, [x19, #0x310]
1000c0bb4: b9041275 str	w21, [x19, #0x410]
1000c0bb8: 54000765 b.pl	0x1000c0ca4 <_backend_c_0+0x180>
1000c0bbc: 1e692000 fcmp	d0, d9
1000c0bc0: 1a9f57e8 cset	w8, mi
1000c0bc4: b9021668 str	w8, [x19, #0x214]
1000c0bc8: b9031674 str	w20, [x19, #0x314]
1000c0bcc: b9041675 str	w21, [x19, #0x414]
1000c0bd0: fd400661 ldr	d1, [x19, #0x8]
1000c0bd4: 1e610801 fmul	d1, d0, d1
1000c0bd8: 9e660028 fmov	x8, d1
1000c0bdc: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0be0: 540001a5 b.pl	0x1000c0c14 <_backend_c_0+0xf0>
1000c0be4: eb16011f cmp	x8, x22
1000c0be8: 5400054c b.gt	0x1000c0c90 <_backend_c_0+0x16c>
1000c0bec: fd001a61 str	d1, [x19, #0x30]
1000c0bf0: b9031a75 str	w21, [x19, #0x318]
1000c0bf4: b9041a75 str	w21, [x19, #0x418]
1000c0bf8: fd400a62 ldr	d2, [x19, #0x10]
1000c0bfc: 1e612841 fadd	d1, d2, d1
1000c0c00: 9e660028 fmov	x8, d1
1000c0c04: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0c08: eb16011f cmp	x8, x22
1000c0c0c: 540001ad b.le	0x1000c0c40 <_backend_c_0+0x11c>
1000c0c10: 14000024 b	0x1000c0ca0 <_backend_c_0+0x17c>
1000c0c14: eb16011f cmp	x8, x22
1000c0c18: 5400038c b.gt	0x1000c0c88 <_backend_c_0+0x164>
1000c0c1c: fd001a61 str	d1, [x19, #0x30]
1000c0c20: b9031a75 str	w21, [x19, #0x318]
1000c0c24: b9041a75 str	w21, [x19, #0x418]
1000c0c28: fd400a62 ldr	d2, [x19, #0x10]
1000c0c2c: 1e613841 fsub	d1, d2, d1
1000c0c30: 9e660028 fmov	x8, d1
1000c0c34: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0c38: eb16011f cmp	x8, x22
1000c0c3c: 540002ec b.gt	0x1000c0c98 <_backend_c_0+0x174>
1000c0c40: fd000a61 str	d1, [x19, #0x10]
1000c0c44: b9030a75 str	w21, [x19, #0x308]
1000c0c48: b9040a75 str	w21, [x19, #0x408]
1000c0c4c: 1e6c2800 fadd	d0, d0, d12
1000c0c50: 9e660008 fmov	x8, d0
1000c0c54: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0c58: eb16011f cmp	x8, x22
1000c0c5c: 5400012c b.gt	0x1000c0c80 <_backend_c_0+0x15c>
1000c0c60: fd000e60 str	d0, [x19, #0x18]
1000c0c64: b9030e75 str	w21, [x19, #0x30c]
1000c0c68: b9040e75 str	w21, [x19, #0x40c]
1000c0c6c: 52800020 mov	w0, #0x1                ; =1
1000c0c70: 94001c95 bl	0x1000c7ec4 <_bender_native_poll>
1000c0c74: 34fff940 cbz	w0, 0x1000c0b9c <_backend_c_0+0x78>
1000c0c78: 4eae1dc8 mov.16b	v8, v14
1000c0c7c: 1400000a b	0x1000c0ca4 <_backend_c_0+0x180>
1000c0c80: 4ead1da8 mov.16b	v8, v13
1000c0c84: 14000008 b	0x1000c0ca4 <_backend_c_0+0x180>
1000c0c88: 4eaf1de8 mov.16b	v8, v15
1000c0c8c: 14000006 b	0x1000c0ca4 <_backend_c_0+0x180>
1000c0c90: fd4007e8 ldr	d8, [sp, #0x8]
1000c0c94: 14000004 b	0x1000c0ca4 <_backend_c_0+0x180>
1000c0c98: 4eaa1d48 mov.16b	v8, v10
1000c0c9c: 14000002 b	0x1000c0ca4 <_backend_c_0+0x180>
1000c0ca0: 4eab1d68 mov.16b	v8, v11
1000c0ca4: fd028268 str	d8, [x19, #0x500]
1000c0ca8: a9477bfd ldp	x29, x30, [sp, #0x70]
1000c0cac: a9464ff4 ldp	x20, x19, [sp, #0x60]
1000c0cb0: a94557f6 ldp	x22, x21, [sp, #0x50]
1000c0cb4: 6d4423e9 ldp	d9, d8, [sp, #0x40]
1000c0cb8: 6d432beb ldp	d11, d10, [sp, #0x30]
1000c0cbc: 6d4233ed ldp	d13, d12, [sp, #0x20]
1000c0cc0: 6d413bef ldp	d15, d14, [sp, #0x10]
1000c0cc4: 910203ff add	sp, sp, #0x80
1000c0cc8: d65f03c0 ret
