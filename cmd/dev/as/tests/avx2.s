	.text
# the avx2 integer compare, subtract and unpacks, and the broadcasts of a single float
vpsubd %ymm2, %ymm1, %ymm0
vpcmpgtd 32(%rdi), %xmm9, %xmm8
vpunpckldq %ymm3, %ymm4, %ymm5
vpunpckhdq %xmm6, %xmm7, %xmm8
vpunpcklqdq (%rsp), %ymm10, %ymm11
vpunpckhqdq %xmm12, %xmm13, %xmm14
vbroadcastss %xmm15, %ymm0
vbroadcastss 4(%rax), %xmm1
vbroadcastsd %xmm2, %ymm3
