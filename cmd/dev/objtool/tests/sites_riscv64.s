# one of everything that is listed or changed. the kernel objtool does not
# know the architecture, so sites_riscv64.want was read over by hand
.globl __SCK__tick
.pushsection .discard.addressable, "aw"
.quad __SCK__tick
.popsection

.option norvc
.text
.globl f
.type f, @function
f:
	call __SCT__tick
1:	j 3f
2:	nop
3:	tail __SCT__tick
.size f, . - f

.section .noinstr.text, "ax"
.globl g
.type g, @function
g:
	call __sanitizer_cov_trace_pc
	call __SCT__tick
	ret
.size g, . - g

.section __jump_table, "aw"
.balign 8
# turned off, so the jump does nothing until the kernel says so
.long 1b - ., 3b - .
.quad key + 2 - .
.long 2b - ., 3b - .
.quad key - .
