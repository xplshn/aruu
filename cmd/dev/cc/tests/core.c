#include "t.h"

static int
div_tests(void)
{
  volatile int       a = -17, b = 5;
  volatile unsigned  u = 4000000000u;
  volatile long long l = -1234567890123LL;

  CHECK(a / b == -3);
  CHECK(a % b == -2);
  CHECK(a / 4 == -4);
  CHECK(a % 4 == -1);
  CHECK(u / 7 == 571428571u);
  CHECK(u % 7 == 3);
  CHECK(u / 8 == 500000000u);
  CHECK(l / 1000 == -1234567890LL);
  CHECK(l % 1000 == -123);
  return 0;
}

int
main(void)
{
  volatile char          c  = 100;
  volatile unsigned char uc = 200;
  volatile short         s  = -2;
  volatile unsigned      x  = 1;
  int                    r;

  CHECK(c + c == 200);
  CHECK((signed char)(c + c) == -56);
  CHECK(uc + uc == 400);
  CHECK((unsigned char)(uc + uc) == 144);
  CHECK(s >> 1 == -1);
  CHECK((unsigned short)s == 65534);
  CHECK(x << 31 == 0x80000000u);
  CHECK(-x == 0xffffffffu);
  CHECK(~x == 0xfffffffeu);
  CHECK(!x == 0);
  CHECK((long)-1 < 0);
  CHECK(-1 > 0u);
  CHECK(-1LL < 0u);
  CHECK(sizeof(long long) == 8);
  CHECK(1ULL << 63 >> 63 == 1);
  /* long ranks above int though as wide, and a signed type that cant hold the other gives its
   * unsigned one */
  CHECK(_Generic(0ul + 0, unsigned long: 1, default: 0));
  CHECK(_Generic(0ul << 2, unsigned long: 1, default: 0));
  CHECK(_Generic(0l + 0u, long: 8, unsigned long: 4, default: 0) == sizeof(long));
  CHECK(_Generic(0ul + 0ll, unsigned long long: 8, long long: 4, default: 0) == sizeof(long));
  r = div_tests();
  if (r)
    return r;
  return 0;
}
