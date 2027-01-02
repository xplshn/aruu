/* floating point exceptions */
#include <fenv.h>

#define CHECK(x)                                                                                   \
  do {                                                                                             \
    if (!(x))                                                                                      \
      return __LINE__ & 0xff;                                                                      \
  } while (0)
#define RAISED(e) (fetestexcept(FE_ALL_EXCEPT) == (e))
#define CLEAR()   feclearexcept(FE_ALL_EXCEPT)

static volatile float     sink;
static volatile double    dsink;
static volatile long long isink;

static void
force(float x)
{
  sink = x;
}

/* both branches add the same, and the way out before them adds nothing */
static float
roundup(float x, int whole, int negative)
{
  if (whole >= 0) {
    if (whole > 0)
      return x;
    force(x + 0x1p120f);
    x += 1;
  } else {
    force(x + 0x1p120f);
    x = negative ? -0.0f : 1;
  }
  return x;
}

static double
pick(double x, int c)
{
  return c ? x / 3 : x;
}

static long long
toint(double x, int c)
{
  return c ? (long long)x : 0;
}

int
main(void)
{
  volatile float  f = 1;
  volatile double d = 1, big = 1e300;
  volatile int    no = 0;
  double          r;

  CLEAR();
  sink = roundup(f, 1, 0);
  CHECK(RAISED(0));
  dsink = pick(d, no);
  CHECK(RAISED(0));
  isink = toint(big, no);
  CHECK(RAISED(0));

  /* constants */
  dsink = 0 / 0.0;
  CHECK(RAISED(FE_INVALID));
  CLEAR();
  dsink = 1 / 0.0;
  CHECK(RAISED(FE_DIVBYZERO));
  CLEAR();
  sink = 0x1p100f * 0x1p100f;
  CHECK(fetestexcept(FE_OVERFLOW));
  CLEAR();
  sink = 0x1p-100f * 0x1p-100f;
  CHECK(fetestexcept(FE_UNDERFLOW));
  CLEAR();
  r = 0x1p1023 * 2.0;
  CHECK(r > 0);
  CHECK(fetestexcept(FE_OVERFLOW));
  CLEAR();

  /* what raises nothing may be folded, and has its value */
  CHECK(1.0 / 4 == 0.25);
  CHECK((long long)-2.0 == -2);
  CHECK((unsigned)3.0f == 3u);
  CHECK(RAISED(0));
  return 0;
}
