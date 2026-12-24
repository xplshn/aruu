# directives, macros, expressions and sections
# gas keeps local commons after the rest of .bss, so they come last here
.file "directives.c"
.text
.globl start
.type start, @function
start:
	movl $(1 << 4) | 3, %eax
	movl $~0 & 0xff, %ebx
	movl $(2 + 3 * 4 == 14) + 2, %ecx
	movl $'a + '\n, %edx
	movl $end_of_start - start, %esi
1:	decl %eax
	jne 1b
	je 1f
	nop
1:	ret
end_of_start:
.size start, . - start

.equ base, 8
.set field, base + 4
	movq field(%rdi), %rax
	movq base*2(%rsi), %rax
.set field, field + 4
	movq field(%rdi), %rax
i = 0
.rept 4
	pushq $i
	i = i + 1
.endr

.macro load reg, off=0, base=%rsp
	movq \off(\base), \reg
.endm
.macro twice body:vararg
	\body
	\body
.endm
.macro label name
\name\()_start:
	jmp \name\()_start
.L\@:
	jmp .L\@
.endm
.macro count from=0, to=3
	.byte \from
	.if \to - \from
	count "(\from+1)", \to
	.endif
.endm
	load %rax
	load %rbx, 16
	load %rcx, base=%rbp, off=24
	load off=8 reg=%rdx
	twice nop
	twice addl $1, %eax
	label alpha
	label beta
.irp r, rax, rbx, r12
	pushq %\r
.endr
.irpc c, 0123
	.byte \c
.endr
.ifdef base
	.byte 1
.else
	.byte 2
.endif
.ifndef nothing
	.byte 3
.endif
.ifc abc, abc
	.byte 4
.endif
.ifnb \nothing
	.byte 5
.endif
.if base > 100
	.byte 6
.elseif base == 8
	.byte 7
.else
	.byte 8
.endif

.section .rodata
.align 8
.byte 1, 2, 3, -1
.short 1, 0x1234
.long 1, -1, start, start + 4
.quad start, end_of_start - start
.long end_of_start - .
.ascii "ab\n\t\"\\\101\x41"
.asciz "one", "two"
.string ""
.zero 3
.space 2, 0xaa
.fill 3, 2, 0x55aa
.fill 2
.p2align 4
.uleb128 624485, later - earlier
.sleb128 -123456, earlier - later
earlier:
.zero 200
later:
.float 1.5, -0.25
.double 3.141592653589793

.data
.globl table
.type table, @object
table:
	.quad start
	.long 0
.size table, . - table
.org 32
	.int 7
.balign 16, 0x90
.comm shared, 64, 32
.weak absent
.hidden hidden_one
.globl hidden_one
hidden_one:
	.quad absent

.bss
.p2align 3
.zero 16
.lcomm buffer, 128
.local private
.comm private, 16, 8

.data
.section .text.other, "ax", @progbits
other:
	call start
	jmp other
	lea table(%rip), %rax
.previous
	.byte 9
.pushsection .rodata.str, "aMS", @progbits, 1
text_one:
	.asciz "merged"
text_two:
	.asciz "again"
.popsection
	.byte 10
.data
	.quad text_one, text_two
.section .note.GNU-stack,"",@progbits
.ident "a compiler"
