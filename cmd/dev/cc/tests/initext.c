/* casts to a union, transparent unions, flexible array members given a value and designators
 * that go through a member with no name */
#include <string.h>
#include "t.h"

struct s {
  int a;
  struct {
    int b;
    int c;
  };
  int d;
  int e;
};
struct s x = {.b = 1, 2, 3, 4};

union u {
  long  l;
  int   i;
  char *p;
  float f;
};
static long
take(union u v)
{
  return v.l;
}

typedef union {
  int       **pages;
  long      **folios;
  const char *name;
} pageset __attribute__((__transparent_union__));
union __attribute__((transparent_union)) num {
  int      i;
  unsigned u;
};

static void *
first(pageset p, int n)
{
  return n ? (void *)p.pages[0] : (void *)p.name;
}
static int
asint(union num n)
{
  return n.i;
}

struct flex {
  int n;
  int d[];
};
struct flex f = {3, {1, 2, 3}};
struct flex g = {2, 7, 8};
struct flex h = {.d = {[2] = 5}, .n = 1};
struct str {
  short n;
  char  s[];
};
struct str t     = {4, "four"};
int        after = 42;

/* an element written as empty braces counts, also the only one */
struct two {
  int  a;
  long b;
};
static const struct two blank[] = {{}}, blanks[] = {{}, {}}, last[] = {{1, 0}, {}};
static int              none[] = {{}}, rows[][2] = {{1}, {}};

int
main(void)
{
  struct s           y     = {.b = 1, 2, 3, 4};
  static struct flex local = {1, {9, 10}};
  long               big   = 5;
  char              *p     = "p";

  CHECK(x.b == 1 && x.c == 2 && x.d == 3 && x.e == 4);
  CHECK(y.b == 1 && y.c == 2 && y.d == 3 && y.e == 4);
  CHECK(take((union u)big) == 5);
  CHECK(((union u)p).p == p && ((union u)1.5f).f == 1.5f);
  int     i = 4, *ip = &i, **pp = &ip;
  long    l = 6, *lp = &l, **lpp = &lp;
  pageset set = {.pages = pp};
  CHECK(first(pp, 1) == &i && first(lpp, 1) == &l);
  CHECK(first("name", 0) != 0 && first(0, 0) == 0 && first(set, 1) == &i);
  CHECK(asint(7) == 7 && asint(8u) == 8);
  CHECK(f.n == 3 && f.d[0] == 1 && f.d[2] == 3);
  CHECK(g.d[0] == 7 && g.d[1] == 8);
  CHECK(h.n == 1 && h.d[0] == 0 && h.d[2] == 5);
  CHECK(t.n == 4 && !strcmp(t.s, "four"));
  CHECK(local.d[1] == 10 && sizeof(local) == sizeof(int));
  CHECK(after == 42);
  CHECK(sizeof(blank) == sizeof(struct two) && sizeof(blanks) == 2 * sizeof(struct two));
  CHECK(
      sizeof(last) == 2 * sizeof(struct two) && sizeof(none) == sizeof(int)
      && sizeof(rows) == 4 * sizeof(int)
  );
  CHECK(blank[0].a == 0 && blank[0].b == 0 && none[0] == 0 && rows[1][0] == 0 && last[0].a == 1);
  return 0;
}
