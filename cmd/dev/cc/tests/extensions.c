/* what a header finds out of a compiler that says it is gcc */
#include <assert.h>
#include <iso646.h>
#include <limits.h>
#include <string.h>
#include "t.h"

#if !defined __GNUC__ || !defined __ELF__ && !defined __APPLE__
#error no extensions
#endif

struct __attribute__((__packed__)) p {
  char c;
  int  i;
};

int renamed(int);
int renamed(int) __asm__("real_name");
int
real_name(int x)
{
  return x + 1;
}

int
main(void)
{
  CHECK(sizeof(struct p) == 5);
  CHECK(renamed(1) == 2);
  CHECK(not strcmp(__FUNCTION__, "main") and not strcmp(__PRETTY_FUNCTION__, __func__));
  CHECK(INT_MAX == 2147483647 and LLONG_MIN < 0 and CHAR_BIT == 8);
  assert(INT_MIN < 0);
  return 0;
}
