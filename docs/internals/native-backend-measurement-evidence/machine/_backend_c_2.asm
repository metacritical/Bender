1000c0ee4: d10243ff sub	sp, sp, #0x90
1000c0ee8: 6d013bef stp	d15, d14, [sp, #0x10]
1000c0eec: 6d0233ed stp	d13, d12, [sp, #0x20]
1000c0ef0: 6d032beb stp	d11, d10, [sp, #0x30]
1000c0ef4: 6d0423e9 stp	d9, d8, [sp, #0x40]
1000c0ef8: a9055ff8 stp	x24, x23, [sp, #0x50]
1000c0efc: a90657f6 stp	x22, x21, [sp, #0x60]
1000c0f00: a9074ff4 stp	x20, x19, [sp, #0x70]
1000c0f04: a9087bfd stp	x29, x30, [sp, #0x80]
1000c0f08: 910203fd add	x29, sp, #0x80
1000c0f0c: aa0003f3 mov	x19, x0
1000c0f10: 52800054 mov	w20, #0x2               ; =2
1000c0f14: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0f18: fd456508 ldr	d8, [x8, #0xac8]
1000c0f1c: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0f20: fd456d09 ldr	d9, [x8, #0xad8]
1000c0f24: 52800035 mov	w21, #0x1               ; =1
1000c0f28: f0000448 adrp	x8, 0x10014b000 <_bender_ffi_type_info+0x38>
1000c0f2c: fd41b10a ldr	d10, [x8, #0x360]
1000c0f30: 92f00216 mov	x22, #0x7fefffffffffffff ; =9218868437227405311
1000c0f34: 0f00042b movi.2s	v11, #0x1
1000c0f38: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0f3c: fd453100 ldr	d0, [x8, #0xa60]
1000c0f40: fd0007e0 str	d0, [sp, #0x8]
1000c0f44: b20003f7 mov	x23, #0x100000001       ; =4294967297
1000c0f48: 1e6e100d fmov	d13, #1.00000000
1000c0f4c: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0f50: fd45510e ldr	d14, [x8, #0xaa0]
1000c0f54: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0f58: fd45690f ldr	d15, [x8, #0xad0]
1000c0f5c: 900000e8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c0f60: fd45410c ldr	d12, [x8, #0xa80]
1000c0f64: fd401660 ldr	d0, [x19, #0x28]
1000c0f68: fd400261 ldr	d1, [x19]
1000c0f6c: 1e612000 fcmp	d0, d1
1000c0f70: 1a9f57e8 cset	w8, mi
1000c0f74: b9021a68 str	w8, [x19, #0x218]
1000c0f78: b9031a74 str	w20, [x19, #0x318]
1000c0f7c: b9041a75 str	w21, [x19, #0x418]
1000c0f80: 540006e5 b.pl	0x1000c105c <_backend_c_2+0x178>
1000c0f84: fd400e61 ldr	d1, [x19, #0x18]
1000c0f88: 1e610801 fmul	d1, d0, d1
1000c0f8c: 9e660028 fmov	x8, d1
1000c0f90: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0f94: eb16011f cmp	x8, x22
1000c0f98: 5400054c b.gt	0x1000c1040 <_backend_c_2+0x15c>
1000c0f9c: b9031e75 str	w21, [x19, #0x31c]
1000c0fa0: b9041e75 str	w21, [x19, #0x41c]
1000c0fa4: 6d038661 stp	d1, d1, [x19, #0x38]
1000c0fa8: fd400a62 ldr	d2, [x19, #0x10]
1000c0fac: 1e622000 fcmp	d0, d2
1000c0fb0: 1a9f57e8 cset	w8, mi
1000c0fb4: b9022668 str	w8, [x19, #0x224]
1000c0fb8: fd01926a str	d10, [x19, #0x320]
1000c0fbc: fd02126b str	d11, [x19, #0x420]
1000c0fc0: fd401262 ldr	d2, [x19, #0x20]
1000c0fc4: 540000e5 b.pl	0x1000c0fe0 <_backend_c_2+0xfc>
1000c0fc8: 1e622821 fadd	d1, d1, d2
1000c0fcc: 9e660028 fmov	x8, d1
1000c0fd0: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0fd4: eb16011f cmp	x8, x22
1000c0fd8: 540000ed b.le	0x1000c0ff4 <_backend_c_2+0x110>
1000c0fdc: 1400001f b	0x1000c1058 <_backend_c_2+0x174>
1000c0fe0: 1e613841 fsub	d1, d2, d1
1000c0fe4: 9e660028 fmov	x8, d1
1000c0fe8: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c0fec: eb16011f cmp	x8, x22
1000c0ff0: 5400030c b.gt	0x1000c1050 <_backend_c_2+0x16c>
1000c0ff4: fd400662 ldr	d2, [x19, #0x8]
1000c0ff8: 6d018662 stp	d2, d1, [x19, #0x18]
1000c0ffc: 910c3268 add	x8, x19, #0x30c
1000c1000: f9000117 str	x23, [x8]
1000c1004: 91103268 add	x8, x19, #0x40c
1000c1008: f9000117 str	x23, [x8]
1000c100c: 1e6d2800 fadd	d0, d0, d13
1000c1010: 9e660008 fmov	x8, d0
1000c1014: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1018: eb16011f cmp	x8, x22
1000c101c: 5400016c b.gt	0x1000c1048 <_backend_c_2+0x164>
1000c1020: fd001660 str	d0, [x19, #0x28]
1000c1024: b9031675 str	w21, [x19, #0x314]
1000c1028: b9041675 str	w21, [x19, #0x414]
1000c102c: 52800020 mov	w0, #0x1                ; =1
1000c1030: 94001ba5 bl	0x1000c7ec4 <_bender_native_poll>
1000c1034: 34fff980 cbz	w0, 0x1000c0f64 <_backend_c_2+0x80>
1000c1038: 4eaf1de8 mov.16b	v8, v15
1000c103c: 14000008 b	0x1000c105c <_backend_c_2+0x178>
1000c1040: 4ea91d28 mov.16b	v8, v9
1000c1044: 14000006 b	0x1000c105c <_backend_c_2+0x178>
1000c1048: 4eae1dc8 mov.16b	v8, v14
1000c104c: 14000004 b	0x1000c105c <_backend_c_2+0x178>
1000c1050: 4eac1d88 mov.16b	v8, v12
1000c1054: 14000002 b	0x1000c105c <_backend_c_2+0x178>
1000c1058: fd4007e8 ldr	d8, [sp, #0x8]
1000c105c: fd028268 str	d8, [x19, #0x500]
1000c1060: a9487bfd ldp	x29, x30, [sp, #0x80]
1000c1064: a9474ff4 ldp	x20, x19, [sp, #0x70]
1000c1068: a94657f6 ldp	x22, x21, [sp, #0x60]
1000c106c: a9455ff8 ldp	x24, x23, [sp, #0x50]
1000c1070: 6d4423e9 ldp	d9, d8, [sp, #0x40]
1000c1074: 6d432beb ldp	d11, d10, [sp, #0x30]
1000c1078: 6d4233ed ldp	d13, d12, [sp, #0x20]
1000c107c: 6d413bef ldp	d15, d14, [sp, #0x10]
1000c1080: 910243ff add	sp, sp, #0x90
1000c1084: d65f03c0 ret
