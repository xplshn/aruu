// every operand shape of the integer, floating point, vector and system instructions
	.text
	add x1, x2, #0
	add x0, x0, #1<<3
	add x1, x2, #1, lsl #12
	add x1, x2, x3
	add x1, x2, xzr
	add x1, x2, x3, lsl #4
	add x1, x2, x3, lsr #31
	add x1, x2, x3, asr #7
	add x1, x2, w3, uxtb
	add x1, x2, w3, sxtw #2
	add x1, x2, w3, uxth #4
	add w1, w2, #0
	add w1, w2, 7
	add w1, w2, #1, lsl #12
	add w1, w2, w3
	add w1, w2, wzr
	add w1, w2, w3, lsl #4
	add w1, w2, w3, lsr #31
	add w1, w2, w3, asr #7
	add w1, w2, w3, uxtb
	add w1, w2, w3, sxtw #2
	add w1, w2, w3, uxth #4
	add x1, x2, x3, sxtx #1
	add x1, sp, x3
	add x1, sp, x3, lsl #3
	add w1, wsp, w3
	adds x1, x2, #0
	adds x1, x2, 7
	adds x1, x2, #1, lsl #12
	adds x1, x2, x3
	adds x1, x2, xzr
	adds x1, x2, x3, lsl #4
	adds x1, x2, x3, lsr #31
	adds x1, x2, x3, asr #7
	adds x1, x2, w3, uxtb
	adds x1, x2, w3, sxtw #2
	adds x1, x2, w3, uxth #4
	adds w1, w2, #0
	adds w1, w2, 7
	adds w1, w2, #1, lsl #12
	adds w1, w2, w3
	adds w1, w2, wzr
	adds w1, w2, w3, lsl #4
	adds w1, w2, w3, lsr #31
	adds w1, w2, w3, asr #7
	adds w1, w2, w3, uxtb
	adds w1, w2, w3, sxtw #2
	adds w1, w2, w3, uxth #4
	adds x1, x2, x3, sxtx #1
	adds x1, sp, x3
	adds x1, sp, x3, lsl #3
	adds w1, wsp, w3
	sub x1, x2, #0
	sub x1, x2, 7
	sub x1, x2, #1, lsl #12
	sub x1, x2, x3
	sub x1, x2, xzr
	sub x1, x2, x3, lsl #4
	sub x1, x2, x3, lsr #31
	sub x1, x2, x3, asr #7
	sub x1, x2, w3, uxtb
	sub x1, x2, w3, sxtw #2
	sub x1, x2, w3, uxth #4
	sub w1, w2, #0
	sub w1, w2, 7
	sub w1, w2, #1, lsl #12
	sub w1, w2, w3
	sub w1, w2, wzr
	sub w1, w2, w3, lsl #4
	sub w1, w2, w3, lsr #31
	sub w1, w2, w3, asr #7
	sub w1, w2, w3, uxtb
	sub w1, w2, w3, sxtw #2
	sub w1, w2, w3, uxth #4
	sub x1, x2, x3, sxtx #1
	sub x1, sp, x3
	sub x1, sp, x3, lsl #3
	sub w1, wsp, w3
	subs x1, x2, #0
	subs x1, x2, 7
	subs x1, x2, #1, lsl #12
	subs x1, x2, x3
	subs x1, x2, xzr
	subs x1, x2, x3, lsl #4
	subs x1, x2, x3, lsr #31
	subs x1, x2, x3, asr #7
	subs x1, x2, w3, uxtb
	subs x1, x2, w3, sxtw #2
	subs x1, x2, w3, uxth #4
	subs w1, w2, #0
	subs w1, w2, 7
	subs w1, w2, #1, lsl #12
	subs w1, w2, w3
	subs w1, w2, wzr
	subs w1, w2, w3, lsl #4
	subs w1, w2, w3, lsr #31
	subs w1, w2, w3, asr #7
	subs w1, w2, w3, uxtb
	subs w1, w2, w3, sxtw #2
	subs w1, w2, w3, uxth #4
	subs x1, x2, x3, sxtx #1
	subs x1, sp, x3
	subs x1, sp, x3, lsl #3
	subs w1, wsp, w3
	add sp, sp, #16
	add sp, x29, #0
	sub sp, sp, #1, lsl #12
	add sp, sp, x16
	sub sp, sp, x16
	add x0, sp, #8
	add sp, x1, x2
	add wsp, w1, #4
	cmp x1, #3
	cmp x0, #(128-64)
	cmp x1, x2
	cmp x1, x2, lsr #3
	cmp x1, w2, sxtw
	cmn x1, #3
	cmn x1, x2
	neg x1, x2
	neg x1, x2, lsl #5
	negs x1, x2
	mvn x1, x2
	mvn x1, x2, ror #3
	cmp w1, #3
	cmp w1, #-3
	cmp w1, w2
	cmp w1, w2, lsr #3
	cmp w1, w2, sxtw
	cmn w1, #3
	cmn w1, w2
	neg w1, w2
	neg w1, w2, lsl #5
	negs w1, w2
	mvn w1, w2
	mvn w1, w2, ror #3
	cmp sp, x1
	cmp x1, #4095, lsl #12
	and x1, x2, #1
	and x1, x2, #-4096
	and x1, x2, x3
	and x1, x2, x3, ror #9
	and x1, x2, x3, lsl #1
	and w1, w2, #1
	and w1, w2, #0xfffffff0
	and w1, w2, w3
	and w1, w2, w3, ror #9
	and w1, w2, w3, lsl #1
	orr x1, x2, #1
	orr x1, x2, #-4096
	orr x1, x2, x3
	orr x1, x2, x3, ror #9
	orr x1, x2, x3, lsl #1
	orr w1, w2, #1
	orr w1, w2, #0xfffffff0
	orr w1, w2, w3
	orr w1, w2, w3, ror #9
	orr w1, w2, w3, lsl #1
	eor x1, x2, #1
	eor x1, x2, #-4096
	eor x1, x2, x3
	eor x1, x2, x3, ror #9
	eor x1, x2, x3, lsl #1
	eor w1, w2, #1
	eor w1, w2, #0xfffffff0
	eor w1, w2, w3
	eor w1, w2, w3, ror #9
	eor w1, w2, w3, lsl #1
	ands x1, x2, #1
	ands x1, x2, #-4096
	ands x1, x2, x3
	ands x1, x2, x3, ror #9
	ands x1, x2, x3, lsl #1
	ands w1, w2, #1
	ands w1, w2, #0xfffffff0
	ands w1, w2, w3
	ands w1, w2, w3, ror #9
	ands w1, w2, w3, lsl #1
	and sp, x1, #-16
	orr wsp, w2, #8
	bic x1, x2, x3
	bic x1, x2, x3, lsr #2
	bic w1, w2, w3
	bic w1, w2, w3, lsr #2
	orn x1, x2, x3
	orn x1, x2, x3, lsr #2
	orn w1, w2, w3
	orn w1, w2, w3, lsr #2
	eon x1, x2, x3
	eon x1, x2, x3, lsr #2
	eon w1, w2, w3
	eon w1, w2, w3, lsr #2
	bics x1, x2, x3
	bics x1, x2, x3, lsr #2
	bics w1, w2, w3
	bics w1, w2, w3, lsr #2
	tst x1, #7
	tst w1, #0x80
	tst x1, x2
	tst w1, w2, lsl #2
	mov x3, #0
	mov x0, 5
	mov w3, #0
	mov w3, #4294901760
	mov x1, x2
	mov x1, xzr
	mov w1, w2
	mov w1, wzr
	mov x1, sp
	mov x29, sp
	mov sp, x1
	mov w1, wsp
	mov x0, #~0
	mov sp, #8
	movz x1, #5
	movz w1, #65535, lsl #16
	movz x1, #0xabcd, lsl #48
	movz x1, 2, lsl 16
	movn x1, #5
	movn w1, #65535, lsl #16
	movn x1, #0xabcd, lsl #48
	movn x1, 2, lsl 16
	movk x1, #5
	movk w1, #65535, lsl #16
	movk x1, #0xabcd, lsl #48
	movk x1, 2, lsl 16
	lsl x1, x2, #0
	lsl x1, x2, #63
	lsl x1, x2, x3
	lsr x1, x2, #0
	lsr x1, x2, #63
	lsr x1, x2, x3
	asr x1, x2, #0
	asr x1, x2, #63
	asr x1, x2, x3
	ror x1, x2, #0
	ror x1, x2, #63
	ror x1, x2, x3
	ubfx x1, x2, #3, #5
	sbfx x1, x2, #0, #63
	ubfiz x1, x2, #3, #5
	sbfiz x1, x2, #4, #4
	bfi x1, x2, #8, #8
	bfxil x1, x2, #8, #8
	bfc x1, #3, #4
	ubfm x1, x2, #3, #7
	sbfm x1, x2, #3, #7
	bfm x1, x2, #3, #7
	extr x1, x2, x3, #5
	udiv x1, x2, x3
	sdiv x1, x2, x3
	mul x1, x2, x3
	mneg x1, x2, x3
	madd x1, x2, x3, x4
	msub x1, x2, x3, x4
	rbit x1, x2
	rev x1, x2
	rev16 x1, x2
	clz x1, x2
	cls x1, x2
	adc x1, x2, x3
	adcs x1, x2, x3
	sbc x1, x2, x3
	sbcs x1, x2, x3
	ngc x1, x2
	ngcs x1, x2
	csel x1, x2, x3, eq
	csel x1, x2, x3, le
	cset x1, eq
	cset x1, le
	csinc x1, x2, x3, eq
	csinv x1, x2, xzr, ne
	csneg x1, x2, x3, gt
	csetm x1, lt
	cinc x1, x2, hi
	cinv x1, x2, ls
	cneg x1, x2, lo
	ccmp x1, x2, #0, eq
	ccmp x1, #31, #15, ne
	ccmn x1, x2, #3, lt
	ccmn x1, #1, #2, hs
	lsl w1, w2, #0
	lsl w1, w2, #31
	lsl w1, w2, w3
	lsr w1, w2, #0
	lsr w1, w2, #31
	lsr w1, w2, w3
	asr w1, w2, #0
	asr w1, w2, #31
	asr w1, w2, w3
	ror w1, w2, #0
	ror w1, w2, #31
	ror w1, w2, w3
	ubfx w1, w2, #3, #5
	sbfx w1, w2, #0, #31
	ubfiz w1, w2, #3, #5
	sbfiz w1, w2, #4, #4
	bfi w1, w2, #8, #8
	bfxil w1, w2, #8, #8
	bfc w1, #3, #4
	ubfm w1, w2, #3, #7
	sbfm w1, w2, #3, #7
	bfm w1, w2, #3, #7
	extr w1, w2, w3, #5
	udiv w1, w2, w3
	sdiv w1, w2, w3
	mul w1, w2, w3
	mneg w1, w2, w3
	madd w1, w2, w3, w4
	msub w1, w2, w3, w4
	rbit w1, w2
	rev w1, w2
	rev16 w1, w2
	clz w1, w2
	cls w1, w2
	adc w1, w2, w3
	adcs w1, w2, w3
	sbc w1, w2, w3
	sbcs w1, w2, w3
	ngc w1, w2
	ngcs w1, w2
	csel w1, w2, w3, eq
	csel w1, w2, w3, le
	cset w1, eq
	cset w1, le
	csinc w1, w2, w3, eq
	csinv w1, w2, wzr, ne
	csneg w1, w2, w3, gt
	csetm w1, lt
	cinc w1, w2, hi
	cinv w1, w2, ls
	cneg w1, w2, lo
	ccmp w1, w2, #0, eq
	ccmp w1, #31, #15, ne
	ccmn w1, w2, #3, lt
	ccmn w1, #1, #2, hs
	sxtb w1, w2
	sxtb x1, w2
	sxth w1, w2
	sxth x1, w2
	sxtw x1, w2
	uxtb w1, w2
	uxth w1, w2
	uxtw x1, w2
	rev32 x1, x2
	smaddl x1, w2, w3, x4
	umaddl x1, w2, w3, x4
	smsubl x1, w2, w3, x4
	umsubl x1, w2, w3, x4
	smull x1, w2, w3
	umull x1, w2, w3
	smnegl x1, w2, w3
	umnegl x1, w2, w3
	smulh x1, x2, x3
	umulh x1, x2, x3
	nop
	yield
	wfe
	wfi
	sev
	sevl
	clrex
	isb
	eret
	hint #0
	hint 34
	bti
	bti c
	bti j
	bti jc
	paciasp
	autiasp
	pacibsp
	autibsp
	svc #0
	svc 1
	brk #0
	brk #1000
	hlt #3
	hvc #1
	smc #2
	dmb sy
	dsb sy
	dmb st
	dsb st
	dmb ld
	dsb ld
	dmb ish
	dsb ish
	dmb ishst
	dsb ishst
	dmb ishld
	dsb ishld
	dmb nsh
	dsb nsh
	dmb nshst
	dsb nshst
	dmb nshld
	dsb nshld
	dmb osh
	dsb osh
	dmb oshst
	dsb oshst
	dmb oshld
	dsb oshld
	dmb #7
	dsb #7
	mrs x5, tpidr_el0
	mrs x5, tpidrro_el0
	mrs x5, fpcr
	mrs x5, fpsr
	mrs x5, nzcv
	mrs x5, dczid_el0
	mrs x5, ctr_el0
	mrs x5, cntvct_el0
	mrs x5, cntfrq_el0
	mrs x5, midr_el1
	mrs x5, mpidr_el1
	mrs x5, id_aa64pfr0_el1
	mrs x5, id_aa64isar0_el1
	mrs x5, id_aa64isar1_el1
	mrs x5, id_aa64mmfr0_el1
	mrs x5, rndr
	mrs x5, S3_3_c13_c0_2
	mrs x5, s3_0_c0_c6_0
	msr tpidr_el0, x1
	msr fpcr, x2
	msr fpsr, x3
	msr nzcv, x4
	msr s3_3_c13_c0_2, xzr
	dc zva, x3
	dc cvau, x3
	dc civac, x3
	dc cvac, x3
	dc ivac, x3
	ic ivau, x4
	ic iallu
	ic ialluis
	prfm pldl1keep, [x1]
	prfm pstl3strm, [x1]
	prfm pldl1keep, [x1, #256]
	br x3
	blr x17
	ret
	ret x5
	ldr x3, [x1]
	ldr x3, [sp, #8]
	ldr x3, [x1, #32760]
	ldr x3, [x1, 0]
	ldr x3, [x1], #8
	ldr x3, [x1], #-256
	ldr x3, [x1, #16]!
	ldr x3, [x1, #-16]!
	ldr x3, [x1, x2]
	ldr x3, [x1, x2, lsl #3]
	ldr x3, [x1, x2, lsl #0]
	ldr x3, [x1, x2, sxtx]
	ldr x3, [x1, x2, sxtx #3]
	ldr x3, [x1, w2, uxtw]
	ldr x3, [x1, w2, uxtw #3]
	ldr x3, [x1, w2, sxtw]
	ldr x3, [x1, w2, sxtw #3]
	ldur x3, [x1]
	ldur x3, [x1, #-7]
	ldur x3, [sp, #255]
	str x3, [x1]
	str xzr, [x1]
	str x3, [sp, #8]
	str x3, [x1, #32760]
	str x3, [x1, 0]
	str x3, [x1], #8
	str x3, [x1], #-256
	str x3, [x1, #16]!
	str x3, [x1, #-16]!
	str x3, [x1, x2]
	str x3, [x1, x2, lsl #3]
	str x3, [x1, x2, lsl #0]
	str x3, [x1, x2, sxtx]
	str x3, [x1, x2, sxtx #3]
	str x3, [x1, w2, uxtw]
	str x3, [x1, w2, uxtw #3]
	str x3, [x1, w2, sxtw]
	str x3, [x1, w2, sxtw #3]
	stur x3, [x1]
	stur x3, [x1, #-7]
	stur x3, [sp, #255]
	ldr w3, [x1]
	ldr w3, [sp, #4]
	ldr w3, [x1, #16380]
	ldr w3, [x1, 0]
	ldr w3, [x1], #8
	ldr w3, [x1], #-256
	ldr w3, [x1, #16]!
	ldr w3, [x1, #-16]!
	ldr w3, [x1, x2]
	ldr w3, [x1, x2, lsl #2]
	ldr w3, [x1, x2, lsl #0]
	ldr w3, [x1, x2, sxtx]
	ldr w3, [x1, x2, sxtx #2]
	ldr w3, [x1, w2, uxtw]
	ldr w3, [x1, w2, uxtw #2]
	ldr w3, [x1, w2, sxtw]
	ldr w3, [x1, w2, sxtw #2]
	ldur w3, [x1]
	ldur w3, [x1, #-7]
	ldur w3, [sp, #255]
	str w3, [x1]
	str w3, [sp, #4]
	str w3, [x1, #16380]
	str w3, [x1, 0]
	str w3, [x1], #8
	str w3, [x1], #-256
	str w3, [x1, #16]!
	str w3, [x1, #-16]!
	str w3, [x1, x2]
	str w3, [x1, x2, lsl #2]
	str w3, [x1, x2, lsl #0]
	str w3, [x1, x2, sxtx]
	str w3, [x1, x2, sxtx #2]
	str w3, [x1, w2, uxtw]
	str w3, [x1, w2, uxtw #2]
	str w3, [x1, w2, sxtw]
	str w3, [x1, w2, sxtw #2]
	stur w3, [x1]
	stur w3, [x1, #-7]
	stur w3, [sp, #255]
	ldrb w3, [x1]
	ldrb w3, [sp, #1]
	ldrb w3, [x1, #4095]
	ldrb w3, [x1, 0]
	ldrb w3, [x1], #8
	ldrb w3, [x1], #-256
	ldrb w3, [x1, #16]!
	ldrb w3, [x1, #-16]!
	ldrb w3, [x1, x2]
	ldrb w3, [x1, x2, lsl #0]
	ldrb w3, [x1, x2, sxtx]
	ldrb w3, [x1, x2, sxtx #0]
	ldrb w3, [x1, w2, uxtw]
	ldrb w3, [x1, w2, uxtw #0]
	ldrb w3, [x1, w2, sxtw]
	ldrb w3, [x1, w2, sxtw #0]
	ldurb w3, [x1]
	ldurb w3, [x1, #-7]
	ldurb w3, [sp, #255]
	strb w3, [x1]
	strb w3, [sp, #1]
	strb w3, [x1, #4095]
	strb w3, [x1, 0]
	strb w3, [x1], #8
	strb w3, [x1], #-256
	strb w3, [x1, #16]!
	strb w3, [x1, #-16]!
	strb w3, [x1, x2]
	strb w3, [x1, x2, lsl #0]
	strb w3, [x1, x2, sxtx]
	strb w3, [x1, x2, sxtx #0]
	strb w3, [x1, w2, uxtw]
	strb w3, [x1, w2, uxtw #0]
	strb w3, [x1, w2, sxtw]
	strb w3, [x1, w2, sxtw #0]
	sturb w3, [x1]
	sturb w3, [x1, #-7]
	sturb w3, [sp, #255]
	ldrh w3, [x1]
	ldrh w3, [sp, #2]
	ldrh w3, [x1, #8190]
	ldrh w3, [x1, 0]
	ldrh w3, [x1], #8
	ldrh w3, [x1], #-256
	ldrh w3, [x1, #16]!
	ldrh w3, [x1, #-16]!
	ldrh w3, [x1, x2]
	ldrh w3, [x1, x2, lsl #1]
	ldrh w3, [x1, x2, lsl #0]
	ldrh w3, [x1, x2, sxtx]
	ldrh w3, [x1, x2, sxtx #1]
	ldrh w3, [x1, w2, uxtw]
	ldrh w3, [x1, w2, uxtw #1]
	ldrh w3, [x1, w2, sxtw]
	ldrh w3, [x1, w2, sxtw #1]
	ldurh w3, [x1]
	ldurh w3, [x1, #-7]
	ldurh w3, [sp, #255]
	strh w3, [x1]
	strh w3, [sp, #2]
	strh w3, [x1, #8190]
	strh w3, [x1, 0]
	strh w3, [x1], #8
	strh w3, [x1], #-256
	strh w3, [x1, #16]!
	strh w3, [x1, #-16]!
	strh w3, [x1, x2]
	strh w3, [x1, x2, lsl #1]
	strh w3, [x1, x2, lsl #0]
	strh w3, [x1, x2, sxtx]
	strh w3, [x1, x2, sxtx #1]
	strh w3, [x1, w2, uxtw]
	strh w3, [x1, w2, uxtw #1]
	strh w3, [x1, w2, sxtw]
	strh w3, [x1, w2, sxtw #1]
	sturh w3, [x1]
	sturh w3, [x1, #-7]
	sturh w3, [sp, #255]
	ldrsb w3, [x1]
	ldrsb w3, [sp, #1]
	ldrsb w3, [x1, #4095]
	ldrsb w3, [x1, 0]
	ldrsb w3, [x1], #8
	ldrsb w3, [x1], #-256
	ldrsb w3, [x1, #16]!
	ldrsb w3, [x1, #-16]!
	ldrsb w3, [x1, x2]
	ldrsb w3, [x1, x2, lsl #0]
	ldrsb w3, [x1, x2, sxtx]
	ldrsb w3, [x1, x2, sxtx #0]
	ldrsb w3, [x1, w2, uxtw]
	ldrsb w3, [x1, w2, uxtw #0]
	ldrsb w3, [x1, w2, sxtw]
	ldrsb w3, [x1, w2, sxtw #0]
	ldursb w3, [x1]
	ldursb w3, [x1, #-7]
	ldursb w3, [sp, #255]
	ldrsb x3, [x1]
	ldrsb x3, [sp, #1]
	ldrsb x3, [x1, #4095]
	ldrsb x3, [x1, 0]
	ldrsb x3, [x1], #8
	ldrsb x3, [x1], #-256
	ldrsb x3, [x1, #16]!
	ldrsb x3, [x1, #-16]!
	ldrsb x3, [x1, x2]
	ldrsb x3, [x1, x2, lsl #0]
	ldrsb x3, [x1, x2, sxtx]
	ldrsb x3, [x1, x2, sxtx #0]
	ldrsb x3, [x1, w2, uxtw]
	ldrsb x3, [x1, w2, uxtw #0]
	ldrsb x3, [x1, w2, sxtw]
	ldrsb x3, [x1, w2, sxtw #0]
	ldursb x3, [x1]
	ldursb x3, [x1, #-7]
	ldursb x3, [sp, #255]
	ldrsh w3, [x1]
	ldrsh w3, [sp, #2]
	ldrsh w3, [x1, #8190]
	ldrsh w3, [x1, 0]
	ldrsh w3, [x1], #8
	ldrsh w3, [x1], #-256
	ldrsh w3, [x1, #16]!
	ldrsh w3, [x1, #-16]!
	ldrsh w3, [x1, x2]
	ldrsh w3, [x1, x2, lsl #1]
	ldrsh w3, [x1, x2, lsl #0]
	ldrsh w3, [x1, x2, sxtx]
	ldrsh w3, [x1, x2, sxtx #1]
	ldrsh w3, [x1, w2, uxtw]
	ldrsh w3, [x1, w2, uxtw #1]
	ldrsh w3, [x1, w2, sxtw]
	ldrsh w3, [x1, w2, sxtw #1]
	ldursh w3, [x1]
	ldursh w3, [x1, #-7]
	ldursh w3, [sp, #255]
	ldrsh x3, [x1]
	ldrsh x3, [sp, #2]
	ldrsh x3, [x1, #8190]
	ldrsh x3, [x1, 0]
	ldrsh x3, [x1], #8
	ldrsh x3, [x1], #-256
	ldrsh x3, [x1, #16]!
	ldrsh x3, [x1, #-16]!
	ldrsh x3, [x1, x2]
	ldrsh x3, [x1, x2, lsl #1]
	ldrsh x3, [x1, x2, lsl #0]
	ldrsh x3, [x1, x2, sxtx]
	ldrsh x3, [x1, x2, sxtx #1]
	ldrsh x3, [x1, w2, uxtw]
	ldrsh x3, [x1, w2, uxtw #1]
	ldrsh x3, [x1, w2, sxtw]
	ldrsh x3, [x1, w2, sxtw #1]
	ldursh x3, [x1]
	ldursh x3, [x1, #-7]
	ldursh x3, [sp, #255]
	ldrsw x3, [x1]
	ldrsw x3, [sp, #4]
	ldrsw x3, [x1, #16380]
	ldrsw x3, [x1, 0]
	ldrsw x3, [x1], #8
	ldrsw x3, [x1], #-256
	ldrsw x3, [x1, #16]!
	ldrsw x3, [x1, #-16]!
	ldrsw x3, [x1, x2]
	ldrsw x3, [x1, x2, lsl #2]
	ldrsw x3, [x1, x2, lsl #0]
	ldrsw x3, [x1, x2, sxtx]
	ldrsw x3, [x1, x2, sxtx #2]
	ldrsw x3, [x1, w2, uxtw]
	ldrsw x3, [x1, w2, uxtw #2]
	ldrsw x3, [x1, w2, sxtw]
	ldrsw x3, [x1, w2, sxtw #2]
	ldursw x3, [x1]
	ldursw x3, [x1, #-7]
	ldursw x3, [sp, #255]
	ldr b3, [x1]
	ldr b3, [sp, #1]
	ldr b3, [x1, #4095]
	ldr b3, [x1, 0]
	ldr b3, [x1], #8
	ldr b3, [x1], #-256
	ldr b3, [x1, #16]!
	ldr b3, [x1, #-16]!
	ldr b3, [x1, x2]
	ldr b3, [x1, x2, lsl #0]
	ldr b3, [x1, x2, sxtx]
	ldr b3, [x1, x2, sxtx #0]
	ldr b3, [x1, w2, uxtw]
	ldr b3, [x1, w2, uxtw #0]
	ldr b3, [x1, w2, sxtw]
	ldr b3, [x1, w2, sxtw #0]
	ldur b3, [x1]
	ldur b3, [x1, #-7]
	ldur b3, [sp, #255]
	str b3, [x1]
	str b3, [sp, #1]
	str b3, [x1, #4095]
	str b3, [x1, 0]
	str b3, [x1], #8
	str b3, [x1], #-256
	str b3, [x1, #16]!
	str b3, [x1, #-16]!
	str b3, [x1, x2]
	str b3, [x1, x2, lsl #0]
	str b3, [x1, x2, sxtx]
	str b3, [x1, x2, sxtx #0]
	str b3, [x1, w2, uxtw]
	str b3, [x1, w2, uxtw #0]
	str b3, [x1, w2, sxtw]
	str b3, [x1, w2, sxtw #0]
	stur b3, [x1]
	stur b3, [x1, #-7]
	stur b3, [sp, #255]
	ldr h3, [x1]
	ldr h3, [sp, #2]
	ldr h3, [x1, #8190]
	ldr h3, [x1, 0]
	ldr h3, [x1], #8
	ldr h3, [x1], #-256
	ldr h3, [x1, #16]!
	ldr h3, [x1, #-16]!
	ldr h3, [x1, x2]
	ldr h3, [x1, x2, lsl #1]
	ldr h3, [x1, x2, lsl #0]
	ldr h3, [x1, x2, sxtx]
	ldr h3, [x1, x2, sxtx #1]
	ldr h3, [x1, w2, uxtw]
	ldr h3, [x1, w2, uxtw #1]
	ldr h3, [x1, w2, sxtw]
	ldr h3, [x1, w2, sxtw #1]
	ldur h3, [x1]
	ldur h3, [x1, #-7]
	ldur h3, [sp, #255]
	str h3, [x1]
	str h3, [sp, #2]
	str h3, [x1, #8190]
	str h3, [x1, 0]
	str h3, [x1], #8
	str h3, [x1], #-256
	str h3, [x1, #16]!
	str h3, [x1, #-16]!
	str h3, [x1, x2]
	str h3, [x1, x2, lsl #1]
	str h3, [x1, x2, lsl #0]
	str h3, [x1, x2, sxtx]
	str h3, [x1, x2, sxtx #1]
	str h3, [x1, w2, uxtw]
	str h3, [x1, w2, uxtw #1]
	str h3, [x1, w2, sxtw]
	str h3, [x1, w2, sxtw #1]
	stur h3, [x1]
	stur h3, [x1, #-7]
	stur h3, [sp, #255]
	ldr s3, [x1]
	ldr s3, [sp, #4]
	ldr s3, [x1, #16380]
	ldr s3, [x1, 0]
	ldr s3, [x1], #8
	ldr s3, [x1], #-256
	ldr s3, [x1, #16]!
	ldr s3, [x1, #-16]!
	ldr s3, [x1, x2]
	ldr s3, [x1, x2, lsl #2]
	ldr s3, [x1, x2, lsl #0]
	ldr s3, [x1, x2, sxtx]
	ldr s3, [x1, x2, sxtx #2]
	ldr s3, [x1, w2, uxtw]
	ldr s3, [x1, w2, uxtw #2]
	ldr s3, [x1, w2, sxtw]
	ldr s3, [x1, w2, sxtw #2]
	ldur s3, [x1]
	ldur s3, [x1, #-7]
	ldur s3, [sp, #255]
	str s3, [x1]
	str s3, [sp, #4]
	str s3, [x1, #16380]
	str s3, [x1, 0]
	str s3, [x1], #8
	str s3, [x1], #-256
	str s3, [x1, #16]!
	str s3, [x1, #-16]!
	str s3, [x1, x2]
	str s3, [x1, x2, lsl #2]
	str s3, [x1, x2, lsl #0]
	str s3, [x1, x2, sxtx]
	str s3, [x1, x2, sxtx #2]
	str s3, [x1, w2, uxtw]
	str s3, [x1, w2, uxtw #2]
	str s3, [x1, w2, sxtw]
	str s3, [x1, w2, sxtw #2]
	stur s3, [x1]
	stur s3, [x1, #-7]
	stur s3, [sp, #255]
	ldr d3, [x1]
	ldr d3, [sp, #8]
	ldr d3, [x1, #32760]
	ldr d3, [x1, 0]
	ldr d3, [x1], #8
	ldr d3, [x1], #-256
	ldr d3, [x1, #16]!
	ldr d3, [x1, #-16]!
	ldr d3, [x1, x2]
	ldr d3, [x1, x2, lsl #3]
	ldr d3, [x1, x2, lsl #0]
	ldr d3, [x1, x2, sxtx]
	ldr d3, [x1, x2, sxtx #3]
	ldr d3, [x1, w2, uxtw]
	ldr d3, [x1, w2, uxtw #3]
	ldr d3, [x1, w2, sxtw]
	ldr d3, [x1, w2, sxtw #3]
	ldur d3, [x1]
	ldur d3, [x1, #-7]
	ldur d3, [sp, #255]
	str d3, [x1]
	str d3, [sp, #8]
	str d3, [x1, #32760]
	str d3, [x1, 0]
	str d3, [x1], #8
	str d3, [x1], #-256
	str d3, [x1, #16]!
	str d3, [x1, #-16]!
	str d3, [x1, x2]
	str d3, [x1, x2, lsl #3]
	str d3, [x1, x2, lsl #0]
	str d3, [x1, x2, sxtx]
	str d3, [x1, x2, sxtx #3]
	str d3, [x1, w2, uxtw]
	str d3, [x1, w2, uxtw #3]
	str d3, [x1, w2, sxtw]
	str d3, [x1, w2, sxtw #3]
	stur d3, [x1]
	stur d3, [x1, #-7]
	stur d3, [sp, #255]
	ldr q3, [x1]
	ldr q3, [sp, #16]
	ldr q3, [x1, #65520]
	ldr q3, [x1, 0]
	ldr q3, [x1], #8
	ldr q3, [x1], #-256
	ldr q3, [x1, #16]!
	ldr q3, [x1, #-16]!
	ldr q3, [x1, x2]
	ldr q3, [x1, x2, lsl #4]
	ldr q3, [x1, x2, lsl #0]
	ldr q3, [x1, x2, sxtx]
	ldr q3, [x1, x2, sxtx #4]
	ldr q3, [x1, w2, uxtw]
	ldr q3, [x1, w2, uxtw #4]
	ldr q3, [x1, w2, sxtw]
	ldr q3, [x1, w2, sxtw #4]
	ldur q3, [x1]
	ldur q3, [x1, #-7]
	ldur q3, [sp, #255]
	str q3, [x1]
	str q3, [sp, #16]
	str q3, [x1, #65520]
	str q3, [x1, 0]
	str q3, [x1], #8
	str q3, [x1], #-256
	str q3, [x1, #16]!
	str q3, [x1, #-16]!
	str q3, [x1, x2]
	str q3, [x1, x2, lsl #4]
	str q3, [x1, x2, lsl #0]
	str q3, [x1, x2, sxtx]
	str q3, [x1, x2, sxtx #4]
	str q3, [x1, w2, uxtw]
	str q3, [x1, w2, uxtw #4]
	str q3, [x1, w2, sxtw]
	str q3, [x1, w2, sxtw #4]
	stur q3, [x1]
	stur q3, [x1, #-7]
	stur q3, [sp, #255]
	ldp x1, x2, [x3]
	ldp x1, x2, [sp, #8]
	ldp x1, x2, [x3, #-512]
	ldp x1, x2, [x3, #(2*8)]
	ldp x1, x2, [x3], #16
	ldp x1, x2, [x3, #-16]!
	ldp x1, x2, [x3, #0]!
	stp x1, x2, [x3]
	stp xzr, xzr, [x0]
	stp x1, x2, [sp, #8]
	stp x1, x2, [x3, #-512]
	stp x1, x2, [x3, #(2*8)]
	stp x1, x2, [x3], #16
	stp x1, x2, [x3, #-16]!
	stp x1, x2, [x3, #0]!
	ldnp x1, x2, [x3, #8]
	stnp x1, x2, [x3]
	ldp w1, w2, [x3]
	ldp w1, w2, [sp, #4]
	ldp w1, w2, [x3, #-256]
	ldp w1, w2, [x3, #(2*4)]
	ldp w1, w2, [x3], #8
	ldp w1, w2, [x3, #-8]!
	ldp w1, w2, [x3, #0]!
	stp w1, w2, [x3]
	stp w1, w2, [sp, #4]
	stp w1, w2, [x3, #-256]
	stp w1, w2, [x3, #(2*4)]
	stp w1, w2, [x3], #8
	stp w1, w2, [x3, #-8]!
	stp w1, w2, [x3, #0]!
	ldnp w1, w2, [x3, #4]
	stnp w1, w2, [x3]
	ldp s1, s2, [x3]
	ldp s1, s2, [sp, #4]
	ldp s1, s2, [x3, #-256]
	ldp s1, s2, [x3, #(2*4)]
	ldp s1, s2, [x3], #8
	ldp s1, s2, [x3, #-8]!
	ldp s1, s2, [x3, #0]!
	stp s1, s2, [x3]
	stp s1, s2, [sp, #4]
	stp s1, s2, [x3, #-256]
	stp s1, s2, [x3, #(2*4)]
	stp s1, s2, [x3], #8
	stp s1, s2, [x3, #-8]!
	stp s1, s2, [x3, #0]!
	ldnp s1, s2, [x3, #4]
	stnp s1, s2, [x3]
	ldp d1, d2, [x3]
	ldp d1, d2, [sp, #8]
	ldp d1, d2, [x3, #-512]
	ldp d1, d2, [x3, #(2*8)]
	ldp d1, d2, [x3], #16
	ldp d1, d2, [x3, #-16]!
	ldp d1, d2, [x3, #0]!
	stp d1, d2, [x3]
	stp d1, d2, [sp, #8]
	stp d1, d2, [x3, #-512]
	stp d1, d2, [x3, #(2*8)]
	stp d1, d2, [x3], #16
	stp d1, d2, [x3, #-16]!
	stp d1, d2, [x3, #0]!
	ldnp d1, d2, [x3, #8]
	stnp d1, d2, [x3]
	ldp q1, q2, [x3]
	ldp q1, q2, [sp, #16]
	ldp q1, q2, [x3, #-1024]
	ldp q1, q2, [x3, #(2*16)]
	ldp q1, q2, [x3], #32
	ldp q1, q2, [x3, #-32]!
	ldp q1, q2, [x3, #0]!
	stp q1, q2, [x3]
	stp q1, q2, [sp, #16]
	stp q1, q2, [x3, #-1024]
	stp q1, q2, [x3, #(2*16)]
	stp q1, q2, [x3], #32
	stp q1, q2, [x3, #-32]!
	stp q1, q2, [x3, #0]!
	ldnp q1, q2, [x3, #16]
	stnp q1, q2, [x3]
	ldpsw x1, x2, [x3, #8]
	ldpsw x1, x2, [x3], #-8
	stp x29, x30, [sp, -16]!
	ldp x29, x30, [sp], 16
	ldxr w1, [x2]
	ldaxr w1, [x2]
	ldar w1, [x2]
	stlr w1, [x2]
	stxr w3, w1, [x2]
	stlxr w3, w1, [x2]
	ldxrb w1, [x2]
	ldaxrb w1, [x2]
	ldarb w1, [x2]
	stlrb w1, [x2]
	stxrb w3, w1, [x2]
	stlxrb w3, w1, [x2]
	ldxrh w1, [x2]
	ldaxrh w1, [x2]
	ldarh w1, [x2]
	stlrh w1, [x2]
	stxrh w3, w1, [x2]
	stlxrh w3, w1, [x2]
	ldxr x1, [sp]
	ldxr x1, [x2, #0]
	ldaxr x1, [sp]
	ldaxr x1, [x2, #0]
	ldar x1, [sp]
	ldar x1, [x2, #0]
	stlr x1, [sp]
	stlr x1, [x2, #0]
	stxr w3, x1, [x2]
	stlxr w3, x1, [x2]
	stxp w1, x2, x3, [x4]
	stlxp w1, w2, w3, [x4]
	ldxp x1, x2, [x3]
	ldaxp w1, w2, [x3]
	fadd s1, s2, s3
	fsub s1, s2, s3
	fmul s1, s2, s3
	fdiv s1, s2, s3
	fmax s1, s2, s3
	fmin s1, s2, s3
	fmaxnm s1, s2, s3
	fminnm s1, s2, s3
	fnmul s1, s2, s3
	fmov s4, s5
	fabs s4, s5
	fneg s4, s5
	fsqrt s4, s5
	frintn s4, s5
	frintp s4, s5
	frintm s4, s5
	frintz s4, s5
	frinta s4, s5
	frintx s4, s5
	frinti s4, s5
	fmadd s1, s2, s3, s4
	fmsub s1, s2, s3, s4
	fnmadd s1, s2, s3, s4
	fnmsub s1, s2, s3, s4
	fcmp s1, s2
	fcmpe s1, s2
	fcmp s1, #0.0
	fcmpe s1, #0.0
	fccmp s1, s2, #3, ne
	fccmpe s1, s2, #3, ne
	fcsel s1, s2, s3, gt
	fmov s7, #1.0
	fmov s7, #1.9375
	fcvtns x1, s2
	fcvtnu x1, s2
	fcvtas x1, s2
	fcvtau x1, s2
	fcvtps x1, s2
	fcvtpu x1, s2
	fcvtms x1, s2
	fcvtmu x1, s2
	fcvtzs x1, s2
	fcvtzu x1, s2
	scvtf s1, x2
	ucvtf s1, x2
	fcvtns w1, s2
	fcvtnu w1, s2
	fcvtas w1, s2
	fcvtau w1, s2
	fcvtps w1, s2
	fcvtpu w1, s2
	fcvtms w1, s2
	fcvtmu w1, s2
	fcvtzs w1, s2
	fcvtzu w1, s2
	scvtf s1, w2
	ucvtf s1, w2
	fadd d1, d2, d3
	fsub d1, d2, d3
	fmul d1, d2, d3
	fdiv d1, d2, d3
	fmax d1, d2, d3
	fmin d1, d2, d3
	fmaxnm d1, d2, d3
	fminnm d1, d2, d3
	fnmul d1, d2, d3
	fmov d4, d5
	fabs d4, d5
	fneg d4, d5
	fsqrt d4, d5
	frintn d4, d5
	frintp d4, d5
	frintm d4, d5
	frintz d4, d5
	frinta d4, d5
	frintx d4, d5
	frinti d4, d5
	fmadd d1, d2, d3, d4
	fmsub d1, d2, d3, d4
	fnmadd d1, d2, d3, d4
	fnmsub d1, d2, d3, d4
	fcmp d1, d2
	fcmpe d1, d2
	fcmp d1, #0.0
	fcmpe d1, #0.0
	fccmp d1, d2, #3, ne
	fccmpe d1, d2, #3, ne
	fcsel d1, d2, d3, gt
	fmov d7, #1.0
	fmov d7, #1.9375
	fcvtns x1, d2
	fcvtnu x1, d2
	fcvtas x1, d2
	fcvtau x1, d2
	fcvtps x1, d2
	fcvtpu x1, d2
	fcvtms x1, d2
	fcvtmu x1, d2
	fcvtzs x1, d2
	fcvtzu x1, d2
	scvtf d1, x2
	ucvtf d1, x2
	fcvtns w1, d2
	fcvtnu w1, d2
	fcvtas w1, d2
	fcvtau w1, d2
	fcvtps w1, d2
	fcvtpu w1, d2
	fcvtms w1, d2
	fcvtmu w1, d2
	fcvtzs w1, d2
	fcvtzu w1, d2
	scvtf d1, w2
	ucvtf d1, w2
	fadd h1, h2, h3
	fsub h1, h2, h3
	fmul h1, h2, h3
	fdiv h1, h2, h3
	fmax h1, h2, h3
	fmin h1, h2, h3
	fmaxnm h1, h2, h3
	fminnm h1, h2, h3
	fnmul h1, h2, h3
	fmov h4, h5
	fabs h4, h5
	fneg h4, h5
	fsqrt h4, h5
	frintn h4, h5
	frintp h4, h5
	frintm h4, h5
	frintz h4, h5
	frinta h4, h5
	frintx h4, h5
	frinti h4, h5
	fmadd h1, h2, h3, h4
	fmsub h1, h2, h3, h4
	fnmadd h1, h2, h3, h4
	fnmsub h1, h2, h3, h4
	fcmp h1, h2
	fcmpe h1, h2
	fcmp h1, #0.0
	fcmpe h1, #0.0
	fccmp h1, h2, #3, ne
	fccmpe h1, h2, #3, ne
	fcsel h1, h2, h3, gt
	fmov h7, #1.0
	fmov h7, #1.9375
	fcvtns x1, h2
	fcvtnu x1, h2
	fcvtas x1, h2
	fcvtau x1, h2
	fcvtps x1, h2
	fcvtpu x1, h2
	fcvtms x1, h2
	fcvtmu x1, h2
	fcvtzs x1, h2
	fcvtzu x1, h2
	scvtf h1, x2
	ucvtf h1, x2
	fcvtns w1, h2
	fcvtnu w1, h2
	fcvtas w1, h2
	fcvtau w1, h2
	fcvtps w1, h2
	fcvtpu w1, h2
	fcvtms w1, h2
	fcvtmu w1, h2
	fcvtzs w1, h2
	fcvtzu w1, h2
	scvtf h1, w2
	ucvtf h1, w2
	fcvt d1, s2
	fcvt s1, d2
	fcvt h1, s2
	fcvt s1, h2
	fcvt d1, h2
	fcvt h1, d2
	fmov x1, d2
	fmov d1, x2
	fmov d1, xzr
	fmov w1, s2
	fmov s1, w2
	fmov s1, wzr
	fmov w1, h2
	fmov x1, h2
	fmov h1, w2
	fmov x1, v2.d[1]
	fmov v1.d[1], x2
	add v1.8b, v2.8b, v3.8b
	add v1.2d, v2.2d, v3.2d
	sub v1.8b, v2.8b, v3.8b
	sub v1.2d, v2.2d, v3.2d
	addp v1.8b, v2.8b, v3.8b
	addp v1.2d, v2.2d, v3.2d
	cmeq v1.8b, v2.8b, v3.8b
	cmeq v1.2d, v2.2d, v3.2d
	cmhi v1.8b, v2.8b, v3.8b
	cmhi v1.2d, v2.2d, v3.2d
	cmhs v1.8b, v2.8b, v3.8b
	cmhs v1.2d, v2.2d, v3.2d
	cmgt v1.8b, v2.8b, v3.8b
	cmgt v1.2d, v2.2d, v3.2d
	cmge v1.8b, v2.8b, v3.8b
	cmge v1.2d, v2.2d, v3.2d
	cmtst v1.8b, v2.8b, v3.8b
	cmtst v1.2d, v2.2d, v3.2d
	cmeq v1.8b, v2.8b, #0
	cmeq v1.2d, v2.2d, #0
	cmgt v1.8b, v2.8b, #0
	cmgt v1.2d, v2.2d, #0
	cmge v1.8b, v2.8b, #0
	cmge v1.2d, v2.2d, #0
	neg v1.8b, v2.8b
	neg v1.2d, v2.2d
	dup v1.8b, w5
	dup v1.4s, w5
	umax v1.8b, v2.8b, v3.8b
	umax v1.4s, v2.4s, v3.4s
	umin v1.8b, v2.8b, v3.8b
	umin v1.4s, v2.4s, v3.4s
	smax v1.8b, v2.8b, v3.8b
	smax v1.4s, v2.4s, v3.4s
	smin v1.8b, v2.8b, v3.8b
	smin v1.4s, v2.4s, v3.4s
	umaxp v1.8b, v2.8b, v3.8b
	umaxp v1.4s, v2.4s, v3.4s
	uminp v1.8b, v2.8b, v3.8b
	uminp v1.4s, v2.4s, v3.4s
	smaxp v1.8b, v2.8b, v3.8b
	smaxp v1.4s, v2.4s, v3.4s
	sminp v1.8b, v2.8b, v3.8b
	sminp v1.4s, v2.4s, v3.4s
	mul v1.8b, v2.8b, v3.8b
	mul v1.4s, v2.4s, v3.4s
	clz v1.8b, v2.8b
	clz v1.4s, v2.4s
	rev64 v1.8b, v2.8b
	rev64 v1.4s, v2.4s
	dup v1.2d, x5
	and v31.8b, v30.8b, v29.8b
	and v31.16b, v30.16b, v29.16b
	orr v31.8b, v30.8b, v29.8b
	orr v31.16b, v30.16b, v29.16b
	eor v31.8b, v30.8b, v29.8b
	eor v31.16b, v30.16b, v29.16b
	bic v31.8b, v30.8b, v29.8b
	bic v31.16b, v30.16b, v29.16b
	orn v31.8b, v30.8b, v29.8b
	orn v31.16b, v30.16b, v29.16b
	bsl v31.8b, v30.8b, v29.8b
	bsl v31.16b, v30.16b, v29.16b
	bit v31.8b, v30.8b, v29.8b
	bit v31.16b, v30.16b, v29.16b
	bif v31.8b, v30.8b, v29.8b
	bif v31.16b, v30.16b, v29.16b
	mov v1.8b, v2.8b
	mov v1.16b, v2.16b
	mvn v1.8b, v2.8b
	mvn v1.16b, v2.16b
	cnt v1.8b, v2.8b
	cnt v1.16b, v2.16b
	rbit v1.8b, v2.8b
	rbit v1.16b, v2.16b
	rev16 v1.8b, v2.8b
	rev16 v1.16b, v2.16b
	rev32 v1.16b, v2.16b
	rev32 v1.4h, v2.4h
	fadd v1.2s, v2.2s, v3.2s
	fadd v1.2d, v2.2d, v3.2d
	fsub v1.2s, v2.2s, v3.2s
	fsub v1.2d, v2.2d, v3.2d
	fmul v1.2s, v2.2s, v3.2s
	fmul v1.2d, v2.2d, v3.2d
	fdiv v1.2s, v2.2s, v3.2s
	fdiv v1.2d, v2.2d, v3.2d
	fmax v1.2s, v2.2s, v3.2s
	fmax v1.2d, v2.2d, v3.2d
	fmin v1.2s, v2.2s, v3.2s
	fmin v1.2d, v2.2d, v3.2d
	fmaxnm v1.2s, v2.2s, v3.2s
	fmaxnm v1.2d, v2.2d, v3.2d
	fminnm v1.2s, v2.2s, v3.2s
	fminnm v1.2d, v2.2d, v3.2d
	faddp v1.2s, v2.2s, v3.2s
	faddp v1.2d, v2.2d, v3.2d
	fabd v1.2s, v2.2s, v3.2s
	fabd v1.2d, v2.2d, v3.2d
	fabs v1.2s, v2.2s
	fabs v1.2d, v2.2d
	fneg v1.2s, v2.2s
	fneg v1.2d, v2.2d
	fsqrt v1.2s, v2.2s
	fsqrt v1.2d, v2.2d
	addv b1, v2.8b
	addv b1, v2.16b
	addv h1, v2.4h
	addv h1, v2.8h
	addv s1, v2.4s
	umaxv b1, v2.16b
	uminv s1, v2.4s
	addp d1, v2.2d
	umov w1, v2.b[15]
	umov w1, v2.b[0]
	mov v2.b[15], w1
	ins v2.b[0], w1
	mov v1.b[15], v2.b[0]
	mov v1.b[0], v2.b[15]
	dup v1.16b, v2.b[15]
	mov b1, v2.b[15]
	umov w1, v2.h[7]
	umov w1, v2.h[0]
	mov v2.h[7], w1
	ins v2.h[0], w1
	mov v1.h[7], v2.h[0]
	mov v1.h[0], v2.h[7]
	dup v1.8h, v2.h[7]
	mov h1, v2.h[7]
	umov w1, v2.s[3]
	umov w1, v2.s[0]
	mov v2.s[3], w1
	ins v2.s[0], w1
	mov v1.s[3], v2.s[0]
	mov v1.s[0], v2.s[3]
	dup v1.4s, v2.s[3]
	mov s1, v2.s[3]
	umov x1, v2.d[1]
	umov x1, v2.d[0]
	mov v2.d[1], x1
	ins v2.d[0], x1
	mov v1.d[1], v2.d[0]
	mov v1.d[0], v2.d[1]
	dup v1.2d, v2.d[1]
	mov d1, v2.d[1]
	mov x0, v1.d[1]
	mov w0, v1.s[2]
	smov w1, v2.b[3]
	smov x1, v2.b[3]
	smov w1, v2.h[3]
	smov x1, v2.h[3]
	smov x1, v2.s[1]
	movi v0.16b, #0
	movi v5.4h, #0
	movi d3, #0
	shrn v1.8b, v2.8h, #1
	shrn v1.2s, v2.2d, #32
	shl v1.8b, v2.8b, #0
	shl v1.2d, v2.2d, #63
	sshr v1.8b, v2.8b, #1
	sshr v1.2d, v2.2d, #1
	ushr v1.8b, v2.8b, #8
	ushr v1.2d, v2.2d, #64
	sshll v1.8h, v2.8b, #0
	sshll v1.2d, v2.2s, #0
	ushll v1.8h, v2.8b, #7
	ushll v1.2d, v2.2s, #31
	sxtl v1.8h, v2.8b
	sxtl v1.2d, v2.2s
	uxtl v1.8h, v2.8b
	uxtl v1.2d, v2.2s
	ld1 {v1.8b}, [x2]
	ld1 {v1.2d}, [x2]
	ld1 {v1.8b}, [x2], #8
	ld1 {v1.2d}, [x2], #16
	ld1 {v1.8b}, [x2], x3
	ld1 {v1.2d}, [x2], x3
	ld1 {v1.8b, v2.8b}, [sp]
	ld1 {v1.2d, v2.2d}, [sp]
	ld1 {v31.8b, v0.8b}, [x2], #16
	ld1 {v31.2d, v0.2d}, [x2], #32
	ld1 {v1.8b, v2.8b, v3.8b}, [x2], #24
	ld1 {v1.2d, v2.2d, v3.2d}, [x2], #48
	ld1 {v1.8b-v4.8b}, [x2]
	ld1 {v1.2d-v4.2d}, [x2]
	st1 {v1.8b}, [x2]
	st1 {v1.2d}, [x2]
	st1 {v1.8b}, [x2], #8
	st1 {v1.2d}, [x2], #16
	st1 {v1.8b}, [x2], x3
	st1 {v1.2d}, [x2], x3
	st1 {v1.8b, v2.8b}, [sp]
	st1 {v1.2d, v2.2d}, [sp]
	st1 {v31.8b, v0.8b}, [x2], #16
	st1 {v31.2d, v0.2d}, [x2], #32
	st1 {v1.8b, v2.8b, v3.8b}, [x2], #24
	st1 {v1.2d, v2.2d, v3.2d}, [x2], #48
	st1 {v1.8b-v4.8b}, [x2]
	st1 {v1.2d-v4.2d}, [x2]
	ld1r {v1.8b}, [x2]
	ld1r {v1.2d}, [x2]
	ld1r {v1.8b}, [x2], #1
	ld1r {v1.2d}, [x2], #8
	ld1r {v1.8b}, [x2], x4
	ld1r {v1.2d}, [x2], x4
