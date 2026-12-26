	.text
# the vex forms the simd paths of the libraries take: shuffles, unpacks, blends, inserts, and the xor and and-not
vshufps $0x1b, %ymm2, %ymm1, %ymm0
vshufpd $5, %xmm9, %xmm8, %xmm7
vmovddup %xmm3, %xmm4
vblendps $6, %ymm5, %ymm6, %ymm7
vinsertps $0x30, (%rdi), %xmm8, %xmm9
vpinsrb $3, %eax, %xmm10, %xmm11
vpermd %ymm12, %ymm13, %ymm14
vpandn %ymm15, %ymm0, %ymm1
vxorps %xmm2, %xmm3, %xmm4
vmovlhps %xmm5, %xmm6, %xmm7
vpshufhw $9, %xmm1, %xmm2
vpshuflw $9, (%rsi), %ymm3
vunpcklps %ymm4, %ymm5, %ymm6
vunpckhpd %xmm7, %xmm8, %xmm9
vpsubd %ymm2, %ymm1, %ymm0
# the avx-512 forms with the 128-bit lanes and the permutes of two sources
vpermi2ps %zmm2, %zmm1, %zmm0
vpermt2ps (%rax), %zmm11, %zmm10
vpandd %zmm4, %zmm3, %zmm5
vpandnd %ymm8, %ymm7, %ymm6
vinserti32x4 $2, (%rdx), %zmm9, %zmm8
vshufi64x2 $0x44, %zmm13, %zmm12, %zmm11
