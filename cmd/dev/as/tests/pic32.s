# the suffixes of i386, as position independent code and thread local variables have them
	.text
	.globl start
start:
	call 1f
1:	popl %ebx
	addl $_GLOBAL_OFFSET_TABLE_+(.-1b), %ebx
	addl $_GLOBAL_OFFSET_TABLE_, %ecx
	movl held@GOT(%ebx), %eax
	movl held@GOT, %eax
	movl held@GOT, %ecx
	call *held@GOT(%ebx)
	leal near@GOTOFF(%ebx), %eax
	movl near@GOTOFF+4(%ebx), %edx
	call far@PLT
	movl %gs:0, %eax
	addl tv@indntpoff, %eax
	movl %gs:tv@ntpoff, %edx
	leal tv@NTPOFF(%eax), %ecx
	movl tv@gotntpoff(%ebx), %ecx
	leal tv@dtpoff(%eax), %eax
	leal tv@tlsgd(,%ebx,1), %eax
	leal tv@tlsldm(%ebx), %eax
	movl $tv@tpoff, %esi
	ret
	.data
near:
	.long 1, 2
