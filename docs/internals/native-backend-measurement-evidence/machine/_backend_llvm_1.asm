1000c18e8: d10243ff sub	sp, sp, #0x90
1000c18ec: 6d023bef stp	d15, d14, [sp, #0x20]
1000c18f0: 6d0333ed stp	d13, d12, [sp, #0x30]
1000c18f4: 6d042beb stp	d11, d10, [sp, #0x40]
1000c18f8: 6d0523e9 stp	d9, d8, [sp, #0x50]
1000c18fc: a90657f6 stp	x22, x21, [sp, #0x60]
1000c1900: a9074ff4 stp	x20, x19, [sp, #0x70]
1000c1904: a9087bfd stp	x29, x30, [sp, #0x80]
1000c1908: 910203fd add	x29, sp, #0x80
1000c190c: aa0003f3 mov	x19, x0
1000c1910: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1914: fd454d08 ldr	d8, [x8, #0xa98]
1000c1918: 52800054 mov	w20, #0x2               ; =2
1000c191c: 52800035 mov	w21, #0x1               ; =1
1000c1920: 1e611009 fmov	d9, #3.00000000
1000c1924: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1928: fd454500 ldr	d0, [x8, #0xa88]
1000c192c: fd000fe0 str	d0, [sp, #0x18]
1000c1930: 92f00216 mov	x22, #0x7fefffffffffffff ; =9218868437227405311
1000c1934: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1938: fd456100 ldr	d0, [x8, #0xac0]
1000c193c: fd000be0 str	d0, [sp, #0x10]
1000c1940: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1944: fd453100 ldr	d0, [x8, #0xa60]
1000c1948: fd0007e0 str	d0, [sp, #0x8]
1000c194c: 1e6e100d fmov	d13, #1.00000000
1000c1950: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1954: fd455d0e ldr	d14, [x8, #0xab8]
1000c1958: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c195c: fd45590f ldr	d15, [x8, #0xab0]
1000c1960: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1964: fd45410a ldr	d10, [x8, #0xa80]
1000c1968: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c196c: fd45550b ldr	d11, [x8, #0xaa8]
1000c1970: f00000c8 adrp	x8, 0x1000dc000 <_write+0x1000dc000>
1000c1974: fd45510c ldr	d12, [x8, #0xaa0]
1000c1978: fd400e60 ldr	d0, [x19, #0x18]
1000c197c: fd400261 ldr	d1, [x19]
1000c1980: 1e612000 fcmp	d0, d1
1000c1984: 1a9f57e8 cset	w8, mi
1000c1988: b9021668 str	w8, [x19, #0x214]
1000c198c: b9031674 str	w20, [x19, #0x314]
1000c1990: b9041675 str	w21, [x19, #0x414]
1000c1994: 54000a25 b.pl	0x1000c1ad8 <_backend_llvm_1+0x1f0>
1000c1998: 1e692000 fcmp	d0, d9
1000c199c: 1a9f57e8 cset	w8, mi
1000c19a0: b9021a68 str	w8, [x19, #0x218]
1000c19a4: b9031a74 str	w20, [x19, #0x318]
1000c19a8: b9041a75 str	w21, [x19, #0x418]
1000c19ac: fd400661 ldr	d1, [x19, #0x8]
1000c19b0: 1e610801 fmul	d1, d0, d1
1000c19b4: 9e660028 fmov	x8, d1
1000c19b8: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c19bc: 540002c5 b.pl	0x1000c1a14 <_backend_llvm_1+0x12c>
1000c19c0: eb16011f cmp	x8, x22
1000c19c4: 5400078c b.gt	0x1000c1ab4 <_backend_llvm_1+0x1cc>
1000c19c8: fd001e61 str	d1, [x19, #0x38]
1000c19cc: b9031e75 str	w21, [x19, #0x31c]
1000c19d0: b9041e75 str	w21, [x19, #0x41c]
1000c19d4: fd401262 ldr	d2, [x19, #0x20]
1000c19d8: 1e622821 fadd	d1, d1, d2
1000c19dc: 9e660028 fmov	x8, d1
1000c19e0: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c19e4: eb16011f cmp	x8, x22
1000c19e8: 540006ec b.gt	0x1000c1ac4 <_backend_llvm_1+0x1dc>
1000c19ec: fd001261 str	d1, [x19, #0x20]
1000c19f0: b9031275 str	w21, [x19, #0x310]
1000c19f4: b9041275 str	w21, [x19, #0x410]
1000c19f8: fd400a61 ldr	d1, [x19, #0x10]
1000c19fc: 1e612801 fadd	d1, d0, d1
1000c1a00: 9e660028 fmov	x8, d1
1000c1a04: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1a08: eb16011f cmp	x8, x22
1000c1a0c: 540002cd b.le	0x1000c1a64 <_backend_llvm_1+0x17c>
1000c1a10: 14000031 b	0x1000c1ad4 <_backend_llvm_1+0x1ec>
1000c1a14: eb16011f cmp	x8, x22
1000c1a18: 540004ac b.gt	0x1000c1aac <_backend_llvm_1+0x1c4>
1000c1a1c: fd001e61 str	d1, [x19, #0x38]
1000c1a20: b9031e75 str	w21, [x19, #0x31c]
1000c1a24: b9041e75 str	w21, [x19, #0x41c]
1000c1a28: fd401262 ldr	d2, [x19, #0x20]
1000c1a2c: 1e613841 fsub	d1, d2, d1
1000c1a30: 9e660028 fmov	x8, d1
1000c1a34: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1a38: eb16011f cmp	x8, x22
1000c1a3c: 5400040c b.gt	0x1000c1abc <_backend_llvm_1+0x1d4>
1000c1a40: fd001261 str	d1, [x19, #0x20]
1000c1a44: b9031275 str	w21, [x19, #0x310]
1000c1a48: b9041275 str	w21, [x19, #0x410]
1000c1a4c: fd400a61 ldr	d1, [x19, #0x10]
1000c1a50: 1e603821 fsub	d1, d1, d0
1000c1a54: 9e660028 fmov	x8, d1
1000c1a58: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1a5c: eb16011f cmp	x8, x22
1000c1a60: 5400036c b.gt	0x1000c1acc <_backend_llvm_1+0x1e4>
1000c1a64: fd000a61 str	d1, [x19, #0x10]
1000c1a68: b9030a75 str	w21, [x19, #0x308]
1000c1a6c: b9040a75 str	w21, [x19, #0x408]
1000c1a70: 1e6d2800 fadd	d0, d0, d13
1000c1a74: 9e660008 fmov	x8, d0
1000c1a78: 9240f908 and	x8, x8, #0x7fffffffffffffff
1000c1a7c: eb16011f cmp	x8, x22
1000c1a80: 5400012c b.gt	0x1000c1aa4 <_backend_llvm_1+0x1bc>
1000c1a84: fd000e60 str	d0, [x19, #0x18]
1000c1a88: b9030e75 str	w21, [x19, #0x30c]
1000c1a8c: b9040e75 str	w21, [x19, #0x40c]
1000c1a90: 52800020 mov	w0, #0x1                ; =1
1000c1a94: 9400190c bl	0x1000c7ec4 <_bender_native_poll>
1000c1a98: 34fff700 cbz	w0, 0x1000c1978 <_backend_llvm_1+0x90>
1000c1a9c: 4eaf1de8 mov.16b	v8, v15
1000c1aa0: 1400000e b	0x1000c1ad8 <_backend_llvm_1+0x1f0>
1000c1aa4: 4eae1dc8 mov.16b	v8, v14
1000c1aa8: 1400000c b	0x1000c1ad8 <_backend_llvm_1+0x1f0>
1000c1aac: 4eaa1d48 mov.16b	v8, v10
1000c1ab0: 1400000a b	0x1000c1ad8 <_backend_llvm_1+0x1f0>
1000c1ab4: fd400fe8 ldr	d8, [sp, #0x18]
1000c1ab8: 14000008 b	0x1000c1ad8 <_backend_llvm_1+0x1f0>
1000c1abc: 4eab1d68 mov.16b	v8, v11
1000c1ac0: 14000006 b	0x1000c1ad8 <_backend_llvm_1+0x1f0>
1000c1ac4: fd400be8 ldr	d8, [sp, #0x10]
1000c1ac8: 14000004 b	0x1000c1ad8 <_backend_llvm_1+0x1f0>
1000c1acc: 4eac1d88 mov.16b	v8, v12
1000c1ad0: 14000002 b	0x1000c1ad8 <_backend_llvm_1+0x1f0>
1000c1ad4: fd4007e8 ldr	d8, [sp, #0x8]
1000c1ad8: fd028268 str	d8, [x19, #0x500]
1000c1adc: a9487bfd ldp	x29, x30, [sp, #0x80]
1000c1ae0: a9474ff4 ldp	x20, x19, [sp, #0x70]
1000c1ae4: a94657f6 ldp	x22, x21, [sp, #0x60]
1000c1ae8: 6d4523e9 ldp	d9, d8, [sp, #0x50]
1000c1aec: 6d442beb ldp	d11, d10, [sp, #0x40]
1000c1af0: 6d4333ed ldp	d13, d12, [sp, #0x30]
1000c1af4: 6d423bef ldp	d15, d14, [sp, #0x20]
1000c1af8: 910243ff add	sp, sp, #0x90
1000c1afc: d65f03c0 ret
