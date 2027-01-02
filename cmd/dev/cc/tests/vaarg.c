/* va_arg of aggregates, more of each shape than there are registers */
#include <stdarg.h>
#include "t.h"

struct pair {
  int a, b;
};
struct wide {
  long a, b;
};
struct reals {
  double a, b;
};
struct mixed {
  long   a;
  double b;
};
struct floats {
  float v[3];
};
struct large {
  char v[40];
};
union either {
  double d;
  long   l;
};

#define ROUNDS 4

/* the widest integer there is, whose halves hold 14 and 15 */
#ifdef __SIZEOF_INT128__
typedef __int128 widest;
#else
typedef long long widest;
#endif
#define HALF (sizeof(widest) * 4)

static long
check(int rounds, ...)
{
  va_list ap;
  long    sum = 0;
  int     i;

  va_start(ap, rounds);
  for (i = 0; i < rounds; i++) {
    struct pair   p = va_arg(ap, struct pair);
    struct mixed  m = va_arg(ap, struct mixed);
    struct wide   w = va_arg(ap, struct wide);
    struct reals  r = va_arg(ap, struct reals);
    struct floats f = va_arg(ap, struct floats);
    struct large  l = va_arg(ap, struct large);
    union either  e = va_arg(ap, union either);
    widest        q = va_arg(ap, widest);
    double        d = va_arg(ap, double);

    sum += p.a + p.b + m.a + (long)m.b + w.a + w.b + (long)(r.a + r.b);
    sum += (long)(f.v[0] + f.v[1] + f.v[2]) + l.v[0] + l.v[39] + e.l;
    sum += (long)(q >> HALF) + (long)q + (long)d + va_arg(ap, struct pair).b;
    /* what was fetched is a copy */
    l.v[0] = 100;
  }
  va_end(ap);
  return sum;
}

int
main(void)
{
  struct pair   p = {1, 2};
  struct mixed  m = {3, 4};
  struct wide   w = {5, 6};
  struct reals  r = {7, 8};
  struct floats f = {{9, 10, 11}};
  struct large  l = {{12}};
  union either  e = {.l = 13};
  widest        q = ((widest)14 << HALF) + 15;

  l.v[39] = 16;
#define ROUND p, m, w, r, f, l, e, q, 17.0, p
  CHECK(check(ROUNDS, ROUND, ROUND, ROUND, ROUND) == ROUNDS * 155);
  CHECK(l.v[0] == 12);
  return 0;
}
