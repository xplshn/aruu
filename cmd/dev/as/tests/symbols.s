.text
.globl gfn
gfn:
near:
	nop
	jmp near
	jne near
	loop near
	je far
	jmp far
	call near
	call gfn
	call ext
	jmp ext
	je ext
	.zero 200
far:
	ret
	jmp near
	movl $0, ext(%rip)
	movb $1, ext+3(%rip)
	cmpq $1000, ext(%rip)
	imull $3, ext(%rip), %ecx
	movsd ext(%rip), %xmm9
	leaq ext(%rip), %rdi
	movq ext@gotpcrel(%rip), %rax
	movq %fs:ext@tpoff, %rax
	movb $24, %fs:ext@tpoff+3
	leaq ext@tpoff(%rax), %rax
	addq ext@gottpoff(%rip), %rax
	movl $ext, %eax
	movq $ext, %rax
	pushq $ext
	movl ext(%rbx), %eax
	movl ext, %eax
	movabsq $ext, %r11
	jmp *ext(,%rax,8)
	call *ext(%rip)
.data
	.quad ext
	.long ext+4
	.quad gfn
.globl shown
.hidden shown
shown:
	.long 1
.weak maybe
