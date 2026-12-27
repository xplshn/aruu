	.text
# the evex forms: the registers 16 to 31, the 512 bit vectors, and the broadcasts with a displacement of the element
vmovaps 64(%rsp), %xmm18
vmovaps %zmm17, 128(%rdi)
vpaddd %xmm16, %xmm15, %xmm15
vpermd %ymm10, %ymm16, %ymm16
vpsrld $31, %zmm8, %zmm8
vpsrld %xmm17, %zmm9, %zmm10
vpbroadcastd (%rdx), %zmm0
vpbroadcastd 12(%rdx), %zmm1
vpbroadcastd 130(%rdi), %zmm2
vpbroadcastq 40(%rsi), %zmm3
vbroadcastss 8(%rax), %ymm18
vbroadcastsd 16(%rax), %zmm19
vshufps $30, %xmm17, %xmm17, %xmm14
vshufpd $3, %zmm20, %zmm21, %zmm22
vunpcklps %xmm1, %xmm10, %xmm17
vunpckhpd %zmm23, %zmm24, %zmm25
vpbroadcastd %r8d, %zmm8
vpunpckldq %zmm9, %zmm8, %zmm24
vpunpckhdq %zmm9, %zmm8, %zmm8
vpunpcklqdq %zmm9, %zmm24, %zmm23
vpunpckhqdq %ymm2, %ymm30, %ymm31
vmovups 32(%rax,%r13), %ymm17
vmovups %zmm16, 64(%rcx,%r13)
