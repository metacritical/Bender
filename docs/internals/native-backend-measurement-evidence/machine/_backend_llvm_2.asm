1000c1b00: d10243ff sub	sp, sp, #0x90
1000c1b04: 6d013bef stp	d15, d14, [sp, #0x10]
1000c1b08: 6d0233ed stp	d13, d12, [sp, #0x20]
1000c1b0c: 6d032beb stp	d11, d10, [sp, #0x30]
1000c1b10: 6d0423e9 stp	d9, d8, [sp, #0x40]
1000c1b14: a9055ff8 stp	x24, x23, [sp, #0x50]
1000c1b18: a90657f6 stp	x22, x21, [sp, #0x60]
1000c1b1c: a9074ff4 stp	x20, x19, [sp, #0x70]
1000c1b20: a9087bfd stp	x29, x30, [sp, #0x80]
1000c1b24: 910203fd add	x29, sp, #0x80
1000c1b28: aa0003f3 mov	x19, x0
1000c1b2c: 52800054 mov	w20, #0x2               ; =2
1000c1b30: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1b34: fd456508 ldr	d8, [x8, #0xac8]
1000c1b38: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1b3c: fd456d09 ldr	d9, [x8, #0xad8]
1000c1b40: 52800035 mov	w21, #0x1               ; =1
1000c1b44: d0000448 adrp	x8, 0x10014b000 <_bender_ffi_type_info+0x38>
1000c1b48: fd41b10a ldr	d10, [x8, #0x360]
1000c1b4c: 92f00216 mov	x22, #0x7fefffffffffffff ; =9218868437227405311
1000c1b50: 0f00042b movi.2s	v11, #0x1
1000c1b54: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1b58: fd453100 ldr	d0, [x8, #0xa60]
1000c1b5c: fd0007e0 str	d0, [sp, #0x8]
1000c1b60: b20003f7 mov	x23, #0x100000001       ; =4294967297
1000c1b64: 1e6e100d fmov	d13, #1.00000000
1000c1b68: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1b6c: fd45510e ldr	d14, [x8, #0xaa0]
1000c1b70: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1b74: fd45690f ldr	d15, [x8, #0xad0]
1000c1b78: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1b7c: fd45410c ldr	d12, [x8, #0xa80]
1000c1b80: fd401660 ldr	d0, [x19, #0x28]
1000c1b84: fd400261 ldr	d1, [x19]
1000c1b88: 1e612000 fcmp	d0, d1
1000c1b8c: 1a9f57e8 cset	w8, mi
1000c1b90: b9021a68 str	w8, [x19, #0x218]
1000c1b94: b9031a74 str	w20, [x19, #0x318]
1000c1b98: b9041a75 str	w21, [x19, #0x418]
1000c1b9c: 540006e5 b.pl	0x1000c1c78 <_backend_llvm_2+0x178>
1000c1ba0: fd400e61 ldr	d1, [x19, #0x18]
1000c1ba4: 1e610801 fmul	d1, d0, d1
1000c1ba8: 9e660028 fmov	x8, d1
1000c1bac: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1bb0: eb16011f cmp	x8, x22
1000c1bb4: 5400054c b.gt	0x1000c1c5c <_backend_llvm_2+0x15c>
1000c1bb8: b9031e75 str	w21, [x19, #0x31c]
1000c1bbc: b9041e75 str	w21, [x19, #0x41c]
1000c1bc0: 6d038661 stp	d1, d1, [x19, #0x38]
1000c1bc4: fd400a62 ldr	d2, [x19, #0x10]
1000c1bc8: 1e622000 fcmp	d0, d2
1000c1bcc: 1a9f57e8 cset	w8, mi
1000c1bd0: b9022668 str	w8, [x19, #0x224]
1000c1bd4: fd01926a str	d10, [x19, #0x320]
1000c1bd8: fd02126b str	d11, [x19, #0x420]
1000c1bdc: fd401262 ldr	d2, [x19, #0x20]
1000c1be0: 540000e5 b.pl	0x1000c1bfc <_backend_llvm_2+0xfc>
1000c1be4: 1e622821 fadd	d1, d1, d2
1000c1be8: 9e660028 fmov	x8, d1
1000c1bec: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1bf0: eb16011f cmp	x8, x22
1000c1bf4: 540000ed b.le	0x1000c1c10 <_backend_llvm_2+0x110>
1000c1bf8: 1400001f b	0x1000c1c74 <_backend_llvm_2+0x174>
1000c1bfc: 1e613841 fsub	d1, d2, d1
1000c1c00: 9e660028 fmov	x8, d1
1000c1c04: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1c08: eb16011f cmp	x8, x22
1000c1c0c: 5400030c b.gt	0x1000c1c6c <_backend_llvm_2+0x16c>
1000c1c10: fd400662 ldr	d2, [x19, #0x8]
1000c1c14: 6d018662 stp	d2, d1, [x19, #0x18]
1000c1c18: 910c3268 add	x8, x19, #0x30c
1000c1c1c: f9000117 str	x23, [x8]
1000c1c20: 91103268 add	x8, x19, #0x40c
1000c1c24: f9000117 str	x23, [x8]
1000c1c28: 1e6d2800 fadd	d0, d0, d13
1000c1c2c: 9e660008 fmov	x8, d0
1000c1c30: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1c34: eb16011f cmp	x8, x22
1000c1c38: 5400016c b.gt	0x1000c1c64 <_backend_llvm_2+0x164>
1000c1c3c: fd001660 str	d0, [x19, #0x28]
1000c1c40: b9031675 str	w21, [x19, #0x314]
1000c1c44: b9041675 str	w21, [x19, #0x414]
1000c1c48: 52800020 mov	w0, #0x1                ; =1
1000c1c4c: 9400189e bl	0x1000c7ec4 <_bender_native_poll>
1000c1c50: 34fff980 cbz	w0, 0x1000c1b80 <_backend_llvm_2+0x80>
1000c1c54: 4eaf1de8 mov.16b	v8, v15
1000c1c58: 14000008 b	0x1000c1c78 <_backend_llvm_2+0x178>
1000c1c5c: 4ea91d28 mov.16b	v8, v9
1000c1c60: 14000006 b	0x1000c1c78 <_backend_llvm_2+0x178>
1000c1c64: 4eae1dc8 mov.16b	v8, v14
1000c1c68: 14000004 b	0x1000c1c78 <_backend_llvm_2+0x178>
1000c1c6c: 4eac1d88 mov.16b	v8, v12
1000c1c70: 14000002 b	0x1000c1c78 <_backend_llvm_2+0x178>
1000c1c74: fd4007e8 ldr	d8, [sp, #0x8]
1000c1c78: fd028268 str	d8, [x19, #0x500]
1000c1c7c: a9487bfd ldp	x29, x30, [sp, #0x80]
1000c1c80: a9474ff4 ldp	x20, x19, [sp, #0x70]
1000c1c84: a94657f6 ldp	x22, x21, [sp, #0x60]
1000c1c88: a9455ff8 ldp	x24, x23, [sp, #0x50]
1000c1c8c: 6d4423e9 ldp	d9, d8, [sp, #0x40]
1000c1c90: 6d432beb ldp	d11, d10, [sp, #0x30]
1000c1c94: 6d4233ed ldp	d13, d12, [sp, #0x20]
1000c1c98: 6d413bef ldp	d15, d14, [sp, #0x10]
1000c1c9c: 910243ff add	sp, sp, #0x90
1000c1ca0: d65f03c0 ret
