# symbols, calls, branches that need a long form, halves of addresses and data
	.text
	.globl g
g:
	ret
l:
	ret
	call g
	call l
	call ext
	call t0, ext
	tail l
	tail ext
	j g
	j l
	j ext
	jal l
	jal t0, g
	beq a0, a1, l
	bne a0, a1, l
	blt a0, a1, l
	bge a0, a1, l
	bltu a0, a1, l
	bgeu a0, a1, l
	bgt a0, a1, l
	ble a0, a1, l
	bgtu a0, a1, l
	bleu a0, a1, l
	beqz a0, l
	bnez a0, l
	blez a0, l
	bgez a0, l
	bltz a0, l
	bgtz a0, l
	beqz a0, g
	bne s1, s2, ext
	beq a0, a1, far
	j .
	beqz a0, 1f
1:
	bnez a0, 1b
	lla a0, g
	la a0, g
	lga a0, g
	la.tls.ie a0, tv
	la.tls.gd a0, tv
	ld a1, g
	lw a1, g+4
	sd a1, g, t0
	sb a2, ext, t1
	fld fa0, ext, t0
	fsd fa0, ext, t0
.Lhi:
	auipc a0, %pcrel_hi(ext)
	addi a0, a0, %pcrel_lo(.Lhi)
	lw a1, %pcrel_lo(.Lhi)(a0)
	sw a1, %pcrel_lo(.Lhi)(a0)
	auipc a0, %got_pcrel_hi(ext)
	auipc a0, %tls_ie_pcrel_hi(tv)
	auipc a0, %tls_gd_pcrel_hi(tv)
	lui a0, %hi(g)
	addi a0, a0, %lo(g)
	ld a1, %lo(g+8)(a0)
	sd a1, %lo(g)(a0)
	lui a0, %tprel_hi(tv)
	add a0, a0, tp, %tprel_add(tv)
	addi a0, a0, %tprel_lo(tv)
	ld a1, %tprel_lo(tv)(a0)
	sd a1, %tprel_lo(tv)(a0)
.option push
.option pic
	la a0, ext
.option pop
	la a0, ext
.option norelax
	.zero 5000
far:
	ret
	.p2align 4
	nop
	.align 3
	.data
	.half 1
	.2byte 2
	.word 3
	.align 3
	.dword g
	.quad ext + 8
	.word g - .
	.word ext - .
	.word ext
	.section .tbss,"awT",@nobits
tv:
	.zero 16
