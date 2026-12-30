# code16gcc: the code of a 32 bit compiler run in real mode. the stack and
# calls are of 32 bits, jumps and iret keep the size of the code
	.code16gcc
f:
	pushl %ebp
	movl %esp, %ebp
	push $5
	pushf
	popf
	pusha
	popa
	push %ebx
	pop %ebx
	pushl 8(%ebp)
	popl 12(%ebp)
	call f
	call *%eax
	jmp *%eax
	call *4(%ebx)
	jmp *(%eax)
	jmpl *(%eax)
	jmp 1f
1:	je 1b
	loop 1b
	jecxz 1b
	jcxz 1b
	enter $16, $0
	leave
	iret
	ret $4
	ret
	lret
	rep stosb
	inb $0x60, %al
	outl %eax, %dx
	lgdtl 0x100
	ljmpl $0x8, $0x1000
	movl %eax, (%esp)
	mov %eax, %cr0
	.code16
	jmp *%eax
	call *%eax
	push $5
	ret
