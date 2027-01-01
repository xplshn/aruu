// symbols and what is written before them, branches, literals and data
	.text
	.globl g
g:
	ret
l:
	ret
.Lx:
	b g
	bl g
	b l
	bl .Lx
	b.eq g
	b.ne l
	beq l
	bhs .Lx
	blo g
	ble l
	blt l
	bls l
	cbz x0, g
	cbnz w1, l
	tbz x0, #3, g
	tbnz x0, #33, l
	adr x0, l
	adr x0, g
	adrp x0, l
	add x0, x0, :lo12:l
	adrp x0, ext
	add x0, x0, #:lo12:ext
	adrp x1, ext+16
	ldr x1, [x1, #:lo12:ext+16]
	ldr w1, [x1, :lo12:var]
	ldrb w1, [x1, :lo12:var+1]
	strh w1, [x1, #:lo12:var]
	ldr q1, [x1, #:lo12:var]
	str d1, [x1, :lo12:var]
	adrp x2, :got:ext
	ldr x2, [x2, #:got_lo12:ext]
	mrs x3, tpidr_el0
	add x3, x3, #:tprel_hi12:tv, lsl #12
	add x3, x3, #:tprel_lo12_nc:tv
	add x4, x3, :tprel_lo12:tv
	ldr x5, [x3, #:tprel_lo12_nc:tv]
	adrp x6, :gottprel:tv
	ldr x6, [x6, :gottprel_lo12:tv]
	adrp x0, :tlsdesc:tv
	ldr x1, [x0, #:tlsdesc_lo12:tv]
	add x0, x0, :tlsdesc_lo12:tv
	ldr x0, l
	ldr w0, g
	ldrsw x0, l
	ldr d0, l
	ldr q0, ext
	b ext
	bl ext
	b .
	b 1f
1:
	b 1b
	.p2align 4
	nop
	.align 3
	adrp x0, .Lloc
	add x0, x0, :lo12:.Lloc
	.data
	.p2align 3
.Lloc:
	.word 1
	.hword 3
	.align 3
var:
	.word .Lloc - .
	.word g - .
	.word g
	.xword g
	.xword l + 8
	.quad ext - .
	.dword ext + 4
	.word ext - var
	.inst 0xd503201f
	.section .tbss,"awT",@nobits
tv:
	.zero 16
