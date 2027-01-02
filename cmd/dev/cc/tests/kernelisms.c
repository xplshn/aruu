/* the extensions that a kernel leans on */
#include <stddef.h>
#include "t.h"

struct flex {
  int n;
  int items[];
};
struct wrap {
  struct flex f;
  long        after;
};

struct in {
  int x, y;
};
struct out {
  int       a;
  struct in in;
  int       b;
};

static struct out whole     = {1, (struct in){2, 3}, 4};
static struct out over      = {1, .in = {5, 6}, .in = (struct in){.y = 7}};
struct out        filescope = {.in = ((struct in){8}), .b = 9};

struct vec {
  long pad;
  char node[3][8];
};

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

struct self {
  struct self *first, *second;
};

/* the other convention is taken where a type is only declared, and marks no
 * type that a typedef shares */
typedef long efi_fn(int);
struct services {
  efi_fn __attribute__((ms_abi)) * get;
};
int takes(int(__attribute__((unused)) * f)(void));

static char          stack[64];
static unsigned long top = (unsigned long)&stack + sizeof(stack) - 16;
static unsigned long low = (unsigned long)&stack - 8;

static long
twice(int x)
{
  return 2 * x;
}

_Static_assert('\e' == 27, "the escape of a terminal");
_Static_assert(__alignof__(((struct flex *)0)->items) == __alignof__(int), "of no length");
_Static_assert(
    __alignof__ *((struct flex *)0)->items == __alignof__(int)
        && __alignof__((struct flex *)0)->items[0] == __alignof__(int),
    "of an expression as sizeof takes one"
);

/* what a used object of a function names is wanted only where the function is */
extern int defined_nowhere, somewhere;
int        somewhere;
static inline void
never(void)
{
  static void *keep __attribute__((__used__, __section__("kept"))) = &defined_nowhere;
}
static inline void
once(void)
{
  static void *keep __attribute__((__used__, __section__("kept"))) = &somewhere;
}
extern void *__start_kept[], *__stop_kept[];

/* the name of a function is an object also where only an initializer says it */
static const char *
named(void)
{
  static const char *const who = __func__;
  return who;
}

_Static_assert(
    __builtin_strlen("ab"
                     "c"
    ) == 3,
    "length of a literal"
);

int
main(void)
{
  int                n = 0;
  volatile int       i = 2;
  unsigned long long u = 5;
  long long         *signedp;
  struct in          a       = {1, 2}, b;
  struct out         autos   = {0, (struct in){a.y, a.x}, 0};
  int                empty[] = {};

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
    efi_fn *plain = twice;

    CHECK(plain(4) == 8);
  }
  {
    struct wide {
      int v[20];
    } __attribute__((aligned(64))) w = {{[3] = 1}};

    CHECK(w.v[0] == 0 && w.v[3] == 1 && w.v[19] == 0);
  }
  CHECK(top == (unsigned long)stack + 48 && low == (unsigned long)stack - 8);
  {
    struct self head = {&head, ({ &head; })};

    CHECK(head.first == &head && head.second == &head);
  }
  once();
  CHECK(__builtin_strcmp(named(), "named") == 0);
  CHECK(__stop_kept - __start_kept == 1 && __start_kept[0] == &somewhere);
  return 0;
}
