/* case ranges of the extensions */
#include "t.h"

static int
kind(int c)
{
  switch (c) {
    case '0' ... '9':
      return 1;
    case 'a' ... 'z':
    case 'A' ... 'Z':
      return 2;
    case '_':
      return 3;
    case -5 ... 5:
      return 4;
    case -100:
      return 5;
    case 1000 ... 0x7fffffff:
      return 6;
    default:
      return 0;
  }
}

static int
wide(unsigned long x)
{
  switch (x) {
    case 0 ... 9:
      return 1;
    case 0x100000000ul ... 0xfffffffffffffffful:
      return 2;
    default:
      return 0;
  }
}

static int
low(signed char x)
{
  switch (x) {
    case -128 ... -1:
      return -1;
    case 0:
      return 0;
    case 1 ... 127:
      return 1;
  }
  return 9;
}

int
main(void)
{
  int i;

  CHECK(kind('0') == 1 && kind('9') == 1 && kind('m') == 2 && kind('Z') == 2 && kind('_') == 3);
  CHECK(kind(-5) == 4 && kind(0) == 4 && kind(5) == 4 && kind(6) == 0 && kind(-6) == 0);
  CHECK(kind(-100) == 5 && kind(1000) == 6 && kind(0x7fffffff) == 6 && kind(999) == 0);
  CHECK(wide(0) == 1 && wide(9) == 1 && wide(10) == 0);
  CHECK(wide(0x100000000ul) == 2 && wide(-1ul) == 2 && wide(0xfffffffful) == 0);
  for (i = -128; i < 128; i++)
    CHECK(low(i) == (i < 0 ? -1 : i > 0));
  return 0;
}
