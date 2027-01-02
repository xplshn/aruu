/* complex numbers in constants, where the compiler works them out, and as conditions */
#include <complex.h>

#define CHECK(x)                                                                                   \
  do {                                                                                             \
    if (!(x))                                                                                      \
      return __LINE__ & 255 ? __LINE__ & 255 : 1;                                                  \
  } while (0)
#define IS(z, re, im) (__real__(z) == (re) && __imag__(z) == (im))

static double _Complex z      = 3.0 + 4.0 * I;
static float _Complex w[4]    = {CMPLXF(1, 2), -I, (1 + 2 * I) / (3 - I), (2 + I) * (1 - 3 * I)};
static long double _Complex l = 2.0L * I * I + 5;
static struct {
  char c;
  double _Complex z;
} held             = {1, 7 - I};
static double real = (double)(7 + 9 * I);
static int    same = (1 + I) * (1 - I) == 2, other = I != I;
static _Bool  nonzero = I;

static int
constants(void)
{
  volatile float _Complex a = 1 + 2 * I, b = 3 - I;
  float _Complex q = a / b;

  CHECK(IS(z, 3, 4));
  CHECK(IS(w[0], 1, 2) && IS(w[1], 0, -1) && IS(w[3], 5, -5));
  /* as the program divides it when it runs */
  CHECK(IS(w[2], __real__ q, __imag__ q));
  CHECK(IS(l, 3, 0));
  CHECK(held.c == 1 && IS(held.z, 7, -1));
  CHECK(real == 7 && same == 1 && other == 0 && nonzero == 1);
  return 0;
}

static int
conditions(void)
{
  volatile double _Complex none = 0, one = I;
  _Bool b = one;
  int   n = 0;

  CHECK(b);
  if (none)
    n += 1;
  if (one)
    n += 2;
  n += !none ? 4 : 0;
  n += one && 1 ? 8 : 0;
  n += none || 0 ? 16 : 0;
  while (none)
    return 1;
  for (; one; one = 0)
    n += 32;
  CHECK(n == 46);
  return 0;
}

int
main(void)
{
  int r;

  if ((r = constants()) || (r = conditions()))
    return r;
  return 0;
}
