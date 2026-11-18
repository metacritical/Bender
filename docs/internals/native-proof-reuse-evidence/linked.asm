
/tmp/bender-proof-reuse-bgRIinha/study/timed:	file format mach-o arm64

Disassembly of section __TEXT,__text:

0000000100001e98 <_nx_3_core>:
100001e98: d10143ff    	sub	sp, sp, #0x50
100001e9c: a9015ff8    	stp	x24, x23, [sp, #0x10]
100001ea0: a90257f6    	stp	x22, x21, [sp, #0x20]
100001ea4: a9034ff4    	stp	x20, x19, [sp, #0x30]
100001ea8: a9047bfd    	stp	x29, x30, [sp, #0x40]
100001eac: 910103fd    	add	x29, sp, #0x40
100001eb0: aa0303f5    	mov	x21, x3
100001eb4: aa0203f3    	mov	x19, x2
100001eb8: aa0103f4    	mov	x20, x1
100001ebc: aa0003f6    	mov	x22, x0
100001ec0: f9401808    	ldr	x8, [x0, #0x30]
100001ec4: b9801409    	ldrsw	x9, [x0, #0x14]
100001ec8: 8b090d17    	add	x23, x8, x9, lsl #3
100001ecc: f9400049    	ldr	x9, [x2]
100001ed0: f8428e88    	ldr	x8, [x20, #0x28]!
100001ed4: cb080129    	sub	x9, x9, x8
100001ed8: 9342fd29    	asr	x9, x9, #2
100001edc: f100053f    	cmp	x9, #0x1
100001ee0: 5400010d    	b.le	0x100001f00 <_nx_3_core+0x68>
100001ee4: f100093f    	cmp	x9, #0x2
100001ee8: 540001a0    	b.eq	0x100001f1c <_nx_3_core+0x84>
100001eec: f1000d3f    	cmp	x9, #0x3
100001ef0: 54000400    	b.eq	0x100001f70 <_nx_3_core+0xd8>
100001ef4: f100113f    	cmp	x9, #0x4
100001ef8: 54000f80    	b.eq	0x1000020e8 <_nx_3_core+0x250>
100001efc: 1400005b    	b	0x100002068 <_nx_3_core+0x1d0>
100001f00: b40004e9    	cbz	x9, 0x100001f9c <_nx_3_core+0x104>
100001f04: f100053f    	cmp	x9, #0x1
100001f08: 54000b01    	b.ne	0x100002068 <_nx_3_core+0x1d0>
100001f0c: 91001108    	add	x8, x8, #0x4
100001f10: f9000268    	str	x8, [x19]
100001f14: b5000795    	cbnz	x21, 0x100002004 <_nx_3_core+0x16c>
100001f18: 14000064    	b	0x1000020a8 <_nx_3_core+0x210>
100001f1c: 91002108    	add	x8, x8, #0x8
100001f20: f9000268    	str	x8, [x19]
100001f24: b40010d5    	cbz	x21, 0x10000213c <_nx_3_core+0x2a4>
100001f28: aa1503e0    	mov	x0, x21
100001f2c: aa1603e1    	mov	x1, x22
100001f30: aa1303e2    	mov	x2, x19
100001f34: 94005c19    	bl	0x100018f98 <_bender_native_private_call>
100001f38: 7100041f    	cmp	w0, #0x1
100001f3c: 54000e80    	b.eq	0x10000210c <_nx_3_core+0x274>
100001f40: 7100081f    	cmp	w0, #0x2
100001f44: 54000f21    	b.ne	0x100002128 <_nx_3_core+0x290>
100001f48: f9400288    	ldr	x8, [x20]
100001f4c: 91002108    	add	x8, x8, #0x8
100001f50: f9000268    	str	x8, [x19]
100001f54: 52800020    	mov	w0, #0x1                ; =1
100001f58: a9447bfd    	ldp	x29, x30, [sp, #0x40]
100001f5c: a9434ff4    	ldp	x20, x19, [sp, #0x30]
100001f60: a94257f6    	ldp	x22, x21, [sp, #0x20]
100001f64: a9415ff8    	ldp	x24, x23, [sp, #0x10]
100001f68: 910143ff    	add	sp, sp, #0x50
100001f6c: d65f03c0    	ret
100001f70: 91003108    	add	x8, x8, #0xc
100001f74: f9000268    	str	x8, [x19]
100001f78: b4000a55    	cbz	x21, 0x1000020c0 <_nx_3_core+0x228>
100001f7c: 910023e3    	add	x3, sp, #0x8
100001f80: aa1503e0    	mov	x0, x21
100001f84: aa1603e1    	mov	x1, x22
100001f88: aa1303e2    	mov	x2, x19
100001f8c: 94005d98    	bl	0x1000195ec <_bender_native_private_take>
100001f90: 34000940    	cbz	w0, 0x1000020b8 <_nx_3_core+0x220>
100001f94: fd4007e0    	ldr	d0, [sp, #0x8]
100001f98: 14000050    	b	0x1000020d8 <_nx_3_core+0x240>
100001f9c: fd4006e0    	ldr	d0, [x23, #0x8]
100001fa0: 1e602000    	fcmp	d0, d0
100001fa4: 9e660009    	fmov	x9, d0
100001fa8: 92510d29    	and	x9, x9, #0x7800000000000
100001fac: fa406924    	ccmp	x9, #0x0, #0x4, vs
100001fb0: 54000fa1    	b.ne	0x1000021a4 <_nx_3_core+0x30c>
100001fb4: 1e6e1001    	fmov	d1, #1.00000000
100001fb8: 1e612800    	fadd	d0, d0, d1
100001fbc: fd000ee0    	str	d0, [x23, #0x18]
100001fc0: f9400288    	ldr	x8, [x20]
100001fc4: 91001108    	add	x8, x8, #0x4
100001fc8: f9000268    	str	x8, [x19]
100001fcc: b4000695    	cbz	x21, 0x10000209c <_nx_3_core+0x204>
100001fd0: fd400ae1    	ldr	d1, [x23, #0x10]
100001fd4: 1e612020    	fcmp	d1, d1
100001fd8: 9e660028    	fmov	x8, d1
100001fdc: 92510d08    	and	x8, x8, #0x7800000000000
100001fe0: aa1503e0    	mov	x0, x21
100001fe4: fa406904    	ccmp	x8, #0x0, #0x4, vs
100001fe8: 54000ea1    	b.ne	0x1000021bc <_nx_3_core+0x324>
100001fec: aa1603e1    	mov	x1, x22
100001ff0: aa1303e2    	mov	x2, x19
100001ff4: 940059fb    	bl	0x1000187e0 <_bender_native_private_prepare>
100001ff8: f9400288    	ldr	x8, [x20]
100001ffc: 91001108    	add	x8, x8, #0x4
100002000: f9000268    	str	x8, [x19]
100002004: 90000003    	adrp	x3, 0x100002000 <_nx_3_core+0x168>
100002008: 91078063    	add	x3, x3, #0x1e0
10000200c: aa1503e0    	mov	x0, x21
100002010: aa1603e1    	mov	x1, x22
100002014: aa1303e2    	mov	x2, x19
100002018: 94005a85    	bl	0x100018a2c <_bender_native_private_push2>
10000201c: 340003a0    	cbz	w0, 0x100002090 <_nx_3_core+0x1f8>
100002020: f9401ac8    	ldr	x8, [x22, #0x30]
100002024: b98016c9    	ldrsw	x9, [x22, #0x14]
100002028: 8b090d08    	add	x8, x8, x9, lsl #3
10000202c: f85e0108    	ldur	x8, [x8, #-0x20]
100002030: b40001e8    	cbz	x8, 0x10000206c <_nx_3_core+0x1d4>
100002034: f9400914    	ldr	x20, [x8, #0x10]
100002038: b40001b4    	cbz	x20, 0x10000206c <_nx_3_core+0x1d4>
10000203c: d0000a81    	adrp	x1, 0x100154000 <_native_init.regs>
100002040: 9103e021    	add	x1, x1, #0xf8
100002044: aa1403e0    	mov	x0, x20
100002048: 940054a5    	bl	0x1000172dc <_bender_native_matches>
10000204c: 34000100    	cbz	w0, 0x10000206c <_nx_3_core+0x1d4>
100002050: f9400268    	ldr	x8, [x19]
100002054: f8428e89    	ldr	x9, [x20, #0x28]!
100002058: 91002129    	add	x9, x9, #0x8
10000205c: eb09011f    	cmp	x8, x9
100002060: 54000061    	b.ne	0x10000206c <_nx_3_core+0x1d4>
100002064: 17ffffb1    	b	0x100001f28 <_nx_3_core+0x90>
100002068: b4000075    	cbz	x21, 0x100002074 <_nx_3_core+0x1dc>
10000206c: aa1503e0    	mov	x0, x21
100002070: 940056e5    	bl	0x100017c04 <_bender_native_private_context_init>
100002074: 52800000    	mov	w0, #0x0                ; =0
100002078: a9447bfd    	ldp	x29, x30, [sp, #0x40]
10000207c: a9434ff4    	ldp	x20, x19, [sp, #0x30]
100002080: a94257f6    	ldp	x22, x21, [sp, #0x20]
100002084: a9415ff8    	ldp	x24, x23, [sp, #0x10]
100002088: 910143ff    	add	sp, sp, #0x50
10000208c: d65f03c0    	ret
100002090: aa1503e0    	mov	x0, x21
100002094: 940056dc    	bl	0x100017c04 <_bender_native_private_context_init>
100002098: 14000004    	b	0x1000020a8 <_nx_3_core+0x210>
10000209c: f9400288    	ldr	x8, [x20]
1000020a0: 91001108    	add	x8, x8, #0x4
1000020a4: f9000268    	str	x8, [x19]
1000020a8: 52800000    	mov	w0, #0x0                ; =0
1000020ac: f9400288    	ldr	x8, [x20]
1000020b0: 91001108    	add	x8, x8, #0x4
1000020b4: 1400000f    	b	0x1000020f0 <_nx_3_core+0x258>
1000020b8: aa1503e0    	mov	x0, x21
1000020bc: 940056d2    	bl	0x100017c04 <_bender_native_private_context_init>
1000020c0: fd4012e0    	ldr	d0, [x23, #0x20]
1000020c4: 1e602000    	fcmp	d0, d0
1000020c8: 9e660008    	fmov	x8, d0
1000020cc: 92510d08    	and	x8, x8, #0x7800000000000
1000020d0: fa406904    	ccmp	x8, #0x0, #0x4, vs
1000020d4: 54000781    	b.ne	0x1000021c4 <_nx_3_core+0x32c>
1000020d8: 1e601001    	fmov	d1, #2.00000000
1000020dc: 1e612800    	fadd	d0, d0, d1
1000020e0: fd000ee0    	str	d0, [x23, #0x18]
1000020e4: f9400288    	ldr	x8, [x20]
1000020e8: 52800000    	mov	w0, #0x0                ; =0
1000020ec: 91004108    	add	x8, x8, #0x10
1000020f0: f9000268    	str	x8, [x19]
1000020f4: a9447bfd    	ldp	x29, x30, [sp, #0x40]
1000020f8: a9434ff4    	ldp	x20, x19, [sp, #0x30]
1000020fc: a94257f6    	ldp	x22, x21, [sp, #0x20]
100002100: a9415ff8    	ldp	x24, x23, [sp, #0x10]
100002104: 910143ff    	add	sp, sp, #0x50
100002108: d65f03c0    	ret
10000210c: 52800040    	mov	w0, #0x2                ; =2
100002110: a9447bfd    	ldp	x29, x30, [sp, #0x40]
100002114: a9434ff4    	ldp	x20, x19, [sp, #0x30]
100002118: a94257f6    	ldp	x22, x21, [sp, #0x20]
10000211c: a9415ff8    	ldp	x24, x23, [sp, #0x10]
100002120: 910143ff    	add	sp, sp, #0x50
100002124: d65f03c0    	ret
100002128: aa1503e0    	mov	x0, x21
10000212c: 940056b6    	bl	0x100017c04 <_bender_native_private_context_init>
100002130: f9401ac8    	ldr	x8, [x22, #0x30]
100002134: b98016c9    	ldrsw	x9, [x22, #0x14]
100002138: 8b090d17    	add	x23, x8, x9, lsl #3
10000213c: b940d2c8    	ldr	w8, [x22, #0xd0]
100002140: 340000a8    	cbz	w8, 0x100002154 <_nx_3_core+0x2bc>
100002144: 52800000    	mov	w0, #0x0                ; =0
100002148: f9400288    	ldr	x8, [x20]
10000214c: 91002108    	add	x8, x8, #0x8
100002150: 17ffffe8    	b	0x1000020f0 <_nx_3_core+0x258>
100002154: f90007ff    	str	xzr, [sp, #0x8]
100002158: 294322c9    	ldp	w9, w8, [x22, #0x18]
10000215c: 4b090102    	sub	w2, w8, w9
100002160: f9400288    	ldr	x8, [x20]
100002164: f94002e1    	ldr	x1, [x23]
100002168: 91002103    	add	x3, x8, #0x8
10000216c: 910023e4    	add	x4, sp, #0x8
100002170: aa1603e0    	mov	x0, x22
100002174: 94005c31    	bl	0x100019238 <_bender_native_call_enter>
100002178: 7100081f    	cmp	w0, #0x2
10000217c: 540000c0    	b.eq	0x100002194 <_nx_3_core+0x2fc>
100002180: 7100041f    	cmp	w0, #0x1
100002184: 54fffe01    	b.ne	0x100002144 <_nx_3_core+0x2ac>
100002188: 52800040    	mov	w0, #0x2                ; =2
10000218c: f94007e8    	ldr	x8, [sp, #0x8]
100002190: 17ffffd8    	b	0x1000020f0 <_nx_3_core+0x258>
100002194: f9400288    	ldr	x8, [x20]
100002198: 91002108    	add	x8, x8, #0x8
10000219c: 52800020    	mov	w0, #0x1                ; =1
1000021a0: 17ffffd4    	b	0x1000020f0 <_nx_3_core+0x258>
1000021a4: b4000095    	cbz	x21, 0x1000021b4 <_nx_3_core+0x31c>
1000021a8: aa1503e0    	mov	x0, x21
1000021ac: 94005696    	bl	0x100017c04 <_bender_native_private_context_init>
1000021b0: f9400288    	ldr	x8, [x20]
1000021b4: 52800000    	mov	w0, #0x0                ; =0
1000021b8: 17ffffce    	b	0x1000020f0 <_nx_3_core+0x258>
1000021bc: 94005692    	bl	0x100017c04 <_bender_native_private_context_init>
1000021c0: 17ffff8e    	b	0x100001ff8 <_nx_3_core+0x160>
1000021c4: b4000075    	cbz	x21, 0x1000021d0 <_nx_3_core+0x338>
1000021c8: aa1503e0    	mov	x0, x21
1000021cc: 9400568e    	bl	0x100017c04 <_bender_native_private_context_init>
1000021d0: 52800000    	mov	w0, #0x0                ; =0
1000021d4: f9400288    	ldr	x8, [x20]
1000021d8: 91003108    	add	x8, x8, #0xc
1000021dc: 17ffffc5    	b	0x1000020f0 <_nx_3_core+0x258>

000000010000ea2c <_bender_verify_symbolmap>:
10000ea2c: b940a408    	ldr	w8, [x0, #0xa4]
10000ea30: 7100051f    	cmp	w8, #0x1
10000ea34: 5400038b    	b.lt	0x10000eaa4 <_bender_verify_symbolmap+0x78>
10000ea38: f9403c09    	ldr	x9, [x0, #0x78]
10000ea3c: 5280030a    	mov	w10, #0x18              ; =24
10000ea40: 9baa2509    	umaddl	x9, w8, w10, x9
10000ea44: d1002129    	sub	x9, x9, #0x8
10000ea48: 297e2d2c    	ldp	w12, w11, [x9, #-0x10]
10000ea4c: f940012a    	ldr	x10, [x9]
10000ea50: 3100059f    	cmn	w12, #0x1
10000ea54: 54000180    	b.eq	0x10000ea84 <_bender_verify_symbolmap+0x58>
10000ea58: b85f812d    	ldur	w13, [x9, #-0x8]
10000ea5c: b940840e    	ldr	w14, [x0, #0x84]
10000ea60: 6b0e01bf    	cmp	w13, w14
10000ea64: 54000282    	b.hs	0x10000eab4 <_bender_verify_symbolmap+0x88>
10000ea68: b940980d    	ldr	w13, [x0, #0x98]
10000ea6c: 6b0d019f    	cmp	w12, w13
10000ea70: 54000262    	b.hs	0x10000eabc <_bender_verify_symbolmap+0x90>
10000ea74: 3100057f    	cmn	w11, #0x1
10000ea78: 7a4d1160    	ccmp	w11, w13, #0x0, ne
10000ea7c: 540000a9    	b.ls	0x10000ea90 <_bender_verify_symbolmap+0x64>
10000ea80: 14000011    	b	0x10000eac4 <_bender_verify_symbolmap+0x98>
10000ea84: b9409c0c    	ldr	w12, [x0, #0x9c]
10000ea88: 6b0c017f    	cmp	w11, w12
10000ea8c: 54000202    	b.hs	0x10000eacc <_bender_verify_symbolmap+0xa0>
10000ea90: b40000ea    	cbz	x10, 0x10000eaac <_bender_verify_symbolmap+0x80>
10000ea94: d1006129    	sub	x9, x9, #0x18
10000ea98: 51000508    	sub	w8, w8, #0x1
10000ea9c: 7100051f    	cmp	w8, #0x1
10000eaa0: 54fffd4a    	b.ge	0x10000ea48 <_bender_verify_symbolmap+0x1c>
10000eaa4: 52800000    	mov	w0, #0x0                ; =0
10000eaa8: d65f03c0    	ret
10000eaac: 528001c0    	mov	w0, #0xe                ; =14
10000eab0: d65f03c0    	ret
10000eab4: 52800160    	mov	w0, #0xb                ; =11
10000eab8: d65f03c0    	ret
10000eabc: 52800180    	mov	w0, #0xc                ; =12
10000eac0: d65f03c0    	ret
10000eac4: 528001a0    	mov	w0, #0xd                ; =13
10000eac8: d65f03c0    	ret
10000eacc: 52800140    	mov	w0, #0xa                ; =10
10000ead0: d65f03c0    	ret

00000001000172dc <_bender_native_matches>:
1000172dc: a9be4ff4    	stp	x20, x19, [sp, #-0x20]!
1000172e0: a9017bfd    	stp	x29, x30, [sp, #0x10]
1000172e4: 910043fd    	add	x29, sp, #0x10
1000172e8: aa0003f3    	mov	x19, x0
1000172ec: 9402ab0c    	bl	0x1000c1f1c <_native_structure_matches>
1000172f0: 340000a0    	cbz	w0, 0x100017304 <_bender_native_matches+0x28>
1000172f4: aa1303e0    	mov	x0, x19
1000172f8: 97ffddf7    	bl	0x10000ead4 <_bender_verify>
1000172fc: 7100001f    	cmp	w0, #0x0
100017300: 1a9f17e0    	cset	w0, eq
100017304: a9417bfd    	ldp	x29, x30, [sp, #0x10]
100017308: a8c24ff4    	ldp	x20, x19, [sp], #0x20
10001730c: d65f03c0    	ret

0000000100017310 <_bender_native_matches_proven_words>:
100017310: a9be4ff4    	stp	x20, x19, [sp, #-0x20]!
100017314: a9017bfd    	stp	x29, x30, [sp, #0x10]
100017318: 910043fd    	add	x29, sp, #0x10
10001731c: aa0003f3    	mov	x19, x0
100017320: 9402aaff    	bl	0x1000c1f1c <_native_structure_matches>
100017324: 34000400    	cbz	w0, 0x1000173a4 <_bender_native_matches_proven_words+0x94>
100017328: b940a668    	ldr	w8, [x19, #0xa4]
10001732c: 7100051f    	cmp	w8, #0x1
100017330: 5400040b    	b.lt	0x1000173b0 <_bender_native_matches_proven_words+0xa0>
100017334: f9403e69    	ldr	x9, [x19, #0x78]
100017338: 5280030a    	mov	w10, #0x18              ; =24
10001733c: 9baa2509    	umaddl	x9, w8, w10, x9
100017340: d1002129    	sub	x9, x9, #0x8
100017344: 14000008    	b	0x100017364 <_bender_native_matches_proven_words+0x54>
100017348: b9409e6c    	ldr	w12, [x19, #0x9c]
10001734c: 6b0c017f    	cmp	w11, w12
100017350: fa403944    	ccmp	x10, #0x0, #0x4, lo
100017354: 54000360    	b.eq	0x1000173c0 <_bender_native_matches_proven_words+0xb0>
100017358: d1006129    	sub	x9, x9, #0x18
10001735c: 71000508    	subs	w8, w8, #0x1
100017360: 5400028d    	b.le	0x1000173b0 <_bender_native_matches_proven_words+0xa0>
100017364: 297e2d2c    	ldp	w12, w11, [x9, #-0x10]
100017368: f940012a    	ldr	x10, [x9]
10001736c: 3100059f    	cmn	w12, #0x1
100017370: 54fffec0    	b.eq	0x100017348 <_bender_native_matches_proven_words+0x38>
100017374: b85f812d    	ldur	w13, [x9, #-0x8]
100017378: b940866e    	ldr	w14, [x19, #0x84]
10001737c: 6b0e01bf    	cmp	w13, w14
100017380: 54000202    	b.hs	0x1000173c0 <_bender_native_matches_proven_words+0xb0>
100017384: b9409a6d    	ldr	w13, [x19, #0x98]
100017388: 6b0d019f    	cmp	w12, w13
10001738c: 540001a2    	b.hs	0x1000173c0 <_bender_native_matches_proven_words+0xb0>
100017390: 6b0d017f    	cmp	w11, w13
100017394: 3a418964    	ccmn	w11, #0x1, #0x4, hi
100017398: fa400944    	ccmp	x10, #0x0, #0x4, eq
10001739c: 54fffde1    	b.ne	0x100017358 <_bender_native_matches_proven_words+0x48>
1000173a0: 52800000    	mov	w0, #0x0                ; =0
1000173a4: a9417bfd    	ldp	x29, x30, [sp, #0x10]
1000173a8: a8c24ff4    	ldp	x20, x19, [sp], #0x20
1000173ac: d65f03c0    	ret
1000173b0: 52800020    	mov	w0, #0x1                ; =1
1000173b4: a9417bfd    	ldp	x29, x30, [sp, #0x10]
1000173b8: a8c24ff4    	ldp	x20, x19, [sp], #0x20
1000173bc: d65f03c0    	ret
1000173c0: 52800000    	mov	w0, #0x0                ; =0
1000173c4: a9417bfd    	ldp	x29, x30, [sp, #0x10]
1000173c8: a8c24ff4    	ldp	x20, x19, [sp], #0x20
1000173cc: d65f03c0    	ret

0000000100018608 <_private_frame>:
100018608: a9be4ff4    	stp	x20, x19, [sp, #-0x20]!
10001860c: a9017bfd    	stp	x29, x30, [sp, #0x10]
100018610: 910043fd    	add	x29, sp, #0x10
100018614: aa0003e8    	mov	x8, x0
100018618: b0000e60    	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
10001861c: 91310000    	add	x0, x0, #0xc40
100018620: f9400009    	ldr	x9, [x0]
100018624: d63f0120    	blr	x9
100018628: b940000a    	ldr	w10, [x0]
10001862c: b0000e60    	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
100018630: 9130a000    	add	x0, x0, #0xc28
100018634: f9400009    	ldr	x9, [x0]
100018638: d63f0120    	blr	x9
10001863c: aa0003e9    	mov	x9, x0
100018640: d2800000    	mov	x0, #0x0                ; =0
100018644: b40001e8    	cbz	x8, 0x100018680 <_private_frame+0x78>
100018648: b948c92b    	ldr	w11, [x9, #0x8c8]
10001864c: f0000f8c    	adrp	x12, 0x10020b000 <_bender_lane_probe_stop0+0x5550>
100018650: b94d718c    	ldr	w12, [x12, #0xd70]
100018654: f944712d    	ldr	x13, [x9, #0x8e0]
100018658: 7100015f    	cmp	w10, #0x0
10001865c: 7a401964    	ccmp	w11, #0x0, #0x4, ne
100018660: 7a401980    	ccmp	w12, #0x0, #0x0, ne
100018664: fa4801a0    	ccmp	x13, x8, #0x0, eq
100018668: 540000c1    	b.ne	0x100018680 <_private_frame+0x78>
10001866c: 39404d0a    	ldrb	w10, [x8, #0x13]
100018670: 3700016a    	tbnz	w10, #0x0, 0x10001869c <_private_frame+0x94>
100018674: b940d10a    	ldr	w10, [x8, #0xd0]
100018678: 340000aa    	cbz	w10, 0x10001868c <_private_frame+0x84>
10001867c: d2800000    	mov	x0, #0x0                ; =0
100018680: a9417bfd    	ldp	x29, x30, [sp, #0x10]
100018684: a8c24ff4    	ldp	x20, x19, [sp], #0x20
100018688: d65f03c0    	ret
10001868c: b9401d0a    	ldr	w10, [x8, #0x1c]
100018690: b940250b    	ldr	w11, [x8, #0x24]
100018694: 6b0b015f    	cmp	w10, w11
100018698: 540000ad    	b.le	0x1000186ac <_private_frame+0xa4>
10001869c: d2800000    	mov	x0, #0x0                ; =0
1000186a0: a9417bfd    	ldp	x29, x30, [sp, #0x10]
1000186a4: a8c24ff4    	ldp	x20, x19, [sp], #0x20
1000186a8: d65f03c0    	ret
1000186ac: d2800000    	mov	x0, #0x0                ; =0
1000186b0: b4fffe82    	cbz	x2, 0x100018680 <_private_frame+0x78>
1000186b4: f944c129    	ldr	x9, [x9, #0x980]
1000186b8: b5fffe49    	cbnz	x9, 0x100018680 <_private_frame+0x78>
1000186bc: f9400449    	ldr	x9, [x2, #0x8]
1000186c0: b0000e60    	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
1000186c4: 9131c000    	add	x0, x0, #0xc70
1000186c8: f940000b    	ldr	x11, [x0]
1000186cc: d63f0160    	blr	x11
1000186d0: b940000b    	ldr	w11, [x0]
1000186d4: 340001ab    	cbz	w11, 0x100018708 <_private_frame+0x100>
1000186d8: b0000e60    	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
1000186dc: 91322000    	add	x0, x0, #0xc88
1000186e0: f940000c    	ldr	x12, [x0]
1000186e4: d63f0180    	blr	x12
1000186e8: d280000c    	mov	x12, #0x0               ; =0
1000186ec: f86c780d    	ldr	x13, [x0, x12, lsl #3]
1000186f0: f94005ae    	ldr	x14, [x13, #0x8]
1000186f4: eb0901df    	cmp	x14, x9
1000186f8: 540000c0    	b.eq	0x100018710 <_private_frame+0x108>
1000186fc: 9100058c    	add	x12, x12, #0x1
100018700: eb0c017f    	cmp	x11, x12
100018704: 54ffff41    	b.ne	0x1000186ec <_private_frame+0xe4>
100018708: d280000b    	mov	x11, #0x0               ; =0
10001870c: 14000008    	b	0x10001872c <_private_frame+0x124>
100018710: b0000e60    	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
100018714: 91328000    	add	x0, x0, #0xca0
100018718: f940000b    	ldr	x11, [x0]
10001871c: d63f0160    	blr	x11
100018720: 386c680b    	ldrb	w11, [x0, x12]
100018724: 7100017f    	cmp	w11, #0x0
100018728: 9a9f01ab    	csel	x11, x13, xzr, eq
10001872c: d2800000    	mov	x0, #0x0                ; =0
100018730: 7100103f    	cmp	w1, #0x4
100018734: 54fffa63    	b.lo	0x100018680 <_private_frame+0x78>
100018738: eb02017f    	cmp	x11, x2
10001873c: 54fffa21    	b.ne	0x100018680 <_private_frame+0x78>
100018740: 37fffa0a    	tbnz	w10, #0x1f, 0x100018680 <_private_frame+0x78>
100018744: d2800000    	mov	x0, #0x0                ; =0
100018748: 6b0a003f    	cmp	w1, w10
10001874c: 54fff9a8    	b.hi	0x100018680 <_private_frame+0x78>
100018750: b940210b    	ldr	w11, [x8, #0x20]
100018754: 6b0b015f    	cmp	w10, w11
100018758: 54fff94c    	b.gt	0x100018680 <_private_frame+0x78>
10001875c: 2a0103eb    	mov	w11, w1
100018760: b980252c    	ldrsw	x12, [x9, #0x24]
100018764: 8b0b018c    	add	x12, x12, x11
100018768: eb0a019f    	cmp	x12, x10
10001876c: 54fff98c    	b.gt	0x10001869c <_private_frame+0x94>
100018770: f9401908    	ldr	x8, [x8, #0x30]
100018774: 8b0b0d0a    	add	x10, x8, x11, lsl #3
100018778: f85e0148    	ldur	x8, [x10, #-0x20]
10001877c: b4fff908    	cbz	x8, 0x10001869c <_private_frame+0x94>
100018780: f85f014a    	ldur	x10, [x10, #-0x10]
100018784: b5fff8ca    	cbnz	x10, 0x10001869c <_private_frame+0x94>
100018788: 3940090a    	ldrb	w10, [x8, #0x2]
10001878c: 3707f88a    	tbnz	w10, #0x0, 0x10001869c <_private_frame+0x94>
100018790: f9400908    	ldr	x8, [x8, #0x10]
100018794: b4fff848    	cbz	x8, 0x10001869c <_private_frame+0x94>
100018798: f940190a    	ldr	x10, [x8, #0x30]
10001879c: eb09015f    	cmp	x10, x9
1000187a0: 54fff7e1    	b.ne	0x10001869c <_private_frame+0x94>
1000187a4: aa0803f3    	mov	x19, x8
1000187a8: b9409d08    	ldr	w8, [x8, #0x9c]
1000187ac: 35fff788    	cbnz	w8, 0x10001869c <_private_frame+0x94>
1000187b0: b940a268    	ldr	w8, [x19, #0xa0]
1000187b4: 35fff748    	cbnz	w8, 0x10001869c <_private_frame+0x94>
1000187b8: b940aa68    	ldr	w8, [x19, #0xa8]
1000187bc: 35fff708    	cbnz	w8, 0x10001869c <_private_frame+0x94>
1000187c0: aa1303e0    	mov	x0, x19
1000187c4: aa0203e1    	mov	x1, x2
1000187c8: 9400025a    	bl	0x100019130 <_private_matches_registered>
1000187cc: 7100001f    	cmp	w0, #0x0
1000187d0: 9a9303e0    	csel	x0, xzr, x19, eq
1000187d4: a9417bfd    	ldp	x29, x30, [sp, #0x10]
1000187d8: a8c24ff4    	ldp	x20, x19, [sp], #0x20
1000187dc: d65f03c0    	ret

0000000100018f98 <_bender_native_private_call>:
100018f98: d10143ff    	sub	sp, sp, #0x50
100018f9c: a9015ff8    	stp	x24, x23, [sp, #0x10]
100018fa0: a90257f6    	stp	x22, x21, [sp, #0x20]
100018fa4: a9034ff4    	stp	x20, x19, [sp, #0x30]
100018fa8: a9047bfd    	stp	x29, x30, [sp, #0x40]
100018fac: 910103fd    	add	x29, sp, #0x40
100018fb0: aa0003f3    	mov	x19, x0
100018fb4: b9400008    	ldr	w8, [x0]
100018fb8: 7100091f    	cmp	w8, #0x2
100018fbc: 54000701    	b.ne	0x10001909c <_bender_native_private_call+0x104>
100018fc0: aa0203f4    	mov	x20, x2
100018fc4: aa0103f5    	mov	x21, x1
100018fc8: f9400056    	ldr	x22, [x2]
100018fcc: f9401268    	ldr	x8, [x19, #0x20]
100018fd0: b9402503    	ldr	w3, [x8, #0x24]
100018fd4: aa1303e0    	mov	x0, x19
100018fd8: aa1603e2    	mov	x2, x22
100018fdc: 97ffff81    	bl	0x100018de0 <_private_pending>
100018fe0: 340005e0    	cbz	w0, 0x10001909c <_bender_native_private_call+0x104>
100018fe4: f9401aa8    	ldr	x8, [x21, #0x30]
100018fe8: b98016a9    	ldrsw	x9, [x21, #0x14]
100018fec: f8697917    	ldr	x23, [x8, x9, lsl #3]
100018ff0: 321e3be8    	mov	w8, #0x1fffc            ; =131068
100018ff4: eb57bd1f    	cmp	x8, x23, lsr #47
100018ff8: 54000521    	b.ne	0x10001909c <_bender_native_private_call+0x104>
100018ffc: 9240bae9    	and	x9, x23, #0x7fffffffffff
100019000: f9400928    	ldr	x8, [x9, #0x10]
100019004: b40004c8    	cbz	x8, 0x10001909c <_bender_native_private_call+0x104>
100019008: f940190a    	ldr	x10, [x8, #0x30]
10001900c: 90000e60    	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
100019010: 9131c000    	add	x0, x0, #0xc70
100019014: f940000b    	ldr	x11, [x0]
100019018: d63f0160    	blr	x11
10001901c: b940000b    	ldr	w11, [x0]
100019020: 340003eb    	cbz	w11, 0x10001909c <_bender_native_private_call+0x104>
100019024: 90000e60    	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
100019028: 91322000    	add	x0, x0, #0xc88
10001902c: f940000c    	ldr	x12, [x0]
100019030: d63f0180    	blr	x12
100019034: d280000c    	mov	x12, #0x0               ; =0
100019038: f86c7818    	ldr	x24, [x0, x12, lsl #3]
10001903c: f940070d    	ldr	x13, [x24, #0x8]
100019040: eb0a01bf    	cmp	x13, x10
100019044: 540000a0    	b.eq	0x100019058 <_bender_native_private_call+0xc0>
100019048: 9100058c    	add	x12, x12, #0x1
10001904c: eb0c017f    	cmp	x11, x12
100019050: 54ffff41    	b.ne	0x100019038 <_bender_native_private_call+0xa0>
100019054: 14000012    	b	0x10001909c <_bender_native_private_call+0x104>
100019058: 90000e60    	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
10001905c: 91328000    	add	x0, x0, #0xca0
100019060: f940000a    	ldr	x10, [x0]
100019064: d63f0140    	blr	x10
100019068: 386c680a    	ldrb	w10, [x0, x12]
10001906c: 3500018a    	cbnz	w10, 0x10001909c <_bender_native_private_call+0x104>
100019070: b9401b0a    	ldr	w10, [x24, #0x18]
100019074: 7100095f    	cmp	w10, #0x2
100019078: 54000121    	b.ne	0x10001909c <_bender_native_private_call+0x104>
10001907c: 39400929    	ldrb	w9, [x9, #0x2]
100019080: 370000e9    	tbnz	w9, #0x0, 0x10001909c <_bender_native_private_call+0x104>
100019084: b9409d09    	ldr	w9, [x8, #0x9c]
100019088: 350000a9    	cbnz	w9, 0x10001909c <_bender_native_private_call+0x104>
10001908c: b940a109    	ldr	w9, [x8, #0xa0]
100019090: 35000069    	cbnz	w9, 0x10001909c <_bender_native_private_call+0x104>
100019094: b940a909    	ldr	w9, [x8, #0xa8]
100019098: 34000189    	cbz	w9, 0x1000190c8 <_bender_native_private_call+0x130>
10001909c: 52800000    	mov	w0, #0x0                ; =0
1000190a0: 6f00e400    	movi.2d	v0, #0000000000000000
1000190a4: ad020260    	stp	q0, q0, [x19, #0x40]
1000190a8: ad010260    	stp	q0, q0, [x19, #0x20]
1000190ac: ad000260    	stp	q0, q0, [x19]
1000190b0: a9447bfd    	ldp	x29, x30, [sp, #0x40]
1000190b4: a9434ff4    	ldp	x20, x19, [sp, #0x30]
1000190b8: a94257f6    	ldp	x22, x21, [sp, #0x20]
1000190bc: a9415ff8    	ldp	x24, x23, [sp, #0x10]
1000190c0: 910143ff    	add	sp, sp, #0x50
1000190c4: d65f03c0    	ret
1000190c8: aa0803e0    	mov	x0, x8
1000190cc: aa1803e1    	mov	x1, x24
1000190d0: 94000018    	bl	0x100019130 <_private_matches_registered>
1000190d4: 34fffe40    	cbz	w0, 0x10001909c <_bender_native_private_call+0x104>
1000190d8: f9001678    	str	x24, [x19, #0x28]
1000190dc: f90007ff    	str	xzr, [sp, #0x8]
1000190e0: 910023e4    	add	x4, sp, #0x8
1000190e4: aa1503e0    	mov	x0, x21
1000190e8: aa1703e1    	mov	x1, x23
1000190ec: 52800042    	mov	w2, #0x2                ; =2
1000190f0: aa1603e3    	mov	x3, x22
1000190f4: 94000051    	bl	0x100019238 <_bender_native_call_enter>
1000190f8: 7100041f    	cmp	w0, #0x1
1000190fc: 54fffd21    	b.ne	0x1000190a0 <_bender_native_private_call+0x108>
100019100: b94016a8    	ldr	w8, [x21, #0x14]
100019104: b9000a68    	str	w8, [x19, #0x8]
100019108: 52800068    	mov	w8, #0x3                ; =3
10001910c: b9000268    	str	w8, [x19]
100019110: f94007e8    	ldr	x8, [sp, #0x8]
100019114: f9000288    	str	x8, [x20]
100019118: a9447bfd    	ldp	x29, x30, [sp, #0x40]
10001911c: a9434ff4    	ldp	x20, x19, [sp, #0x30]
100019120: a94257f6    	ldp	x22, x21, [sp, #0x20]
100019124: a9415ff8    	ldp	x24, x23, [sp, #0x10]
100019128: 910143ff    	add	sp, sp, #0x50
10001912c: d65f03c0    	ret
