#include <setjmp.h>
#include "t.h"

__attribute__((noinline)) static long
id(long x)
{
  return x;
}

/* values that live across calls in one case only, so the slots they are spilled to are no other
 * ones */
#define ONE(n)                                                                                     \
  case n: {                                                                                        \
    long a = id(x + 1), b = id(x + 2), c = id(x + 3), d = id(x + 4), e = id(x + 5), f = id(x + 6); \
    long g = id(x + 7), h = id(x + 8), i = id(x + 9), j = id(x + 10), k = id(x + 11),              \
         l = id(x + 12);                                                                           \
    r      = a + b + c + d + e + f + g + h + i + j + k + l + deep(depth - 1, x);                   \
    break;                                                                                         \
  }
#define FOUR(n)    ONE(n) ONE(n + 1) ONE(n + 2) ONE(n + 3)
#define SIXTEEN(n) FOUR(n) FOUR(n + 4) FOUR(n + 8) FOUR(n + 12)

/* a frame that gave every spilled value a slot of its own would not fit this deep in a stack of 8
 * MB */
static long
deep(int depth, long x)
{
  long r = 0;

  if (depth == 0)
    return x;
  switch (depth % 64) {
    SIXTEEN(0) SIXTEEN(16) SIXTEEN(32) SIXTEEN(48)
  }
  return r;
}

static jmp_buf back;

__attribute__((noinline)) static void
leap(void)
{
  longjmp(back, 1);
}

/* what was spilled before setjmp is read after it comes back a second time, so no slot may be taken
 * again */
static long
kept(long x)
{
  long a = id(x + 1), b = id(x + 2), c = id(x + 3), d = id(x + 4), e = id(x + 5), f = id(x + 6),
       g = id(x + 7);

  if (setjmp(back) == 0) {
    long h = id(x + 8), i = id(x + 9), j = id(x + 10), k = id(x + 11), l = id(x + 12),
         m = id(x + 13);
    long n = id(h + i + j + k + l + m);

    id(h + i + j + k + l + m + n);
    leap();
  }
  return a + b + c + d + e + f + g;
}

int
main(void)
{
  /* twelve values of x + 1 to x + 12 each level, and x at the bottom */
  CHECK(deep(6000, 1) == 6000L * 90 + 1);
  CHECK(kept(100) == 728);
  return 0;
}
