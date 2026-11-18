
/tmp/bender-tuple-fold-XMd2ChyZ/baseline.o:	file format mach-o arm64

Disassembly of section __TEXT,__text:

00000000000002ac <_nx_1>:
     2ac: d10103ff     	sub	sp, sp, #0x40
     2b0: a90157f6     	stp	x22, x21, [sp, #0x10]
     2b4: a9024ff4     	stp	x20, x19, [sp, #0x20]
     2b8: a9037bfd     	stp	x29, x30, [sp, #0x30]
     2bc: 9100c3fd     	add	x29, sp, #0x30
     2c0: aa0203f3     	mov	x19, x2
     2c4: aa0103f4     	mov	x20, x1
     2c8: aa0003e8     	mov	x8, x0
     2cc: 52800000     	mov	w0, #0x0                ; =0
     2d0: b24d37f5     	mov	x21, #-0x7ffffffffffff  ; =-2251799813685247
     2d4: f2d00015     	movk	x21, #0x8000, lsl #32
     2d8: f9401909     	ldr	x9, [x8, #0x30]
     2dc: b9801508     	ldrsw	x8, [x8, #0x14]
     2e0: 8b080d36     	add	x22, x9, x8, lsl #3
     2e4: f9400048     	ldr	x8, [x2]
     2e8: f9401429     	ldr	x9, [x1, #0x28]
     2ec: cb090108     	sub	x8, x8, x9
     2f0: 9342fd08     	asr	x8, x8, #2
     2f4: f1000d1f     	cmp	x8, #0x3
     2f8: 5400014d     	b.le	0x320 <_nx_1+0x74>
     2fc: f100151f     	cmp	x8, #0x5
     300: 5400032d     	b.le	0x364 <_nx_1+0xb8>
     304: f100191f     	cmp	x8, #0x6
     308: 54001540     	b.eq	0x5b0 <_nx_1+0x304>
     30c: f1001d1f     	cmp	x8, #0x7
     310: 54001620     	b.eq	0x5d4 <_nx_1+0x328>
     314: f100211f     	cmp	x8, #0x8
     318: 540003e0     	b.eq	0x394 <_nx_1+0xe8>
     31c: 14000016     	b	0x374 <_nx_1+0xc8>
     320: f100051f     	cmp	x8, #0x1
     324: 540000ac     	b.gt	0x338 <_nx_1+0x8c>
     328: b4000308     	cbz	x8, 0x388 <_nx_1+0xdc>
     32c: f100051f     	cmp	x8, #0x1
     330: 540002e0     	b.eq	0x38c <_nx_1+0xe0>
     334: 14000010     	b	0x374 <_nx_1+0xc8>
     338: f100091f     	cmp	x8, #0x2
     33c: 540003e0     	b.eq	0x3b8 <_nx_1+0x10c>
     340: f1000d1f     	cmp	x8, #0x3
     344: 54000181     	b.ne	0x374 <_nx_1+0xc8>
     348: f94012c8     	ldr	x8, [x22, #0x20]
     34c: 92514109     	and	x9, x8, #0xffff800000000000
     350: d2ffff2a     	mov	x10, #-0x7000000000000  ; =-1970324836974592
     354: eb0a013f     	cmp	x9, x10
     358: 54000581     	b.ne	0x408 <_nx_1+0x15c>
     35c: 370005e8     	tbnz	w8, #0x0, 0x418 <_nx_1+0x16c>
     360: 1400000d     	b	0x394 <_nx_1+0xe8>
     364: f100111f     	cmp	x8, #0x4
     368: 54000580     	b.eq	0x418 <_nx_1+0x16c>
     36c: f100151f     	cmp	x8, #0x5
     370: 54001040     	b.eq	0x578 <_nx_1+0x2cc>
     374: a9437bfd     	ldp	x29, x30, [sp, #0x30]
     378: a9424ff4     	ldp	x20, x19, [sp, #0x20]
     37c: a94157f6     	ldp	x22, x21, [sp, #0x10]
     380: 910103ff     	add	sp, sp, #0x40
     384: d65f03c0     	ret
     388: f9000adf     	str	xzr, [x22, #0x10]
     38c: f9000edf     	str	xzr, [x22, #0x18]
     390: 1400000a     	b	0x3b8 <_nx_1+0x10c>
     394: 52800000     	mov	w0, #0x0                ; =0
     398: f9401688     	ldr	x8, [x20, #0x28]
     39c: 91008108     	add	x8, x8, #0x20
     3a0: f9000268     	str	x8, [x19]
     3a4: a9437bfd     	ldp	x29, x30, [sp, #0x30]
     3a8: a9424ff4     	ldp	x20, x19, [sp, #0x20]
     3ac: a94157f6     	ldp	x22, x21, [sp, #0x10]
     3b0: 910103ff     	add	sp, sp, #0x40
     3b4: d65f03c0     	ret
     3b8: fd400ac0     	ldr	d0, [x22, #0x10]
     3bc: 1e602000     	fcmp	d0, d0
     3c0: 9e660008     	fmov	x8, d0
     3c4: 92510d08     	and	x8, x8, #0x7800000000000
     3c8: fa406904     	ccmp	x8, #0x0, #0x4, vs
     3cc: 54001601     	b.ne	0x68c <_nx_1+0x3e0>
     3d0: fd4006c1     	ldr	d1, [x22, #0x8]
     3d4: 1e612020     	fcmp	d1, d1
     3d8: 9e660028     	fmov	x8, d1
     3dc: 92510d08     	and	x8, x8, #0x7800000000000
     3e0: fa406904     	ccmp	x8, #0x0, #0x4, vs
     3e4: 54001541     	b.ne	0x68c <_nx_1+0x3e0>
     3e8: 1e612000     	fcmp	d0, d1
     3ec: d2ffff28     	mov	x8, #-0x7000000000000   ; =-1970324836974592
     3f0: 9a885508     	cinc	x8, x8, mi
     3f4: f90012c8     	str	x8, [x22, #0x20]
     3f8: 92514109     	and	x9, x8, #0xffff800000000000
     3fc: d2ffff2a     	mov	x10, #-0x7000000000000  ; =-1970324836974592
     400: eb0a013f     	cmp	x9, x10
     404: 54fffac0     	b.eq	0x35c <_nx_1+0xb0>
     408: d2d00008     	mov	x8, #0x800000000000     ; =140737488355328
     40c: f2ffff08     	movk	x8, #0xfff8, lsl #48
     410: eb08013f     	cmp	x9, x8
     414: 54fffc00     	b.eq	0x394 <_nx_1+0xe8>
     418: f94002c0     	ldr	x0, [x22]
     41c: f9400ac1     	ldr	x1, [x22, #0x10]
     420: 92514008     	and	x8, x0, #0xffff800000000000
     424: d2d00009     	mov	x9, #0x800000000000     ; =140737488355328
     428: f2ffffa9     	movk	x9, #0xfffd, lsl #48
     42c: eb09011f     	cmp	x8, x9
     430: 540006c0     	b.eq	0x508 <_nx_1+0x25c>
     434: d2ffff89     	mov	x9, #-0x4000000000000   ; =-1125899906842624
     438: eb09011f     	cmp	x8, x9
     43c: 54000380     	b.eq	0x4ac <_nx_1+0x200>
     440: d2d00009     	mov	x9, #0x800000000000     ; =140737488355328
     444: f2ffff69     	movk	x9, #0xfffb, lsl #48
     448: eb09011f     	cmp	x8, x9
     44c: 540008c1     	b.ne	0x564 <_nx_1+0x2b8>
     450: 9e670020     	fmov	d0, x1
     454: 92510c28     	and	x8, x1, #0x7800000000000
     458: 1e602000     	fcmp	d0, d0
     45c: fa406904     	ccmp	x8, #0x0, #0x4, vs
     460: 1e780008     	fcvtzs	w8, d0
     464: 1e620101     	scvtf	d1, w8
     468: d2f83c09     	mov	x9, #-0x3e20000000000000 ; =-4476578029606273024
     46c: 9e670122     	fmov	d2, x9
     470: 1e620408     	fccmp	d0, d2, #0x8, eq
     474: b26a67e9     	mov	x9, #0xffffffc00000     ; =281474972516352
     478: f2e83be9     	movk	x9, #0x41df, lsl #48
     47c: 9e670122     	fmov	d2, x9
     480: 1e62a402     	fccmp	d0, d2, #0x2, ge
     484: 1e619400     	fccmp	d0, d1, #0x0, ls
     488: 540005e1     	b.ne	0x544 <_nx_1+0x298>
     48c: 9240b809     	and	x9, x0, #0x7fffffffffff
     490: b940112b     	ldr	w11, [x9, #0x10]
     494: b24d37ea     	mov	x10, #-0x7ffffffffffff  ; =-2251799813685247
     498: f2d0000a     	movk	x10, #0x8000, lsl #32
     49c: 6b08017f     	cmp	w11, w8
     4a0: 54000c69     	b.ls	0x62c <_nx_1+0x380>
     4a4: f9400d29     	ldr	x9, [x9, #0x18]
     4a8: 14000016     	b	0x500 <_nx_1+0x254>
     4ac: 9e670020     	fmov	d0, x1
     4b0: 92510c28     	and	x8, x1, #0x7800000000000
     4b4: 1e602000     	fcmp	d0, d0
     4b8: fa406904     	ccmp	x8, #0x0, #0x4, vs
     4bc: 1e780008     	fcvtzs	w8, d0
     4c0: 1e620101     	scvtf	d1, w8
     4c4: d2f83c09     	mov	x9, #-0x3e20000000000000 ; =-4476578029606273024
     4c8: 9e670122     	fmov	d2, x9
     4cc: 1e620408     	fccmp	d0, d2, #0x8, eq
     4d0: b26a67e9     	mov	x9, #0xffffffc00000     ; =281474972516352
     4d4: f2e83be9     	movk	x9, #0x41df, lsl #48
     4d8: 9e670122     	fmov	d2, x9
     4dc: 1e62a402     	fccmp	d0, d2, #0x2, ge
     4e0: 1e619400     	fccmp	d0, d1, #0x0, ls
     4e4: 54000301     	b.ne	0x544 <_nx_1+0x298>
     4e8: 9240b809     	and	x9, x0, #0x7fffffffffff
     4ec: b85f012b     	ldur	w11, [x9, #-0x10]
     4f0: b24d37ea     	mov	x10, #-0x7ffffffffffff  ; =-2251799813685247
     4f4: f2d0000a     	movk	x10, #0x8000, lsl #32
     4f8: 6b08017f     	cmp	w11, w8
     4fc: 54000989     	b.ls	0x62c <_nx_1+0x380>
     500: f868d92a     	ldr	x10, [x9, w8, sxtw #3]
     504: 1400004a     	b	0x62c <_nx_1+0x380>
     508: 9e670020     	fmov	d0, x1
     50c: 92510c28     	and	x8, x1, #0x7800000000000
     510: 1e602000     	fcmp	d0, d0
     514: fa406904     	ccmp	x8, #0x0, #0x4, vs
     518: 1e780008     	fcvtzs	w8, d0
     51c: 1e620101     	scvtf	d1, w8
     520: d2f83c09     	mov	x9, #-0x3e20000000000000 ; =-4476578029606273024
     524: 9e670122     	fmov	d2, x9
     528: 1e620408     	fccmp	d0, d2, #0x8, eq
     52c: b26a67e9     	mov	x9, #0xffffffc00000     ; =281474972516352
     530: f2e83be9     	movk	x9, #0x41df, lsl #48
     534: 9e670122     	fmov	d2, x9
     538: 1e62a402     	fccmp	d0, d2, #0x2, ge
     53c: 1e619400     	fccmp	d0, d1, #0x0, ls
     540: 54000620     	b.eq	0x604 <_nx_1+0x358>
     544: f90016d5     	str	x21, [x22, #0x28]
     548: fd400ec0     	ldr	d0, [x22, #0x18]
     54c: 1e602000     	fcmp	d0, d0
     550: 9e660008     	fmov	x8, d0
     554: 92510d08     	and	x8, x8, #0x7800000000000
     558: fa406904     	ccmp	x8, #0x0, #0x4, vs
     55c: 540001a0     	b.eq	0x590 <_nx_1+0x2e4>
     560: 1400003a     	b	0x648 <_nx_1+0x39c>
     564: 910023e2     	add	x2, sp, #0x8
     568: 94000000     	bl	0x568 <_nx_1+0x2bc>
		0000000000000568:  ARM64_RELOC_BRANCH26	_bender_native_table_get_fast
     56c: 34000800     	cbz	w0, 0x66c <_nx_1+0x3c0>
     570: f94007e8     	ldr	x8, [sp, #0x8]
     574: f90016c8     	str	x8, [x22, #0x28]
     578: fd400ec0     	ldr	d0, [x22, #0x18]
     57c: 1e602000     	fcmp	d0, d0
     580: 9e660008     	fmov	x8, d0
     584: 92510d08     	and	x8, x8, #0x7800000000000
     588: fa406904     	ccmp	x8, #0x0, #0x4, vs
     58c: 540005e1     	b.ne	0x648 <_nx_1+0x39c>
     590: fd4016c1     	ldr	d1, [x22, #0x28]
     594: 1e612020     	fcmp	d1, d1
     598: 9e660028     	fmov	x8, d1
     59c: 92510d08     	and	x8, x8, #0x7800000000000
     5a0: fa406904     	ccmp	x8, #0x0, #0x4, vs
     5a4: 54000521     	b.ne	0x648 <_nx_1+0x39c>
     5a8: 1e612800     	fadd	d0, d0, d1
     5ac: fd000ec0     	str	d0, [x22, #0x18]
     5b0: fd400ac0     	ldr	d0, [x22, #0x10]
     5b4: 1e602000     	fcmp	d0, d0
     5b8: 9e660008     	fmov	x8, d0
     5bc: 92510d08     	and	x8, x8, #0x7800000000000
     5c0: fa406904     	ccmp	x8, #0x0, #0x4, vs
     5c4: 54000761     	b.ne	0x6b0 <_nx_1+0x404>
     5c8: 1e6e1001     	fmov	d1, #1.00000000
     5cc: 1e612800     	fadd	d0, d0, d1
     5d0: fd000ac0     	str	d0, [x22, #0x10]
     5d4: 52800020     	mov	w0, #0x1                ; =1
     5d8: 94000000     	bl	0x5d8 <_nx_1+0x32c>
		00000000000005d8:  ARM64_RELOC_BRANCH26	_bender_native_poll
     5dc: 34ffeee0     	cbz	w0, 0x3b8 <_nx_1+0x10c>
     5e0: f9401688     	ldr	x8, [x20, #0x28]
     5e4: 91007108     	add	x8, x8, #0x1c
     5e8: f9000268     	str	x8, [x19]
     5ec: 52800020     	mov	w0, #0x1                ; =1
     5f0: a9437bfd     	ldp	x29, x30, [sp, #0x30]
     5f4: a9424ff4     	ldp	x20, x19, [sp, #0x20]
     5f8: a94157f6     	ldp	x22, x21, [sp, #0x10]
     5fc: 910103ff     	add	sp, sp, #0x40
     600: d65f03c0     	ret
     604: 9240b809     	and	x9, x0, #0x7fffffffffff
     608: b940112b     	ldr	w11, [x9, #0x10]
     60c: b24d37ea     	mov	x10, #-0x7ffffffffffff  ; =-2251799813685247
     610: f2d0000a     	movk	x10, #0x8000, lsl #32
     614: 6b08017f     	cmp	w11, w8
     618: 540000a9     	b.ls	0x62c <_nx_1+0x380>
     61c: f9400d29     	ldr	x9, [x9, #0x18]
     620: 3c68c920     	ldr	b0, [x9, w8, sxtw]
     624: 7e61d800     	ucvtf	d0, d0
     628: 9e66000a     	fmov	x10, d0
     62c: f90016ca     	str	x10, [x22, #0x28]
     630: fd400ec0     	ldr	d0, [x22, #0x18]
     634: 1e602000     	fcmp	d0, d0
     638: 9e660008     	fmov	x8, d0
     63c: 92510d08     	and	x8, x8, #0x7800000000000
     640: fa406904     	ccmp	x8, #0x0, #0x4, vs
     644: 54fffa60     	b.eq	0x590 <_nx_1+0x2e4>
     648: 52800000     	mov	w0, #0x0                ; =0
     64c: f9401688     	ldr	x8, [x20, #0x28]
     650: 91005108     	add	x8, x8, #0x14
     654: f9000268     	str	x8, [x19]
     658: a9437bfd     	ldp	x29, x30, [sp, #0x30]
     65c: a9424ff4     	ldp	x20, x19, [sp, #0x20]
     660: a94157f6     	ldp	x22, x21, [sp, #0x10]
     664: 910103ff     	add	sp, sp, #0x40
     668: d65f03c0     	ret
     66c: f9401688     	ldr	x8, [x20, #0x28]
     670: 91004108     	add	x8, x8, #0x10
     674: f9000268     	str	x8, [x19]
     678: a9437bfd     	ldp	x29, x30, [sp, #0x30]
     67c: a9424ff4     	ldp	x20, x19, [sp, #0x20]
     680: a94157f6     	ldp	x22, x21, [sp, #0x10]
     684: 910103ff     	add	sp, sp, #0x40
     688: d65f03c0     	ret
     68c: 52800000     	mov	w0, #0x0                ; =0
     690: f9401688     	ldr	x8, [x20, #0x28]
     694: 91002108     	add	x8, x8, #0x8
     698: f9000268     	str	x8, [x19]
     69c: a9437bfd     	ldp	x29, x30, [sp, #0x30]
     6a0: a9424ff4     	ldp	x20, x19, [sp, #0x20]
     6a4: a94157f6     	ldp	x22, x21, [sp, #0x10]
     6a8: 910103ff     	add	sp, sp, #0x40
     6ac: d65f03c0     	ret
     6b0: 52800000     	mov	w0, #0x0                ; =0
     6b4: f9401688     	ldr	x8, [x20, #0x28]
     6b8: 91006108     	add	x8, x8, #0x18
     6bc: f9000268     	str	x8, [x19]
     6c0: a9437bfd     	ldp	x29, x30, [sp, #0x30]
     6c4: a9424ff4     	ldp	x20, x19, [sp, #0x20]
     6c8: a94157f6     	ldp	x22, x21, [sp, #0x10]
     6cc: 910103ff     	add	sp, sp, #0x40
     6d0: d65f03c0     	ret
