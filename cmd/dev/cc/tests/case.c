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
wide(unsigned long long x)
{
  switch (x) {
    case 0 ... 9:
      return 1;
    case 0x100000000ull ... 0xffffffffffffffffull:
      return 2;
    default:
      return 0;
  }
}

/* a case is converted to the type of what is switched on */
static int
cut(unsigned x)
{
  switch (x) {
    case 0x100000005ull:
      return 1;
    default:
      return 0;
  }
}

static int
low(signed char x)
{
  switch (x) {
    case -128 ... - 1:
      return -1;
    case 0:
      return 0;
    case 1 ... 127:
      return 1;
  }
  return 9;
}

/* an __int128 is an address to the back end, so its switch compares the words, not that address */
#ifdef __SIZEOF_INT128__
static int
huge(__int128 v)
{
  switch (v) {
    case -5 ... - 1:
      return 1;
    case 7:
      return 2;
    case 100 ... 200:
      return 3;
    default:
      return 0;
  }
}

static int
huge_unsigned(unsigned __int128 v)
{
  switch (v) {
    case 3:
      return 1;
    case 0x8000000000000000ull ... 0xffffffffffffffffull:
      return 2;
    default:
      return 0;
  }
}
#endif

int
main(void)
{
  int i;

  CHECK(kind('0') == 1 && kind('9') == 1 && kind('m') == 2 && kind('Z') == 2 && kind('_') == 3);
  CHECK(kind(-5) == 4 && kind(0) == 4 && kind(5) == 4 && kind(6) == 0 && kind(-6) == 0);
  CHECK(kind(-100) == 5 && kind(1000) == 6 && kind(0x7fffffff) == 6 && kind(999) == 0);
  CHECK(wide(0) == 1 && wide(9) == 1 && wide(10) == 0);
  CHECK(cut(5) == 1);
  CHECK(wide(0x100000000ull) == 2 && wide(-1ull) == 2 && wide(0xffffffffull) == 0);
  for (i = -128; i < 128; i++)
    CHECK(low(i) == (i < 0 ? -1 : i > 0));
#ifdef __SIZEOF_INT128__
  CHECK(
      huge(-1) == 1 && huge(-5) == 1 && huge(-6) == 0 && huge(7) == 2 && huge(150) == 3
      && huge(201) == 0
  );
  /* the low word of these is a case value, their high word says they are not that value */
  CHECK(
      huge(((__int128)1 << 64) + 7) == 0 && huge(((__int128)1 << 64) - 1) == 0
      && huge(-((__int128)1 << 64) + 7) == 0
  );
  CHECK(huge_unsigned(3) == 1 && huge_unsigned(((unsigned __int128)1 << 64) + 3) == 0);
  CHECK(huge_unsigned(0xffffffffffffffffull) == 2 && huge_unsigned((unsigned __int128)-1) == 0);
#endif
  return 0;
}
