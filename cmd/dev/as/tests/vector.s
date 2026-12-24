pushw (%rax)
pushw $0xff
pushw $0x1234
pushw %bx
push (%rax)
movq %rax, %ds
lsl %rax, %rax
lar %rcx, %rdx
rdpkru
wrpkru
movntdqa 16(%rax), %xmm1
pblendvb %xmm1, %xmm2
pblendvb %xmm0, 8(%rsi), %xmm9
vmovups 32(%rsp), %ymm4
vmovups %xmm4, (%r12)
vmovaps %ymm1, %ymm9
vmovntdqa 64(%rdi), %ymm2
vperm2f128 $0x23, %ymm1, %ymm2, %ymm3
vinsertf128 $1, %xmm7, %ymm8, %ymm9
vextractf128 $1, %ymm9, 16(%rax)
vpblendd $15, %ymm1, %ymm2, %ymm3
vbroadcasti128 (%rbx), %ymm5
vpblendvb %xmm3, -16(%rax,%rcx), %xmm1, %xmm2
vpextrd $2, %xmm1, %eax
vpextrq $1, %xmm9, 8(%rsp)
vpinsrd $3, %eax, %xmm1, %xmm2
vpinsrq $1, (%rax), %xmm10, %xmm11
vpclmulqdq $0x11, %xmm1, %xmm2, %xmm3
vpclmulqdq $0x00, 32(%rax), %ymm2, %ymm3
vpclmulqdq $0x11, 64(%rax), %zmm2, %zmm3
vpclmulqdq $0x11, %zmm31, %zmm17, %zmm9
vpclmulqdq $0x01, %xmm18, %xmm2, %xmm3
vmovdqa64 -64(%rbp), %zmm1
vmovdqa32 %zmm1, 4096(%rax)
vmovdqu8 128(%rax), %zmm2
vmovdqu8 %ymm2, 33(%rax)
vmovdqu32 (%r13), %xmm20
vmovdqu64 %zmm25, 8192(%rax)
vmovdqu64 8128(%rax), %zmm25
vpxorq 64(%rsi), %zmm0, %zmm0
vpxord %xmm1, %xmm2, %xmm3
vpternlogq $0x96, 128(%rax), %zmm1, %zmm2
vpternlogq $0x96, %xmm2, %xmm1, %xmm0
vpternlogd $0x96, %zmm22, %zmm1, %zmm30
vbroadcasti32x4 48(%rax), %zmm7
vbroadcasti32x4 2032(%rax), %ymm7
vextracti64x4 $1, %zmm0, %ymm1
.macro print a, b
movb $\a, %al
movb $\b, %al
.endm
print ' ', ','
print 'r', ':'
thunk:
int3
int3
.globl thunk_array
.set thunk_array, thunk
.size thunk_array, .-thunk_array
# fused multiply and add, and the spellings of the x87 integer forms
vfmadd132sd %xmm2, %xmm1, %xmm0
vfmadd132ss %xmm2, %xmm1, %xmm0
vfmadd213ps %ymm9, %ymm8, %ymm15
vfmadd231pd 16(%rax), %xmm12, %xmm3
vfmsub213sd %xmm4, %xmm5, %xmm6
vfnmadd231ss (%r9,%rcx,4), %xmm7, %xmm8
vfnmsub132pd %ymm1, %ymm2, %ymm3
fildll 8(%rsp)
fistpll -8(%rsp)
