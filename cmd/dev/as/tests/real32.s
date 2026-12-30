# an elf32 object of 16 and 32 bit code, as the real mode blob of a kernel is
	.code16
	.text
	.globl start
start:
	movw $data, %ax
	movl $data, %eax
	movw data, %bx
	movl data+4, %ecx
	movl %cs:local, %edx
	movw $local, %si
	movb local+1, %al
	call start
	calll start
	call elsewhere
	calll elsewhere
	jmp elsewhere
	ljmpw $0x1000, $start
	ljmpl $0x10, $elsewhere
	lidtl local
	movl $elsewhere - start, %eax
	pushw $local
	pushl $elsewhere
	.code32
	movl $data, %eax
	movl data, %ebx
	call elsewhere
	jmp start
	jz elsewhere
local:
	.long start, elsewhere + 8, local - .
	.word local, elsewhere
	.byte 1
	# code is padded with no operations of 16 bits
	.code16
	.text
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	ret
	.p2align 4
	ret
	ret
	.p2align 4
	ret
	.p2align 4
	ret
	.p2align 8
	ret
	.data
data:
	.long local, start - .
