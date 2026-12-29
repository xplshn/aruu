/* the extensions count a pointer to void or to a function in bytes */
#include "t.h"

static void
f(void)
{
}

int
main(void)
{
  char  buf[16];
  void *p = buf, *q;

  CHECK(sizeof(void) == 1 && sizeof(*p) == 1);
  q = p + 4;
  CHECK(q == buf + 4);
  q += 3;
  CHECK(q - p == 7);
  q = q - 2;
  p++;
  ++p;
  CHECK(q - p == 3 && p == buf + 2);
  p--;
  CHECK(p == buf + 1);
  CHECK((void *)f + 1 != (void *)f);
#ifdef __SIZEOF_INT128__
  CHECK(sizeof(__int128) == __SIZEOF_INT128__);
#endif
  return 0;
}
