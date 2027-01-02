/* the runtime of the compiler, which a link gets with no word of it: 128 bit division and the
 * complex multiply and divide that code of another compiler calls */
#include "t.h"

double _Complex __muldc3(double, double, double, double);
double _Complex __divdc3(double, double, double, double);
float _Complex __mulsc3(float, float, float, float);
long double _Complex __divxc3(long double, long double, long double, long double);

static volatile unsigned long long high = 5, divisor = 7;

int names(void);
int parts(void);
int folded(void);

int
main(void)
{
#ifdef __SIZEOF_INT128__
  unsigned __int128 n   = (unsigned __int128)high << 64 | 3;
  int               rem = 6;
#else
  unsigned long long n   = (unsigned long long)high << 32 | 3;
  int                rem = 2;
#endif
  double _Complex z;
  float _Complex f;
  long double _Complex l;
  double inf = __builtin_inf();

  CHECK(n / divisor * divisor + n % divisor == n && n % divisor == rem);
  z = __muldc3(1, 2, 3, 4);
  CHECK(__real__ z == -5 && __imag__ z == 10);
  z = __divdc3(-5, 10, 3, 4);
  CHECK(__real__ z == 1 && __imag__ z == 2);
  /* an infinite factor stays infinite, though the plain formulas give two nans */
  z = __muldc3(inf, inf, 1, 0);
  CHECK(__builtin_isinf(__real__ z) && __builtin_isinf(__imag__ z));
  z = __divdc3(1, 1, 0, 0);
  CHECK(__builtin_isinf(__real__ z));
  z = __divdc3(1, 1, inf, inf);
  CHECK(__real__ z == 0 && __imag__ z == 0);
  f = __mulsc3(1, 2, 3, 4);
  CHECK(__real__ f == -5 && __imag__ f == 10);
  l = __divxc3(-5, 10, 3, 4);
  CHECK(__real__ l == 1 && __imag__ l == 2);
  int r;

#ifndef __SIZEOF_INT128__
  return parts();
#else
  if ((r = names()) || (r = parts()))
    return r;
  return folded();
#endif
}

/* the parts of a complex number, which are objects where the number is one. a real number has them
 * too */
int
parts(void)
{
  double _Complex z = 0, w;
  double d          = 3, *p;

  __real__ z = 1;
  __imag__ z = 2;
  p          = &__imag__ z;
  *p += 4;
  CHECK(__real__ z == 1 && __imag__ z == 6 && __imag z == 6);
  w = z;
  CHECK(__real__(z + w) == 2 && __imag__(z + w) == 12);
  CHECK(__real__ __muldc3(1, 2, 3, 4) == -5);
  CHECK(__real__ d == 3 && __imag__ d == 0 && sizeof __imag__ d == sizeof(double));
  return 0;
}

#ifdef __SIZEOF_INT128__
/* the rest of the names, which other code calls */
typedef unsigned __int128 u128;
typedef __int128          s128;

u128         __udivti3(u128, u128);
u128         __umodti3(u128, u128);
s128         __divti3(s128, s128);
s128         __modti3(s128, s128);
double       __floatuntidf(u128);
float        __floattisf(s128);
u128         __fixunsdfti(double);
s128         __fixdfti(double);
extern void *__dso_handle;

int
names(void)
{
  u128 big = (u128)1 << 100;

  CHECK(__udivti3(big, 3) * 3 + __umodti3(big, 3) == big);
  CHECK(__divti3(-7, 2) == -3 && __modti3(-7, 2) == -1);
  /* a tie goes to even: 2^100 + 2^47 is half way between two doubles, and one more bit is past it
   */
  CHECK(__floatuntidf(big + ((u128)1 << 47)) == 0x1p100);
  CHECK(__floatuntidf(big + ((u128)1 << 47) + 1) == 0x1.0000000000001p100);
  CHECK(__floattisf(-((s128)1 << 90)) == -0x1p90f);
  CHECK(__fixunsdfti(0x1.8p100) == (u128)3 << 99);
  CHECK(__fixunsdfti(-0.5) == 0 && __fixdfti(-2.5) == -2);
  CHECK(&__dso_handle != 0);
  return 0;
}

/* constants of the compiler are folded in all their 128 bits, in code and in data */
typedef __int128 s128;

static u128   shifted  = (u128)3 << 99;
static u128   mixed[]  = {((u128)1 << 64) - 1, -(u128)2, (u128)0x1.8p100, 7};
static s128   quotient = -((s128)1 << 100) / 3;
static double asreal   = (u128)1 << 100;
static _Bool  truthy   = (u128)1 << 64;
static _Bool  two = 2, half = 0.5;

_Static_assert(((u128)1 << 64) != 0 && ((u128)1 << 64) && !(u128)0, "wide truth");
_Static_assert((((u128)1 << 70) >> 68) == 4, "wide shift");
_Static_assert(~(u128)0 > (u128)0xffffffffffffffffu && ~(s128)0 == -1, "wide complement");
_Static_assert(((s128)1 << 100) % 7 == 2 && -((s128)1 << 100) % 7 == -2, "wide remainder");
_Static_assert(
    (u128)0xffffffffffffffffu * 0xffffffffffffffffu == ((u128)0xfffffffffffffffeu << 64 | 1),
    "wide product"
);

int
folded(void)
{
  volatile int    hi = 99;
  volatile double r  = 0x1p100;

  CHECK(shifted == (u128)3 << hi);
  CHECK(
      mixed[0] == (u128)0xffffffffffffffffu && mixed[1] + 2 == 0 && mixed[2] == (u128)3 << hi
      && mixed[3] == 7
  );
  CHECK(quotient == -((s128)1 << (hi + 1)) / 3 && quotient < 0);
  CHECK(asreal == r && truthy == 1 && two == 1 && half == 1);
  CHECK(shifted != (u128)1 << 64 && ((u128)1 << 64 ? 1 : 0) == 1);
  return 0;
}
#endif
