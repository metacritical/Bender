
/tmp/bender-private-call-uWcYfs8x/measure/private-call-bench:	file format mach-o arm64

Disassembly of section __TEXT,__text:

0000000100001c28 <_nx_1_core>:
100001c28:     	sub	sp, sp, #0x60
100001c2c:     	stp	d9, d8, [sp, #0x10]
100001c30:     	stp	x24, x23, [sp, #0x20]
100001c34:     	stp	x22, x21, [sp, #0x30]
100001c38:     	stp	x20, x19, [sp, #0x40]
100001c3c:     	stp	x29, x30, [sp, #0x50]
100001c40:     	add	x29, sp, #0x50
100001c44:     	mov	x21, x3
100001c48:     	mov	x19, x2
100001c4c:     	ldr	x9, [x2]
100001c50:     	ldr	x8, [x1, #0x28]
100001c54:     	sub	x9, x9, x8
100001c58:     	asr	x9, x9, #2
100001c5c:     	cbz	x9, 0x100001c8c <_nx_1_core+0x64>
100001c60:     	cmp	x9, #0x1
100001c64:     	b.eq	0x100001d40 <_nx_1_core+0x118>
100001c68:     	cbz	x21, 0x100001d48 <_nx_1_core+0x120>
100001c6c:     	mov	x0, x21
100001c70:     	ldp	x29, x30, [sp, #0x50]
100001c74:     	ldp	x20, x19, [sp, #0x40]
100001c78:     	ldp	x22, x21, [sp, #0x30]
100001c7c:     	ldp	x24, x23, [sp, #0x20]
100001c80:     	ldp	d9, d8, [sp, #0x10]
100001c84:     	add	sp, sp, #0x60
100001c88:     	b	0x100016a30 <_bender_native_private_context_init>
100001c8c:     	mov	x20, x1
100001c90:     	mov	x22, x0
100001c94:     	ldr	x23, [x0, #0x30]
100001c98:     	ldrsw	x24, [x0, #0x14]
100001c9c:     	cbz	x21, 0x100001d00 <_nx_1_core+0xd8>
100001ca0:     	add	x3, sp, #0x8
100001ca4:     	mov	x4, sp
100001ca8:     	mov	x0, x21
100001cac:     	mov	x1, x22
100001cb0:     	mov	x2, x19
100001cb4:     	bl	0x1000180fc <_bender_native_private_args>
100001cb8:     	cbz	w0, 0x100001cf8 <_nx_1_core+0xd0>
100001cbc:     	ldp	d1, d0, [sp]
100001cc0:     	bl	0x100001d78 <_nx_1_raw>
100001cc4:     	mov.16b	v8, v0
100001cc8:     	mov	x0, x21
100001ccc:     	mov	x1, x22
100001cd0:     	mov	x2, x19
100001cd4:     	bl	0x10001817c <_bender_native_private_result>
100001cd8:     	cbnz	w0, 0x100001d3c <_nx_1_core+0x114>
100001cdc:     	ldr	x8, [x22, #0x30]
100001ce0:     	ldrsw	x9, [x22, #0x14]
100001ce4:     	add	x8, x8, x9, lsl #3
100001ce8:     	str	d8, [x8, #0x10]
100001cec:     	mov	x0, x21
100001cf0:     	bl	0x100016a30 <_bender_native_private_context_init>
100001cf4:     	b	0x100001d3c <_nx_1_core+0x114>
100001cf8:     	mov	x0, x21
100001cfc:     	bl	0x100016a30 <_bender_native_private_context_init>
100001d00:     	add	x22, x23, x24, lsl #3
100001d04:     	ldr	d0, [x22]
100001d08:     	fcmp	d0, d0
100001d0c:     	fmov	x8, d0
100001d10:     	and	x8, x8, #0x7800000000000
100001d14:     	ccmp	x8, #0x0, #0x4, vs
100001d18:     	b.ne	0x100001d64 <_nx_1_core+0x13c>
100001d1c:     	ldr	d1, [x22, #0x8]
100001d20:     	fcmp	d1, d1
100001d24:     	fmov	x8, d1
100001d28:     	and	x8, x8, #0x7800000000000
100001d2c:     	ccmp	x8, #0x0, #0x4, vs
100001d30:     	b.ne	0x100001d64 <_nx_1_core+0x13c>
100001d34:     	bl	0x100001d78 <_nx_1_raw>
100001d38:     	str	d0, [x22, #0x10]
100001d3c:     	ldr	x8, [x20, #0x28]
100001d40:     	add	x8, x8, #0x4
100001d44:     	str	x8, [x19]
100001d48:     	ldp	x29, x30, [sp, #0x50]
100001d4c:     	ldp	x20, x19, [sp, #0x40]
100001d50:     	ldp	x22, x21, [sp, #0x30]
100001d54:     	ldp	x24, x23, [sp, #0x20]
100001d58:     	ldp	d9, d8, [sp, #0x10]
100001d5c:     	add	sp, sp, #0x60
100001d60:     	ret
100001d64:     	cbz	x21, 0x100001d70 <_nx_1_core+0x148>
100001d68:     	mov	x0, x21
100001d6c:     	bl	0x100016a30 <_bender_native_private_context_init>
100001d70:     	ldr	x8, [x20, #0x28]
100001d74:     	b	0x100001d44 <_nx_1_core+0x11c>

0000000100001d78 <_nx_1_raw>:
100001d78:     	fadd	d0, d0, d1
100001d7c:     	ret

0000000100002170 <_nx_4_core>:
100002170:     	sub	sp, sp, #0x50
100002174:     	stp	x24, x23, [sp, #0x10]
100002178:     	stp	x22, x21, [sp, #0x20]
10000217c:     	stp	x20, x19, [sp, #0x30]
100002180:     	stp	x29, x30, [sp, #0x40]
100002184:     	add	x29, sp, #0x40
100002188:     	mov	x21, x3
10000218c:     	mov	x19, x2
100002190:     	mov	x20, x1
100002194:     	mov	x22, x0
100002198:     	ldr	x8, [x0, #0x30]
10000219c:     	ldrsw	x9, [x0, #0x14]
1000021a0:     	add	x23, x8, x9, lsl #3
1000021a4:     	ldr	x9, [x2]
1000021a8:     	ldr	x8, [x20, #0x28]!
1000021ac:     	sub	x9, x9, x8
1000021b0:     	asr	x9, x9, #2
1000021b4:     	cmp	x9, #0x1
1000021b8:     	b.le	0x1000021d8 <_nx_4_core+0x68>
1000021bc:     	cmp	x9, #0x2
1000021c0:     	b.eq	0x1000021f4 <_nx_4_core+0x84>
1000021c4:     	cmp	x9, #0x3
1000021c8:     	b.eq	0x100002248 <_nx_4_core+0xd8>
1000021cc:     	cmp	x9, #0x4
1000021d0:     	b.eq	0x1000023c0 <_nx_4_core+0x250>
1000021d4:     	b	0x100002340 <_nx_4_core+0x1d0>
1000021d8:     	cbz	x9, 0x100002274 <_nx_4_core+0x104>
1000021dc:     	cmp	x9, #0x1
1000021e0:     	b.ne	0x100002340 <_nx_4_core+0x1d0>
1000021e4:     	add	x8, x8, #0x4
1000021e8:     	str	x8, [x19]
1000021ec:     	cbnz	x21, 0x1000022dc <_nx_4_core+0x16c>
1000021f0:     	b	0x100002380 <_nx_4_core+0x210>
1000021f4:     	add	x8, x8, #0x8
1000021f8:     	str	x8, [x19]
1000021fc:     	cbz	x21, 0x100002414 <_nx_4_core+0x2a4>
100002200:     	mov	x0, x21
100002204:     	mov	x1, x22
100002208:     	mov	x2, x19
10000220c:     	bl	0x100017d04 <_bender_native_private_call>
100002210:     	cmp	w0, #0x1
100002214:     	b.eq	0x1000023e4 <_nx_4_core+0x274>
100002218:     	cmp	w0, #0x2
10000221c:     	b.ne	0x100002400 <_nx_4_core+0x290>
100002220:     	ldr	x8, [x20]
100002224:     	add	x8, x8, #0x8
100002228:     	str	x8, [x19]
10000222c:     	mov	w0, #0x1                ; =1
100002230:     	ldp	x29, x30, [sp, #0x40]
100002234:     	ldp	x20, x19, [sp, #0x30]
100002238:     	ldp	x22, x21, [sp, #0x20]
10000223c:     	ldp	x24, x23, [sp, #0x10]
100002240:     	add	sp, sp, #0x50
100002244:     	ret
100002248:     	add	x8, x8, #0xc
10000224c:     	str	x8, [x19]
100002250:     	cbz	x21, 0x100002398 <_nx_4_core+0x228>
100002254:     	add	x3, sp, #0x8
100002258:     	mov	x0, x21
10000225c:     	mov	x1, x22
100002260:     	mov	x2, x19
100002264:     	bl	0x10001824c <_bender_native_private_take>
100002268:     	cbz	w0, 0x100002390 <_nx_4_core+0x220>
10000226c:     	ldr	d0, [sp, #0x8]
100002270:     	b	0x1000023b0 <_nx_4_core+0x240>
100002274:     	ldr	d0, [x23, #0x8]
100002278:     	fcmp	d0, d0
10000227c:     	fmov	x9, d0
100002280:     	and	x9, x9, #0x7800000000000
100002284:     	ccmp	x9, #0x0, #0x4, vs
100002288:     	b.ne	0x10000247c <_nx_4_core+0x30c>
10000228c:     	fmov	d1, #1.00000000
100002290:     	fadd	d0, d0, d1
100002294:     	str	d0, [x23, #0x18]
100002298:     	ldr	x8, [x20]
10000229c:     	add	x8, x8, #0x4
1000022a0:     	str	x8, [x19]
1000022a4:     	cbz	x21, 0x100002374 <_nx_4_core+0x204>
1000022a8:     	ldr	d1, [x23, #0x10]
1000022ac:     	fcmp	d1, d1
1000022b0:     	fmov	x8, d1
1000022b4:     	and	x8, x8, #0x7800000000000
1000022b8:     	mov	x0, x21
1000022bc:     	ccmp	x8, #0x0, #0x4, vs
1000022c0:     	b.ne	0x100002494 <_nx_4_core+0x324>
1000022c4:     	mov	x1, x22
1000022c8:     	mov	x2, x19
1000022cc:     	bl	0x10001754c <_bender_native_private_prepare>
1000022d0:     	ldr	x8, [x20]
1000022d4:     	add	x8, x8, #0x4
1000022d8:     	str	x8, [x19]
1000022dc:     	adrp	x3, 0x100002000 <_nx_3+0x8c>
1000022e0:     	add	x3, x3, #0x4b8
1000022e4:     	mov	x0, x21
1000022e8:     	mov	x1, x22
1000022ec:     	mov	x2, x19
1000022f0:     	bl	0x100017798 <_bender_native_private_push2>
1000022f4:     	cbz	w0, 0x100002368 <_nx_4_core+0x1f8>
1000022f8:     	ldr	x8, [x22, #0x30]
1000022fc:     	ldrsw	x9, [x22, #0x14]
100002300:     	add	x8, x8, x9, lsl #3
100002304:     	ldur	x8, [x8, #-0x20]
100002308:     	cbz	x8, 0x100002344 <_nx_4_core+0x1d4>
10000230c:     	ldr	x20, [x8, #0x10]
100002310:     	cbz	x20, 0x100002344 <_nx_4_core+0x1d4>
100002314:     	adrp	x1, 0x100154000 <_native_init.regs>
100002318:     	add	x1, x1, #0x138
10000231c:     	mov	x0, x20
100002320:     	bl	0x1000161c8 <_bender_native_matches>
100002324:     	cbz	w0, 0x100002344 <_nx_4_core+0x1d4>
100002328:     	ldr	x8, [x19]
10000232c:     	ldr	x9, [x20, #0x28]!
100002330:     	add	x9, x9, #0x8
100002334:     	cmp	x8, x9
100002338:     	b.ne	0x100002344 <_nx_4_core+0x1d4>
10000233c:     	b	0x100002200 <_nx_4_core+0x90>
100002340:     	cbz	x21, 0x10000234c <_nx_4_core+0x1dc>
100002344:     	mov	x0, x21
100002348:     	bl	0x100016a30 <_bender_native_private_context_init>
10000234c:     	mov	w0, #0x0                ; =0
100002350:     	ldp	x29, x30, [sp, #0x40]
100002354:     	ldp	x20, x19, [sp, #0x30]
100002358:     	ldp	x22, x21, [sp, #0x20]
10000235c:     	ldp	x24, x23, [sp, #0x10]
100002360:     	add	sp, sp, #0x50
100002364:     	ret
100002368:     	mov	x0, x21
10000236c:     	bl	0x100016a30 <_bender_native_private_context_init>
100002370:     	b	0x100002380 <_nx_4_core+0x210>
100002374:     	ldr	x8, [x20]
100002378:     	add	x8, x8, #0x4
10000237c:     	str	x8, [x19]
100002380:     	mov	w0, #0x0                ; =0
100002384:     	ldr	x8, [x20]
100002388:     	add	x8, x8, #0x4
10000238c:     	b	0x1000023c8 <_nx_4_core+0x258>
100002390:     	mov	x0, x21
100002394:     	bl	0x100016a30 <_bender_native_private_context_init>
100002398:     	ldr	d0, [x23, #0x20]
10000239c:     	fcmp	d0, d0
1000023a0:     	fmov	x8, d0
1000023a4:     	and	x8, x8, #0x7800000000000
1000023a8:     	ccmp	x8, #0x0, #0x4, vs
1000023ac:     	b.ne	0x10000249c <_nx_4_core+0x32c>
1000023b0:     	fmov	d1, #2.00000000
1000023b4:     	fadd	d0, d0, d1
1000023b8:     	str	d0, [x23, #0x18]
1000023bc:     	ldr	x8, [x20]
1000023c0:     	mov	w0, #0x0                ; =0
1000023c4:     	add	x8, x8, #0x10
1000023c8:     	str	x8, [x19]
1000023cc:     	ldp	x29, x30, [sp, #0x40]
1000023d0:     	ldp	x20, x19, [sp, #0x30]
1000023d4:     	ldp	x22, x21, [sp, #0x20]
1000023d8:     	ldp	x24, x23, [sp, #0x10]
1000023dc:     	add	sp, sp, #0x50
1000023e0:     	ret
1000023e4:     	mov	w0, #0x2                ; =2
1000023e8:     	ldp	x29, x30, [sp, #0x40]
1000023ec:     	ldp	x20, x19, [sp, #0x30]
1000023f0:     	ldp	x22, x21, [sp, #0x20]
1000023f4:     	ldp	x24, x23, [sp, #0x10]
1000023f8:     	add	sp, sp, #0x50
1000023fc:     	ret
100002400:     	mov	x0, x21
100002404:     	bl	0x100016a30 <_bender_native_private_context_init>
100002408:     	ldr	x8, [x22, #0x30]
10000240c:     	ldrsw	x9, [x22, #0x14]
100002410:     	add	x23, x8, x9, lsl #3
100002414:     	ldr	w8, [x22, #0xd0]
100002418:     	cbz	w8, 0x10000242c <_nx_4_core+0x2bc>
10000241c:     	mov	w0, #0x0                ; =0
100002420:     	ldr	x8, [x20]
100002424:     	add	x8, x8, #0x8
100002428:     	b	0x1000023c8 <_nx_4_core+0x258>
10000242c:     	str	xzr, [sp, #0x8]
100002430:     	ldp	w9, w8, [x22, #0x18]
100002434:     	sub	w2, w8, w9
100002438:     	ldr	x8, [x20]
10000243c:     	ldr	x1, [x23]
100002440:     	add	x3, x8, #0x8
100002444:     	add	x4, sp, #0x8
100002448:     	mov	x0, x22
10000244c:     	bl	0x100017e98 <_bender_native_call_enter>
100002450:     	cmp	w0, #0x2
100002454:     	b.eq	0x10000246c <_nx_4_core+0x2fc>
100002458:     	cmp	w0, #0x1
10000245c:     	b.ne	0x10000241c <_nx_4_core+0x2ac>
100002460:     	mov	w0, #0x2                ; =2
100002464:     	ldr	x8, [sp, #0x8]
100002468:     	b	0x1000023c8 <_nx_4_core+0x258>
10000246c:     	ldr	x8, [x20]
100002470:     	add	x8, x8, #0x8
100002474:     	mov	w0, #0x1                ; =1
100002478:     	b	0x1000023c8 <_nx_4_core+0x258>
10000247c:     	cbz	x21, 0x10000248c <_nx_4_core+0x31c>
100002480:     	mov	x0, x21
100002484:     	bl	0x100016a30 <_bender_native_private_context_init>
100002488:     	ldr	x8, [x20]
10000248c:     	mov	w0, #0x0                ; =0
100002490:     	b	0x1000023c8 <_nx_4_core+0x258>
100002494:     	bl	0x100016a30 <_bender_native_private_context_init>
100002498:     	b	0x1000022d0 <_nx_4_core+0x160>
10000249c:     	cbz	x21, 0x1000024a8 <_nx_4_core+0x338>
1000024a0:     	mov	x0, x21
1000024a4:     	bl	0x100016a30 <_bender_native_private_context_init>
1000024a8:     	mov	w0, #0x0                ; =0
1000024ac:     	ldr	x8, [x20]
1000024b0:     	add	x8, x8, #0xc
1000024b4:     	b	0x1000023c8 <_nx_4_core+0x258>

000000010001754c <_bender_native_private_prepare>:
10001754c:     	sub	sp, sp, #0x60
100017550:     	stp	x29, x30, [sp, #0x50]
100017554:     	add	x29, sp, #0x50
100017558:     	mov	x8, x0
10001755c:     	ldr	w9, [x0]
100017560:     	cbz	w9, 0x100017584 <_bender_native_private_prepare+0x38>
100017564:     	mov	w0, #0x0                ; =0
100017568:     	movi.2d	v0, #0000000000000000
10001756c:     	stp	q0, q0, [x8, #0x40]
100017570:     	stp	q0, q0, [x8, #0x20]
100017574:     	stp	q0, q0, [x8]
100017578:     	ldp	x29, x30, [sp, #0x50]
10001757c:     	add	sp, sp, #0x60
100017580:     	ret
100017584:     	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
100017588:     	add	x0, x0, #0xc40
10001758c:     	ldr	x9, [x0]
100017590:     	blr	x9
100017594:     	ldr	w9, [x0]
100017598:     	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
10001759c:     	add	x0, x0, #0xc28
1000175a0:     	ldr	x10, [x0]
1000175a4:     	blr	x10
1000175a8:     	cbz	x1, 0x100017564 <_bender_native_private_prepare+0x18>
1000175ac:     	ldr	w10, [x0, #0x8c8]
1000175b0:     	adrp	x11, 0x10020b000 <_bender_lane_probe_stop0+0x5590>
1000175b4:     	ldr	w11, [x11, #0xd30]
1000175b8:     	ldr	x12, [x0, #0x8e0]
1000175bc:     	cmp	w9, #0x0
1000175c0:     	ccmp	w10, #0x0, #0x4, ne
1000175c4:     	ccmp	w11, #0x0, #0x0, ne
1000175c8:     	ccmp	x12, x1, #0x0, eq
1000175cc:     	b.ne	0x100017564 <_bender_native_private_prepare+0x18>
1000175d0:     	ldrb	w9, [x1, #0x13]
1000175d4:     	tbnz	w9, #0x0, 0x100017564 <_bender_native_private_prepare+0x18>
1000175d8:     	ldr	w9, [x1, #0xd0]
1000175dc:     	cbnz	w9, 0x100017564 <_bender_native_private_prepare+0x18>
1000175e0:     	ldr	w11, [x1, #0x1c]
1000175e4:     	ldr	w9, [x1, #0x24]
1000175e8:     	cmp	w11, w9
1000175ec:     	b.gt	0x100017564 <_bender_native_private_prepare+0x18>
1000175f0:     	ldr	x9, [x0, #0x980]
1000175f4:     	cbnz	x9, 0x100017564 <_bender_native_private_prepare+0x18>
1000175f8:     	ldr	w9, [x1, #0x14]
1000175fc:     	cmp	w9, #0x4
100017600:     	b.lt	0x100017564 <_bender_native_private_prepare+0x18>
100017604:     	fmov	x10, d0
100017608:     	and	x10, x10, #0x7fffffffffffffff
10001760c:     	mov	x12, #0x7fefffffffffffff ; =9218868437227405311
100017610:     	cmp	x10, x12
100017614:     	cset	w10, gt
100017618:     	fmov	x13, d1
10001761c:     	and	x13, x13, #0x7fffffffffffffff
100017620:     	cmp	x13, x12
100017624:     	b.gt	0x100017564 <_bender_native_private_prepare+0x18>
100017628:     	tbnz	w10, #0x0, 0x100017564 <_bender_native_private_prepare+0x18>
10001762c:     	cmp	w9, w11
100017630:     	b.gt	0x100017564 <_bender_native_private_prepare+0x18>
100017634:     	ldr	x12, [x1, #0x30]
100017638:     	add	x13, x12, x9, lsl #3
10001763c:     	ldur	x10, [x13, #-0x20]
100017640:     	cbz	x10, 0x100017564 <_bender_native_private_prepare+0x18>
100017644:     	ldr	x10, [x10, #0x10]
100017648:     	cbz	x10, 0x100017564 <_bender_native_private_prepare+0x18>
10001764c:     	ldr	x14, [x10, #0x30]
100017650:     	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
100017654:     	add	x0, x0, #0xc58
100017658:     	ldr	x10, [x0]
10001765c:     	blr	x10
100017660:     	ldr	w15, [x0]
100017664:     	cbz	w15, 0x100017564 <_bender_native_private_prepare+0x18>
100017668:     	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
10001766c:     	add	x0, x0, #0xc70
100017670:     	ldr	x10, [x0]
100017674:     	blr	x10
100017678:     	mov	x3, #0x0                ; =0
10001767c:     	ldr	x10, [x0, x3, lsl #3]
100017680:     	ldr	x16, [x10, #0x8]
100017684:     	cmp	x16, x14
100017688:     	b.eq	0x10001769c <_bender_native_private_prepare+0x150>
10001768c:     	add	x3, x3, #0x1
100017690:     	cmp	x15, x3
100017694:     	b.ne	0x10001767c <_bender_native_private_prepare+0x130>
100017698:     	b	0x100017564 <_bender_native_private_prepare+0x18>
10001769c:     	adrp	x0, 0x1001e5000 <_bender_pid_shards+0x84fb0>
1000176a0:     	add	x0, x0, #0xc88
1000176a4:     	ldr	x14, [x0]
1000176a8:     	blr	x14
1000176ac:     	ldrb	w14, [x0, x3]
1000176b0:     	cbnz	w14, 0x100017564 <_bender_native_private_prepare+0x18>
1000176b4:     	ldr	w14, [x10, #0x18]
1000176b8:     	cmp	w14, #0x1
1000176bc:     	b.ne	0x100017564 <_bender_native_private_prepare+0x18>
1000176c0:     	mov	x0, x1
1000176c4:     	stp	x2, x1, [x29, #-0x10]
1000176c8:     	mov	x1, x9
1000176cc:     	mov	x2, x10
1000176d0:     	stur	x8, [x29, #-0x18]
1000176d4:     	str	d1, [sp, #0x18]
1000176d8:     	stur	d0, [x29, #-0x20]
1000176dc:     	str	x9, [sp, #0x10]
1000176e0:     	stp	x13, x10, [sp, #0x20]
1000176e4:     	str	w11, [sp, #0xc]
1000176e8:     	str	x12, [sp]
1000176ec:     	bl	0x100017374 <_private_frame>
1000176f0:     	ldr	x13, [sp]
1000176f4:     	ldp	x11, x12, [sp, #0x20]
1000176f8:     	ldr	w9, [sp, #0xc]
1000176fc:     	ldr	x10, [sp, #0x10]
100017700:     	ldp	x15, x14, [x29, #-0x10]
100017704:     	ldur	d1, [x29, #-0x20]
100017708:     	ldr	d0, [sp, #0x18]
10001770c:     	ldur	x8, [x29, #-0x18]
100017710:     	cbz	x0, 0x100017564 <_bender_native_private_prepare+0x18>
100017714:     	ldr	x15, [x15]
100017718:     	ldr	x16, [x0, #0x28]
10001771c:     	ldr	w17, [x12, #0x20]
100017720:     	add	x16, x16, x17, lsl #2
100017724:     	cmp	x15, x16
100017728:     	b.ne	0x100017564 <_bender_native_private_prepare+0x18>
10001772c:     	ldr	w14, [x14, #0x18]
100017730:     	cmp	w9, w14
100017734:     	b.ne	0x100017564 <_bender_native_private_prepare+0x18>
100017738:     	ldr	w14, [x12, #0x30]
10001773c:     	add	w14, w14, w10
100017740:     	fmov	x15, d1
100017744:     	ldr	x14, [x13, w14, uxtw #3]
100017748:     	cmp	x14, x15
10001774c:     	b.ne	0x100017564 <_bender_native_private_prepare+0x18>
100017750:     	ldr	w14, [x12, #0x34]
100017754:     	add	w14, w14, w10
100017758:     	fmov	x15, d0
10001775c:     	ldr	x13, [x13, w14, uxtw #3]
100017760:     	cmp	x13, x15
100017764:     	b.ne	0x100017564 <_bender_native_private_prepare+0x18>
100017768:     	str	x12, [x8, #0x20]
10001776c:     	str	w10, [x8, #0x4]
100017770:     	ldur	d2, [x11, #-0x8]
100017774:     	stur	d2, [x8, #0x14]
100017778:     	str	w9, [x8, #0xc]
10001777c:     	stp	d1, d0, [x8, #0x30]
100017780:     	stp	d1, d0, [x8, #0x48]
100017784:     	mov	w0, #0x1                ; =1
100017788:     	str	w0, [x8]
10001778c:     	ldp	x29, x30, [sp, #0x50]
100017790:     	add	sp, sp, #0x60
100017794:     	ret

00000001000180fc <_bender_native_private_args>:
1000180fc:     	stp	x22, x21, [sp, #-0x30]!
100018100:     	stp	x20, x19, [sp, #0x10]
100018104:     	stp	x29, x30, [sp, #0x20]
100018108:     	add	x29, sp, #0x20
10001810c:     	mov	x19, x0
100018110:     	ldr	w8, [x0]
100018114:     	cmp	w8, #0x3
100018118:     	b.ne	0x100018158 <_bender_native_private_args+0x5c>
10001811c:     	mov	x20, x4
100018120:     	mov	x21, x3
100018124:     	ldr	x2, [x2]
100018128:     	mov	x0, x19
10001812c:     	bl	0x1000171a8 <_private_child>
100018130:     	cbz	w0, 0x100018158 <_bender_native_private_args+0x5c>
100018134:     	ldr	d0, [x19, #0x30]
100018138:     	str	d0, [x21]
10001813c:     	ldr	d0, [x19, #0x38]
100018140:     	str	d0, [x20]
100018144:     	mov	w0, #0x1                ; =1
100018148:     	ldp	x29, x30, [sp, #0x20]
10001814c:     	ldp	x20, x19, [sp, #0x10]
100018150:     	ldp	x22, x21, [sp], #0x30
100018154:     	ret
100018158:     	mov	w0, #0x0                ; =0
10001815c:     	movi.2d	v0, #0000000000000000
100018160:     	stp	q0, q0, [x19, #0x40]
100018164:     	stp	q0, q0, [x19, #0x20]
100018168:     	stp	q0, q0, [x19]
10001816c:     	ldp	x29, x30, [sp, #0x20]
100018170:     	ldp	x20, x19, [sp, #0x10]
100018174:     	ldp	x22, x21, [sp], #0x30
100018178:     	ret

000000010001817c <_bender_native_private_result>:
10001817c:     	stp	d9, d8, [sp, #-0x30]!
100018180:     	stp	x20, x19, [sp, #0x10]
100018184:     	stp	x29, x30, [sp, #0x20]
100018188:     	add	x29, sp, #0x20
10001818c:     	mov	x19, x0
100018190:     	ldr	w8, [x0]
100018194:     	cmp	w8, #0x3
100018198:     	b.ne	0x100018204 <_bender_native_private_result+0x88>
10001819c:     	mov.16b	v8, v0
1000181a0:     	mov	x20, x1
1000181a4:     	ldr	x2, [x2]
1000181a8:     	mov	x0, x19
1000181ac:     	bl	0x1000171a8 <_private_child>
1000181b0:     	cbz	w0, 0x100018204 <_bender_native_private_result+0x88>
1000181b4:     	ldr	x8, [x20, #0x30]
1000181b8:     	ldr	w9, [x20, #0x14]
1000181bc:     	ldr	x10, [x19, #0x28]
1000181c0:     	ldr	w10, [x10, #0x38]
1000181c4:     	add	w9, w10, w9
1000181c8:     	str	d8, [x8, w9, uxtw #3]
1000181cc:     	fmov	x8, d8
1000181d0:     	and	x8, x8, #0x7fffffffffffffff
1000181d4:     	mov	x9, #0x7fefffffffffffff ; =9218868437227405311
1000181d8:     	cmp	x8, x9
1000181dc:     	b.le	0x100018228 <_bender_native_private_result+0xac>
1000181e0:     	movi.2d	v0, #0000000000000000
1000181e4:     	stp	q0, q0, [x19, #0x40]
1000181e8:     	stp	q0, q0, [x19, #0x20]
1000181ec:     	stp	q0, q0, [x19]
1000181f0:     	mov	w0, #0x1                ; =1
1000181f4:     	ldp	x29, x30, [sp, #0x20]
1000181f8:     	ldp	x20, x19, [sp, #0x10]
1000181fc:     	ldp	d9, d8, [sp], #0x30
100018200:     	ret
100018204:     	mov	w0, #0x0                ; =0
100018208:     	movi.2d	v0, #0000000000000000
10001820c:     	stp	q0, q0, [x19, #0x40]
100018210:     	stp	q0, q0, [x19, #0x20]
100018214:     	stp	q0, q0, [x19]
100018218:     	ldp	x29, x30, [sp, #0x20]
10001821c:     	ldp	x20, x19, [sp, #0x10]
100018220:     	ldp	d9, d8, [sp], #0x30
100018224:     	ret
100018228:     	str	d8, [x19, #0x40]
10001822c:     	str	d8, [x19, #0x58]
100018230:     	mov	w8, #0x4                ; =4
100018234:     	str	w8, [x19]
100018238:     	mov	w0, #0x1                ; =1
10001823c:     	ldp	x29, x30, [sp, #0x20]
100018240:     	ldp	x20, x19, [sp, #0x10]
100018244:     	ldp	d9, d8, [sp], #0x30
100018248:     	ret

000000010001824c <_bender_native_private_take>:
10001824c:     	ldr	w8, [x0]
100018250:     	cmp	w8, #0x4
100018254:     	b.ne	0x100018368 <_bender_native_private_take+0x11c>
100018258:     	stp	d9, d8, [sp, #-0x60]!
10001825c:     	stp	x26, x25, [sp, #0x10]
100018260:     	stp	x24, x23, [sp, #0x20]
100018264:     	stp	x22, x21, [sp, #0x30]
100018268:     	stp	x20, x19, [sp, #0x40]
10001826c:     	stp	x29, x30, [sp, #0x50]
100018270:     	add	x29, sp, #0x50
100018274:     	ldr	d8, [x0, #0x40]
100018278:     	fmov	x8, d8
10001827c:     	and	x8, x8, #0x7fffffffffffffff
100018280:     	mov	x9, #0x7fefffffffffffff ; =9218868437227405311
100018284:     	cmp	x8, x9
100018288:     	b.gt	0x100018384 <_bender_native_private_take+0x138>
10001828c:     	fmov	x21, d8
100018290:     	ldr	x8, [x0, #0x58]
100018294:     	cmp	x8, x21
100018298:     	b.ne	0x100018384 <_bender_native_private_take+0x138>
10001829c:     	mov	x22, x3
1000182a0:     	ldr	x23, [x2]
1000182a4:     	ldr	w19, [x0, #0x4]
1000182a8:     	mov	x24, x0
1000182ac:     	ldr	x20, [x0, #0x20]
1000182b0:     	mov	x25, x1
1000182b4:     	mov	x0, x1
1000182b8:     	mov	x1, x19
1000182bc:     	mov	x2, x20
1000182c0:     	bl	0x100017374 <_private_frame>
1000182c4:     	cbz	x0, 0x1000183b8 <_bender_native_private_take+0x16c>
1000182c8:     	mov	x9, x0
1000182cc:     	ldr	x8, [x25, #0x30]
1000182d0:     	add	x11, x8, x19, lsl #3
1000182d4:     	ldur	w12, [x11, #-0x8]
1000182d8:     	mov	x0, x24
1000182dc:     	ldr	w13, [x24, #0x14]
1000182e0:     	cmp	w12, w13
1000182e4:     	b.ne	0x100018384 <_bender_native_private_take+0x138>
1000182e8:     	ldur	w11, [x11, #-0x4]
1000182ec:     	ldr	w12, [x0, #0x18]
1000182f0:     	cmp	w11, w12
1000182f4:     	b.ne	0x100018384 <_bender_native_private_take+0x138>
1000182f8:     	mov	x10, x25
1000182fc:     	sxtw	x11, w19
100018300:     	ldr	w12, [x25, #0x14]
100018304:     	cmp	w12, w11
100018308:     	b.ne	0x100018384 <_bender_native_private_take+0x138>
10001830c:     	ldr	w12, [x10, #0x18]
100018310:     	ldr	w13, [x0, #0xc]
100018314:     	cmp	w12, w13
100018318:     	b.ne	0x100018384 <_bender_native_private_take+0x138>
10001831c:     	ldr	w10, [x10, #0x1c]
100018320:     	cmp	w10, w12
100018324:     	b.ne	0x100018384 <_bender_native_private_take+0x138>
100018328:     	add	x10, x8, x11, lsl #3
10001832c:     	ldur	x10, [x10, #-0x18]
100018330:     	ldr	x9, [x9, #0x28]
100018334:     	ldr	w11, [x20, #0x28]
100018338:     	add	x9, x9, x11, lsl #2
10001833c:     	cmp	x10, x9
100018340:     	ccmp	x23, x9, #0x0, eq
100018344:     	b.ne	0x100018384 <_bender_native_private_take+0x138>
100018348:     	ldr	w9, [x20, #0x38]
10001834c:     	add	w9, w9, w19
100018350:     	ldr	x8, [x8, w9, uxtw #3]
100018354:     	cmp	x8, x21
100018358:     	b.ne	0x100018384 <_bender_native_private_take+0x138>
10001835c:     	str	d8, [x22]
100018360:     	mov	w8, #0x1                ; =1
100018364:     	b	0x100018388 <_bender_native_private_take+0x13c>
100018368:     	mov	w8, #0x0                ; =0
10001836c:     	movi.2d	v0, #0000000000000000
100018370:     	stp	q0, q0, [x0, #0x40]
100018374:     	stp	q0, q0, [x0, #0x20]
100018378:     	stp	q0, q0, [x0]
10001837c:     	mov	x0, x8
100018380:     	ret
100018384:     	mov	w8, #0x0                ; =0
100018388:     	ldp	x29, x30, [sp, #0x50]
10001838c:     	ldp	x20, x19, [sp, #0x40]
100018390:     	ldp	x22, x21, [sp, #0x30]
100018394:     	ldp	x24, x23, [sp, #0x20]
100018398:     	ldp	x26, x25, [sp, #0x10]
10001839c:     	ldp	d9, d8, [sp], #0x60
1000183a0:     	movi.2d	v0, #0000000000000000
1000183a4:     	stp	q0, q0, [x0, #0x40]
1000183a8:     	stp	q0, q0, [x0, #0x20]
1000183ac:     	stp	q0, q0, [x0]
1000183b0:     	mov	x0, x8
1000183b4:     	ret
1000183b8:     	mov	w8, #0x0                ; =0
1000183bc:     	mov	x0, x24
1000183c0:     	b	0x100018388 <_bender_native_private_take+0x13c>
