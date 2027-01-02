/* xmmintrin.h: sse */
#ifndef _XMMINTRIN_H
#define _XMMINTRIN_H

/* it includes the libc, which a freestanding program has none of */
#if __STDC_HOSTED__
#include <mm_malloc.h>
#endif
#include <xops.h>

typedef float    __m128 __attribute__((__vector_size__(16), __may_alias__));
typedef float    __v4sf __attribute__((__vector_size__(16)));
typedef int      __v4si __attribute__((__vector_size__(16)));
typedef unsigned __v4su __attribute__((__vector_size__(16)));

#define _MM_SHUFFLE(z, y, x, w) (((z) << 6) | ((y) << 4) | ((x) << 2) | (w))

#define _MM_HINT_T0           3
#define _MM_HINT_T1           2
#define _MM_HINT_T2           1
#define _MM_HINT_NTA          0
#define _mm_prefetch(p, hint) __builtin_prefetch((p), 0, (hint))

__intrin void
_mm_sfence(void)
{
  __asm__ __volatile__("sfence" ::: "memory");
}
__intrin void
_mm_pause(void)
{
  __asm__ __volatile__("pause" ::: "memory");
}
__intrin unsigned
_mm_getcsr(void)
{
  unsigned __v;
  __asm__ __volatile__("stmxcsr %0" : "=m"(__v));
  return __v;
}
__intrin void
_mm_setcsr(unsigned __v)
{
  __asm__ __volatile__("ldmxcsr %0" ::"m"(__v));
}
#define _MM_ROUND_MASK             0x6000
#define _MM_ROUND_NEAREST          0x0000
#define _MM_ROUND_DOWN             0x2000
#define _MM_ROUND_UP               0x4000
#define _MM_ROUND_TOWARD_ZERO      0x6000
#define _MM_FLUSH_ZERO_MASK        0x8000
#define _MM_FLUSH_ZERO_ON          0x8000
#define _MM_FLUSH_ZERO_OFF         0x0000
#define _MM_SET_ROUNDING_MODE(m)   _mm_setcsr((_mm_getcsr() & ~_MM_ROUND_MASK) | (m))
#define _MM_GET_ROUNDING_MODE()    (_mm_getcsr() & _MM_ROUND_MASK)
#define _MM_SET_FLUSH_ZERO_MODE(m) _mm_setcsr((_mm_getcsr() & ~_MM_FLUSH_ZERO_MASK) | (m))

/* set, load, store */
__intrin __m128
_mm_undefined_ps(void)
{
  __m128 __r = {0};
  return __r;
}
__intrin __m128
_mm_setzero_ps(void)
{
  __m128 __r = {0};
  return __r;
}
__intrin __m128
_mm_set_ps(float __d, float __c, float __b, float __a)
{
  return (__m128){__a, __b, __c, __d};
}
__intrin __m128
_mm_setr_ps(float __a, float __b, float __c, float __d)
{
  return (__m128){__a, __b, __c, __d};
}
__intrin __m128
_mm_set1_ps(float __a)
{
  return (__m128){__a, __a, __a, __a};
}
#define _mm_set_ps1(a) _mm_set1_ps(a)
__intrin __m128
_mm_set_ss(float __a)
{
  return (__m128){__a, 0, 0, 0};
}
__intrin __m128
_mm_load_ss(const float *__p)
{
  return (__m128){*__p, 0, 0, 0};
}
__intrin __m128
_mm_load1_ps(const float *__p)
{
  return _mm_set1_ps(*__p);
}
#define _mm_load_ps1(p) _mm_load1_ps(p)
__intrin __m128
_mm_load_ps(const float *__p)
{
  return *(const __m128 *)__p;
}
__intrin __m128
_mm_loadu_ps(const float *__p)
{
  __m128 __r;
  __builtin_memcpy(&__r, __p, sizeof(__r));
  return __r;
}
__intrin __m128
_mm_loadr_ps(const float *__p)
{
  return (__m128){__p[3], __p[2], __p[1], __p[0]};
}
__intrin void
_mm_store_ss(float *__p, __m128 __a)
{
  *__p = __a[0];
}
__intrin void
_mm_store_ps(float *__p, __m128 __a)
{
  *(__m128 *)__p = __a;
}
__intrin void
_mm_storeu_ps(float *__p, __m128 __a)
{
  __builtin_memcpy(__p, &__a, sizeof(__a));
}
__intrin void
_mm_store1_ps(float *__p, __m128 __a)
{
  _mm_store_ps(__p, _mm_set1_ps(__a[0]));
}
#define _mm_store_ps1(p, a) _mm_store1_ps(p, a)
__intrin void
_mm_storer_ps(float *__p, __m128 __a)
{
  _mm_store_ps(__p, (__m128){__a[3], __a[2], __a[1], __a[0]});
}
__intrin void
_mm_stream_ps(float *__p, __m128 __a)
{
  _mm_store_ps(__p, __a);
}
__intrin float
_mm_cvtss_f32(__m128 __a)
{
  return __a[0];
}
__intrin __m128
_mm_move_ss(__m128 __a, __m128 __b)
{
  __a[0] = __b[0];
  return __a;
}
__intrin __m128
_mm_movehl_ps(__m128 __a, __m128 __b)
{
  return (__m128){__b[2], __b[3], __a[2], __a[3]};
}
__intrin __m128
_mm_movelh_ps(__m128 __a, __m128 __b)
{
  return (__m128){__a[0], __a[1], __b[0], __b[1]};
}
__intrin __m128
_mm_unpackhi_ps(__m128 __a, __m128 __b)
{
  return (__m128){__a[2], __b[2], __a[3], __b[3]};
}
__intrin __m128
_mm_unpacklo_ps(__m128 __a, __m128 __b)
{
  return (__m128){__a[0], __b[0], __a[1], __b[1]};
}
__intrin __m128
_mm_shuffle_ps(__m128 __a, __m128 __b, unsigned __m)
{
  return (__m128){__a[__m & 3], __a[(__m >> 2) & 3], __b[(__m >> 4) & 3], __b[(__m >> 6) & 3]};
}
#define _MM_TRANSPOSE4_PS(r0, r1, r2, r3)                                                          \
  do {                                                                                             \
    __m128 __t0 = _mm_unpacklo_ps((r0), (r1)), __t1 = _mm_unpacklo_ps((r2), (r3));                 \
    __m128 __t2 = _mm_unpackhi_ps((r0), (r1)), __t3 = _mm_unpackhi_ps((r2), (r3));                 \
    (r0) = _mm_movelh_ps(__t0, __t1);                                                              \
    (r1) = _mm_movehl_ps(__t1, __t0);                                                              \
    (r2) = _mm_movelh_ps(__t2, __t3);                                                              \
    (r3) = _mm_movehl_ps(__t3, __t2);                                                              \
  } while (0)

/* arithmetic and logic */
__BINARY(_mm_add_ss, __m128, "addss")
__BINARY(_mm_add_ps, __m128, "addps")
__BINARY(_mm_sub_ss, __m128, "subss")
__BINARY(_mm_sub_ps, __m128, "subps")
__BINARY(_mm_mul_ss, __m128, "mulss")
__BINARY(_mm_mul_ps, __m128, "mulps")
__BINARY(_mm_div_ss, __m128, "divss")
__BINARY(_mm_div_ps, __m128, "divps")
__BINARY(_mm_min_ss, __m128, "minss")
__BINARY(_mm_min_ps, __m128, "minps")
__BINARY(_mm_max_ss, __m128, "maxss")
__BINARY(_mm_max_ps, __m128, "maxps")
__BINARY(_mm_and_ps, __m128, "andps")
__BINARY(_mm_andnot_ps, __m128, "andnps")
__BINARY(_mm_or_ps, __m128, "orps")
__BINARY(_mm_xor_ps, __m128, "xorps")
__UNARY(_mm_sqrt_ss, __m128, __m128, "sqrtss")
__UNARY(_mm_sqrt_ps, __m128, __m128, "sqrtps")
__UNARY(_mm_rcp_ps, __m128, __m128, "rcpps")
__UNARY(_mm_rsqrt_ps, __m128, __m128, "rsqrtps")
__UNARY(_mm_rcp_ss, __m128, __m128, "rcpss")
__UNARY(_mm_rsqrt_ss, __m128, __m128, "rsqrtss")

/* comparisons */
__BINARY(_mm_cmpeq_ss, __m128, "cmpeqss")
__BINARY(_mm_cmpeq_ps, __m128, "cmpeqps")
__BINARY(_mm_cmplt_ss, __m128, "cmpltss")
__BINARY(_mm_cmplt_ps, __m128, "cmpltps")
__BINARY(_mm_cmple_ss, __m128, "cmpless")
__BINARY(_mm_cmple_ps, __m128, "cmpleps")
__BINARY(_mm_cmpneq_ss, __m128, "cmpneqss")
__BINARY(_mm_cmpneq_ps, __m128, "cmpneqps")
__BINARY(_mm_cmpnlt_ss, __m128, "cmpnltss")
__BINARY(_mm_cmpnlt_ps, __m128, "cmpnltps")
__BINARY(_mm_cmpnle_ss, __m128, "cmpnless")
__BINARY(_mm_cmpnle_ps, __m128, "cmpnleps")
__BINARY(_mm_cmpord_ss, __m128, "cmpordss")
__BINARY(_mm_cmpord_ps, __m128, "cmpordps")
__BINARY(_mm_cmpunord_ss, __m128, "cmpunordss")
__BINARY(_mm_cmpunord_ps, __m128, "cmpunordps")
__intrin __m128
_mm_cmpgt_ps(__m128 __a, __m128 __b)
{
  return _mm_cmplt_ps(__b, __a);
}
__intrin __m128
_mm_cmpge_ps(__m128 __a, __m128 __b)
{
  return _mm_cmple_ps(__b, __a);
}
__intrin __m128
_mm_cmpngt_ps(__m128 __a, __m128 __b)
{
  return _mm_cmpnlt_ps(__b, __a);
}
__intrin __m128
_mm_cmpnge_ps(__m128 __a, __m128 __b)
{
  return _mm_cmpnle_ps(__b, __a);
}
__SWAPPED_SS(_mm_cmpgt_ss, __m128, "cmpltss")
__SWAPPED_SS(_mm_cmpge_ss, __m128, "cmpless")
__SWAPPED_SS(_mm_cmpngt_ss, __m128, "cmpnltss")
__SWAPPED_SS(_mm_cmpnge_ss, __m128, "cmpnless")

#define __COMI(name, op)                                                                           \
  __intrin int name(__m128 __a, __m128 __b)                                                        \
  {                                                                                                \
    return __a[0] op __b[0];                                                                       \
  }
__COMI(_mm_comieq_ss, ==)
__COMI(_mm_comilt_ss, <)
__COMI(_mm_comile_ss, <=)
__COMI(_mm_comigt_ss, >)
__COMI(_mm_comige_ss, >=)
__COMI(_mm_comineq_ss, !=)
__COMI(_mm_ucomieq_ss, ==)
__COMI(_mm_ucomilt_ss, <)
__COMI(_mm_ucomile_ss, <=)
__COMI(_mm_ucomigt_ss, >)
__COMI(_mm_ucomige_ss, >=)
__COMI(_mm_ucomineq_ss, !=)
#undef __COMI

__intrin int
_mm_movemask_ps(__m128 __a)
{
  int __r;
  __asm__("movups %1, %%xmm0\n\tmovmskps %%xmm0, %0" : "=r"(__r) : "m"(__a) : "xmm0");
  return __r;
}

/* conversions. the instruction decides what too large a number becomes */
__intrin int
_mm_cvtss_si32(__m128 __a)
{
  int __r;
  __asm__("cvtss2si %1, %0" : "=r"(__r) : "m"(__a));
  return __r;
}
__intrin int
_mm_cvttss_si32(__m128 __a)
{
  int __r;
  __asm__("cvttss2si %1, %0" : "=r"(__r) : "m"(__a));
  return __r;
}
#define _mm_cvt_ss2si(a)  _mm_cvtss_si32(a)
#define _mm_cvtt_ss2si(a) _mm_cvttss_si32(a)
__intrin __m128
_mm_cvtsi32_ss(__m128 __a, int __b)
{
  __a[0] = (float)__b;
  return __a;
}
#define _mm_cvt_si2ss(a, b) _mm_cvtsi32_ss(a, b)
#ifdef __x86_64__
__intrin long long
_mm_cvtss_si64(__m128 __a)
{
  long long __r;
  __asm__("cvtss2si %1, %0" : "=r"(__r) : "m"(__a));
  return __r;
}
__intrin long long
_mm_cvttss_si64(__m128 __a)
{
  long long __r;
  __asm__("cvttss2si %1, %0" : "=r"(__r) : "m"(__a));
  return __r;
}
__intrin __m128
_mm_cvtsi64_ss(__m128 __a, long long __b)
{
  __a[0] = (float)__b;
  return __a;
}
#endif

/* sse2 comes with it, as the other compilers have it */
#include <emmintrin.h>

#endif
