/* ti_int128.c: what a compiler calls 128 bit division and the conversions between 128 bit integers
 * and floating point, by the names that the libraries it did not build call. none is written with
 * the operator or the cast it implements */
#include <float.h>
#include <math.h>
#include <stdint.h>

/* each program and library links its own copy, so none is exported for another to call */
#pragma GCC visibility push(hidden)

__extension__ typedef unsigned __int128 u128;
__extension__ typedef __int128          s128;

u128 __udivmodti4(u128 n, u128 d, u128 *rem);
u128 __udivti3(u128 n, u128 d);
u128 __umodti3(u128 n, u128 d);
s128 __divti3(s128 a, s128 b);
s128 __modti3(s128 a, s128 b);

/* the magnitude, which the lowest number has too as an unsigned one */
static u128
magnitude(s128 a)
{
  return a < 0 ? -(u128)a : (u128)a;
}

u128
__udivti3(u128 n, u128 d)
{
  return __udivmodti4(n, d, 0);
}

u128
__umodti3(u128 n, u128 d)
{
  u128 r;

  __udivmodti4(n, d, &r);
  return r;
}

s128
__divti3(s128 a, s128 b)
{
  u128 q = __udivmodti4(magnitude(a), magnitude(b), 0);

  return (s128)((a < 0) != (b < 0) ? -q : q);
}

s128
__modti3(s128 a, s128 b)
{
  u128 r;

  __udivmodti4(magnitude(a), magnitude(b), &r);
  return (s128)(a < 0 ? -r : r);
}

/* x to the nearest number of a format with that many bits of mantissa, ties to even. long double
 * holds every result exactly, so the narrower cast after it rounds nothing again */
static long double
rounded(u128 x, int bits)
{
  u128        rest, half;
  long double v;
  int         width, shift = 0;

  for (width = 0; width < 128 && x >> width; width++)
    ;
  if (width > bits) {
    shift = width - bits;
    rest  = x & (((u128)1 << shift) - 1);
    half  = (u128)1 << (shift - 1);
    x >>= shift;
    if (rest > half || (rest == half && (x & 1)))
      x++;
  }
  v = (long double)(uint64_t)(x >> 64) * 0x1p64L + (long double)(uint64_t)x;
  return ldexpl(v, shift);
}

/* a, truncated: zero for what is below one or not a number, all ones for what is too large */
static u128
fixed(long double a)
{
  uint64_t high;

  if (!(a >= 1))
    return 0;
  if (a >= 0x1p128L)
    return ~(u128)0;
  high = (uint64_t)(a / 0x1p64L);
  return (u128)high << 64 | (uint64_t)(a - (long double)high * 0x1p64L);
}

static s128
fixeds(long double a)
{
  u128 top = (u128)1 << 127, m = fixed(a < 0 ? -a : a);

  if (a < 0)
    return (s128)(m > top ? top : -m);
  return (s128)(m >= top ? top - 1 : m);
}

/* the letters of a format in these names: sf float, df double, xf the 80 bit one, tf the 128 bit
 * one */
#define CONVERSIONS(T, mant, floats, floatu, fixs, fixu)                                           \
  T    floats(s128 a);                                                                             \
  T    floatu(u128 a);                                                                             \
  s128 fixs(T a);                                                                                  \
  u128 fixu(T a);                                                                                  \
                                                                                                   \
  T floats(s128 a)                                                                                 \
  {                                                                                                \
    return a < 0 ? -(T)rounded(magnitude(a), mant) : (T)rounded(magnitude(a), mant);               \
  }                                                                                                \
  T floatu(u128 a)                                                                                 \
  {                                                                                                \
    return (T)rounded(a, mant);                                                                    \
  }                                                                                                \
  s128 fixs(T a)                                                                                   \
  {                                                                                                \
    return fixeds(a);                                                                              \
  }                                                                                                \
  u128 fixu(T a)                                                                                   \
  {                                                                                                \
    return fixed(a);                                                                               \
  }

CONVERSIONS(float, FLT_MANT_DIG, __floattisf, __floatuntisf, __fixsfti, __fixunssfti)
CONVERSIONS(double, DBL_MANT_DIG, __floattidf, __floatuntidf, __fixdfti, __fixunsdfti)
#if LDBL_MANT_DIG == 64
CONVERSIONS(long double, LDBL_MANT_DIG, __floattixf, __floatuntixf, __fixxfti, __fixunsxfti)
#elif LDBL_MANT_DIG == 113
CONVERSIONS(long double, LDBL_MANT_DIG, __floattitf, __floatuntitf, __fixtfti, __fixunstfti)
#endif
