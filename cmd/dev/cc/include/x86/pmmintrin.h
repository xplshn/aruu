/* pmmintrin.h: sse3 */
#ifndef _PMMINTRIN_H
#define _PMMINTRIN_H

#include <emmintrin.h>

__BINARY(_mm_addsub_ps, __m128, "addsubps")
__BINARY(_mm_addsub_pd, __m128d, "addsubpd")
__BINARY(_mm_hadd_ps, __m128, "haddps")
__BINARY(_mm_hadd_pd, __m128d, "haddpd")
__BINARY(_mm_hsub_ps, __m128, "hsubps")
__BINARY(_mm_hsub_pd, __m128d, "hsubpd")

__intrin __m128
_mm_movehdup_ps(__m128 __a)
{
  return (__m128){__a[1], __a[1], __a[3], __a[3]};
}
__intrin __m128
_mm_moveldup_ps(__m128 __a)
{
  return (__m128){__a[0], __a[0], __a[2], __a[2]};
}
__intrin __m128d
_mm_movedup_pd(__m128d __a)
{
  return (__m128d){__a[0], __a[0]};
}
__intrin __m128d
_mm_loaddup_pd(const double *__p)
{
  return _mm_set1_pd(*__p);
}
__intrin __m128i
_mm_lddqu_si128(const __m128i *__p)
{
  return _mm_loadu_si128(__p);
}

#define _MM_DENORMALS_ZERO_MASK        0x0040
#define _MM_DENORMALS_ZERO_ON          0x0040
#define _MM_DENORMALS_ZERO_OFF         0x0000
#define _MM_SET_DENORMALS_ZERO_MODE(m) _mm_setcsr((_mm_getcsr() & ~_MM_DENORMALS_ZERO_MASK) | (m))
#define _MM_GET_DENORMALS_ZERO_MODE()  (_mm_getcsr() & _MM_DENORMALS_ZERO_MASK)

#endif
