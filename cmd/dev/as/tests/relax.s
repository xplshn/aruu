# loads through the got that a linker may rewrite, and those it may not
	movq a@GOTPCREL(%rip), %rax
	movl a@GOTPCREL(%rip), %eax
	movl a@GOTPCREL(%rip), %r8d
	movq a@GOTPCREL(%rip), %r15
	movw a@GOTPCREL(%rip), %ax
	movb a@GOTPCREL(%rip), %al
	addq a@GOTPCREL(%rip), %rax
	cmpq a@GOTPCREL(%rip), %rax
	cmpq %rax, a@GOTPCREL(%rip)
	subl a@GOTPCREL(%rip), %eax
	xorq a@GOTPCREL(%rip), %rax
	testq %rax, a@GOTPCREL(%rip)
	call *a@GOTPCREL(%rip)
	jmp *a@GOTPCREL(%rip)
	pushq a@GOTPCREL(%rip)
	movq %rax, a@GOTPCREL(%rip)
	leaq a@GOTPCREL(%rip), %rax
	imulq a@GOTPCREL(%rip), %rax
	movzbl a@GOTPCREL(%rip), %eax
	movslq a@GOTPCREL(%rip), %rax
# the size of operands comes before lock and rep
	lock xaddw %ax, (%rsi)
	lock addl $1, %fs:(%rax)
	rep movsw
	repz scasw
	fstsw %ax
