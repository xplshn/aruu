/* tmmintrin.h: ssse3 */
#ifndef _TMMINTRIN_H
#define _TMMINTRIN_H

#include <pmmintrin.h>

__UNARY(_mm_abs_epi8, __m128i, __m128i, "pabsb")
__UNARY(_mm_abs_epi16, __m128i, __m128i, "pabsw")
__UNARY(_mm_abs_epi32, __m128i, __m128i, "pabsd")
__BINARY(_mm_hadd_epi16, __m128i, "phaddw")
__BINARY(_mm_hadd_epi32, __m128i, "phaddd")
__BINARY(_mm_hadds_epi16, __m128i, "phaddsw")
__BINARY(_mm_hsub_epi16, __m128i, "phsubw")
__BINARY(_mm_hsub_epi32, __m128i, "phsubd")
__BINARY(_mm_hsubs_epi16, __m128i, "phsubsw")
__BINARY(_mm_maddubs_epi16, __m128i, "pmaddubsw")
__BINARY(_mm_mulhrs_epi16, __m128i, "pmulhrsw")
__BINARY(_mm_shuffle_epi8, __m128i, "pshufb")
__BINARY(_mm_sign_epi8, __m128i, "psignb")
__BINARY(_mm_sign_epi16, __m128i, "psignw")
__BINARY(_mm_sign_epi32, __m128i, "psignd")
#define _mm_alignr_epi8(a, b, n) __IMM2("palignr", __m128i, a, b, n)

#endif
