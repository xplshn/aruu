/* a program that is put anywhere and holds no address to adjust */

#include "sys.h"

static int
twice(int v)
{
  return 2 * v;
}

static int
start(void)
{
  static const char name[]   = "pie ";
  int (*volatile pick)(int)  = twice;
  const char *volatile words = name;

  print_number(words, pick(21));
  return 0;
}

void
_start(void)
{
  int r = start();

  sys3(SYS_EXIT, r, 0, 0);
  __builtin_unreachable();
}
