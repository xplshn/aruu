/* "regparm", which only i386 has: a definition keeps what a declaration before it said */
#include "t.h"

#ifdef __i386__
#define R(n) __attribute__((__regparm__(n)))
#else
#define R(n)
#endif

struct three {
  int a, b, c;
};

R(3) int three(int, int, int);
long long    longs(int, long long, int) R(2);
struct three R(1) made(int, int);
R(0) int plain(int, int);
typedef R(3) int fn3(int, int, int);

int
three(int a, int b, int c)
{
  return a * 100 + b * 10 + c;
}
long long
longs(int a, long long b, int c)
{
  return a + b + c;
}
struct three
made(int a, int b)
{
  return (struct three){a, b, 7};
}
int
plain(int a, int b)
{
  return a * b;
}
static inline __attribute__((__always_inline__)) R(3) int small(int a, int b)
{
  return a - b;
}

int
main(void)
{
  fn3         *p = three;
  struct three s = made(8, 9);

  CHECK(three(4, 5, 6) == 456 && p(1, 2, 3) == 123);
  CHECK(longs(1, 5000000000LL, 2) == 5000000003LL);
  CHECK(s.a == 8 && s.b == 9 && s.c == 7);
  CHECK(plain(3, 4) == 12 && small(9, 4) == 5);
#ifdef __i386__
  CHECK(!__builtin_types_compatible_p(fn3, int(int, int, int)));
#endif
  return 0;
}
