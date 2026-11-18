100001d80: a9bd57f6    	stp	x22, x21, [sp, #-0x30]!
100001d84: a9014ff4    	stp	x20, x19, [sp, #0x10]
100001d88: a9027bfd    	stp	x29, x30, [sp, #0x20]
100001d8c: 910083fd    	add	x29, sp, #0x20
100001d90: f9400049    	ldr	x9, [x2]
100001d94: f9401428    	ldr	x8, [x1, #0x28]
100001d98: cb080129    	sub	x9, x9, x8
100001d9c: 9342fd29    	asr	x9, x9, #2
100001da0: f100053f    	cmp	x9, #0x1
100001da4: 540002e0    	b.eq	0x100001e00 <_nx_2+0x80>
100001da8: b5000309    	cbnz	x9, 0x100001e08 <_nx_2+0x88>
100001dac: f9401809    	ldr	x9, [x0, #0x30]
100001db0: b980140a    	ldrsw	x10, [x0, #0x14]
100001db4: 8b0a0d33    	add	x19, x9, x10, lsl #3
100001db8: fd400260    	ldr	d0, [x19]
100001dbc: 1e602000    	fcmp	d0, d0
100001dc0: 9e660009    	fmov	x9, d0
100001dc4: 92510d29    	and	x9, x9, #0x7800000000000
100001dc8: fa406924    	ccmp	x9, #0x0, #0x4, vs
100001dcc: 540001c1    	b.ne	0x100001e04 <_nx_2+0x84>
100001dd0: fd400661    	ldr	d1, [x19, #0x8]
100001dd4: 1e612020    	fcmp	d1, d1
100001dd8: 9e660029    	fmov	x9, d1
100001ddc: 92510d29    	and	x9, x9, #0x7800000000000
100001de0: fa406924    	ccmp	x9, #0x0, #0x4, vs
100001de4: 54000101    	b.ne	0x100001e04 <_nx_2+0x84>
100001de8: aa0103f4    	mov	x20, x1
100001dec: aa0203f5    	mov	x21, x2
100001df0: 9400005f    	bl	0x100001f6c <_nx_2_raw>
100001df4: aa1503e2    	mov	x2, x21
100001df8: fd000a60    	str	d0, [x19, #0x10]
100001dfc: f9401688    	ldr	x8, [x20, #0x28]
100001e00: 91001108    	add	x8, x8, #0x4
100001e04: f9000048    	str	x8, [x2]
100001e08: 52800000    	mov	w0, #0x0                ; =0
100001e0c: a9427bfd    	ldp	x29, x30, [sp, #0x20]
100001e10: a9414ff4    	ldp	x20, x19, [sp, #0x10]
100001e14: a8c357f6    	ldp	x22, x21, [sp], #0x30
100001e18: d65f03c0    	ret
