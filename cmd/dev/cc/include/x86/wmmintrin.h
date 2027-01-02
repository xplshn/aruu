/* wmmintrin.h: aes and the carryless product */
#ifndef _WMMINTRIN_H
#define _WMMINTRIN_H

#include <emmintrin.h>

__BINARY(_mm_aesenc_si128, __m128i, "aesenc")
__BINARY(_mm_aesenclast_si128, __m128i, "aesenclast")
__BINARY(_mm_aesdec_si128, __m128i, "aesdec")
__BINARY(_mm_aesdeclast_si128, __m128i, "aesdeclast")
__UNARY(_mm_aesimc_si128, __m128i, __m128i, "aesimc")
#define _mm_aeskeygenassist_si128(a, r) __IMM2("aeskeygenassist", __m128i, a, a, r)
#define _mm_clmulepi64_si128(a, b, m)   __IMM2("pclmulqdq", __m128i, a, b, m)

#endif
