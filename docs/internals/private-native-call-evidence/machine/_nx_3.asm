100001f74: a9bd57f6    	stp	x22, x21, [sp, #-0x30]!
100001f78: a9014ff4    	stp	x20, x19, [sp, #0x10]
100001f7c: a9027bfd    	stp	x29, x30, [sp, #0x20]
100001f80: 910083fd    	add	x29, sp, #0x20
100001f84: f9400049    	ldr	x9, [x2]
100001f88: f9401428    	ldr	x8, [x1, #0x28]
100001f8c: cb080129    	sub	x9, x9, x8
100001f90: 9342fd29    	asr	x9, x9, #2
100001f94: f100053f    	cmp	x9, #0x1
100001f98: 540002e0    	b.eq	0x100001ff4 <_nx_3+0x80>
100001f9c: b5000309    	cbnz	x9, 0x100001ffc <_nx_3+0x88>
100001fa0: f9401809    	ldr	x9, [x0, #0x30]
100001fa4: b980140a    	ldrsw	x10, [x0, #0x14]
100001fa8: 8b0a0d33    	add	x19, x9, x10, lsl #3
100001fac: fd400260    	ldr	d0, [x19]
100001fb0: 1e602000    	fcmp	d0, d0
100001fb4: 9e660009    	fmov	x9, d0
100001fb8: 92510d29    	and	x9, x9, #0x7800000000000
100001fbc: fa406924    	ccmp	x9, #0x0, #0x4, vs
100001fc0: 540001c1    	b.ne	0x100001ff8 <_nx_3+0x84>
100001fc4: fd400661    	ldr	d1, [x19, #0x8]
100001fc8: 1e612020    	fcmp	d1, d1
100001fcc: 9e660029    	fmov	x9, d1
100001fd0: 92510d29    	and	x9, x9, #0x7800000000000
100001fd4: fa406924    	ccmp	x9, #0x0, #0x4, vs
100001fd8: 54000101    	b.ne	0x100001ff8 <_nx_3+0x84>
100001fdc: aa0103f4    	mov	x20, x1
100001fe0: aa0203f5    	mov	x21, x2
100001fe4: 9400005f    	bl	0x100002160 <_nx_3_raw>
100001fe8: aa1503e2    	mov	x2, x21
100001fec: fd000a60    	str	d0, [x19, #0x10]
100001ff0: f9401688    	ldr	x8, [x20, #0x28]
100001ff4: 91001108    	add	x8, x8, #0x4
100001ff8: f9000048    	str	x8, [x2]
100001ffc: 52800000    	mov	w0, #0x0                ; =0
100002000: a9427bfd    	ldp	x29, x30, [sp, #0x20]
100002004: a9414ff4    	ldp	x20, x19, [sp, #0x10]
100002008: a8c357f6    	ldp	x22, x21, [sp], #0x30
10000200c: d65f03c0    	ret
