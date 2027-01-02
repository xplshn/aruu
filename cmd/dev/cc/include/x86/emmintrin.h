/* emmintrin.h: sse2 */
#ifndef _EMMINTRIN_H
#define _EMMINTRIN_H

#include <xmmintrin.h>

typedef double    __m128d __attribute__((__vector_size__(16), __may_alias__));
typedef long long __m128i __attribute__((__vector_size__(16), __may_alias__));
typedef double    __m128d_u __attribute__((__vector_size__(16), __may_alias__, __aligned__(1)));
typedef long long __m128i_u __attribute__((__vector_size__(16), __may_alias__, __aligned__(1)));

typedef double             __v2df __attribute__((__vector_size__(16)));
typedef long long          __v2di __attribute__((__vector_size__(16)));
typedef unsigned long long __v2du __attribute__((__vector_size__(16)));
typedef short              __v8hi __attribute__((__vector_size__(16)));
typedef unsigned short     __v8hu __attribute__((__vector_size__(16)));
typedef char               __v16qi __attribute__((__vector_size__(16)));
typedef signed char        __v16qs __attribute__((__vector_size__(16)));
typedef unsigned char      __v16qu __attribute__((__vector_size__(16)));

#define _MM_SHUFFLE2(x, y) (((x) << 1) | (y))

__intrin void
_mm_lfence(void)
{
  __asm__ __volatile__("lfence" ::: "memory");
}
__intrin void
_mm_mfence(void)
{
  __asm__ __volatile__("mfence" ::: "memory");
}
__intrin void
_mm_clflush(const void *__p)
{
  __asm__ __volatile__("clflush %0" ::"m"(*(const char *)__p) : "memory");
}

/* set */
__intrin __m128d
_mm_setzero_pd(void)
{
  __m128d __r = {0};
  return __r;
}
__intrin __m128d
_mm_undefined_pd(void)
{
  __m128d __r = {0};
  return __r;
}
__intrin __m128i
_mm_setzero_si128(void)
{
  __m128i __r = {0};
  return __r;
}
__intrin __m128i
_mm_undefined_si128(void)
{
  __m128i __r = {0};
  return __r;
}
__intrin __m128d
_mm_set_pd(double __b, double __a)
{
  return (__m128d){__a, __b};
}
__intrin __m128d
_mm_setr_pd(double __a, double __b)
{
  return (__m128d){__a, __b};
}
__intrin __m128d
_mm_set1_pd(double __a)
{
  return (__m128d){__a, __a};
}
#define _mm_set_pd1(a) _mm_set1_pd(a)
__intrin __m128d
_mm_set_sd(double __a)
{
  return (__m128d){__a, 0};
}
__intrin __m128i
_mm_set_epi64x(long long __b, long long __a)
{
  return (__m128i){__a, __b};
}
__intrin __m128i
_mm_set1_epi64x(long long __a)
{
  return (__m128i){__a, __a};
}
__intrin __m128i
_mm_set_epi32(int __d, int __c, int __b, int __a)
{
  return (__m128i)(__v4si){__a, __b, __c, __d};
}
__intrin __m128i
_mm_setr_epi32(int __a, int __b, int __c, int __d)
{
  return (__m128i)(__v4si){__a, __b, __c, __d};
}
__intrin __m128i
_mm_set1_epi32(int __a)
{
  return (__m128i)(__v4si){__a, __a, __a, __a};
}
__intrin __m128i
_mm_setr_epi16(
    short __a, short __b, short __c, short __d, short __e, short __f, short __g, short __h
)
{
  return (__m128i)(__v8hi){__a, __b, __c, __d, __e, __f, __g, __h};
}
__intrin __m128i
_mm_set_epi16(
    short __h, short __g, short __f, short __e, short __d, short __c, short __b, short __a
)
{
  return _mm_setr_epi16(__a, __b, __c, __d, __e, __f, __g, __h);
}
__intrin __m128i
_mm_set1_epi16(short __a)
{
  return _mm_setr_epi16(__a, __a, __a, __a, __a, __a, __a, __a);
}
__intrin __m128i
_mm_setr_epi8(
    char __a,
    char __b,
    char __c,
    char __d,
    char __e,
    char __f,
    char __g,
    char __h,
    char __i,
    char __j,
    char __k,
    char __l,
    char __m,
    char __n,
    char __o,
    char __p
)
{
  return (__m128i)(__v16qi
  ){__a, __b, __c, __d, __e, __f, __g, __h, __i, __j, __k, __l, __m, __n, __o, __p};
}
__intrin __m128i
_mm_set_epi8(
    char __p,
    char __o,
    char __n,
    char __m,
    char __l,
    char __k,
    char __j,
    char __i,
    char __h,
    char __g,
    char __f,
    char __e,
    char __d,
    char __c,
    char __b,
    char __a
)
{
  return _mm_setr_epi8(
      __a, __b, __c, __d, __e, __f, __g, __h, __i, __j, __k, __l, __m, __n, __o, __p
  );
}
__intrin __m128i
_mm_set1_epi8(char __a)
{
  return _mm_setr_epi8(
      __a, __a, __a, __a, __a, __a, __a, __a, __a, __a, __a, __a, __a, __a, __a, __a
  );
}

/* casts change the type and no bit */
__intrin __m128
_mm_castpd_ps(__m128d __a)
{
  return (__m128)__a;
}
__intrin __m128i
_mm_castpd_si128(__m128d __a)
{
  return (__m128i)__a;
}
__intrin __m128d
_mm_castps_pd(__m128 __a)
{
  return (__m128d)__a;
}
__intrin __m128i
_mm_castps_si128(__m128 __a)
{
  return (__m128i)__a;
}
__intrin __m128
_mm_castsi128_ps(__m128i __a)
{
  return (__m128)__a;
}
__intrin __m128d
_mm_castsi128_pd(__m128i __a)
{
  return (__m128d)__a;
}

/* load and store */
__intrin __m128d
_mm_load_pd(const double *__p)
{
  return *(const __m128d *)__p;
}
__intrin __m128d
_mm_loadu_pd(const double *__p)
{
  __m128d __r;
  __builtin_memcpy(&__r, __p, sizeof(__r));
  return __r;
}
__intrin __m128d
_mm_load1_pd(const double *__p)
{
  return _mm_set1_pd(*__p);
}
#define _mm_load_pd1(p) _mm_load1_pd(p)
__intrin __m128d
_mm_loadr_pd(const double *__p)
{
  return (__m128d){__p[1], __p[0]};
}
__intrin __m128d
_mm_load_sd(const double *__p)
{
  return (__m128d){*__p, 0};
}
__intrin __m128d
_mm_loadl_pd(__m128d __a, const double *__p)
{
  __a[0] = *__p;
  return __a;
}
__intrin __m128d
_mm_loadh_pd(__m128d __a, const double *__p)
{
  __a[1] = *__p;
  return __a;
}
__intrin __m128i
_mm_load_si128(const __m128i *__p)
{
  return *__p;
}
__intrin __m128i
_mm_loadu_si128(const __m128i_u *__p)
{
  __m128i __r;
  __builtin_memcpy(&__r, __p, sizeof(__r));
  return __r;
}
#define __LOADU(name, type)                                                                        \
  __intrin __m128i name(const void *__p)                                                           \
  {                                                                                                \
    type    __v;                                                                                   \
    __m128i __r = {0};                                                                             \
    __builtin_memcpy(&__v, __p, sizeof(__v));                                                      \
    __builtin_memcpy(&__r, &__v, sizeof(__v));                                                     \
    return __r;                                                                                    \
  }
__LOADU(_mm_loadu_si64, long long)
__LOADU(_mm_loadu_si32, int)
__LOADU(_mm_loadu_si16, short)
#undef __LOADU
__intrin __m128i
_mm_loadl_epi64(const __m128i_u *__p)
{
  return _mm_loadu_si64(__p);
}
__intrin void
_mm_store_pd(double *__p, __m128d __a)
{
  *(__m128d *)__p = __a;
}
__intrin void
_mm_storeu_pd(double *__p, __m128d __a)
{
  __builtin_memcpy(__p, &__a, sizeof(__a));
}
__intrin void
_mm_store1_pd(double *__p, __m128d __a)
{
  _mm_store_pd(__p, _mm_set1_pd(__a[0]));
}
#define _mm_store_pd1(p, a) _mm_store1_pd(p, a)
__intrin void
_mm_storer_pd(double *__p, __m128d __a)
{
  _mm_store_pd(__p, (__m128d){__a[1], __a[0]});
}
__intrin void
_mm_store_sd(double *__p, __m128d __a)
{
  __builtin_memcpy(__p, &__a, 8);
}
#define _mm_storel_pd(p, a) _mm_store_sd(p, a)
__intrin void
_mm_storeh_pd(double *__p, __m128d __a)
{
  double __v = __a[1];
  __builtin_memcpy(__p, &__v, 8);
}
__intrin void
_mm_store_si128(__m128i *__p, __m128i __a)
{
  *__p = __a;
}
__intrin void
_mm_storeu_si128(__m128i_u *__p, __m128i __a)
{
  __builtin_memcpy(__p, &__a, sizeof(__a));
}
__intrin void
_mm_storeu_si64(void *__p, __m128i __a)
{
  __builtin_memcpy(__p, &__a, 8);
}
__intrin void
_mm_storeu_si32(void *__p, __m128i __a)
{
  __builtin_memcpy(__p, &__a, 4);
}
__intrin void
_mm_storeu_si16(void *__p, __m128i __a)
{
  __builtin_memcpy(__p, &__a, 2);
}
__intrin void
_mm_storel_epi64(__m128i_u *__p, __m128i __a)
{
  _mm_storeu_si64(__p, __a);
}
__intrin void
_mm_stream_pd(double *__p, __m128d __a)
{
  _mm_store_pd(__p, __a);
}
__intrin void
_mm_stream_si128(__m128i *__p, __m128i __a)
{
  *__p = __a;
}
__intrin void
_mm_stream_si32(int *__p, int __a)
{
  *__p = __a;
}
#ifdef __x86_64__
__intrin void
_mm_stream_si64(long long *__p, long long __a)
{
  *__p = __a;
}
#endif
__intrin void
_mm_maskmoveu_si128(__m128i __a, __m128i __mask, char *__p)
{
  int __i;
  for (__i = 0; __i < 16; __i++)
    if (((__v16qs)__mask)[__i] < 0)
      __p[__i] = ((__v16qi)__a)[__i];
}

/* double arithmetic */
__BINARY(_mm_add_sd, __m128d, "addsd")
__BINARY(_mm_add_pd, __m128d, "addpd")
__BINARY(_mm_sub_sd, __m128d, "subsd")
__BINARY(_mm_sub_pd, __m128d, "subpd")
__BINARY(_mm_mul_sd, __m128d, "mulsd")
__BINARY(_mm_mul_pd, __m128d, "mulpd")
__BINARY(_mm_div_sd, __m128d, "divsd")
__BINARY(_mm_div_pd, __m128d, "divpd")
__BINARY(_mm_sqrt_sd, __m128d, "sqrtsd")
__UNARY(_mm_sqrt_pd, __m128d, __m128d, "sqrtpd")
__BINARY(_mm_min_sd, __m128d, "minsd")
__BINARY(_mm_min_pd, __m128d, "minpd")
__BINARY(_mm_max_sd, __m128d, "maxsd")
__BINARY(_mm_max_pd, __m128d, "maxpd")
__BINARY(_mm_and_pd, __m128d, "andpd")
__BINARY(_mm_andnot_pd, __m128d, "andnpd")
__BINARY(_mm_or_pd, __m128d, "orpd")
__BINARY(_mm_xor_pd, __m128d, "xorpd")

__BINARY(_mm_cmpeq_sd, __m128d, "cmpeqsd")
__BINARY(_mm_cmpeq_pd, __m128d, "cmpeqpd")
__BINARY(_mm_cmplt_sd, __m128d, "cmpltsd")
__BINARY(_mm_cmplt_pd, __m128d, "cmpltpd")
__BINARY(_mm_cmple_sd, __m128d, "cmplesd")
__BINARY(_mm_cmple_pd, __m128d, "cmplepd")
__BINARY(_mm_cmpneq_sd, __m128d, "cmpneqsd")
__BINARY(_mm_cmpneq_pd, __m128d, "cmpneqpd")
__BINARY(_mm_cmpnlt_sd, __m128d, "cmpnltsd")
__BINARY(_mm_cmpnlt_pd, __m128d, "cmpnltpd")
__BINARY(_mm_cmpnle_sd, __m128d, "cmpnlesd")
__BINARY(_mm_cmpnle_pd, __m128d, "cmpnlepd")
__BINARY(_mm_cmpord_sd, __m128d, "cmpordsd")
__BINARY(_mm_cmpord_pd, __m128d, "cmpordpd")
__BINARY(_mm_cmpunord_sd, __m128d, "cmpunordsd")
__BINARY(_mm_cmpunord_pd, __m128d, "cmpunordpd")
__intrin __m128d
_mm_cmpgt_pd(__m128d __a, __m128d __b)
{
  return _mm_cmplt_pd(__b, __a);
}
__intrin __m128d
_mm_cmpge_pd(__m128d __a, __m128d __b)
{
  return _mm_cmple_pd(__b, __a);
}
__intrin __m128d
_mm_cmpngt_pd(__m128d __a, __m128d __b)
{
  return _mm_cmpnlt_pd(__b, __a);
}
__intrin __m128d
_mm_cmpnge_pd(__m128d __a, __m128d __b)
{
  return _mm_cmpnle_pd(__b, __a);
}
__SWAPPED_SS(_mm_cmpgt_sd, __m128d, "cmpltsd")
__SWAPPED_SS(_mm_cmpge_sd, __m128d, "cmplesd")
__SWAPPED_SS(_mm_cmpngt_sd, __m128d, "cmpnltsd")
__SWAPPED_SS(_mm_cmpnge_sd, __m128d, "cmpnlesd")

#define __COMI(name, op)                                                                           \
  __intrin int name(__m128d __a, __m128d __b)                                                      \
  {                                                                                                \
    return __a[0] op __b[0];                                                                       \
  }
__COMI(_mm_comieq_sd, ==)
__COMI(_mm_comilt_sd, <)
__COMI(_mm_comile_sd, <=)
__COMI(_mm_comigt_sd, >)
__COMI(_mm_comige_sd, >=)
__COMI(_mm_comineq_sd, !=)
__COMI(_mm_ucomieq_sd, ==)
__COMI(_mm_ucomilt_sd, <)
__COMI(_mm_ucomile_sd, <=)
__COMI(_mm_ucomigt_sd, >)
__COMI(_mm_ucomige_sd, >=)
__COMI(_mm_ucomineq_sd, !=)
#undef __COMI

__intrin __m128d
_mm_move_sd(__m128d __a, __m128d __b)
{
  __a[0] = __b[0];
  return __a;
}
__intrin __m128d
_mm_unpackhi_pd(__m128d __a, __m128d __b)
{
  return (__m128d){__a[1], __b[1]};
}
__intrin __m128d
_mm_unpacklo_pd(__m128d __a, __m128d __b)
{
  return (__m128d){__a[0], __b[0]};
}
__intrin __m128d
_mm_shuffle_pd(__m128d __a, __m128d __b, int __m)
{
  return (__m128d){__a[__m & 1], __b[(__m >> 1) & 1]};
}
__intrin int
_mm_movemask_pd(__m128d __a)
{
  int __r;
  __asm__("movupd %1, %%xmm0\n\tmovmskpd %%xmm0, %0" : "=r"(__r) : "m"(__a) : "xmm0");
  return __r;
}
__intrin double
_mm_cvtsd_f64(__m128d __a)
{
  return __a[0];
}

/* conversions */
__UNARY(_mm_cvtepi32_pd, __m128d, __m128i, "cvtdq2pd")
__UNARY(_mm_cvtepi32_ps, __m128, __m128i, "cvtdq2ps")
__UNARY(_mm_cvtpd_epi32, __m128i, __m128d, "cvtpd2dq")
__UNARY(_mm_cvttpd_epi32, __m128i, __m128d, "cvttpd2dq")
__UNARY(_mm_cvtpd_ps, __m128, __m128d, "cvtpd2ps")
__UNARY(_mm_cvtps_epi32, __m128i, __m128, "cvtps2dq")
__UNARY(_mm_cvttps_epi32, __m128i, __m128, "cvttps2dq")
__UNARY(_mm_cvtps_pd, __m128d, __m128, "cvtps2pd")
__intrin __m128
_mm_cvtsd_ss(__m128 __a, __m128d __b)
{
  __a[0] = (float)__b[0];
  return __a;
}
__intrin __m128d
_mm_cvtss_sd(__m128d __a, __m128 __b)
{
  __a[0] = __b[0];
  return __a;
}
__intrin int
_mm_cvtsd_si32(__m128d __a)
{
  int __r;
  __asm__("cvtsd2si %1, %0" : "=r"(__r) : "m"(__a));
  return __r;
}
__intrin int
_mm_cvttsd_si32(__m128d __a)
{
  int __r;
  __asm__("cvttsd2si %1, %0" : "=r"(__r) : "m"(__a));
  return __r;
}
__intrin __m128d
_mm_cvtsi32_sd(__m128d __a, int __b)
{
  __a[0] = __b;
  return __a;
}
__intrin int
_mm_cvtsi128_si32(__m128i __a)
{
  return ((__v4si)__a)[0];
}
__intrin __m128i
_mm_cvtsi32_si128(int __a)
{
  return _mm_setr_epi32(__a, 0, 0, 0);
}
#ifdef __x86_64__
__intrin long long
_mm_cvtsd_si64(__m128d __a)
{
  long long __r;
  __asm__("cvtsd2si %1, %0" : "=r"(__r) : "m"(__a));
  return __r;
}
__intrin long long
_mm_cvttsd_si64(__m128d __a)
{
  long long __r;
  __asm__("cvttsd2si %1, %0" : "=r"(__r) : "m"(__a));
  return __r;
}
__intrin __m128d
_mm_cvtsi64_sd(__m128d __a, long long __b)
{
  __a[0] = (double)__b;
  return __a;
}
__intrin long long
_mm_cvtsi128_si64(__m128i __a)
{
  return __a[0];
}
__intrin __m128i
_mm_cvtsi64_si128(long long __a)
{
  return (__m128i){__a, 0};
}
#define _mm_cvtsd_si64x(a)    _mm_cvtsd_si64(a)
#define _mm_cvttsd_si64x(a)   _mm_cvttsd_si64(a)
#define _mm_cvtsi64x_sd(a, b) _mm_cvtsi64_sd(a, b)
#define _mm_cvtsi128_si64x(a) _mm_cvtsi128_si64(a)
#define _mm_cvtsi64x_si128(a) _mm_cvtsi64_si128(a)
#endif
__intrin __m128i
_mm_move_epi64(__m128i __a)
{
  return (__m128i){__a[0], 0};
}

/* integer arithmetic. unsigned elements, which wrap */
#define __VECOP(name, vec, op)                                                                     \
  __intrin __m128i name(__m128i __a, __m128i __b)                                                  \
  {                                                                                                \
    return (__m128i)((vec)__a op(vec) __b);                                                        \
  }
__VECOP(_mm_add_epi8, __v16qu, +)
__VECOP(_mm_add_epi16, __v8hu, +)
__VECOP(_mm_add_epi32, __v4su, +)
__VECOP(_mm_add_epi64, __v2du, +)
__VECOP(_mm_sub_epi8, __v16qu, -)
__VECOP(_mm_sub_epi16, __v8hu, -)
__VECOP(_mm_sub_epi32, __v4su, -)
__VECOP(_mm_sub_epi64, __v2du, -)
__VECOP(_mm_mullo_epi16, __v8hu, *)
__VECOP(_mm_and_si128, __v2du, &)
__VECOP(_mm_or_si128, __v2du, |)
__VECOP(_mm_xor_si128, __v2du, ^)
__VECOP(_mm_cmpeq_epi8, __v16qs, ==)
__VECOP(_mm_cmpeq_epi16, __v8hi, ==)
__VECOP(_mm_cmpeq_epi32, __v4si, ==)
__VECOP(_mm_cmpgt_epi8, __v16qs, >)
__VECOP(_mm_cmpgt_epi16, __v8hi, >)
__VECOP(_mm_cmpgt_epi32, __v4si, >)
__VECOP(_mm_cmplt_epi8, __v16qs, <)
__VECOP(_mm_cmplt_epi16, __v8hi, <)
__VECOP(_mm_cmplt_epi32, __v4si, <)
#undef __VECOP
__intrin __m128i
_mm_andnot_si128(__m128i __a, __m128i __b)
{
  return (__m128i)(~(__v2du)__a & (__v2du)__b);
}
__BINARY(_mm_adds_epi8, __m128i, "paddsb")
__BINARY(_mm_adds_epi16, __m128i, "paddsw")
__BINARY(_mm_adds_epu8, __m128i, "paddusb")
__BINARY(_mm_adds_epu16, __m128i, "paddusw")
__BINARY(_mm_subs_epi8, __m128i, "psubsb")
__BINARY(_mm_subs_epi16, __m128i, "psubsw")
__BINARY(_mm_subs_epu8, __m128i, "psubusb")
__BINARY(_mm_subs_epu16, __m128i, "psubusw")
__BINARY(_mm_avg_epu8, __m128i, "pavgb")
__BINARY(_mm_avg_epu16, __m128i, "pavgw")
__BINARY(_mm_madd_epi16, __m128i, "pmaddwd")
__BINARY(_mm_max_epi16, __m128i, "pmaxsw")
__BINARY(_mm_max_epu8, __m128i, "pmaxub")
__BINARY(_mm_min_epi16, __m128i, "pminsw")
__BINARY(_mm_min_epu8, __m128i, "pminub")
__BINARY(_mm_mulhi_epi16, __m128i, "pmulhw")
__BINARY(_mm_mulhi_epu16, __m128i, "pmulhuw")
__BINARY(_mm_mul_epu32, __m128i, "pmuludq")
__BINARY(_mm_sad_epu8, __m128i, "psadbw")
__BINARY(_mm_packs_epi16, __m128i, "packsswb")
__BINARY(_mm_packs_epi32, __m128i, "packssdw")
__BINARY(_mm_packus_epi16, __m128i, "packuswb")
__BINARY(_mm_unpackhi_epi8, __m128i, "punpckhbw")
__BINARY(_mm_unpackhi_epi16, __m128i, "punpckhwd")
__BINARY(_mm_unpackhi_epi32, __m128i, "punpckhdq")
__BINARY(_mm_unpackhi_epi64, __m128i, "punpckhqdq")
__BINARY(_mm_unpacklo_epi8, __m128i, "punpcklbw")
__BINARY(_mm_unpacklo_epi16, __m128i, "punpcklwd")
__BINARY(_mm_unpacklo_epi32, __m128i, "punpckldq")
__BINARY(_mm_unpacklo_epi64, __m128i, "punpcklqdq")

/* shifts. a count past the width gives zeros or the sign, as the instructions do */
__BINARY(_mm_sll_epi16, __m128i, "psllw")
__BINARY(_mm_sll_epi32, __m128i, "pslld")
__BINARY(_mm_sll_epi64, __m128i, "psllq")
__BINARY(_mm_srl_epi16, __m128i, "psrlw")
__BINARY(_mm_srl_epi32, __m128i, "psrld")
__BINARY(_mm_srl_epi64, __m128i, "psrlq")
__BINARY(_mm_sra_epi16, __m128i, "psraw")
__BINARY(_mm_sra_epi32, __m128i, "psrad")
#define __BYCOUNT(name, by)                                                                        \
  __intrin __m128i name(__m128i __a, int __n)                                                      \
  {                                                                                                \
    return by(__a, _mm_cvtsi32_si128(__n));                                                        \
  }
__BYCOUNT(_mm_slli_epi16, _mm_sll_epi16)
__BYCOUNT(_mm_slli_epi32, _mm_sll_epi32)
__BYCOUNT(_mm_slli_epi64, _mm_sll_epi64)
__BYCOUNT(_mm_srli_epi16, _mm_srl_epi16)
__BYCOUNT(_mm_srli_epi32, _mm_srl_epi32)
__BYCOUNT(_mm_srli_epi64, _mm_srl_epi64)
__BYCOUNT(_mm_srai_epi16, _mm_sra_epi16)
__BYCOUNT(_mm_srai_epi32, _mm_sra_epi32)
#undef __BYCOUNT
__intrin __m128i
_mm_slli_si128(__m128i __a, int __n)
{
  __m128i __r = {0};
  __n &= 0xff;
  if (__n < 16)
    __builtin_memcpy((char *)&__r + __n, &__a, 16 - __n);
  return __r;
}
__intrin __m128i
_mm_srli_si128(__m128i __a, int __n)
{
  __m128i __r = {0};
  __n &= 0xff;
  if (__n < 16)
    __builtin_memcpy(&__r, (const char *)&__a + __n, 16 - __n);
  return __r;
}
#define _mm_bslli_si128(a, n) _mm_slli_si128(a, n)
#define _mm_bsrli_si128(a, n) _mm_srli_si128(a, n)

__intrin int
_mm_movemask_epi8(__m128i __a)
{
  return __builtin_ia32_pmovmskb128((__v16qi)__a);
}
__intrin int
_mm_extract_epi16(__m128i __a, int __n)
{
  return ((__v8hu)__a)[__n & 7];
}
__intrin __m128i
_mm_insert_epi16(__m128i __a, int __v, int __n)
{
  __v8hi __r   = (__v8hi)__a;
  __r[__n & 7] = (short)__v;
  return (__m128i)__r;
}
__intrin __m128i
_mm_shuffle_epi32(__m128i __a, int __m)
{
  __v4si __x = (__v4si)__a;
  return _mm_setr_epi32(
      __x[__m & 3], __x[(__m >> 2) & 3], __x[(__m >> 4) & 3], __x[(__m >> 6) & 3]
  );
}
__intrin __m128i
_mm_shufflelo_epi16(__m128i __a, int __m)
{
  __v8hi __x = (__v8hi)__a;
  return _mm_setr_epi16(
      __x[__m & 3],
      __x[(__m >> 2) & 3],
      __x[(__m >> 4) & 3],
      __x[(__m >> 6) & 3],
      __x[4],
      __x[5],
      __x[6],
      __x[7]
  );
}
__intrin __m128i
_mm_shufflehi_epi16(__m128i __a, int __m)
{
  __v8hi __x = (__v8hi)__a;
  return _mm_setr_epi16(
      __x[0],
      __x[1],
      __x[2],
      __x[3],
      __x[4 + (__m & 3)],
      __x[4 + ((__m >> 2) & 3)],
      __x[4 + ((__m >> 4) & 3)],
      __x[4 + ((__m >> 6) & 3)]
  );
}

#endif
