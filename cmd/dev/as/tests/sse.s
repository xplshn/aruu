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
