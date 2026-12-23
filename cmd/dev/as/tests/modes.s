# code of 16 and 32 bits inside a 64 bit object
	movq %rax, %rbx
.code32
	movl $0x10, %eax
	movw %ax, %ds
	movl %eax, %ss
	movl %cr0, %eax
	movl %eax, %cr4
	movl %cr3, %ebx
	movl 4(%esp), %eax
	movl (%ebx,%esi,4), %ecx
	movl gdt, %eax
	movl %eax, gdt+4
	movl %ebx, gdt
	movb gdt, %al
	movw %ax, gdt
	movl $gdt, %esp
	leal 8(%ebp), %edi
	addl $8, %esp
	addl $0x1000, %eax
	subl $(32), %esp
	andl $~(1 << 31), %eax
	btsl $5, %eax
	btrl $8, %ecx
	testl $0x80000000, %eax
	inc %eax
	incl %ecx
	decl %edx
	incb %al
	incl (%esi)
	pushl %eax
	pushl $1
	pushl $0x1234
	push $2
	popl %ebp
	pushl %ds
	pushl %es
	popl %ds
	pushfl
	popfl
	pushf
	pushal
	popal
	call 1f
	calll 1f
	jmp 1f
	jz 1f
	jmp *%eax
	call *%ebx
1:	lretl
	lret
	retl
	ret
	iretl
	iret
	ljmpl $0x10, $gdt
	ljmp $0x08, $0x1000
	ljmpw $8, $1b
	lcalll $0x10, $0
	lgdt gdt
	lgdtl gdt
	lidtl (%eax)
	sgdtl gdt
	rdmsr
	wrmsr
	cpuid
	cltd
	cwtl
	cbtw
	rep stosl
	movsb
	outb %al, $0x80
	inw %dx, %ax
	outl %eax, %dx
.code16
	movl $0x10, %eax
	movw $0x10, %ax
	movw %ax, %ds
	movw %cs, %bx
	movl %cr0, %eax
	movl %eax, %cr0
	movw (%si), %ax
	movw 2(%bx,%di), %cx
	movw -200(%bp,%si), %dx
	movw (%bp), %ax
	movw 0x1234, %ax
	movw gdt, %bx
	movw %cs:gdt, %cx
	movl gdt, %eax
	movl %eax, gdt
	movl (%eax), %ebx
	movl 4(%ebp,%eax,2), %ecx
	lidtl gdt
	lgdtl %cs:gdt
	lidt (%si)
	addw $2, %ax
	andl $0x7fffffff, %eax
	orb $1, %cl
	xorw %ax, %ax
	incw %si
	decl %ecx
	pushw $1
	pushl $1
	push %ax
	pushl %eax
	popw %bx
	pushfl
	pushf
	call 2f
	calll 2f
	jmp 2f
	jmp *gdt
	jnz 2f
	jmp *%ax
	jmpw *gdt
	ljmpw $0xf000, $0xfff0
	ljmpl $0x10, $gdt
	ljmpl *gdt
2:	ret
	retl
	lretw
	lretl
	iretw
	cli
	sti
	cld
	hlt
	int $0x10
	cwtd
	cltd
	cwtl
	lidtl 0x100
	outb %al, $0x80
	rep; stosw
	movw $gdt, %di
	cmpl $0, gdt
	movzbl %al, %eax
	movzwl %ax, %ebx
.code64
gdt:
	.quad 0, 0
	vzeroupper
	vmovdqa %xmm1, %xmm2
	vmovdqa %ymm9, %ymm10
	vmovdqa (%rax), %xmm3
	vmovdqa %xmm8, 32(%rsp)
	vmovdqu %xmm0, 16(%rdi)
	vmovdqu (%r9,%rsi), %ymm7
	vmovdqa gdt(%rip), %xmm15
	vmovd %ecx, %xmm5
	vmovd %xmm5, %r9d
	vmovq %xmm4, 32(%rdi)
	vmovq 8(%rdi), %xmm12
	vmovq %rax, %xmm1
	vpaddd %xmm1, %xmm2, %xmm3
	vpaddd (%rax,%rbx), %ymm8, %ymm1
	vpaddd %xmm9, %xmm2, %xmm3
	vpaddq %xmm1, %xmm10, %xmm11
	vpxor %xmm14, %xmm14, %xmm14
	vpor %ymm1, %ymm2, %ymm3
	vpand (%r10), %xmm2, %xmm3
	vpsrld $7, %xmm1, %xmm2
	vpsrlq $17, %ymm9, %ymm8
	vpslld $25, %xmm8, %xmm1
	vpsllq $25, %xmm1, %xmm12
	vpsrld %xmm3, %xmm1, %xmm2
	vpsrldq $4, %ymm1, %ymm2
	vpslldq $8, %ymm1, %ymm2
	vpshufd $0xa5, %xmm1, %xmm9
	vpshufd $0x93, (%rsi), %ymm2
	vpshufb gdt(%rip), %xmm1, %xmm2
	vpshufb %ymm9, %ymm1, %ymm2
	vpalignr $4, %xmm1, %xmm2, %xmm3
	vperm2i128 $0x31, %ymm12, %ymm1, %ymm2
	vinserti128 $1, %xmm9, %ymm1, %ymm2
	vextracti128 $1, %ymm8, %xmm8
	vpmovzxbd (%rax), %ymm9
	vpmovzxbd %xmm1, %xmm2
	vprord $16, %xmm3, %xmm11
	vprord $12, %ymm1, %ymm2
	vpternlogd $0x96, %xmm12, %xmm1, %xmm2
	vpermi2d %ymm7, %ymm6, %ymm8
	rorx $25, %eax, %r9d
	rorx $25, %r12, %rdx
	rorx $7, 4(%rsp), %ecx
	andn %eax, %ebx, %ecx
	andn (%rdi), %r14, %r15
	vmcall
	vmmcall
