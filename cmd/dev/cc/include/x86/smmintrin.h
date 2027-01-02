/* smmintrin.h: sse4.1 and sse4.2 */
#ifndef _SMMINTRIN_H
#define _SMMINTRIN_H

#include <popcntintrin.h>
#include <tmmintrin.h>

#define _MM_FROUND_TO_NEAREST_INT 0x00
#define _MM_FROUND_TO_NEG_INF     0x01
#define _MM_FROUND_TO_POS_INF     0x02
#define _MM_FROUND_TO_ZERO        0x03
#define _MM_FROUND_CUR_DIRECTION  0x04
#define _MM_FROUND_RAISE_EXC      0x00
#define _MM_FROUND_NO_EXC         0x08
#define _MM_FROUND_NINT           (_MM_FROUND_RAISE_EXC | _MM_FROUND_TO_NEAREST_INT)
#define _MM_FROUND_FLOOR          (_MM_FROUND_RAISE_EXC | _MM_FROUND_TO_NEG_INF)
#define _MM_FROUND_CEIL           (_MM_FROUND_RAISE_EXC | _MM_FROUND_TO_POS_INF)
#define _MM_FROUND_TRUNC          (_MM_FROUND_RAISE_EXC | _MM_FROUND_TO_ZERO)
#define _MM_FROUND_RINT           (_MM_FROUND_RAISE_EXC | _MM_FROUND_CUR_DIRECTION)
#define _MM_FROUND_NEARBYINT      (_MM_FROUND_NO_EXC | _MM_FROUND_CUR_DIRECTION)

#define _mm_round_ps(a, r)    __IMM2("roundps", __m128, a, a, r)
#define _mm_round_pd(a, r)    __IMM2("roundpd", __m128d, a, a, r)
#define _mm_round_ss(a, b, r) __IMM2("roundss", __m128, a, b, r)
#define _mm_round_sd(a, b, r) __IMM2("roundsd", __m128d, a, b, r)
#define _mm_ceil_ps(a)        _mm_round_ps(a, _MM_FROUND_CEIL)
#define _mm_ceil_pd(a)        _mm_round_pd(a, _MM_FROUND_CEIL)
#define _mm_ceil_ss(a, b)     _mm_round_ss(a, b, _MM_FROUND_CEIL)
#define _mm_ceil_sd(a, b)     _mm_round_sd(a, b, _MM_FROUND_CEIL)
#define _mm_floor_ps(a)       _mm_round_ps(a, _MM_FROUND_FLOOR)
#define _mm_floor_pd(a)       _mm_round_pd(a, _MM_FROUND_FLOOR)
#define _mm_floor_ss(a, b)    _mm_round_ss(a, b, _MM_FROUND_FLOOR)
#define _mm_floor_sd(a, b)    _mm_round_sd(a, b, _MM_FROUND_FLOOR)

#define _mm_dp_ps(a, b, m)        __IMM2("dpps", __m128, a, b, m)
#define _mm_dp_pd(a, b, m)        __IMM2("dppd", __m128d, a, b, m)
#define _mm_mpsadbw_epu8(a, b, m) __IMM2("mpsadbw", __m128i, a, b, m)

/* blends: a bit of the mask, or the sign of the mask's element, takes b */
__intrin __m128i
__select(__m128i __a, __m128i __b, __m128i __m)
{
  return (__m128i)(((__v2du)__b & (__v2du)__m) | ((__v2du)__a & ~(__v2du)__m));
}
__intrin __m128i
_mm_blendv_epi8(__m128i __a, __m128i __b, __m128i __m)
{
  __v16qs __zero = {0};
  return __select(__a, __b, (__m128i)((__v16qs)__m < __zero));
}
__intrin __m128
_mm_blendv_ps(__m128 __a, __m128 __b, __m128 __m)
{
  __v4si __zero = {0};
  return (__m128)__select((__m128i)__a, (__m128i)__b, (__m128i)((__v4si)__m < __zero));
}
__intrin __m128d
_mm_blendv_pd(__m128d __a, __m128d __b, __m128d __m)
{
  __v2di __zero = {0};
  return (__m128d)__select((__m128i)__a, (__m128i)__b, (__m128i)((__v2di)__m < __zero));
}
__intrin __m128i
_mm_blend_epi16(__m128i __a, __m128i __b, int __m)
{
  __v8hi __r = (__v8hi)__a;
  int    __i;
  for (__i = 0; __i < 8; __i++)
    if (__m >> __i & 1)
      __r[__i] = ((__v8hi)__b)[__i];
  return (__m128i)__r;
}
__intrin __m128
_mm_blend_ps(__m128 __a, __m128 __b, int __m)
{
  return (__m128){__m & 1 ? __b[0] : __a[0],
                  __m & 2 ? __b[1] : __a[1],
                  __m & 4 ? __b[2] : __a[2],
                  __m & 8 ? __b[3] : __a[3]};
}
__intrin __m128d
_mm_blend_pd(__m128d __a, __m128d __b, int __m)
{
  return (__m128d){__m & 1 ? __b[0] : __a[0], __m & 2 ? __b[1] : __a[1]};
}

__BINARY(_mm_max_epi8, __m128i, "pmaxsb")
__BINARY(_mm_max_epu16, __m128i, "pmaxuw")
__BINARY(_mm_max_epi32, __m128i, "pmaxsd")
__BINARY(_mm_max_epu32, __m128i, "pmaxud")
__BINARY(_mm_min_epi8, __m128i, "pminsb")
__BINARY(_mm_min_epu16, __m128i, "pminuw")
__BINARY(_mm_min_epi32, __m128i, "pminsd")
__BINARY(_mm_min_epu32, __m128i, "pminud")
__BINARY(_mm_mul_epi32, __m128i, "pmuldq")
__BINARY(_mm_packus_epi32, __m128i, "packusdw")
__UNARY(_mm_minpos_epu16, __m128i, __m128i, "phminposuw")
__intrin __m128i
_mm_mullo_epi32(__m128i __a, __m128i __b)
{
  return (__m128i)((__v4su)__a * (__v4su)__b);
}
__intrin __m128i
_mm_cmpeq_epi64(__m128i __a, __m128i __b)
{
  return (__m128i)((__v2di)__a == (__v2di)__b);
}

/* widening of the low elements */
#define __W2(name, vec)                                                                            \
  __intrin __m128i name(__m128i __a)                                                               \
  {                                                                                                \
    vec __x = (vec)__a;                                                                            \
    return (__m128i){__x[0], __x[1]};                                                              \
  }
#define __W4(name, vec)                                                                            \
  __intrin __m128i name(__m128i __a)                                                               \
  {                                                                                                \
    vec __x = (vec)__a;                                                                            \
    return (__m128i)(__v4si){__x[0], __x[1], __x[2], __x[3]};                                      \
  }
#define __W8(name, vec)                                                                            \
  __intrin __m128i name(__m128i __a)                                                               \
  {                                                                                                \
    vec __x = (vec)__a;                                                                            \
    return (__m128i)(__v8hi){__x[0], __x[1], __x[2], __x[3], __x[4], __x[5], __x[6], __x[7]};      \
  }
__W8(_mm_cvtepi8_epi16, __v16qs)
__W4(_mm_cvtepi8_epi32, __v16qs)
__W2(_mm_cvtepi8_epi64, __v16qs)
__W4(_mm_cvtepi16_epi32, __v8hi)
__W2(_mm_cvtepi16_epi64, __v8hi)
__W2(_mm_cvtepi32_epi64, __v4si)
__W8(_mm_cvtepu8_epi16, __v16qu)
__W4(_mm_cvtepu8_epi32, __v16qu)
__W2(_mm_cvtepu8_epi64, __v16qu)
__W4(_mm_cvtepu16_epi32, __v8hu)
__W2(_mm_cvtepu16_epi64, __v8hu)
__W2(_mm_cvtepu32_epi64, __v4su)
#undef __W2
#undef __W4
#undef __W8

__intrin int
_mm_extract_epi8(__m128i __a, int __n)
{
  return ((__v16qu)__a)[__n & 15];
}
__intrin int
_mm_extract_epi32(__m128i __a, int __n)
{
  return ((__v4si)__a)[__n & 3];
}
__intrin int
_mm_extract_ps(__m128 __a, int __n)
{
  return ((__v4si)__a)[__n & 3];
}
__intrin __m128i
_mm_insert_epi8(__m128i __a, int __v, int __n)
{
  __v16qi __r   = (__v16qi)__a;
  __r[__n & 15] = (char)__v;
  return (__m128i)__r;
}
__intrin __m128i
_mm_insert_epi32(__m128i __a, int __v, int __n)
{
  __v4si __r   = (__v4si)__a;
  __r[__n & 3] = __v;
  return (__m128i)__r;
}
#ifdef __x86_64__
__intrin long long
_mm_extract_epi64(__m128i __a, int __n)
{
  return __a[__n & 1];
}
__intrin __m128i
_mm_insert_epi64(__m128i __a, long long __v, int __n)
{
  __a[__n & 1] = __v;
  return __a;
}
#endif
#define _MM_MK_INSERTPS_NDX(from, to, zero) (((from) << 6) | ((to) << 4) | (zero))
__intrin __m128
_mm_insert_ps(__m128 __a, __m128 __b, int __m)
{
  __v4si __r = (__v4si)__a;
  int    __i;
  __r[(__m >> 4) & 3] = ((__v4si)__b)[(__m >> 6) & 3];
  for (__i = 0; __i < 4; __i++)
    if (__m >> __i & 1)
      __r[__i] = 0;
  return (__m128)__r;
}

__intrin int
_mm_testz_si128(__m128i __a, __m128i __b)
{
  __v2du __r = (__v2du)__a & (__v2du)__b;
  return !(__r[0] | __r[1]);
}
__intrin int
_mm_testc_si128(__m128i __a, __m128i __b)
{
  __v2du __r = ~(__v2du)__a & (__v2du)__b;
  return !(__r[0] | __r[1]);
}
__intrin int
_mm_testnzc_si128(__m128i __a, __m128i __b)
{
  return !_mm_testz_si128(__a, __b) && !_mm_testc_si128(__a, __b);
}
#define _mm_test_all_ones(a)          _mm_testc_si128((a), _mm_cmpeq_epi32((a), (a)))
#define _mm_test_all_zeros(a, m)      _mm_testz_si128((a), (m))
#define _mm_test_mix_ones_zeros(m, a) _mm_testnzc_si128((m), (a))
__intrin __m128i
_mm_stream_load_si128(const __m128i *__p)
{
  return *__p;
}

/* sse4.2 */
__intrin __m128i
_mm_cmpgt_epi64(__m128i __a, __m128i __b)
{
  return (__m128i)((__v2di)__a > (__v2di)__b);
}

#define _SIDD_UBYTE_OPS                0x00
#define _SIDD_UWORD_OPS                0x01
#define _SIDD_SBYTE_OPS                0x02
#define _SIDD_SWORD_OPS                0x03
#define _SIDD_CMP_EQUAL_ANY            0x00
#define _SIDD_CMP_RANGES               0x04
#define _SIDD_CMP_EQUAL_EACH           0x08
#define _SIDD_CMP_EQUAL_ORDERED        0x0c
#define _SIDD_POSITIVE_POLARITY        0x00
#define _SIDD_NEGATIVE_POLARITY        0x10
#define _SIDD_MASKED_POSITIVE_POLARITY 0x20
#define _SIDD_MASKED_NEGATIVE_POLARITY 0x30
#define _SIDD_LEAST_SIGNIFICANT        0x00
#define _SIDD_MOST_SIGNIFICANT         0x40
#define _SIDD_BIT_MASK                 0x00
#define _SIDD_UNIT_MASK                0x40

/* the string compares. the index comes in ecx, the mask in xmm0, the flags with setcc */
#define __ISTR(tail, out, a, b, mode, ...)                                                         \
  __asm__("movdqu %1, %%xmm1\n\tmovdqu %2, %%xmm2\n\t" tail                                        \
          : out                                                                                    \
          : "m"(a), "m"(b), "i"(mode)                                                              \
          : __VA_ARGS__)
#define _mm_cmpistri(a, b, mode)                                                                   \
  __extension__({                                                                                  \
    __m128i __x = (a), __y = (b);                                                                  \
    int     __r;                                                                                   \
    __ISTR("pcmpistri %3, %%xmm2, %%xmm1", "=c"(__r), __x, __y, mode, "xmm1", "xmm2", "cc");       \
    __r;                                                                                           \
  })
#define _mm_cmpistrm(a, b, mode)                                                                   \
  __extension__({                                                                                  \
    __m128i __x = (a), __y = (b), __r;                                                             \
    __ISTR(                                                                                        \
        "pcmpistrm %3, %%xmm2, %%xmm1\n\tmovdqu %%xmm0, %0",                                       \
        "=m"(__r),                                                                                 \
        __x,                                                                                       \
        __y,                                                                                       \
        mode,                                                                                      \
        "xmm0",                                                                                    \
        "xmm1",                                                                                    \
        "xmm2",                                                                                    \
        "cc"                                                                                       \
    );                                                                                             \
    __r;                                                                                           \
  })
#define __ISTRF(set, a, b, mode)                                                                   \
  __extension__({                                                                                  \
    __m128i       __x = (a), __y = (b);                                                            \
    unsigned char __r;                                                                             \
    __ISTR(                                                                                        \
        "pcmpistri %3, %%xmm2, %%xmm1\n\t" set " %0",                                              \
        "=q"(__r),                                                                                 \
        __x,                                                                                       \
        __y,                                                                                       \
        mode,                                                                                      \
        "ecx",                                                                                     \
        "xmm1",                                                                                    \
        "xmm2",                                                                                    \
        "cc"                                                                                       \
    );                                                                                             \
    (int)__r;                                                                                      \
  })
#define _mm_cmpistra(a, b, mode) __ISTRF("seta", a, b, mode)
#define _mm_cmpistrc(a, b, mode) __ISTRF("setc", a, b, mode)
#define _mm_cmpistro(a, b, mode) __ISTRF("seto", a, b, mode)
#define _mm_cmpistrs(a, b, mode) __ISTRF("sets", a, b, mode)
#define _mm_cmpistrz(a, b, mode) __ISTRF("setz", a, b, mode)

#define __ESTR(tail, out, a, la, b, lb, mode, ...)                                                 \
  __asm__("movdqu %1, %%xmm1\n\tmovdqu %2, %%xmm2\n\t" tail                                        \
          : out                                                                                    \
          : "m"(a), "m"(b), "i"(mode), "a"(la), "d"(lb)                                            \
          : __VA_ARGS__)
#define _mm_cmpestri(a, la, b, lb, mode)                                                           \
  __extension__({                                                                                  \
    __m128i __x = (a), __y = (b);                                                                  \
    int     __r;                                                                                   \
    __ESTR(                                                                                        \
        "pcmpestri %3, %%xmm2, %%xmm1", "=c"(__r), __x, la, __y, lb, mode, "xmm1", "xmm2", "cc"    \
    );                                                                                             \
    __r;                                                                                           \
  })
#define _mm_cmpestrm(a, la, b, lb, mode)                                                           \
  __extension__({                                                                                  \
    __m128i __x = (a), __y = (b), __r;                                                             \
    __ESTR(                                                                                        \
        "pcmpestrm %3, %%xmm2, %%xmm1\n\tmovdqu %%xmm0, %0",                                       \
        "=m"(__r),                                                                                 \
        __x,                                                                                       \
        la,                                                                                        \
        __y,                                                                                       \
        lb,                                                                                        \
        mode,                                                                                      \
        "xmm0",                                                                                    \
        "xmm1",                                                                                    \
        "xmm2",                                                                                    \
        "cc"                                                                                       \
    );                                                                                             \
    __r;                                                                                           \
  })
#define __ESTRF(set, a, la, b, lb, mode)                                                           \
  __extension__({                                                                                  \
    __m128i       __x = (a), __y = (b);                                                            \
    unsigned char __r;                                                                             \
    __ESTR(                                                                                        \
        "pcmpestri %3, %%xmm2, %%xmm1\n\t" set " %0",                                              \
        "=q"(__r),                                                                                 \
        __x,                                                                                       \
        la,                                                                                        \
        __y,                                                                                       \
        lb,                                                                                        \
        mode,                                                                                      \
        "ecx",                                                                                     \
        "xmm1",                                                                                    \
        "xmm2",                                                                                    \
        "cc"                                                                                       \
    );                                                                                             \
    (int)__r;                                                                                      \
  })
#define _mm_cmpestra(a, la, b, lb, mode) __ESTRF("seta", a, la, b, lb, mode)
#define _mm_cmpestrc(a, la, b, lb, mode) __ESTRF("setc", a, la, b, lb, mode)
#define _mm_cmpestro(a, la, b, lb, mode) __ESTRF("seto", a, la, b, lb, mode)
#define _mm_cmpestrs(a, la, b, lb, mode) __ESTRF("sets", a, la, b, lb, mode)
#define _mm_cmpestrz(a, la, b, lb, mode) __ESTRF("setz", a, la, b, lb, mode)

__intrin unsigned
_mm_crc32_u8(unsigned __c, unsigned char __v)
{
  __asm__("crc32b %1, %0" : "+r"(__c) : "m"(__v));
  return __c;
}
__intrin unsigned
_mm_crc32_u16(unsigned __c, unsigned short __v)
{
  __asm__("crc32w %1, %0" : "+r"(__c) : "m"(__v));
  return __c;
}
__intrin unsigned
_mm_crc32_u32(unsigned __c, unsigned __v)
{
  __asm__("crc32l %1, %0" : "+r"(__c) : "m"(__v));
  return __c;
}
#ifdef __x86_64__
__intrin unsigned long long
_mm_crc32_u64(unsigned long long __c, unsigned long long __v)
{
  __asm__("crc32q %1, %0" : "+r"(__c) : "m"(__v));
  return __c;
}
#endif

#endif
