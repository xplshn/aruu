/* long double, where it is the extended format of the x87 */
#include <float.h>
#include <stdarg.h>
#include "t.h"

#if LDBL_MANT_DIG == 64

struct wrap {
  long double v;
};
struct two {
  long double a;
  int         b;
};

static long double g = 1.5L, tab[] = {1, 2.25L, -3.0L};
static struct two  st = {0x1.fffffffffffffffep0L, 7};

static long double
add(long double a, long double b)
{
  return a + b;
}
static struct wrap
box(struct wrap w, double d)
{
  w.v += d;
  return w;
}
static struct two
pair(struct two t)
{
  t.a *= 2;
  t.b++;
  return t;
}
static int
same(double d)
{
  return d == 0.1;
}

static long double
total(int n, ...)
{
  va_list     ap;
  long double s = 0;

  va_start(ap, n);
  while (n--)
    s += va_arg(ap, long double);
  va_end(ap);
  return s;
}

static int
mixed(int n, ...)
{
  va_list     ap;
  long        x;
  long double y;
  double      z;

  va_start(ap, n);
  x = va_arg(ap, long);
  y = va_arg(ap, long double);
  z = va_arg(ap, double);
  va_end(ap);
  return x == 3 && y == 4.5L && z == 0.5;
}

static int
arith(void)
{
  volatile long double a = 7, b = 2, tiny = 0x1p-62L, one = 1;
  long double          x;

  CHECK(a + b == 9);
  CHECK(a - b == 5);
  CHECK(b - a == -5);
  CHECK(a * b == 14);
  CHECK(a / b == 3.5L);
  CHECK(-a == -7);
  CHECK(one + tiny != one);
  CHECK((double)(one + tiny) == 1.0);
  CHECK(a > b && b < a && a >= a && b <= b && a != b);
  CHECK(!(a < b) && !(b > a) && !(a == b));
  x = a;
  x += 3;
  CHECK(x == 10);
  x /= 4;
  CHECK(x == 2.5L);
  CHECK(x++ == 2.5L);
  CHECK(x == 3.5L);
  CHECK(--x == 2.5L);
  CHECK(x-- == 2.5L && x == 1.5L);
  CHECK(x ? 1 : 0);
  x = 0;
  CHECK(!x);
  return 0;
}

static int
nans(void)
{
  volatile long double z = 0, n;

  n = z / z;
  CHECK(!(n == n));
  CHECK(n != n);
  CHECK(!(n < 1) && !(n > 1) && !(n <= 1) && !(n >= 1));
  return 0;
}

static int
conversions(void)
{
  volatile int                i   = -5;
  volatile unsigned           u   = 4000000000u;
  volatile long long          l   = -0x7000000000000001LL;
  volatile unsigned long long big = 0xfedcba9876543210ull, small = 12;
  volatile float              f = 1.25f;
  volatile double             d = 0.1;
  volatile long double        x;
  volatile _Bool              t = 1;
  volatile char               c = -3;

  x = i;
  CHECK(x == -5);
  CHECK((int)x == -5);
  x = u;
  CHECK(x == 4000000000.0L);
  CHECK((unsigned)x == 4000000000u);
  x = l;
  CHECK((long long)x == -0x7000000000000001LL);
  x = big;
  CHECK(x == 0xfedcba9876543210p0L);
  CHECK((unsigned long long)x == 0xfedcba9876543210ull);
  x = small;
  CHECK((unsigned long)x == 12);
  x = 2.9L;
  CHECK((int)x == 2 && (long)x == 2 && (unsigned long)x == 2);
  x = -2.9L;
  CHECK((int)x == -2 && (long)x == -2);
  x = f;
  CHECK(x == 1.25L && (float)x == 1.25f);
  x = d;
  CHECK(x == (long double)0.1 && x != 0.1L && same(x));
  x = t;
  CHECK(x == 1);
  x = c;
  CHECK(x == -3 && (char)x == -3);
  x = 0.5L;
  CHECK((_Bool)x);
  return 0;
}

static int
passing(void)
{
  struct wrap w = {1}, arr[2] = {{2}, {3}};
  struct two  t                               = {3, 4};
  long double (*fn)(long double, long double) = add;

  CHECK(add(1, 2) == 3);
  CHECK(fn(g, tab[1]) == 3.75L);
  CHECK(tab[0] + tab[2] == -2);
  CHECK(box(w, 2.5).v == 3.5L && w.v == 1);
  CHECK(box(arr[1], 1).v == 4);
  t = pair(t);
  CHECK(t.a == 6 && t.b == 5);
  CHECK(st.a == 0x1.fffffffffffffffep0L && st.b == 7 && st.a != 2);
  CHECK(total(3, 1.0L, g, tab[2]) == -0.5L);
  CHECK(total(9, 1.0L, 1.0L, 1.0L, 1.0L, 1.0L, 1.0L, 1.0L, 1.0L, 1.0L) == 9);
  CHECK(mixed(0, 3L, 4.5L, 0.5));
  /* the ten bytes of the x87, padded as each machine aligns them */
  CHECK(sizeof(long double) == (sizeof(void *) == 4 ? 12 : 16));
  CHECK(_Alignof(long double) == (sizeof(void *) == 4 ? 4 : 16));
  return 0;
}

#ifdef __x86_64__
static long double
root(long double x)
{
  __asm__("fsqrt" : "+t"(x));
  return x;
}

static long double
rest(long double x, long double y)
{
  unsigned short fpsr;

  do
    __asm__("fprem; fnstsw %%ax" : "+t"(x), "=a"(fpsr) : "u"(y));
  while (fpsr & 0x400);
  return x;
}

static int
constraints(void)
{
  volatile long double v = 16, w = 7;
  volatile double      d = -2.5, e;
  long long            q = 0;
  long                 n;
  float                f = 1.5f, g;
  double               t, x = d;

  CHECK(root(v) == 4);
  CHECK(root(v * 4) == 8);
  CHECK(rest(v, w) == 2);
  __asm__("fistpll %0" : "=m"(q) : "t"(v + 1) : "st");
  CHECK(q == 17);
  __asm__("cvtsd2si %1, %0" : "=r"(n) : "x"(d));
  CHECK(n == -2);
  /* clears the sign bit, with one register for both outputs of a mask */
  __asm__("pcmpeqd %0, %0" : "=x"(t));
  __asm__("psrlq $1, %0" : "+x"(t));
  __asm__("andps %1, %0" : "+x"(x) : "x"(t));
  CHECK(x == 2.5);
  __asm__("sqrtss %1, %0" : "=x"(g) : "0"(f * 6));
  CHECK(g == 3);
  e = d;
  __asm__ volatile("" : : "X"(e));
  __asm__("addsd %1, %0" : "+x"(x) : "x"(e));
  CHECK(x == 0);
  return 0;
}
#else
static int
constraints(void)
{
  return 0;
}
#endif

static int
imaginary(void)
{
  double _Complex d      = 2 + 3.0i;
  long double _Complex l = 1.5Li * 2;
  float _Complex f       = __builtin_complex(1.0f, -1.0f);
  double      *p         = (double *)&d;
  long double *q         = (long double *)&l;
  float       *r         = (float *)&f;

  CHECK(p[0] == 2 && p[1] == 3);
  d *= 1.0fi;
  CHECK(p[0] == -3 && p[1] == 2);
  CHECK(q[0] == 0 && q[1] == 3);
  CHECK(r[0] == 1 && r[1] == -1);
  return 0;
}

static int
mix(void)
{
  double _Complex d = 2;
  float _Complex f  = 3;
  int i;

  i = d * f;
  CHECK(i == 6);
  d += f;
  CHECK(d == 5);
  CHECK((i ? d : 1.0) == 5);
  return 0;
}

static int
complexes(void)
{
  long double _Complex a, b, c;
  long double *p = (long double *)&c;

  a = 3;
  b = 4;
  c = a + b;
  CHECK(p[0] == 7 && p[1] == 0);
  c = a * b - b / a;
  CHECK(p[0] > 10.66L && p[0] < 10.67L && p[1] == 0);
  CHECK(c == c && !(a == b) && a != b);
  CHECK((long double)c == p[0]);
  /* a real operand is taken as complex */
  c = a * 2 + 1.5;
  CHECK(p[0] == 7.5L && p[1] == 0);
  c = 1;
  c += a;
  CHECK(c == 4 && p[0] == 4);
  CHECK(mix() == 0);
  CHECK(imaginary() == 0);
  CHECK(constraints() == 0);
  return 0;
}

int
main(void)
{
  int r;

  if ((r = arith()) || (r = nans()) || (r = conversions()) || (r = passing()))
    return r;
  return complexes();
}
#else
int
main(void)
{
  return 0;
}
#endif
