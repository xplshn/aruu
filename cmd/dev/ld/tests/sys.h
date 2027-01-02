/* what a program without a libc needs to say something. machine.h is the
 * sys_TAG.h of the machine it is built for */

#include "machine.h"

static void
print(const char *s)
{
  long n = 0;

  while (s[n])
    ++n;
  sys3(SYS_WRITE, 1, (long)s, n);
}

static void
print_number(const char *what, long v)
{
  char  b[24];
  char *p = b + sizeof(b);

  *--p = '\0';
  *--p = '\n';
  do
    *--p = '0' + v % 10;
  while (v /= 10);
  print(what);
  print(p);
}
