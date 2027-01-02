/* the entry of a static program without libc on riscv64 linux: main's result is the exit status,
 * sys6 makes a system call of up to six arguments, and thread_start makes a thread with clone
 * that calls fn(arg) and exits, the child getting its own stack */

	.text
	.globl _start
_start:
	call main
	li a7, 93
	ecall

	.globl sys6
sys6:
	mv a7, a0
	mv a0, a1
	mv a1, a2
	mv a2, a3
	mv a3, a4
	mv a4, a5
	mv a5, a6
	ecall
	ret

	.globl thread_start
thread_start:
	mv t0, a2
	mv t1, a3
	li a2, 0
	li a3, 0
	li a4, 0
	li a7, 220
	ecall
	bnez a0, 1f
	mv a0, t1
	jalr t0
	li a0, 0
	li a7, 93
	ecall
1:
	ret

/* the instructions of a function that returns 42, which flush.c copies and runs */
	.section .rodata
	.option push
	.option norvc
	.globl answer
answer:
	li a0, 42
	ret
	.option pop
