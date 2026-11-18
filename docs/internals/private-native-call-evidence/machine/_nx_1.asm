100001b8c: a9bd57f6    	stp	x22, x21, [sp, #-0x30]!
100001b90: a9014ff4    	stp	x20, x19, [sp, #0x10]
100001b94: a9027bfd    	stp	x29, x30, [sp, #0x20]
100001b98: 910083fd    	add	x29, sp, #0x20
100001b9c: f9400049    	ldr	x9, [x2]
100001ba0: f9401428    	ldr	x8, [x1, #0x28]
100001ba4: cb080129    	sub	x9, x9, x8
100001ba8: 9342fd29    	asr	x9, x9, #2
100001bac: f100053f    	cmp	x9, #0x1
100001bb0: 540002e0    	b.eq	0x100001c0c <_nx_1+0x80>
100001bb4: b5000309    	cbnz	x9, 0x100001c14 <_nx_1+0x88>
100001bb8: f9401809    	ldr	x9, [x0, #0x30]
100001bbc: b980140a    	ldrsw	x10, [x0, #0x14]
100001bc0: 8b0a0d33    	add	x19, x9, x10, lsl #3
100001bc4: fd400260    	ldr	d0, [x19]
100001bc8: 1e602000    	fcmp	d0, d0
100001bcc: 9e660009    	fmov	x9, d0
100001bd0: 92510d29    	and	x9, x9, #0x7800000000000
100001bd4: fa406924    	ccmp	x9, #0x0, #0x4, vs
100001bd8: 540001c1    	b.ne	0x100001c10 <_nx_1+0x84>
100001bdc: fd400661    	ldr	d1, [x19, #0x8]
100001be0: 1e612020    	fcmp	d1, d1
100001be4: 9e660029    	fmov	x9, d1
100001be8: 92510d29    	and	x9, x9, #0x7800000000000
100001bec: fa406924    	ccmp	x9, #0x0, #0x4, vs
100001bf0: 54000101    	b.ne	0x100001c10 <_nx_1+0x84>
100001bf4: aa0103f4    	mov	x20, x1
100001bf8: aa0203f5    	mov	x21, x2
100001bfc: 9400005f    	bl	0x100001d78 <_nx_1_raw>
100001c00: aa1503e2    	mov	x2, x21
100001c04: fd000a60    	str	d0, [x19, #0x10]
100001c08: f9401688    	ldr	x8, [x20, #0x28]
100001c0c: 91001108    	add	x8, x8, #0x4
100001c10: f9000048    	str	x8, [x2]
100001c14: 52800000    	mov	w0, #0x0                ; =0
100001c18: a9427bfd    	ldp	x29, x30, [sp, #0x20]
100001c1c: a9414ff4    	ldp	x20, x19, [sp, #0x10]
100001c20: a8c357f6    	ldp	x22, x21, [sp], #0x30
100001c24: d65f03c0    	ret
