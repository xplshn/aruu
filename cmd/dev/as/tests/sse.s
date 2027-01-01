	.text
# the sse compares: each named predicate is the compare with its number first
cmpeqsd %xmm1, %xmm0
cmpltsd %xmm1, %xmm0
cmplesd %xmm1, %xmm0
cmpunordsd %xmm1, %xmm0
cmpneqsd %xmm1, %xmm0
cmpnltsd %xmm1, %xmm0
cmpnlesd %xmm1, %xmm0
cmpordsd %xmm1, %xmm0
cmpeqps 16(%rsp), %xmm9
cmpnleps %xmm15, %xmm8
cmpordpd %xmm2, %xmm3
cmpunordss %xmm4, %xmm5
cmpsd $3, %xmm1, %xmm0
cmpps $7, %xmm8, %xmm9
# the saturating sums, the dot products and the string compares
phaddsw %xmm1, %xmm0
phsubsw 16(%rsp), %xmm9
phminposuw %xmm10, %xmm2
dpps $0x71, %xmm1, %xmm0
dppd $0x31, (%rax), %xmm8
mpsadbw $5, %xmm12, %xmm3
pcmpestrm $0, %xmm1, %xmm0
pcmpestri $12, 8(%rbp), %xmm11
pcmpistrm $0x40, %xmm13, %xmm14
pcmpistri $12, %xmm2, %xmm1
aeskeygenassist $0x1b, %xmm1, %xmm12
