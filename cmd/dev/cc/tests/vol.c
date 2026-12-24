/* volatile objects are read and written as the source says */
#include "t.h"

struct pair {
  long a, b;
};

struct dev {
  unsigned       status : 3, mode : 5;
  int            reg[4];
  volatile short data;
};

volatile int       seen;
volatile struct dev dev;
static volatile long ticks;

int
main(void)
{
  volatile int          x = 1, *p = &x;
  volatile struct pair  vp = {3, 4};
  struct pair           plain;
  volatile _Bool        b = 0;
  int                   i;

  *p = 2;
  x++;
  x += 3;
  CHECK(x == 6);
  CHECK(x++ == 6 && *p == 7);
  dev.status = 5;
  dev.mode   = 17;
  CHECK(dev.status == 5 && dev.mode == 17);
  dev.reg[2] = 9;
  dev.data   = -2;
  CHECK(dev.reg[2] == 9 && dev.data == -2);
  for (i = 0; i < 100; i++)
    seen = i, ticks += seen;
  CHECK(ticks == 4950);
  plain = vp;
  CHECK(plain.a == 3 && plain.b == 4);
  plain.a = 8;
  vp      = plain;
  CHECK(vp.a == 8 && vp.b == 4);
  b = 1;
  CHECK(b);
  return 0;
}
