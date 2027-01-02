/* complex.c: the multiply and divide of complex numbers, which a compiler calls where an operand
 * may be infinite or not a number. an infinity that the plain formulas turn into a nan is recovered
 * as the annex of the c standard on complex arithmetic gives it, and a divisor is scaled so that
 * its square neither overflows nor vanishes */
#include <float.h>
#include <math.h>
#include <stdint.h>

/* each program and library links its own copy, so none is exported for another to call */
#pragma GCC visibility push(hidden)

/* a part of an infinite number: one or zero, with the sign it had */
#define BOXED(x, s) copysign##s(isinf(x) ? 1 : 0, (x))
#define UNNAN(x, s) (isnan(x) ? copysign##s(0, (x)) : (x))

#define COMPLEXOPS(T, C, s, mul, div)                                                              \
  C mul(T a, T b, T c, T d);                                                                       \
  C div(T a, T b, T c, T d);                                                                       \
                                                                                                   \
  C mul(T a, T b, T c, T d)                                                                        \
  {                                                                                                \
    T   ac = a * c, bd = b * d, ad = a * d, bc = b * c;                                            \
    T   x = ac - bd, y = ad + bc;                                                                  \
    int again = 0;                                                                                 \
                                                                                                   \
    if (!isnan(x) || !isnan(y))                                                                    \
      return __builtin_complex(x, y);                                                              \
    if (isinf(a) || isinf(b)) {                                                                    \
      a     = BOXED(a, s);                                                                         \
      b     = BOXED(b, s);                                                                         \
      c     = UNNAN(c, s);                                                                         \
      d     = UNNAN(d, s);                                                                         \
      again = 1;                                                                                   \
    }                                                                                              \
    if (isinf(c) || isinf(d)) {                                                                    \
      c     = BOXED(c, s);                                                                         \
      d     = BOXED(d, s);                                                                         \
      a     = UNNAN(a, s);                                                                         \
      b     = UNNAN(b, s);                                                                         \
      again = 1;                                                                                   \
    }                                                                                              \
    /* finite operands whose products overflowed */                                                \
    if (!again && (isinf(ac) || isinf(bd) || isinf(ad) || isinf(bc))) {                            \
      a     = UNNAN(a, s);                                                                         \
      b     = UNNAN(b, s);                                                                         \
      c     = UNNAN(c, s);                                                                         \
      d     = UNNAN(d, s);                                                                         \
      again = 1;                                                                                   \
    }                                                                                              \
    if (again) {                                                                                   \
      x = (T)INFINITY * (a * c - b * d);                                                           \
      y = (T)INFINITY * (a * d + b * c);                                                           \
    }                                                                                              \
    return __builtin_complex(x, y);                                                                \
  }                                                                                                \
                                                                                                   \
  C div(T a, T b, T c, T d)                                                                        \
  {                                                                                                \
    T   scale = logb##s(fmax##s(fabs##s(c), fabs##s(d))), denom, x, y;                             \
    int e     = 0;                                                                                 \
                                                                                                   \
    if (isfinite(scale)) {                                                                         \
      e = (int)scale;                                                                              \
      c = scalbn##s(c, -e);                                                                        \
      d = scalbn##s(d, -e);                                                                        \
    }                                                                                              \
    denom = c * c + d * d;                                                                         \
    x     = scalbn##s((a * c + b * d) / denom, -e);                                                \
    y     = scalbn##s((b * c - a * d) / denom, -e);                                                \
    if (!isnan(x) || !isnan(y))                                                                    \
      return __builtin_complex(x, y);                                                              \
    if (denom == 0 && (!isnan(a) || !isnan(b))) {                                                  \
      x = copysign##s((T)INFINITY, c) * a;                                                         \
      y = copysign##s((T)INFINITY, c) * b;                                                         \
    } else if ((isinf(a) || isinf(b)) && isfinite(c) && isfinite(d)) {                             \
      a = BOXED(a, s);                                                                             \
      b = BOXED(b, s);                                                                             \
      x = (T)INFINITY * (a * c + b * d);                                                           \
      y = (T)INFINITY * (b * c - a * d);                                                           \
    } else if (isinf(scale) && scale > 0 && isfinite(a) && isfinite(b)) {                          \
      c = BOXED(c, s);                                                                             \
      d = BOXED(d, s);                                                                             \
      x = 0 * (a * c + b * d);                                                                     \
      y = 0 * (b * c - a * d);                                                                     \
    }                                                                                              \
    return __builtin_complex(x, y);                                                                \
  }

/* the names say the format: s single, d double, x the 80 bit one, t the 128 bit one */
COMPLEXOPS(float, float _Complex, f, __mulsc3, __divsc3)
COMPLEXOPS(double, double _Complex, , __muldc3, __divdc3)
#if LDBL_MANT_DIG == 64
COMPLEXOPS(long double, long double _Complex, l, __mulxc3, __divxc3)
#elif LDBL_MANT_DIG == 113
COMPLEXOPS(long double, long double _Complex, l, __multc3, __divtc3)
#endif

/* where long double is another format, __float128 is a type of its own, and no libm has its
 * functions */
#if defined(__SIZEOF_FLOAT128__) && LDBL_MANT_DIG != 113
/* not every compiler takes _Complex beside __float128 */
typedef _Complex float __attribute__((__mode__(__TC__))) complexq;

static __float128
powerq(int e)
{
  uint64_t   words[2] = {0, (uint64_t)(e + 16383) << 48};
  __float128 x;

  __builtin_memcpy(&x, words, sizeof x);
  return x;
}

static __float128
copysignq(__float128 x, __float128 sign)
{
  uint64_t to[2], from[2];

  __builtin_memcpy(to, &x, sizeof x);
  __builtin_memcpy(from, &sign, sizeof sign);
  to[1] = (to[1] & ~0ull >> 1) | (from[1] & 1ull << 63);
  __builtin_memcpy(&x, to, sizeof x);
  return x;
}

static __float128
fabsq(__float128 x)
{
  return copysignq(x, 0);
}

static __float128
fmaxq(__float128 a, __float128 b)
{
  return a > b || isnan(b) ? a : b;
}

static __float128
logbq(__float128 x)
{
  uint64_t words[2];
  int      e;

  if (isnan(x))
    return x;
  if (isinf(x))
    return fabsq(x);
  /* by a division, which raises what logb of zero raises */
  if (x == 0)
    return -1 / fabsq(x);
  __builtin_memcpy(words, &x, sizeof x);
  e = (int)(words[1] >> 48 & 0x7fff);
  if (e)
    return e - 16383;
  /* a denormal, scaled into the normal numbers first */
  x *= powerq(113);
  __builtin_memcpy(words, &x, sizeof x);
  return (int)(words[1] >> 48 & 0x7fff) - 16383 - 113;
}

static __float128
scalbnq(__float128 x, int n)
{
  /* the steps down stay above the denormals, so that the value is rounded once */
  for (; n > 16383; n -= 16383)
    x *= powerq(16383);
  for (; n < -16382; n += 16382 - 113)
    x *= powerq(-16382 + 113);
  return x * powerq(n);
}

COMPLEXOPS(__float128, complexq, q, __multc3, __divtc3)
#endif
