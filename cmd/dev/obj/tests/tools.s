# a symbol of every kind nm gives a letter, and sections for objcopy to
# change
.file "tools.c"
.text
.globl f
.type f, @function
f:
	call g
	ret
.size f, . - f
.type local_f, @function
local_f:
	ret
.size local_f, . - local_f
.weak w
.type w, @function
w:
	ret
.data
.globl d
.type d, @object
d:
	.quad f
	.quad local_d
.size d, . - d
local_d:
	.long 1
.weak wd
.type wd, @object
wd:
	.long 2
.size wd, 4
.section .rodata, "a"
r:
	.asciz "r"
.globl absolute
.set absolute, 42
.bss
b:
	.zero 8
.comm common, 16, 8
.section .note.extra, "", @progbits
	.asciz "extra"
.section .debug_info, "", @progbits
	.long 0
