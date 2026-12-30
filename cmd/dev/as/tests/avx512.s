# what a kernel does with aes, avx-512 and its masks
	.text
	vaesenc %xmm1, %xmm2, %xmm3
	vaesenc -16(%r8), %ymm9, %ymm10
	vaesenc 64(%rdi), %zmm1, %zmm2
	vaesenc %zmm31, %zmm16, %zmm17
	vaesenclast 112(%rdi), %xmm0, %xmm0
	vaesenclast %zmm4, %zmm5, %zmm6
	vaesdec -16(%r8), %xmm0, %xmm8
	vaesdec (%rax), %zmm3, %zmm4
	vaesdeclast %xmm1, %xmm0, %xmm0
	vaesdeclast %ymm12, %ymm13, %ymm14
	vpshufb %zmm4, %zmm0, %zmm0
	vpshufb 16(%rip), %zmm1, %zmm9
	vpshufd $0x4e, %zmm0, %zmm20
	vpaddb %xmm1, %xmm2, %xmm3
	vpaddb %zmm1, %zmm2, %zmm3
	vpaddq 64(%rsp), %zmm9, %zmm9
	vpandq %zmm2, %zmm3, %zmm4
	vpsllq $1, %zmm10, %zmm11
	vpsllq %xmm2, %zmm3, %zmm4
	vpsrlq $52, %zmm6, %zmm4
	vpsrlq %xmm2, %zmm3, %zmm4
	vpslldq $1, %zmm6, %zmm8
	vpsrldq $7, %zmm6, %zmm2
	vpsllvq %zmm4, %zmm6, %zmm6
	vpsrlvq %zmm4, %zmm6, %zmm0
	vpsraw $7, %xmm1, %xmm2
	vpsraw %xmm3, %ymm1, %ymm2
	vpsrad $31, %xmm0, %xmm0
	vpsrad %xmm9, %xmm1, %xmm2
	vpcmpgtb %xmm1, %xmm2, %xmm3
	vpcmpgtb %zmm1, %zmm2, %k1
	vpmovm2b %k1, %zmm5
	vptest (%rcx), %xmm4
	vptest %ymm1, %ymm12
	vmovntdq %xmm1, (%rdi)
	vmovntdq %ymm9, 32(%rdi)
	vmovntdq %zmm1, 64(%rdi)
	vmovapd (%rax), %ymm1
	vmovapd %xmm1, 16(%rax)
	vmovdqu8 (%rcx), %zmm1 {%k1}{z}
	vmovdqu8 %zmm2, 64(%rdx) {%k2}
	vmovdqu8 %xmm2, %xmm3 {%k7}
	vpmovzxbq 8(%rip), %zmm4
	vpbroadcastb %eax, %zmm9
	vpbroadcastb %xmm2, %zmm9
	vpbroadcastb 3(%rsi), %zmm7
	vpsraw $7, %zmm1, %zmm20
	vpsraw %xmm3, %zmm1, %zmm2
	vmovapd 64(%rax), %zmm1
	vmovapd %zmm1, 128(%rax)
	vpbroadcastq %rcx, %zmm9
	vbroadcasti64x2 16(%rsi), %zmm7
	vextracti32x4 $1, %zmm10, %xmm4
	vinserti64x4 $1, %ymm3, %zmm4, %zmm3
	vpextrb $0, %xmm0, (%rdi)
	vpextrb $15, %xmm9, %r10d
	kmovd %eax, %k1
	kmovd %k2, %r9d
	kmovd (%rax), %k3
	kmovd %k3, 4(%rax)
	kmovq %rax, %k1
	kmovq %r10, %k7
	kmovq %k1, %rdx
	kmovq %k1, %k2
	kmovq 8(%rsp), %k1
	kmovq %k4, 16(%rsp)
