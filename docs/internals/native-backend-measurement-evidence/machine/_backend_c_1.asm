1000c0ccc: d10243ff sub	sp, sp, #0x90
1000c0cd0: 6d023bef stp	d15, d14, [sp, #0x20]
1000c0cd4: 6d0333ed stp	d13, d12, [sp, #0x30]
1000c0cd8: 6d042beb stp	d11, d10, [sp, #0x40]
1000c0cdc: 6d0523e9 stp	d9, d8, [sp, #0x50]
1000c0ce0: a90657f6 stp	x22, x21, [sp, #0x60]
1000c0ce4: a9074ff4 stp	x20, x19, [sp, #0x70]
1000c0ce8: a9087bfd stp	x29, x30, [sp, #0x80]
1000c0cec: 910203fd add	x29, sp, #0x80
1000c0cf0: aa0003f3 mov	x19, x0
1000c0cf4: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0cf8: fd454d08 ldr	d8, [x8, #0xa98]
1000c0cfc: 52800054 mov	w20, #0x2               ; =2
1000c0d00: 52800035 mov	w21, #0x1               ; =1
1000c0d04: 1e611009 fmov	d9, #3.00000000
1000c0d08: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0d0c: fd454500 ldr	d0, [x8, #0xa88]
1000c0d10: fd000fe0 str	d0, [sp, #0x18]
1000c0d14: 92f00216 mov	x22, #0x7fefffffffffffff ; =9218868437227405311
1000c0d18: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0d1c: fd456100 ldr	d0, [x8, #0xac0]
1000c0d20: fd000be0 str	d0, [sp, #0x10]
1000c0d24: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0d28: fd453100 ldr	d0, [x8, #0xa60]
1000c0d2c: fd0007e0 str	d0, [sp, #0x8]
1000c0d30: 1e6e100d fmov	d13, #1.00000000
1000c0d34: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0d38: fd455d0e ldr	d14, [x8, #0xab8]
1000c0d3c: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0d40: fd45590f ldr	d15, [x8, #0xab0]
1000c0d44: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0d48: fd45410a ldr	d10, [x8, #0xa80]
1000c0d4c: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0d50: fd45550b ldr	d11, [x8, #0xaa8]
1000c0d54: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0d58: fd45510c ldr	d12, [x8, #0xaa0]
1000c0d5c: fd400e60 ldr	d0, [x19, #0x18]
1000c0d60: fd400261 ldr	d1, [x19]
1000c0d64: 1e612000 fcmp	d0, d1
1000c0d68: 1a9f57e8 cset	w8, mi
1000c0d6c: b9021668 str	w8, [x19, #0x214]
1000c0d70: b9031674 str	w20, [x19, #0x314]
1000c0d74: b9041675 str	w21, [x19, #0x414]
1000c0d78: 54000a25 b.pl	0x1000c0ebc <_backend_c_1+0x1f0>
1000c0d7c: 1e692000 fcmp	d0, d9
1000c0d80: 1a9f57e8 cset	w8, mi
1000c0d84: b9021a68 str	w8, [x19, #0x218]
1000c0d88: b9031a74 str	w20, [x19, #0x318]
1000c0d8c: b9041a75 str	w21, [x19, #0x418]
1000c0d90: fd400661 ldr	d1, [x19, #0x8]
1000c0d94: 1e610801 fmul	d1, d0, d1
1000c0d98: 9e660028 fmov	x8, d1
1000c0d9c: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0da0: 540002c5 b.pl	0x1000c0df8 <_backend_c_1+0x12c>
1000c0da4: eb16011f cmp	x8, x22
1000c0da8: 5400078c b.gt	0x1000c0e98 <_backend_c_1+0x1cc>
1000c0dac: fd001e61 str	d1, [x19, #0x38]
1000c0db0: b9031e75 str	w21, [x19, #0x31c]
1000c0db4: b9041e75 str	w21, [x19, #0x41c]
1000c0db8: fd401262 ldr	d2, [x19, #0x20]
1000c0dbc: 1e612841 fadd	d1, d2, d1
1000c0dc0: 9e660028 fmov	x8, d1
1000c0dc4: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0dc8: eb16011f cmp	x8, x22
1000c0dcc: 540006ec b.gt	0x1000c0ea8 <_backend_c_1+0x1dc>
1000c0dd0: fd001261 str	d1, [x19, #0x20]
1000c0dd4: b9031275 str	w21, [x19, #0x310]
1000c0dd8: b9041275 str	w21, [x19, #0x410]
1000c0ddc: fd400a61 ldr	d1, [x19, #0x10]
1000c0de0: 1e612801 fadd	d1, d0, d1
1000c0de4: 9e660028 fmov	x8, d1
1000c0de8: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0dec: eb16011f cmp	x8, x22
1000c0df0: 540002cd b.le	0x1000c0e48 <_backend_c_1+0x17c>
1000c0df4: 14000031 b	0x1000c0eb8 <_backend_c_1+0x1ec>
1000c0df8: eb16011f cmp	x8, x22
1000c0dfc: 540004ac b.gt	0x1000c0e90 <_backend_c_1+0x1c4>
1000c0e00: fd001e61 str	d1, [x19, #0x38]
1000c0e04: b9031e75 str	w21, [x19, #0x31c]
1000c0e08: b9041e75 str	w21, [x19, #0x41c]
1000c0e0c: fd401262 ldr	d2, [x19, #0x20]
1000c0e10: 1e613841 fsub	d1, d2, d1
1000c0e14: 9e660028 fmov	x8, d1
1000c0e18: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0e1c: eb16011f cmp	x8, x22
1000c0e20: 5400040c b.gt	0x1000c0ea0 <_backend_c_1+0x1d4>
1000c0e24: fd001261 str	d1, [x19, #0x20]
1000c0e28: b9031275 str	w21, [x19, #0x310]
1000c0e2c: b9041275 str	w21, [x19, #0x410]
1000c0e30: fd400a61 ldr	d1, [x19, #0x10]
1000c0e34: 1e603821 fsub	d1, d1, d0
1000c0e38: 9e660028 fmov	x8, d1
1000c0e3c: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0e40: eb16011f cmp	x8, x22
1000c0e44: 5400036c b.gt	0x1000c0eb0 <_backend_c_1+0x1e4>
1000c0e48: fd000a61 str	d1, [x19, #0x10]
1000c0e4c: b9030a75 str	w21, [x19, #0x308]
1000c0e50: b9040a75 str	w21, [x19, #0x408]
1000c0e54: 1e6d2800 fadd	d0, d0, d13
1000c0e58: 9e660008 fmov	x8, d0
1000c0e5c: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0e60: eb16011f cmp	x8, x22
1000c0e64: 5400012c b.gt	0x1000c0e88 <_backend_c_1+0x1bc>
1000c0e68: fd000e60 str	d0, [x19, #0x18]
1000c0e6c: b9030e75 str	w21, [x19, #0x30c]
1000c0e70: b9040e75 str	w21, [x19, #0x40c]
1000c0e74: 52800020 mov	w0, #0x1                ; =1
1000c0e78: 94001c13 bl	0x1000c7ec4 <_bender_native_poll>
1000c0e7c: 34fff700 cbz	w0, 0x1000c0d5c <_backend_c_1+0x90>
1000c0e80: 4eaf1de8 mov.16b	v8, v15
1000c0e84: 1400000e b	0x1000c0ebc <_backend_c_1+0x1f0>
1000c0e88: 4eae1dc8 mov.16b	v8, v14
1000c0e8c: 1400000c b	0x1000c0ebc <_backend_c_1+0x1f0>
1000c0e90: 4eaa1d48 mov.16b	v8, v10
1000c0e94: 1400000a b	0x1000c0ebc <_backend_c_1+0x1f0>
1000c0e98: fd400fe8 ldr	d8, [sp, #0x18]
1000c0e9c: 14000008 b	0x1000c0ebc <_backend_c_1+0x1f0>
1000c0ea0: 4eab1d68 mov.16b	v8, v11
1000c0ea4: 14000006 b	0x1000c0ebc <_backend_c_1+0x1f0>
1000c0ea8: fd400be8 ldr	d8, [sp, #0x10]
1000c0eac: 14000004 b	0x1000c0ebc <_backend_c_1+0x1f0>
1000c0eb0: 4eac1d88 mov.16b	v8, v12
1000c0eb4: 14000002 b	0x1000c0ebc <_backend_c_1+0x1f0>
1000c0eb8: fd4007e8 ldr	d8, [sp, #0x8]
1000c0ebc: fd028268 str	d8, [x19, #0x500]
1000c0ec0: a9487bfd ldp	x29, x30, [sp, #0x80]
1000c0ec4: a9474ff4 ldp	x20, x19, [sp, #0x70]
1000c0ec8: a94657f6 ldp	x22, x21, [sp, #0x60]
1000c0ecc: 6d4523e9 ldp	d9, d8, [sp, #0x50]
1000c0ed0: 6d442beb ldp	d11, d10, [sp, #0x40]
1000c0ed4: 6d4333ed ldp	d13, d12, [sp, #0x30]
1000c0ed8: 6d423bef ldp	d15, d14, [sp, #0x20]
1000c0edc: 910243ff add	sp, sp, #0x90
1000c0ee0: d65f03c0 ret
