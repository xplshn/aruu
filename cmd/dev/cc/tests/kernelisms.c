/* gnu c that a kernel leans on */
#include <stddef.h>
#include "t.h"

struct flex { int n; int items[]; };
struct wrap { struct flex f; long after; };

struct in { int x, y; };
struct out { int a; struct in in; int b; };

static struct out whole = {1, (struct in){2, 3}, 4};
static struct out over  = {1, .in = {5, 6}, .in = (struct in){.y = 7}};
struct out filescope    = {.in = ((struct in){8}), .b = 9};

struct vec { long pad; char node[3][8]; };

static void
nothing(int *p)
{
  ++*p;
}

static void
tail(int *p)
{
  return nothing(p);
}

struct self { struct self *first, *second; };

_Static_assert('\e' == 27, "the escape of a terminal");
_Static_assert(__alignof__(((struct flex *)0)->items) == __alignof__(int), "of no length");

_Static_assert(__builtin_strlen("ab"
                                "c") == 3,
               "length of a literal");

int
main(void)
{
  int                 n = 0;
  volatile int        i = 2;
  unsigned long long  u = 5;
  long long          *signedp;
  struct in           a = {1, 2}, b;
  struct out          autos = {0, (struct in){a.y, a.x}, 0};
  int                 empty[] = {};

  CHECK(sizeof(struct wrap) >= sizeof(struct flex) + sizeof(long));
  CHECK(whole.a == 1 && whole.in.x == 2 && whole.in.y == 3 && whole.b == 4);
  CHECK(over.in.x == 0 && over.in.y == 7);
  CHECK(filescope.in.x == 8 && filescope.in.y == 0 && filescope.b == 9);
  CHECK(autos.in.x == 2 && autos.in.y == 1);
  CHECK(offsetof(struct vec, node[i]) == sizeof(long) + 16);
  CHECK(offsetof(struct vec, node[i][3]) == sizeof(long) + 19);
  CHECK(offsetof(struct vec, node[1]) == sizeof(long) + 8);
  b = (struct in)a;
  CHECK(b.x == 1 && b.y == 2);
  signedp = &u;
  CHECK(*signedp == 5);
  tail(&n);
  CHECK(n == 1);
  CHECK(sizeof(empty) == 0);
  CHECK((void *)&n != nothing);
  i ? nothing(&n) : 0;
  CHECK(n == 2);
  {
    struct self head = {&head, ({ &head; })};

    CHECK(head.first == &head && head.second == &head);
  }
  return 0;
}
