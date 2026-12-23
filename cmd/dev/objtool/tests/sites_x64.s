# one of everything that is listed or changed. sites_x64.want was written by the
# objtool of a kernel tree
.globl __SCK__tick
.pushsection .discard.addressable, "aw"
.quad __SCK__tick
.popsection

.text
.globl f
.type f, @function
f:
	call __x86_indirect_thunk_rax
	call __SCT__tick
	je __x86_indirect_thunk_r11
1:	jmp 3f
2:	.byte 0xe9
	.long 3f - . - 4
3:	test %eax, %eax
	je __SCT__tick
	jne __x86_return_thunk
	jmp __SCT__tick
	jmp __x86_return_thunk
.size f, . - f

.section .noinstr.text, "ax"
.globl g
.type g, @function
g:
	call __sanitizer_cov_trace_pc
	call __SCT__tick
	jmp __x86_return_thunk
.size g, . - g

.section __jump_table, "aw"
.balign 8
# turned off, so the jump does nothing until the kernel says so
.long 1b - ., 3b - .
.quad key + 2 - .
.long 2b - ., 3b - .
.quad key - .
