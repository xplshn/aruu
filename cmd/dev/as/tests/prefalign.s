# clang asks for the alignment of a function this way. the want is what llvm-mc makes of it, which the host as may not read
	.text
	.fill 10, 1, 0xc3
	.prefalign 4, .Lend, nop
preferred:
	.zero 32
.Lend:
