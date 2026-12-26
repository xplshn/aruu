	.text
# the avx2 integer broadcasts, from a register and from memory, to a 128 and a 256 bit register
vpbroadcastb %xmm1, %xmm0
vpbroadcastw %xmm1, %ymm2
vpbroadcastd %xmm3, %ymm4
vpbroadcastq %xmm5, %ymm6
vpbroadcastd 12(%rsp), %ymm7
vpbroadcastq -8(%rbp,%rcx,4), %ymm8
