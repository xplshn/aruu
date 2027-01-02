/* the 128 bit type, __float128 of the x86 and long double where that is binary128: every value
 * below is the one the system compiler gives for this program too */
#include <float.h>
#include <stdarg.h>
#include "../t.h"

#if LDBL_MANT_DIG == 113
typedef long double q;
#define Q(x)   x##L
#define QINF() __builtin_infl()
#define QNAN() __builtin_nanl("")
#define QMAX() __builtin_huge_vall()
#else
typedef __float128 q;
#define Q(x)   x##q
#define QINF() __builtin_infq()
#define QNAN() __builtin_nanq("")
#define QMAX() __builtin_huge_valq()
#endif
typedef _Complex float __attribute__((mode(TC))) qc;
struct pair {
  int k;
  q   x, y;
};

static q       third = Q(1.0) / 3, huge_ = Q(0x1p16000), tiny = Q(0x1p-16494);
static q       table[] = {1, -2.5, 3.25L, 4.125f, Q(0.1)};
static const q minus   = -Q(0.0);
static int folded = (Q(1.0) / 3 > 0.333333333333333333L) + 2 * (Q(1.0) / 3 < 0.333333333333333334L);

static int
is(q x, unsigned long long hi, unsigned long long lo)
{
  unsigned long long w[2];

  __builtin_memcpy(w, &x, sizeof w);
  return w[0] == lo && w[1] == hi;
}

static q
sum(int n, ...)
{
  va_list ap;
  q       s = 0;

  va_start(ap, n);
  while (n--) {
    s += va_arg(ap, q);
    s += va_arg(ap, int);
  }
  va_end(ap);
  return s;
}

static struct pair
swap(struct pair p)
{
  q t = p.x;

  p.x = p.y;
  p.y = t;
  return p;
}

static q
seventh(q a, q b, q c, q d, q e, q f, q g, q h, q i, q j)
{
  return a + b + c + d + e + f + g - h - i - j;
}

int
main(void)
{
  volatile q      one = 1, three = 3, zero = 0, x;
  volatile double d   = 0.1;
  struct pair     p   = {7, 2, 5};
  q               inf = QINF(), nan = QNAN(), y;
  qc              z, w;

  CHECK(sizeof(q) == 16 && _Alignof(q) == 16 && sizeof(qc) == 32);
  /* literals and initializers, rounded once from all of their digits */
  CHECK(is(third, 0x3ffd555555555555ull, 0x5555555555555555ull));
  CHECK(is(Q(0.1), 0x3ffb999999999999ull, 0x999999999999999aull));
  CHECK(is(
      Q(1.18973149535723176508575932662800702e4932), 0x7ffeffffffffffffull, 0xffffffffffffffffull
  ));
  CHECK(is(Q(6.475175119438025110924438958227646552e-4966), 0, 1));
  CHECK(is(Q(1e5000), 0x7fff000000000000ull, 0) && is(Q(1e-5000), 0, 0));
  CHECK(is(tiny, 0, 1) && is(huge_, 0x7e7f000000000000ull, 0));
  CHECK(
      is(table[1], 0xc000400000000000ull, 0) && table[3] == Q(4.125)
      && is(table[4], 0x3ffb999999999999ull, 0x999999999999999aull)
  );
  CHECK(is(minus, 0x8000000000000000ull, 0));
  CHECK(folded == 3);
  /* arithmetic */
  x = one / three;
  CHECK(x == third);
  CHECK(is(x + x, 0x3ffe555555555555ull, 0x5555555555555555ull));
  CHECK(x * three == 1 && x - x == 0 && -x < zero);
  CHECK(one / zero == inf && -one / zero == -inf);
  y = x;
  y += 1;
  y -= x;
  y *= three;
  y /= 3;
  CHECK(y == 1 && ++y == 2 && y++ == 2 && y == 3 && --y == 2);
  CHECK(seventh(1, 2, 3, 4, 5, 6, 7, 8, 9, 10) == 1);
  CHECK(sum(3, (q)0.25, 1, (q)2, 3, (q)4.5, 5) == Q(15.75));
  p = swap(p);
  CHECK(p.k == 7 && p.x == 5 && p.y == 2);
  /* comparisons, and a nan that is unordered */
  x = nan;
  CHECK(x != x && !(x == x) && !(x < one) && !(x > one) && !(x <= one) && !(x >= one));
  CHECK(
      __builtin_isunordered(x, one) && !__builtin_isless(x, one) && !__builtin_islessgreater(one, x)
  );
  CHECK(__builtin_isless(one, three) && __builtin_isgreaterequal(three, one));
  CHECK(!zero && !(-zero) && (one ? 2 : 3) == 2 && (_Bool)x == 1 && (_Bool)(q)zero == 0);
  /* conversions */
  x = d;
  CHECK(is(x, 0x3ffb999999999999ull, 0xa000000000000000ull) && (double)x == d && (float)x == 0.1f);
  CHECK((long double)third == 1.0L / 3 && (double)third == 1.0 / 3);
  x = -7.75;
  CHECK((int)x == -7 && (long long)x == -7 && (char)-x == 7 && (short)x == -7);
  x = 4e9;
  CHECK((unsigned)x == 4000000000u);
  x = 0x1p63;
  CHECK((unsigned long long)x == 1ull << 63);
  x = 0xffffffffffffffffull;
  CHECK(is(x, 0x403effffffffffffull, 0xfffe000000000000ull));
  x = -(long long)5;
  CHECK(x == -5);
#ifdef __SIZEOF_INT128__
  x = (__int128)1 << 100;
  CHECK(
      x == Q(0x1p100) && (__int128)x == (__int128)1 << 100 && (__int128)-x == -((__int128)1 << 100)
  );
  CHECK((unsigned __int128)(q)3 == 3);
#endif
  CHECK((int)Q(2.5) == 2 && (double)(Q(1.0) / 4) == 0.25);
  /* the builtins */
  CHECK(QMAX() == inf && __builtin_isinf(inf) && __builtin_isinf_sign(-inf) == -1);
  CHECK(
      __builtin_isnan(nan) && !__builtin_isfinite(inf) && __builtin_isfinite(third)
      && !__builtin_isnormal(tiny)
  );
  CHECK(__builtin_signbit(minus) && !__builtin_signbit(third) && __builtin_signbit(-one));
  x = -third;
#if LDBL_MANT_DIG != 113
  CHECK(__builtin_fabsq(x) == third && __builtin_copysignq(one, x) == -1);
#endif
  CHECK(
      __builtin_fpclassify(1, 2, 3, 4, 5, x) == 3 && __builtin_fpclassify(1, 2, 3, 4, 5, tiny) == 4
  );
  CHECK(
      __builtin_fpclassify(1, 2, 3, 4, 5, zero) == 5
      && __builtin_fpclassify(1, 2, 3, 4, 5, nan) == 1
  );
  CHECK(
      __builtin_classify_type(x) == 8 && __builtin_classify_type(z) == 9
      && __builtin_classify_type(p) == 12
  );
  /* the same questions of the other types, in their own precision */
  {
    volatile float       f = 1e-40f;
    volatile double      g = 0x1p-1060;
    volatile long double l = 1e4000L;

    CHECK(!__builtin_isnormal(f) && !__builtin_isnormal(g) && __builtin_isnormal(l));
    CHECK(!__builtin_isinf(l) && __builtin_isfinite(l) && __builtin_isinf_sign(l * l) == 1);
    CHECK(
        __builtin_fpclassify(1, 2, 3, 4, 5, f) == 4 && __builtin_fpclassify(1, 2, 3, 4, 5, l) == 3
    );
    CHECK(__builtin_isinf(1e300 * 1e300) && !__builtin_isnan(1.0));
  }
  /* complex */
  z = __builtin_complex(one, (q)2);
  w = __builtin_complex((q)4, (q)4);
  z = z * w;
  CHECK(__real__ z == -4 && __imag__ z == 12);
  z = z / w;
  CHECK(__real__ z == 1 && __imag__ z == 2);
  z += 1;
  CHECK(__real__ z == 2 && __imag__ z == 2);
  w = z++;
  --z;
  ++z;
  CHECK(__real__ w == 2 && __imag__ w == 2 && __real__ z == 3);
  z--;
  CHECK(__real__ z == 2 && z == w && z != third && -__imag__ z == -2);
  return 0;
}
