#include <stdarg.h>
#include "t.h"

struct big {
  long a, b, c;
};
struct mix {
  double d;
  int    i;
};

static int
sum(int n, ...)
{
  va_list ap, aq;
  int     s = 0, i;

  va_start(ap, n);
  va_copy(aq, ap);
  for (i = 0; i < n; i++)
    s += va_arg(ap, int);
  for (i = 0; i < n; i++)
    s += va_arg(aq, int);
  va_end(ap);
  va_end(aq);
  return s;
}

static double
fsum(const char *fmt, ...)
{
  va_list ap;
  double  s = 0;

  va_start(ap, fmt);
  for (; *fmt; fmt++)
    if (*fmt == 'd')
      s += va_arg(ap, double);
    else if (*fmt == 'l')
      s += va_arg(ap, long);
    else
      s += va_arg(ap, struct mix).i;
  va_end(ap);
  return s;
}

static struct big
mk(long a)
{
  struct big r = {a, a * 2, a * 3};
  return r;
}

static long
many(int a, int b, int c, int d, int e, int f, int g, int h, float x, double y)
{
  return a + 10 * b + 100 * c + d + e + f + 1000 * g + 10000 * h + (long)x + (long)y;
}

static int
fact(int n)
{
  return n ? n * fact(n - 1) : 1;
}
static int
twice(int (*f)(int), int v)
{
  return f(f(v));
}
static int
inc(int v)
{
  return v + 1;
}

/* declared without a prototype, then called through and redeclared with one */
int  unsaid();
long taken();

static int
callunsaid(int (*f)(), long a)
{
  return f(a, 2);
}

int
unsaid(long a, int b)
{
  return (int)a + b;
}
long
taken(long a)
{
  return a;
}

/* a pointer to an array of a length known at run time is itself of one size */
static int
row(void *base, int width, int i)
{
  char(*p)[width] = base;

  return p[i][0] + (int)sizeof(*p) + (int)sizeof(p);
}

/* advice about a function says nothing of an object declared after it */
__attribute__((__noinline__)) static const char advised[] = "a";

int
main(void)
{
  struct mix m = {1.5, 7};
  struct big b;
  int (*fp)(int) = inc;

  CHECK(sum(3, 1, 2, 3) == 12);
  CHECK(sum(8, 1, 2, 3, 4, 5, 6, 7, 8) == 72);
  CHECK(fsum("dlm", 2.5, 40L, m) == 49.5);
  b = mk(5);
  CHECK(b.a == 5 && b.b == 10 && b.c == 15);
  CHECK(mk(2).c == 6);
  CHECK(many(1, 2, 3, 4, 5, 6, 7, 8, 9.5f, 10.5) == 87355);
  CHECK(fact(6) == 720);
  CHECK(twice(fp, 1) == 3);
  CHECK(twice(&inc, 2) == 4);
  CHECK((*fp)(9) == 10);
  CHECK(callunsaid(unsaid, 40) == 42);
  CHECK(callunsaid(&unsaid, 1) == 3);
  CHECK(unsaid(5, 6) == 11);
  CHECK(taken(7) == 7);
  CHECK(row("ab\0cd\0", 3, 1) == 'c' + 3 + (int)sizeof(void *));
  CHECK(advised[0] == 'a');
  return 0;
}
