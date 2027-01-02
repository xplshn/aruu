/* long double where it is binary128, as cc passes and returns it: quadcheck.c, which clang
 * compiles, calls each of these and is called back */
#include <stdarg.h>

typedef long double q;
struct pair {
  int k;
  q   x;
};

extern q take(int, q, struct pair, _Complex long double, double, q);

/* a constant with the q suffix, which is a long double here: one third, with all 112 bits */
q
third(void)
{
  return 0x1.5555555555555555555555555555p-2q;
}

q
quotient(q a, q b)
{
  return a / b;
}

struct pair
bump(struct pair p)
{
  p.k++;
  p.x += 1;
  return p;
}

_Complex long double
turned(_Complex long double z)
{
  return __builtin_complex(__imag__ z, __real__ z);
}

q
sum(int n, ...)
{
  va_list ap;
  q       s = 0;

  va_start(ap, n);
  while (n--) {
    s += va_arg(ap, int);
    s += va_arg(ap, q);
  }
  va_end(ap);
  return s;
}

/* past every register */
q
last(q a, q b, q c, q d, q e, q f, q g, q h, int k, q i, q j)
{
  return a + b + c + d + e + f + g + h + k + i * 100 + j * 1000;
}

q
out(q x)
{
  struct pair p = {3, x};

  return take(1, x, p, __builtin_complex(x, x + 1), 0.5, x * 2);
}
