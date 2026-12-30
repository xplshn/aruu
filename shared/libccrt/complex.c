/* complex.c: the multiply and divide of complex numbers, which a compiler calls where an operand may be infinite or not a
 * number. an infinity that the plain formulas turn into a nan is recovered as the annex of the c standard on complex
 * arithmetic gives it, and a divisor is scaled so that its square neither overflows nor vanishes */
#include <float.h>
#include <math.h>

/* each program and library links its own copy, so none is exported for another to call */
#pragma GCC visibility push(hidden)

/* a part of an infinite number: one or zero, with the sign it had */
#define BOXED(x, s)   copysign##s(isinf(x) ? 1 : 0, (x))
#define UNNAN(x, s)   (isnan(x) ? copysign##s(0, (x)) : (x))

#define COMPLEXOPS(T, s, mul, div)                                                                 \
  T _Complex mul(T a, T b, T c, T d);                                                              \
  T _Complex div(T a, T b, T c, T d);                                                              \
                                                                                                   \
  T _Complex mul(T a, T b, T c, T d)                                                               \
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
  T _Complex div(T a, T b, T c, T d)                                                               \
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
COMPLEXOPS(float, f, __mulsc3, __divsc3)
COMPLEXOPS(double, , __muldc3, __divdc3)
#if LDBL_MANT_DIG == 64
COMPLEXOPS(long double, l, __mulxc3, __divxc3)
#elif LDBL_MANT_DIG == 113
COMPLEXOPS(long double, l, __multc3, __divtc3)
#endif
