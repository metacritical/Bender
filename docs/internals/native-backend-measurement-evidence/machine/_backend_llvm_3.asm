1000c1ca4: 6db93bef stp	d15, d14, [sp, #-0x70]!
1000c1ca8: 6d0133ed stp	d13, d12, [sp, #0x10]
1000c1cac: 6d022beb stp	d11, d10, [sp, #0x20]
1000c1cb0: 6d0323e9 stp	d9, d8, [sp, #0x30]
1000c1cb4: a90457f6 stp	x22, x21, [sp, #0x40]
1000c1cb8: a9054ff4 stp	x20, x19, [sp, #0x50]
1000c1cbc: a9067bfd stp	x29, x30, [sp, #0x60]
1000c1cc0: 910183fd add	x29, sp, #0x60
1000c1cc4: aa0003f3 mov	x19, x0
1000c1cc8: 52800054 mov	w20, #0x2               ; =2
1000c1ccc: 52800035 mov	w21, #0x1               ; =1
1000c1cd0: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1cd4: fd452d08 ldr	d8, [x8, #0xa58]
1000c1cd8: 1e611009 fmov	d9, #3.00000000
1000c1cdc: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1ce0: fd45450a ldr	d10, [x8, #0xa88]
1000c1ce4: 92f00216 mov	x22, #0x7fefffffffffffff ; =9218868437227405311
1000c1ce8: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1cec: fd45610b ldr	d11, [x8, #0xac0]
1000c1cf0: 1e6e100c fmov	d12, #1.00000000
1000c1cf4: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1cf8: fd45410d ldr	d13, [x8, #0xa80]
1000c1cfc: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1d00: fd45390e ldr	d14, [x8, #0xa70]
1000c1d04: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1d08: fd45350f ldr	d15, [x8, #0xa68]
1000c1d0c: fd401260 ldr	d0, [x19, #0x20]
1000c1d10: fd400261 ldr	d1, [x19]
1000c1d14: 1e612000 fcmp	d0, d1
1000c1d18: 1a9f57e8 cset	w8, mi
1000c1d1c: b9021a68 str	w8, [x19, #0x218]
1000c1d20: b9031a74 str	w20, [x19, #0x318]
1000c1d24: b9041a75 str	w21, [x19, #0x418]
1000c1d28: 54000685 b.pl	0x1000c1df8 <_backend_llvm_3+0x154>
1000c1d2c: 1e692000 fcmp	d0, d9
1000c1d30: 1a9f57e8 cset	w8, mi
1000c1d34: b9021e68 str	w8, [x19, #0x21c]
1000c1d38: b9031e74 str	w20, [x19, #0x31c]
1000c1d3c: b9041e75 str	w21, [x19, #0x41c]
1000c1d40: 54000225 b.pl	0x1000c1d84 <_backend_llvm_3+0xe0>
1000c1d44: fd400661 ldr	d1, [x19, #0x8]
1000c1d48: 1e610801 fmul	d1, d0, d1
1000c1d4c: 9e660028 fmov	x8, d1
1000c1d50: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1d54: eb16011f cmp	x8, x22
1000c1d58: 5400046c b.gt	0x1000c1de4 <_backend_llvm_3+0x140>
1000c1d5c: fd000e61 str	d1, [x19, #0x18]
1000c1d60: b9030e75 str	w21, [x19, #0x30c]
1000c1d64: b9040e75 str	w21, [x19, #0x40c]
1000c1d68: fd401661 ldr	d1, [x19, #0x28]
1000c1d6c: 1e612801 fadd	d1, d0, d1
1000c1d70: 9e660028 fmov	x8, d1
1000c1d74: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1d78: eb16011f cmp	x8, x22
1000c1d7c: 5400010d b.le	0x1000c1d9c <_backend_llvm_3+0xf8>
1000c1d80: 1400001d b	0x1000c1df4 <_backend_llvm_3+0x150>
1000c1d84: fd401661 ldr	d1, [x19, #0x28]
1000c1d88: 1e603821 fsub	d1, d1, d0
1000c1d8c: 9e660028 fmov	x8, d1
1000c1d90: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1d94: eb16011f cmp	x8, x22
1000c1d98: 540002ac b.gt	0x1000c1dec <_backend_llvm_3+0x148>
1000c1d9c: fd001661 str	d1, [x19, #0x28]
1000c1da0: b9031675 str	w21, [x19, #0x314]
1000c1da4: b9041675 str	w21, [x19, #0x414]
1000c1da8: 1e6c2800 fadd	d0, d0, d12
1000c1dac: 9e660008 fmov	x8, d0
1000c1db0: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1db4: eb16011f cmp	x8, x22
1000c1db8: 5400012c b.gt	0x1000c1ddc <_backend_llvm_3+0x138>
1000c1dbc: fd001260 str	d0, [x19, #0x20]
1000c1dc0: b9031275 str	w21, [x19, #0x310]
1000c1dc4: b9041275 str	w21, [x19, #0x410]
1000c1dc8: 52800020 mov	w0, #0x1                ; =1
1000c1dcc: 9400183e bl	0x1000c7ec4 <_bender_native_poll>
1000c1dd0: 34fff9e0 cbz	w0, 0x1000c1d0c <_backend_llvm_3+0x68>
1000c1dd4: 4eae1dc8 mov.16b	v8, v14
1000c1dd8: 14000008 b	0x1000c1df8 <_backend_llvm_3+0x154>
1000c1ddc: 4ead1da8 mov.16b	v8, v13
1000c1de0: 14000006 b	0x1000c1df8 <_backend_llvm_3+0x154>
1000c1de4: 4eaa1d48 mov.16b	v8, v10
1000c1de8: 14000004 b	0x1000c1df8 <_backend_llvm_3+0x154>
1000c1dec: 4eaf1de8 mov.16b	v8, v15
1000c1df0: 14000002 b	0x1000c1df8 <_backend_llvm_3+0x154>
1000c1df4: 4eab1d68 mov.16b	v8, v11
1000c1df8: fd028268 str	d8, [x19, #0x500]
1000c1dfc: a9467bfd ldp	x29, x30, [sp, #0x60]
1000c1e00: a9454ff4 ldp	x20, x19, [sp, #0x50]
1000c1e04: a94457f6 ldp	x22, x21, [sp, #0x40]
1000c1e08: 6d4323e9 ldp	d9, d8, [sp, #0x30]
1000c1e0c: 6d422beb ldp	d11, d10, [sp, #0x20]
1000c1e10: 6d4133ed ldp	d13, d12, [sp, #0x10]
1000c1e14: 6cc73bef ldp	d15, d14, [sp], #0x70
1000c1e18: d65f03c0 ret
