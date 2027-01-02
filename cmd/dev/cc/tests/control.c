#include "t.h"

static int
sw(int v)
{
  switch (v) {
    case 0:
      return 1;
    case 1:
      return 2;
    case 2:
    case 3:
      return 3;
    case 100:
      return 4;
    case -5:
      return 5;
    default:
      break;
  }
  return 0;
}

static int hits;

static int
hit(int v)
{
  hits++;
  return v;
}

_Noreturn void abort(void);

/* an arm that never returns is no way into what follows the conditional */
static char *
arm(int c, int d, char *p)
{
  return c ? (abort(), (char *)0) : d ? p + 1 : (abort(), (char *)0);
}

int
main(void)
{
  static char two[2];
  int         i, n;

  CHECK(sw(0) == 1 && sw(1) == 2 && sw(2) == 3 && sw(3) == 3);
  CHECK(sw(100) == 4 && sw(-5) == 5 && sw(7) == 0);
  CHECK(arm(0, 1, two) == two + 1);
  for (i = 0, n = 0; i < 100; i++) {
    if (i % 3 == 0)
      continue;
    if (i > 50)
      break;
    n += i;
  }
  CHECK(n == 867);
  i = 0;
  do
    i++;
  while (i < 10);
  CHECK(i == 10);
  i = 0;
again:
  if (++i < 5)
    goto again;
  CHECK(i == 5);
  hits = 0;
  CHECK((hit(0) && hit(1)) == 0 && hits == 1);
  CHECK((hit(1) || hit(0)) == 1 && hits == 2);
  CHECK((hit(1), hit(7)) == 7 && hits == 4);
  CHECK((i > 3 ? 10 : 20) == 10);
  return 0;
}
