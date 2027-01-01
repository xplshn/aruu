# every operand shape of rv64imafd, the control registers and the pseudo instructions
	.text
	add x0, a1, a2
	add x31, a1, a2
	add a1, x0, a2
	add a1, x31, a2
	add zero, a1, a2
	add a1, zero, a2
	add ra, a1, a2
	add a1, ra, a2
	add sp, a1, a2
	add a1, sp, a2
	add gp, a1, a2
	add a1, gp, a2
	add tp, a1, a2
	add a1, tp, a2
	add t0, a1, a2
	add a0, a1, a2
	add s0, a1, a2
	add s11, a1, a2
	add a1, s0, a2
	add a1, s11, a2
	add fp, a1, a2
	add a1, fp, a2
	fmv.d ft0, ft0
	fmv.d fa0, fa1
	fmv.d f0, ft0
	fmv.d fa0, f0
	fmv.d f17, ft0
	fmv.d fa0, f17
	fmv.d f31, ft0
	fmv.d fa0, f31
	add t6, s11, zero
	sub a0, a1, a2
	sub t6, s11, zero
	sll a0, a1, a2
	sll t6, s11, zero
	slt a0, a1, a2
	slt t6, s11, zero
	sltu a0, a1, a2
	sltu t6, s11, zero
	xor a0, a1, a2
	xor t6, s11, zero
	srl a0, a1, a2
	srl t6, s11, zero
	sra a0, a1, a2
	sra t6, s11, zero
	or a0, a1, a2
	or t6, s11, zero
	and a0, a1, a2
	and t6, s11, zero
	addw a0, a1, a2
	addw t6, s11, zero
	subw a0, a1, a2
	subw t6, s11, zero
	sllw a0, a1, a2
	sllw t6, s11, zero
	srlw a0, a1, a2
	srlw t6, s11, zero
	sraw a0, a1, a2
	sraw t6, s11, zero
	mul a0, a1, a2
	mul t6, s11, zero
	mulh a0, a1, a2
	mulh t6, s11, zero
	mulhsu a0, a1, a2
	mulhsu t6, s11, zero
	mulhu a0, a1, a2
	mulhu t6, s11, zero
	div a0, a1, a2
	div t6, s11, zero
	divu a0, a1, a2
	divu t6, s11, zero
	rem a0, a1, a2
	rem t6, s11, zero
	remu a0, a1, a2
	remu t6, s11, zero
	mulw a0, a1, a2
	mulw t6, s11, zero
	divw a0, a1, a2
	divw t6, s11, zero
	divuw a0, a1, a2
	divuw t6, s11, zero
	remw a0, a1, a2
	remw t6, s11, zero
	remuw a0, a1, a2
	remuw t6, s11, zero
	sgt a0, a1, a2
	sgt t6, s11, zero
	sgtu a0, a1, a2
	sgtu t6, s11, zero
	add a0, a1, 0
	add a0, a1, -2048
	add a0, a1, (1<<3)
	add a0, a1, %lo(0x12345fff)
	slt a0, a1, 0
	slt a0, a1, -2048
	slt a0, a1, (1<<3)
	slt a0, a1, %lo(0x12345fff)
	sltu a0, a1, 0
	sltu a0, a1, -2048
	sltu a0, a1, (1<<3)
	sltu a0, a1, %lo(0x12345fff)
	xor a0, a1, 0
	xor a0, a1, -2048
	xor a0, a1, (1<<3)
	xor a0, a1, %lo(0x12345fff)
	or a0, a1, 0
	or a0, a1, -2048
	or a0, a1, (1<<3)
	or a0, a1, %lo(0x12345fff)
	and a0, a1, 0
	and a0, a1, -2048
	and a0, a1, (1<<3)
	and a0, a1, %lo(0x12345fff)
	addw a0, a1, 0
	addw a0, a1, -2048
	addw a0, a1, (1<<3)
	addw a0, a1, %lo(0x12345fff)
	addi a0, a1, 0
	addi a0, a1, -2048
	addi a0, a1, (1<<3)
	addi a0, a1, %lo(0x12345fff)
	slti a0, a1, 0
	slti a0, a1, -2048
	slti a0, a1, (1<<3)
	slti a0, a1, %lo(0x12345fff)
	sltiu a0, a1, 0
	sltiu a0, a1, -2048
	sltiu a0, a1, (1<<3)
	sltiu a0, a1, %lo(0x12345fff)
	xori a0, a1, 0
	xori a0, a1, -2048
	xori a0, a1, (1<<3)
	xori a0, a1, %lo(0x12345fff)
	ori a0, a1, 0
	ori a0, a1, -2048
	ori a0, a1, (1<<3)
	ori a0, a1, %lo(0x12345fff)
	andi a0, a1, 0
	andi a0, a1, -2048
	andi a0, a1, (1<<3)
	andi a0, a1, %lo(0x12345fff)
	addiw a0, a1, 0
	addiw a0, a1, -2048
	addiw a0, a1, (1<<3)
	addiw a0, a1, %lo(0x12345fff)
	sll a0, a1, 0
	sll a0, a1, 63
	srl a0, a1, 0
	srl a0, a1, 63
	sra a0, a1, 0
	sra a0, a1, 63
	slli a0, a1, 0
	slli a0, a1, 63
	srli a0, a1, 0
	srli a0, a1, 63
	srai a0, a1, 0
	srai a0, a1, 63
	sllw a0, a1, 0
	sllw a0, a1, 31
	srlw a0, a1, 0
	srlw a0, a1, 31
	sraw a0, a1, 0
	sraw a0, a1, 31
	slliw a0, a1, 0
	slliw a0, a1, 31
	srliw a0, a1, 0
	srliw a0, a1, 31
	sraiw a0, a1, 0
	sraiw a0, a1, 31
	lb a0, 0(a1)
	lb a0, (a1)
	lb a0, 2047(sp)
	lb a0, -2048(s0)
	lb a0, (8+8)(a1)
	lh a0, 0(a1)
	lh a0, (a1)
	lh a0, 2047(sp)
	lh a0, -2048(s0)
	lh a0, (8+8)(a1)
	lw a0, 0(a1)
	lw a0, (a1)
	lw a0, 2047(sp)
	lw a0, -2048(s0)
	lw a0, (8+8)(a1)
	ld a0, 0(a1)
	ld a0, (a1)
	ld a0, 2047(sp)
	ld a0, -2048(s0)
	ld a0, (8+8)(a1)
	lbu a0, 0(a1)
	lbu a0, (a1)
	lbu a0, 2047(sp)
	lbu a0, -2048(s0)
	lbu a0, (8+8)(a1)
	lhu a0, 0(a1)
	lhu a0, (a1)
	lhu a0, 2047(sp)
	lhu a0, -2048(s0)
	lhu a0, (8+8)(a1)
	lwu a0, 0(a1)
	lwu a0, (a1)
	lwu a0, 2047(sp)
	lwu a0, -2048(s0)
	lwu a0, (8+8)(a1)
	sb a0, 0(a1)
	sb a0, (a1)
	sb a0, 2047(sp)
	sb a0, -2048(s0)
	sb a0, (8+8)(a1)
	sh a0, 0(a1)
	sh a0, (a1)
	sh a0, 2047(sp)
	sh a0, -2048(s0)
	sh a0, (8+8)(a1)
	sw a0, 0(a1)
	sw a0, (a1)
	sw a0, 2047(sp)
	sw a0, -2048(s0)
	sw a0, (8+8)(a1)
	sd a0, 0(a1)
	sd a0, (a1)
	sd a0, 2047(sp)
	sd a0, -2048(s0)
	sd a0, (8+8)(a1)
	flw fa0, 0(a1)
	flw ft11, -2048(a0)
	flw fs11, 2047(sp)
	flw fa0, (a1)
	fld fa0, 0(a1)
	fld ft11, -2048(a0)
	fld fs11, 2047(sp)
	fld fa0, (a1)
	fsw fa0, 0(a1)
	fsw ft11, -2048(a0)
	fsw fs11, 2047(sp)
	fsw fa0, (a1)
	fsd fa0, 0(a1)
	fsd ft11, -2048(a0)
	fsd fs11, 2047(sp)
	fsd fa0, (a1)
	lui a0, 0
	lui a0, 1
	lui a0, 0xfffff
	auipc a1, 0x12345
	lui a0, %hi(0x12345fff)
	mv a0, a1
	mv s11, t6
	not a0, a1
	not s11, t6
	neg a0, a1
	neg s11, t6
	negw a0, a1
	negw s11, t6
	sext.w a0, a1
	sext.w s11, t6
	seqz a0, a1
	seqz s11, t6
	snez a0, a1
	snez s11, t6
	sltz a0, a1
	sltz s11, t6
	sgtz a0, a1
	sgtz s11, t6
	zext.b a0, a1
	zext.b s11, t6
	zext.h a0, a1
	zext.h s11, t6
	zext.w a0, a1
	zext.w s11, t6
	sext.b a0, a1
	sext.b s11, t6
	sext.h a0, a1
	sext.h s11, t6
	li a0, 0
	li a0, 2147479552
	nop
	ret
	ecall
	ebreak
	fence
	fence rw, rw
	fence r, rw
	fence rw, w
	fence iorw, iorw
	fence i, o
	fence.i
	fence.tso
	pause
	wfi
	unimp
	sfence.vma
	sfence.vma a0, a1
	jr a0
	jr ra
	jr 8(a0)
	jalr a0
	jalr t0, a0
	jalr t0, 16(a0)
	jalr zero, 0(ra)
	jalr t0, a0, 4
	add a0, a1, tp, %tprel_add(tv)
	csrr a0, fflags
	csrr a0, frm
	csrr a0, fcsr
	csrr a0, cycle
	csrr a0, time
	csrr a0, instret
	csrr a0, sstatus
	csrr a0, sie
	csrr a0, stvec
	csrr a0, sscratch
	csrr a0, sepc
	csrr a0, scause
	csrr a0, stval
	csrr a0, sip
	csrr a0, satp
	csrr a0, mstatus
	csrr a0, misa
	csrr a0, mie
	csrr a0, mtvec
	csrr a0, mscratch
	csrr a0, mepc
	csrr a0, mcause
	csrr a0, mtval
	csrr a0, mip
	csrr a0, mhartid
	csrr a0, 0x7c0
	csrr a0, 3
	csrw frm, a0
	csrs fflags, a1
	csrc fflags, a2
	csrwi frm, 3
	csrsi fflags, 31
	csrci fflags, 1
	csrrw a0, fcsr, a1
	csrrs a0, fcsr, a1
	csrrc a0, fcsr, a1
	csrrwi a0, frm, 2
	csrrsi a0, frm, 2
	csrrci a0, frm, 2
	frcsr a0
	frflags a1
	frrm a2
	fscsr a0
	fscsr a1, a0
	fsrm a0
	fsrm a1, a0
	fsrmi 2
	fsrmi a0, 2
	fsflags a0
	fsflags a1, a0
	fsflagsi 3
	rdcycle a0
	rdtime a0
	rdinstret a0
	lr.w a0, (a1)
	sc.w a0, a1, (a2)
	lr.w a0, 0(a1)
	amoswap.w a0, a1, (a2)
	amoadd.w a0, a1, (a2)
	amoxor.w a0, a1, (a2)
	amoand.w a0, a1, (a2)
	amoor.w a0, a1, (a2)
	amomin.w a0, a1, (a2)
	amomax.w a0, a1, (a2)
	amominu.w a0, a1, (a2)
	amomaxu.w a0, a1, (a2)
	lr.w.aq a0, (a1)
	sc.w.aq a0, a1, (a2)
	lr.w.aq a0, 0(a1)
	amoswap.w.aq a0, a1, (a2)
	amoadd.w.aq a0, a1, (a2)
	amoxor.w.aq a0, a1, (a2)
	amoand.w.aq a0, a1, (a2)
	amoor.w.aq a0, a1, (a2)
	amomin.w.aq a0, a1, (a2)
	amomax.w.aq a0, a1, (a2)
	amominu.w.aq a0, a1, (a2)
	amomaxu.w.aq a0, a1, (a2)
	lr.w.rl a0, (a1)
	sc.w.rl a0, a1, (a2)
	lr.w.rl a0, 0(a1)
	amoswap.w.rl a0, a1, (a2)
	amoadd.w.rl a0, a1, (a2)
	amoxor.w.rl a0, a1, (a2)
	amoand.w.rl a0, a1, (a2)
	amoor.w.rl a0, a1, (a2)
	amomin.w.rl a0, a1, (a2)
	amomax.w.rl a0, a1, (a2)
	amominu.w.rl a0, a1, (a2)
	amomaxu.w.rl a0, a1, (a2)
	lr.w.aqrl a0, (a1)
	sc.w.aqrl a0, a1, (a2)
	lr.w.aqrl a0, 0(a1)
	amoswap.w.aqrl a0, a1, (a2)
	amoadd.w.aqrl a0, a1, (a2)
	amoxor.w.aqrl a0, a1, (a2)
	amoand.w.aqrl a0, a1, (a2)
	amoor.w.aqrl a0, a1, (a2)
	amomin.w.aqrl a0, a1, (a2)
	amomax.w.aqrl a0, a1, (a2)
	amominu.w.aqrl a0, a1, (a2)
	amomaxu.w.aqrl a0, a1, (a2)
	lr.d a0, (a1)
	sc.d a0, a1, (a2)
	lr.d a0, 0(a1)
	amoswap.d a0, a1, (a2)
	amoadd.d a0, a1, (a2)
	amoxor.d a0, a1, (a2)
	amoand.d a0, a1, (a2)
	amoor.d a0, a1, (a2)
	amomin.d a0, a1, (a2)
	amomax.d a0, a1, (a2)
	amominu.d a0, a1, (a2)
	amomaxu.d a0, a1, (a2)
	lr.d.aq a0, (a1)
	sc.d.aq a0, a1, (a2)
	lr.d.aq a0, 0(a1)
	amoswap.d.aq a0, a1, (a2)
	amoadd.d.aq a0, a1, (a2)
	amoxor.d.aq a0, a1, (a2)
	amoand.d.aq a0, a1, (a2)
	amoor.d.aq a0, a1, (a2)
	amomin.d.aq a0, a1, (a2)
	amomax.d.aq a0, a1, (a2)
	amominu.d.aq a0, a1, (a2)
	amomaxu.d.aq a0, a1, (a2)
	lr.d.rl a0, (a1)
	sc.d.rl a0, a1, (a2)
	lr.d.rl a0, 0(a1)
	amoswap.d.rl a0, a1, (a2)
	amoadd.d.rl a0, a1, (a2)
	amoxor.d.rl a0, a1, (a2)
	amoand.d.rl a0, a1, (a2)
	amoor.d.rl a0, a1, (a2)
	amomin.d.rl a0, a1, (a2)
	amomax.d.rl a0, a1, (a2)
	amominu.d.rl a0, a1, (a2)
	amomaxu.d.rl a0, a1, (a2)
	lr.d.aqrl a0, (a1)
	sc.d.aqrl a0, a1, (a2)
	lr.d.aqrl a0, 0(a1)
	amoswap.d.aqrl a0, a1, (a2)
	amoadd.d.aqrl a0, a1, (a2)
	amoxor.d.aqrl a0, a1, (a2)
	amoand.d.aqrl a0, a1, (a2)
	amoor.d.aqrl a0, a1, (a2)
	amomin.d.aqrl a0, a1, (a2)
	amomax.d.aqrl a0, a1, (a2)
	amominu.d.aqrl a0, a1, (a2)
	amomaxu.d.aqrl a0, a1, (a2)
	fadd.s fa0, fa1, fa2
	fadd.s fa0, fa1, fa2, rtz
	fadd.s fa0, fa1, fa2, rne
	fsub.s fa0, fa1, fa2
	fsub.s fa0, fa1, fa2, rtz
	fsub.s fa0, fa1, fa2, rne
	fmul.s fa0, fa1, fa2
	fmul.s fa0, fa1, fa2, rtz
	fmul.s fa0, fa1, fa2, rne
	fdiv.s fa0, fa1, fa2
	fdiv.s fa0, fa1, fa2, rtz
	fdiv.s fa0, fa1, fa2, rne
	fsgnj.s fa0, fa1, fa2
	fsgnjn.s fa0, fa1, fa2
	fsgnjx.s fa0, fa1, fa2
	fmin.s fa0, fa1, fa2
	fmax.s fa0, fa1, fa2
	fmadd.s fa0, fa1, fa2, fa3
	fmadd.s fa0, fa1, fa2, fa3, rup
	fmsub.s fa0, fa1, fa2, fa3
	fmsub.s fa0, fa1, fa2, fa3, rup
	fnmsub.s fa0, fa1, fa2, fa3
	fnmsub.s fa0, fa1, fa2, fa3, rup
	fnmadd.s fa0, fa1, fa2, fa3
	fnmadd.s fa0, fa1, fa2, fa3, rup
	fsqrt.s fa0, fa1
	fsqrt.s fa0, fa1, rdn
	fmv.s fa0, fa1
	fabs.s fa0, fa1
	fneg.s fa0, fa1
	fclass.s a0, fa1
	feq.s a0, fa1, fa2
	flt.s a0, fa1, fa2
	fle.s a0, fa1, fa2
	fgt.s a0, fa1, fa2
	fge.s a0, fa1, fa2
	fcvt.w.s a0, fa1
	fcvt.w.s a0, fa1, rtz
	fcvt.s.w fa0, a1
	fcvt.wu.s a0, fa1
	fcvt.wu.s a0, fa1, rtz
	fcvt.s.wu fa0, a1
	fcvt.l.s a0, fa1
	fcvt.l.s a0, fa1, rtz
	fcvt.s.l fa0, a1
	fcvt.lu.s a0, fa1
	fcvt.lu.s a0, fa1, rtz
	fcvt.s.lu fa0, a1
	fcvt.s.l fa0, a1, rmm
	fadd.d fa0, fa1, fa2
	fadd.d fa0, fa1, fa2, rtz
	fadd.d fa0, fa1, fa2, rne
	fsub.d fa0, fa1, fa2
	fsub.d fa0, fa1, fa2, rtz
	fsub.d fa0, fa1, fa2, rne
	fmul.d fa0, fa1, fa2
	fmul.d fa0, fa1, fa2, rtz
	fmul.d fa0, fa1, fa2, rne
	fdiv.d fa0, fa1, fa2
	fdiv.d fa0, fa1, fa2, rtz
	fdiv.d fa0, fa1, fa2, rne
	fsgnj.d fa0, fa1, fa2
	fsgnjn.d fa0, fa1, fa2
	fsgnjx.d fa0, fa1, fa2
	fmin.d fa0, fa1, fa2
	fmax.d fa0, fa1, fa2
	fmadd.d fa0, fa1, fa2, fa3
	fmadd.d fa0, fa1, fa2, fa3, rup
	fmsub.d fa0, fa1, fa2, fa3
	fmsub.d fa0, fa1, fa2, fa3, rup
	fnmsub.d fa0, fa1, fa2, fa3
	fnmsub.d fa0, fa1, fa2, fa3, rup
	fnmadd.d fa0, fa1, fa2, fa3
	fnmadd.d fa0, fa1, fa2, fa3, rup
	fsqrt.d fa0, fa1
	fsqrt.d fa0, fa1, rdn
	fabs.d fa0, fa1
	fneg.d fa0, fa1
	fclass.d a0, fa1
	feq.d a0, fa1, fa2
	flt.d a0, fa1, fa2
	fle.d a0, fa1, fa2
	fgt.d a0, fa1, fa2
	fge.d a0, fa1, fa2
	fcvt.w.d a0, fa1
	fcvt.w.d a0, fa1, rtz
	fcvt.d.w fa0, a1
	fcvt.wu.d a0, fa1
	fcvt.wu.d a0, fa1, rtz
	fcvt.d.wu fa0, a1
	fcvt.l.d a0, fa1
	fcvt.l.d a0, fa1, rtz
	fcvt.d.l fa0, a1
	fcvt.lu.d a0, fa1
	fcvt.lu.d a0, fa1, rtz
	fcvt.d.lu fa0, a1
	fcvt.d.l fa0, a1, rmm
	fcvt.s.d fa0, fa1
	fcvt.d.s fa0, fa1
	fcvt.s.d fa0, fa1, rtz
	fmv.x.w a0, fa1
	fmv.x.s a0, fa1
	fmv.x.d a0, fa1
	fmv.w.x fa0, a1
	fmv.s.x fa0, a1
	fmv.d.x fa0, a1
