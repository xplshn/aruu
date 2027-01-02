/* the entry of a static program without libc on aarch64 linux: main's result is the exit status,
 * sys6 makes a system call of up to six arguments, and thread_start makes a thread with clone
 * that calls fn(arg) and exits, the child getting its own stack */

	.text
	.globl _start
_start:
	bl main
	mov x8, #93
	svc #0

	.globl sys6
sys6:
	mov x8, x0
	mov x0, x1
	mov x1, x2
	mov x2, x3
	mov x3, x4
	mov x4, x5
	mov x5, x6
	svc #0
	ret

	.globl thread_start
thread_start:
	mov x9, x2
	mov x10, x3
	mov x2, xzr
	mov x3, xzr
	mov x4, xzr
	mov x8, #220
	svc #0
	cbnz x0, 1f
	mov x0, x10
	blr x9
	mov x0, xzr
	mov x8, #93
	svc #0
1:
	ret

/* the instructions of a function that returns 42, which flush.c copies and runs */
	.section .rodata
	.globl answer
answer:
	mov w0, #42
	ret
