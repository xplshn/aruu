#include "t.h"

struct point {
  int x, y;
};
struct rect {
  struct point a, b;
  char         name[8];
};
union word {
  unsigned      u;
  unsigned char b[4];
};
struct bits {
  unsigned           a : 3;
  signed int         b : 5;
  unsigned           c : 20;
  unsigned long long d : 40;
  _Bool              e : 1;
};

static struct rect rects[] = {
    {{1, 2}, {3, 4}, "one"},
    [2] = {.b = {.y = 9}, .name = "three"},
};
static int         primes[10] = {2, 3, 5, [5] = 13};
static const char *names[]    = {"a", "bb", "ccc"};

/* an address in an integer takes a number on either side */
static int           target;
static unsigned long before = 0 + (unsigned long)&target;
static unsigned long after  = 1 + 2 + (unsigned long)primes;

static int
counter(void)
{
  static int n = 40;
  return ++n;
}

static struct point
add(struct point a, struct point b)
{
  struct point r = {a.x + b.x, a.y + b.y};
  return r;
}

int
main(void)
{
  union word   w;
  struct bits  b = {0};
  struct point p, *q;
  char         buf[]   = "hello";
  int          a[5][3] = {{1}, {0, 2}, {0, 0, 3}};

  CHECK(sizeof rects / sizeof rects[0] == 3);
  CHECK(rects[0].b.x == 3 && rects[0].name[2] == 'e' && rects[0].name[3] == 0);
  CHECK(rects[1].a.x == 0 && rects[2].b.y == 9 && rects[2].name[0] == 't');
  CHECK(primes[2] == 5 && primes[3] == 0 && primes[5] == 13 && primes[9] == 0);
  CHECK(names[2][1] == 'c' && names[1][2] == 0);
  CHECK(counter() == 41 && counter() == 42);
  CHECK(sizeof buf == 6 && buf[4] == 'o');
  CHECK(a[0][0] == 1 && a[1][1] == 2 && a[2][2] == 3 && a[4][2] == 0);
  w.u = 0x01020304;
  CHECK(w.b[0] == 4 && w.b[3] == 1);
  b.a = 9;
  b.b = -3;
  b.c = 0xfffff;
  b.d = 0x123456789aULL;
  b.e = 2;
  CHECK(b.a == 1 && b.b == -3 && b.c == 0xfffff);
  CHECK(b.d == 0x123456789aULL && b.e == 1);
  b.c++;
  CHECK(b.c == 0);
  p = add((struct point){1, 2}, (struct point){.y = 5, .x = 4});
  q = &p;
  CHECK(q->x == 5 && q->y == 7);
  CHECK((&p)[0].y == 7);
  CHECK(before == (unsigned long)&target && after == (unsigned long)primes + 3);
  return 0;
}
