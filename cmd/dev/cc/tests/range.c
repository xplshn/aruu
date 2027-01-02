/* range designators of initializers */
#include "t.h"

struct p {
  int a, b;
};

static int      flat[10]   = {[0 ... 4] = 1, [5] = 2, [6 ... 9] = 3};
static int      over[8]    = {[0 ... 7] = 7, [2] = 2, [7] = 1};
static int      sized[]    = {[1 ... 3] = 4, 5};
static struct p rec[4]     = {[0 ... 2] = {1, 2}, {3, 4}};
static int      grid[3][4] = {[0 ... 1] = {[1 ... 2] = 6}};
static struct {
  int x[4];
  int y;
} in                        = {.x[1 ... 2] = 8, .y = 9};
static const char *names[5] = {[0 ... 4] = "none", [1] = "one"};

static int calls;

static int
once(void)
{
  return ++calls;
}

static int
sum(const int *p, int n)
{
  int s = 0;

  while (n--)
    s = s * 10 + p[n];
  return s;
}

int
main(void)
{
  int      local[6] = {[0 ... 3] = once(), [5] = 9};
  struct p lrec[3]  = {[0 ... 2] = {once(), 5}};
  int      i, j;

  CHECK(sum(flat, 5) == 11111 && flat[5] == 2 && sum(flat + 6, 4) == 3333);
  CHECK(over[0] == 7 && over[2] == 2 && over[6] == 7 && over[7] == 1);
  CHECK(sizeof(sized) == 5 * sizeof(int));
  CHECK(sized[0] == 0 && sized[1] == 4 && sized[3] == 4 && sized[4] == 5);
  CHECK(rec[0].b == 2 && rec[2].a == 1 && rec[3].a == 3 && rec[3].b == 4);
  for (i = 0; i < 3; i++)
    for (j = 0; j < 4; j++)
      CHECK(grid[i][j] == (i < 2 && (j == 1 || j == 2) ? 6 : 0));
  CHECK(in.x[0] == 0 && in.x[1] == 8 && in.x[2] == 8 && in.x[3] == 0 && in.y == 9);
  CHECK(names[0][0] == 'n' && names[1][0] == 'o' && names[4][0] == 'n');
  /* a value is worked out once however many elements take it */
  CHECK(local[0] == 1 && local[3] == 1 && local[4] == 0 && local[5] == 9);
  CHECK(lrec[0].a == 2 && lrec[2].a == 2 && lrec[1].b == 5);
  CHECK(calls == 2);
  return 0;
}
