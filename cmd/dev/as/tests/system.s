# virtual machines, carry chains, the general register forms of bmi2 and mmx
	.text
	vmxon (%rax)
	vmxon 8(%r12,%r13,4)
	vmxoff
	vmclear (%rdi)
	vmptrld -16(%rbp)
	vmptrst (%r9)
	vmlaunch
	vmresume
	vmread %rax, %rbx
	vmread %r12, (%rsi)
	vmread %rdx, %r15
	vmwrite %rax, %rbx
	vmwrite (%r14), %rcx
	vmwrite %r9, %r10
	invept (%rax), %rcx
	invvpid 32(%rsp), %r11
	vmrun
	vmrun %rax
	vmload %rax
	vmsave %rax
	vmsave
	stgi
	clgi
	invlpga
	invlpga %rax, %ecx
	adcx %eax, %ebx
	adcxq %r8, %r9
	adcx (%rsi), %rcx
	adox %edx, %r10d
	adoxq 8(%rdi), %rax
	mulx %rax, %rbx, %rcx
	mulxq 8(%rsi), %r8, %r9
	mulx %r10d, %r11d, %eax
	bzhi %rax, %rbx, %rcx
	bzhi %r8d, (%rdi), %r9d
	shlx %rax, %rbx, %rcx
	shrx %ecx, %edx, %esi
	sarx %r12, (%r13), %r14
	pdep %rax, %rbx, %rcx
	pext 8(%rax), %r9, %r10
	bextr %eax, %ebx, %ecx
	movq (%rax), %mm0
	movq %mm1, (%rbx)
	movq 8(%r8,%r9,2), %mm7
	movq %mm2, %mm3
	movq %rax, %mm4
	movq %mm5, %r11
	movd %eax, %mm6
	movd %mm7, (%rcx)
	movd (%rdx), %mm1
	emms
	inb %dx
	inw %dx
	inl %dx
	outb %dx
	outw %dx
	inb $0x80
	outl $0x80
	ud2a
