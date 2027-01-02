/* every intrinsic of the x86 headers, each result printed as its bytes. intrin.out is what clang
 * prints. 77 says the processor lacks what is tested */
#include <cpuid.h>
#include <immintrin.h>
#include <x86intrin.h>
#include <stdio.h>
#include <string.h>

static void
show(const char *name, const void *p, int n)
{
  const unsigned char *b = p;
  int                  i;

  printf("%s ", name);
  for (i = 0; i < n; i++)
    printf("%02x", b[i]);
  printf("\n");
}
/* a value */
#define V(e)                                                                                       \
  do {                                                                                             \
    __typeof__(e) v_ = (e);                                                                        \
    show(#e, &v_, sizeof(v_));                                                                     \
  } while (0)
/* a buffer a store fills */
#define S(call)                                                                                    \
  do {                                                                                             \
    memset(buf, 0x55, sizeof buf);                                                                 \
    call;                                                                                          \
    show(#call, buf, 32);                                                                          \
  } while (0)

static volatile float  vf[8] = {1.5f, -2.25f, 3e10f, 0.0f / 1, 7.75f, -0.0f, 0.5f, -100.125f};
static volatile double vd[4] = {2.5, -3.75, 1e300, 16.0};
static volatile int vi[8] = {1, -2, 0x7fffffff, (int)0x80000000, 100000, -100000, 0x01020304, -1};

int
main(void)
{
  static char          buf[64] __attribute__((aligned(16)));
  static unsigned char bytes[64] __attribute__((aligned(16)));
  volatile float       zero = 0;
  float                nan  = zero / zero;
  float               *fb   = (float *)buf;
  double              *db   = (double *)buf;
  __m128i             *ib   = (__m128i *)buf;
  int                  i;
  /* sse3, pclmul, ssse3, sse4.1, sse4.2, popcnt and aes, as leaf 1 numbers them */
  unsigned need = 1u << 0 | 1u << 1 | 1u << 9 | 1u << 19 | 1u << 20 | 1u << 23 | 1u << 25;
  unsigned ax, bx, cx, dx;

  if (!__get_cpuid(1, &ax, &bx, &cx, &dx) || (cx & need) != need)
    return 77;
  /* rdtscp */
  if (!__get_cpuid(0x80000001, &ax, &bx, &cx, &dx) || !(dx & 1u << 27))
    return 77;

  for (i = 0; i < 64; i++)
    bytes[i] = (unsigned char)(i * 37 + 11);

  __m128  a = _mm_setr_ps(vf[0], vf[1], vf[2], vf[3]), b = _mm_setr_ps(vf[4], vf[5], vf[6], vf[7]);
  __m128  n = _mm_setr_ps(nan, 1.5f, nan, -2.25f);
  __m128d c = _mm_setr_pd(vd[0], vd[1]), d = _mm_setr_pd(vd[2], vd[3]),
          dn = _mm_setr_pd(nan, -3.75);
  __m128i x  = _mm_setr_epi32(vi[0], vi[1], vi[2], vi[3]),
          y  = _mm_setr_epi32(vi[4], vi[5], vi[6], vi[7]);
  __m128i p  = _mm_loadu_si128((const __m128i *)(bytes + 1)),
          q  = _mm_loadu_si128((const __m128i *)(bytes + 23));

  V(a);
  V(b);
  V(_mm_setzero_ps());
  V(_mm_set_ps(vf[0], vf[1], vf[2], vf[3]));
  V(_mm_set1_ps(vf[1]));
  V(_mm_set_ss(vf[2]));
  V(_mm_load_ss((const float *)bytes));
  V(_mm_load1_ps((const float *)bytes));
  V(_mm_load_ps((const float *)bytes));
  V(_mm_loadu_ps((const float *)(bytes + 3)));
  V(_mm_loadr_ps((const float *)bytes));
  S(_mm_store_ss(fb, a));
  S(_mm_store_ps(fb, a));
  S(_mm_storeu_ps((float *)(buf + 3), a));
  S(_mm_store1_ps(fb, b));
  S(_mm_storer_ps(fb, a));
  S(_mm_stream_ps(fb, b));
  V(_mm_cvtss_f32(a));
  V(_mm_move_ss(a, b));
  V(_mm_movehl_ps(a, b));
  V(_mm_movelh_ps(a, b));
  V(_mm_unpackhi_ps(a, b));
  V(_mm_unpacklo_ps(a, b));
  V(_mm_shuffle_ps(a, b, _MM_SHUFFLE(0, 3, 1, 2)));
  {
    __m128 r0 = a, r1 = b, r2 = n, r3 = a;
    _MM_TRANSPOSE4_PS(r0, r1, r2, r3);
    V(r0);
    V(r1);
    V(r2);
    V(r3);
  }
#define PS(f)                                                                                      \
  V(f(a, b));                                                                                      \
  V(f(n, a));                                                                                      \
  V(f(a, n))
  PS(_mm_add_ss);
  PS(_mm_add_ps);
  PS(_mm_sub_ss);
  PS(_mm_sub_ps);
  PS(_mm_mul_ss);
  PS(_mm_mul_ps);
  PS(_mm_div_ss);
  PS(_mm_div_ps);
  PS(_mm_min_ss);
  PS(_mm_min_ps);
  PS(_mm_max_ss);
  PS(_mm_max_ps);
  PS(_mm_and_ps);
  PS(_mm_andnot_ps);
  PS(_mm_or_ps);
  PS(_mm_xor_ps);
  PS(_mm_cmpeq_ss);
  PS(_mm_cmpeq_ps);
  PS(_mm_cmplt_ss);
  PS(_mm_cmplt_ps);
  PS(_mm_cmple_ss);
  PS(_mm_cmple_ps);
  PS(_mm_cmpneq_ss);
  PS(_mm_cmpneq_ps);
  PS(_mm_cmpnlt_ss);
  PS(_mm_cmpnlt_ps);
  PS(_mm_cmpnle_ss);
  PS(_mm_cmpnle_ps);
  PS(_mm_cmpord_ss);
  PS(_mm_cmpord_ps);
  PS(_mm_cmpunord_ss);
  PS(_mm_cmpunord_ps);
  PS(_mm_cmpgt_ss);
  PS(_mm_cmpgt_ps);
  PS(_mm_cmpge_ss);
  PS(_mm_cmpge_ps);
  PS(_mm_cmpngt_ss);
  PS(_mm_cmpngt_ps);
  PS(_mm_cmpnge_ss);
  PS(_mm_cmpnge_ps);
  PS(_mm_comieq_ss);
  PS(_mm_comilt_ss);
  PS(_mm_comile_ss);
  PS(_mm_comigt_ss);
  PS(_mm_comige_ss);
  PS(_mm_comineq_ss);
  PS(_mm_ucomieq_ss);
  PS(_mm_ucomilt_ss);
  PS(_mm_ucomineq_ss);
  V(_mm_sqrt_ss(b));
  V(_mm_sqrt_ps(b));
  V(_mm_rcp_ps(a));
  V(_mm_rsqrt_ps(b));
  V(_mm_rcp_ss(a));
  V(_mm_rsqrt_ss(b));
  V(_mm_movemask_ps(b));
  V(_mm_cvtss_si32(b));
  V(_mm_cvttss_si32(b));
  V(_mm_cvtss_si32(n));
  V(_mm_cvtsi32_ss(a, vi[4]));
  V(_mm_cvtss_si64(a));
  V(_mm_cvttss_si64(a));
  V(_mm_cvtsi64_ss(a, -5000000000LL));

  V(_mm_set_pd(vd[0], vd[1]));
  V(_mm_set1_pd(vd[1]));
  V(_mm_set_sd(vd[3]));
  V(_mm_set_epi64x(0x0102030405060708LL, -2));
  V(_mm_set1_epi64x(-3));
  V(_mm_set_epi32(vi[0], vi[1], vi[2], vi[3]));
  V(_mm_set1_epi32(vi[5]));
  V(_mm_setr_epi16(1, -2, 3, -4, 5, -6, 7, -8));
  V(_mm_set_epi16(1, -2, 3, -4, 5, -6, 7, -8));
  V(_mm_set1_epi16(-7));
  V(_mm_set_epi8(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, -16));
  V(_mm_set1_epi8(-9));
  V(_mm_load_pd((const double *)bytes));
  V(_mm_loadu_pd((const double *)(bytes + 5)));
  V(_mm_load1_pd((const double *)bytes));
  V(_mm_loadr_pd((const double *)bytes));
  V(_mm_load_sd((const double *)bytes));
  V(_mm_loadl_pd(c, (const double *)bytes));
  V(_mm_loadh_pd(c, (const double *)bytes));
  V(_mm_load_si128((const __m128i *)bytes));
  V(_mm_loadu_si64(bytes + 3));
  V(_mm_loadu_si32(bytes + 3));
  V(_mm_loadu_si16(bytes + 3));
  V(_mm_loadl_epi64((const __m128i *)(bytes + 7)));
  S(_mm_store_pd(db, c));
  S(_mm_storeu_pd((double *)(buf + 3), c));
  S(_mm_store1_pd(db, c));
  S(_mm_storer_pd(db, c));
  S(_mm_store_sd(db, c));
  S(_mm_storeh_pd(db, c));
  S(_mm_store_si128(ib, p));
  S(_mm_storeu_si128((__m128i *)(buf + 5), p));
  S(_mm_storeu_si64(buf + 1, p));
  S(_mm_storeu_si32(buf + 1, p));
  S(_mm_storeu_si16(buf + 1, p));
  S(_mm_storel_epi64(ib, p));
  S(_mm_stream_si128(ib, p));
  S(_mm_stream_si32((int *)buf, vi[1]));
  S(_mm_stream_si64((long long *)buf, -9));
  S(_mm_maskmoveu_si128(p, q, buf));
#define PD(f)                                                                                      \
  V(f(c, d));                                                                                      \
  V(f(dn, c));                                                                                     \
  V(f(c, dn))
  PD(_mm_add_sd);
  PD(_mm_add_pd);
  PD(_mm_sub_sd);
  PD(_mm_sub_pd);
  PD(_mm_mul_sd);
  PD(_mm_mul_pd);
  PD(_mm_div_sd);
  PD(_mm_div_pd);
  PD(_mm_sqrt_sd);
  PD(_mm_min_sd);
  PD(_mm_min_pd);
  PD(_mm_max_sd);
  PD(_mm_max_pd);
  PD(_mm_and_pd);
  PD(_mm_andnot_pd);
  PD(_mm_or_pd);
  PD(_mm_xor_pd);
  PD(_mm_cmpeq_sd);
  PD(_mm_cmpeq_pd);
  PD(_mm_cmplt_sd);
  PD(_mm_cmplt_pd);
  PD(_mm_cmple_sd);
  PD(_mm_cmple_pd);
  PD(_mm_cmpneq_sd);
  PD(_mm_cmpneq_pd);
  PD(_mm_cmpnlt_sd);
  PD(_mm_cmpnlt_pd);
  PD(_mm_cmpnle_sd);
  PD(_mm_cmpnle_pd);
  PD(_mm_cmpord_sd);
  PD(_mm_cmpord_pd);
  PD(_mm_cmpunord_sd);
  PD(_mm_cmpunord_pd);
  PD(_mm_cmpgt_sd);
  PD(_mm_cmpgt_pd);
  PD(_mm_cmpge_sd);
  PD(_mm_cmpge_pd);
  PD(_mm_cmpngt_sd);
  PD(_mm_cmpngt_pd);
  PD(_mm_cmpnge_sd);
  PD(_mm_cmpnge_pd);
  PD(_mm_comieq_sd);
  PD(_mm_comilt_sd);
  PD(_mm_comile_sd);
  PD(_mm_comigt_sd);
  PD(_mm_comige_sd);
  PD(_mm_comineq_sd);
  PD(_mm_ucomieq_sd);
  PD(_mm_ucomineq_sd);
  V(_mm_move_sd(c, d));
  V(_mm_unpackhi_pd(c, d));
  V(_mm_unpacklo_pd(c, d));
  V(_mm_shuffle_pd(c, d, _MM_SHUFFLE2(1, 0)));
  V(_mm_sqrt_pd(d));
  V(_mm_movemask_pd(c));
  V(_mm_cvtsd_f64(c));
  V(_mm_cvtepi32_pd(x));
  V(_mm_cvtepi32_ps(x));
  V(_mm_cvtpd_epi32(c));
  V(_mm_cvttpd_epi32(d));
  V(_mm_cvtpd_ps(c));
  V(_mm_cvtps_epi32(a));
  V(_mm_cvttps_epi32(b));
  V(_mm_cvtps_pd(a));
  V(_mm_cvtsd_ss(a, c));
  V(_mm_cvtss_sd(c, b));
  V(_mm_cvtsd_si32(c));
  V(_mm_cvttsd_si32(c));
  V(_mm_cvtsd_si32(d));
  V(_mm_cvtsi32_sd(c, vi[1]));
  V(_mm_cvtsi128_si32(x));
  V(_mm_cvtsi32_si128(vi[3]));
  V(_mm_cvtsd_si64(c));
  V(_mm_cvttsd_si64(c));
  V(_mm_cvtsi64_sd(c, -7));
  V(_mm_cvtsi128_si64(y));
  V(_mm_cvtsi64_si128(-11));
  V(_mm_move_epi64(p));
#define PI(f)                                                                                      \
  V(f(p, q));                                                                                      \
  V(f(x, y));                                                                                      \
  V(f(q, x))
  PI(_mm_add_epi8);
  PI(_mm_add_epi16);
  PI(_mm_add_epi32);
  PI(_mm_add_epi64);
  PI(_mm_sub_epi8);
  PI(_mm_sub_epi16);
  PI(_mm_sub_epi32);
  PI(_mm_sub_epi64);
  PI(_mm_mullo_epi16);
  PI(_mm_and_si128);
  PI(_mm_or_si128);
  PI(_mm_xor_si128);
  PI(_mm_andnot_si128);
  PI(_mm_cmpeq_epi8);
  PI(_mm_cmpeq_epi16);
  PI(_mm_cmpeq_epi32);
  PI(_mm_cmpgt_epi8);
  PI(_mm_cmpgt_epi16);
  PI(_mm_cmpgt_epi32);
  PI(_mm_cmplt_epi8);
  PI(_mm_cmplt_epi16);
  PI(_mm_cmplt_epi32);
  PI(_mm_adds_epi8);
  PI(_mm_adds_epi16);
  PI(_mm_adds_epu8);
  PI(_mm_adds_epu16);
  PI(_mm_subs_epi8);
  PI(_mm_subs_epi16);
  PI(_mm_subs_epu8);
  PI(_mm_subs_epu16);
  PI(_mm_avg_epu8);
  PI(_mm_avg_epu16);
  PI(_mm_madd_epi16);
  PI(_mm_max_epi16);
  PI(_mm_max_epu8);
  PI(_mm_min_epi16);
  PI(_mm_min_epu8);
  PI(_mm_mulhi_epi16);
  PI(_mm_mulhi_epu16);
  PI(_mm_mul_epu32);
  PI(_mm_sad_epu8);
  PI(_mm_packs_epi16);
  PI(_mm_packs_epi32);
  PI(_mm_packus_epi16);
  PI(_mm_unpackhi_epi8);
  PI(_mm_unpackhi_epi16);
  PI(_mm_unpackhi_epi32);
  PI(_mm_unpackhi_epi64);
  PI(_mm_unpacklo_epi8);
  PI(_mm_unpacklo_epi16);
  PI(_mm_unpacklo_epi32);
  PI(_mm_unpacklo_epi64);
  for (i = 0; i <= 70; i += 7) {
    volatile int count = i;
    __m128i      k     = _mm_cvtsi32_si128(count);

    printf("shift %d\n", i);
    V(_mm_sll_epi16(p, k));
    V(_mm_sll_epi32(p, k));
    V(_mm_sll_epi64(p, k));
    V(_mm_srl_epi16(p, k));
    V(_mm_srl_epi32(p, k));
    V(_mm_srl_epi64(p, k));
    V(_mm_sra_epi16(p, k));
    V(_mm_sra_epi32(p, k));
    V(_mm_slli_epi16(q, count));
    V(_mm_slli_epi32(q, count));
    V(_mm_slli_epi64(q, count));
    V(_mm_srli_epi16(q, count));
    V(_mm_srli_epi32(q, count));
    V(_mm_srli_epi64(q, count));
    V(_mm_srai_epi16(q, count));
    V(_mm_srai_epi32(q, count));
  }
  V(_mm_slli_si128(p, 3));
  V(_mm_srli_si128(p, 5));
  V(_mm_slli_si128(p, 16));
  V(_mm_bsrli_si128(p, 0));
  V(_mm_movemask_epi8(p));
  V(_mm_extract_epi16(p, 5));
  V(_mm_insert_epi16(p, -3, 6));
  V(_mm_shuffle_epi32(p, _MM_SHUFFLE(0, 1, 3, 2)));
  V(_mm_shufflelo_epi16(p, 0x1b));
  V(_mm_shufflehi_epi16(p, 0x4e));

  /* sse3, ssse3 */
  V(_mm_addsub_ps(a, b));
  V(_mm_addsub_pd(c, d));
  V(_mm_hadd_ps(a, b));
  V(_mm_hadd_pd(c, d));
  V(_mm_hsub_ps(a, b));
  V(_mm_hsub_pd(c, d));
  V(_mm_movehdup_ps(a));
  V(_mm_moveldup_ps(a));
  V(_mm_movedup_pd(c));
  V(_mm_loaddup_pd((const double *)bytes));
  V(_mm_lddqu_si128((const __m128i *)(bytes + 9)));
  V(_mm_abs_epi8(p));
  V(_mm_abs_epi16(p));
  V(_mm_abs_epi32(x));
  PI(_mm_hadd_epi16);
  PI(_mm_hadd_epi32);
  PI(_mm_hadds_epi16);
  PI(_mm_hsub_epi16);
  PI(_mm_hsub_epi32);
  PI(_mm_hsubs_epi16);
  PI(_mm_maddubs_epi16);
  PI(_mm_mulhrs_epi16);
  PI(_mm_shuffle_epi8);
  PI(_mm_sign_epi8);
  PI(_mm_sign_epi16);
  PI(_mm_sign_epi32);
  V(_mm_alignr_epi8(p, q, 5));
  V(_mm_alignr_epi8(p, q, 20));
  V(_mm_alignr_epi8(p, q, 32));

  /* sse4 */
  V(_mm_round_ps(b, _MM_FROUND_TO_NEAREST_INT));
  V(_mm_ceil_ps(b));
  V(_mm_floor_ps(b));
  V(_mm_ceil_pd(c));
  V(_mm_floor_pd(c));
  V(_mm_round_ss(a, b, _MM_FROUND_TO_ZERO));
  V(_mm_round_sd(c, d, _MM_FROUND_TO_ZERO));
  V(_mm_ceil_ss(a, b));
  V(_mm_floor_sd(d, c));
  V(_mm_dp_ps(a, b, 0x71));
  V(_mm_dp_pd(c, d, 0x31));
  V(_mm_mpsadbw_epu8(p, q, 5));
  V(_mm_blendv_epi8(p, q, x));
  V(_mm_blendv_ps(a, b, (__m128)p));
  V(_mm_blendv_pd(c, d, (__m128d)p));
  V(_mm_blend_epi16(p, q, 0x5a));
  V(_mm_blend_ps(a, b, 5));
  V(_mm_blend_pd(c, d, 2));
  PI(_mm_max_epi8);
  PI(_mm_max_epu16);
  PI(_mm_max_epi32);
  PI(_mm_max_epu32);
  PI(_mm_min_epi8);
  PI(_mm_min_epu16);
  PI(_mm_min_epi32);
  PI(_mm_min_epu32);
  PI(_mm_mul_epi32);
  PI(_mm_packus_epi32);
  PI(_mm_mullo_epi32);
  PI(_mm_cmpeq_epi64);
  PI(_mm_cmpgt_epi64);
  V(_mm_minpos_epu16(p));
  V(_mm_cvtepi8_epi16(p));
  V(_mm_cvtepi8_epi32(p));
  V(_mm_cvtepi8_epi64(p));
  V(_mm_cvtepi16_epi32(p));
  V(_mm_cvtepi16_epi64(p));
  V(_mm_cvtepi32_epi64(x));
  V(_mm_cvtepu8_epi16(p));
  V(_mm_cvtepu8_epi32(p));
  V(_mm_cvtepu8_epi64(p));
  V(_mm_cvtepu16_epi32(p));
  V(_mm_cvtepu16_epi64(p));
  V(_mm_cvtepu32_epi64(x));
  V(_mm_extract_epi8(p, 9));
  V(_mm_extract_epi32(p, 2));
  V(_mm_extract_ps(a, 1));
  V(_mm_extract_epi64(p, 1));
  V(_mm_insert_epi8(p, -5, 11));
  V(_mm_insert_epi32(p, vi[4], 3));
  V(_mm_insert_epi64(p, -13, 0));
  V(_mm_insert_ps(a, b, _MM_MK_INSERTPS_NDX(2, 1, 8)));
  V(_mm_testz_si128(p, q));
  V(_mm_testc_si128(p, p));
  V(_mm_testnzc_si128(p, q));
  V(_mm_test_all_ones(p));
  V(_mm_test_all_zeros(p, q));
  V(_mm_test_mix_ones_zeros(p, q));
  V(_mm_stream_load_si128((__m128i *)bytes));
  {
    __m128i hay  = _mm_loadu_si128((const __m128i *)"hello, world\0\0\0");
    __m128i want = _mm_loadu_si128((const __m128i *)"lo\0\0\0\0\0\0\0\0\0\0\0\0\0");
#define IMODE (_SIDD_UBYTE_OPS | _SIDD_CMP_EQUAL_ORDERED)
    V(_mm_cmpistri(want, hay, IMODE));
    V(_mm_cmpistrm(want, hay, _SIDD_CMP_EQUAL_ANY));
    V(_mm_cmpistra(want, hay, IMODE));
    V(_mm_cmpistrc(want, hay, IMODE));
    V(_mm_cmpistro(want, hay, IMODE));
    V(_mm_cmpistrs(want, hay, IMODE));
    V(_mm_cmpistrz(want, hay, IMODE));
    V(_mm_cmpestri(want, 2, hay, 12, IMODE));
    V(_mm_cmpestrm(want, 2, hay, 12, _SIDD_CMP_EQUAL_ANY));
    V(_mm_cmpestra(want, 2, hay, 12, IMODE));
    V(_mm_cmpestrc(want, 2, hay, 12, IMODE));
    V(_mm_cmpestro(want, 2, hay, 12, IMODE));
    V(_mm_cmpestrs(want, 2, hay, 12, IMODE));
    V(_mm_cmpestrz(want, 2, hay, 12, IMODE));
  }
  V(_mm_crc32_u8(vi[0], 0xab));
  V(_mm_crc32_u16(vi[0], 0xabcd));
  V(_mm_crc32_u32(vi[0], 0xabcdef01u));
  V(_mm_crc32_u64(vi[0], 0x0123456789abcdefULL));

  /* aes, the carryless product */
  V(_mm_aesenc_si128(p, q));
  V(_mm_aesenclast_si128(p, q));
  V(_mm_aesdec_si128(p, q));
  V(_mm_aesdeclast_si128(p, q));
  V(_mm_aesimc_si128(p));
  V(_mm_aeskeygenassist_si128(p, 0x1b));
  V(_mm_clmulepi64_si128(p, q, 0x10));

  /* the rest */
  V(_mm_popcnt_u32(vi[6]));
  V(_mm_popcnt_u64(0xf0f0f0f0f0ULL));
  V(__bsfd(vi[3]));
  V(__bsrd(vi[4]));
  V(__popcntd(vi[7]));
  V(_popcnt64(255));
  V(_bswap(vi[6]));
  V(__bsfq(1LL << 40));
  V(__bsrq(1LL << 40));
  V(_bswap64(0x0102030405060708LL));
  V(_rotl((unsigned)vi[6], 5));
  V(_rotr((unsigned)vi[6], 5));
  V(__rolq(3ULL, 63));
  V(__rorq(3ULL, 1));
  {
    unsigned           cpu;
    unsigned long long t0 = __rdtsc(), t1 = __rdtscp(&cpu);

    V(t1 > t0);
  }
  {
    void *m = _mm_malloc(100, 64);

    V((int)((unsigned long long)m % 64));
    _mm_free(m);
  }
  V(_MM_GET_ROUNDING_MODE());
  _MM_SET_ROUNDING_MODE(_MM_ROUND_DOWN);
  /* read anew, as a compiler may keep what it converted under the other mode */
  V(_mm_cvtps_epi32(_mm_setr_ps(vf[0], vf[1], vf[2], vf[3])));
  V(_MM_GET_ROUNDING_MODE());
  _MM_SET_ROUNDING_MODE(_MM_ROUND_NEAREST);
  _mm_sfence();
  _mm_lfence();
  _mm_mfence();
  _mm_pause();
  _mm_clflush(bytes);
  _mm_prefetch((char *)bytes, _MM_HINT_T0);
  return 0;
}
