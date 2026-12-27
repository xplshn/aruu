/* __attribute__((cleanup)) of the extensions: every way out of a scope runs it */
#include "t.h"

static char log_[64];
static int  n;

static void
note(char *c)
{
  log_[n++] = *c;
}

static int
same(const char *want)
{
  int i;

  for (i = 0; want[i] && log_[i] == want[i]; i++)
    ;
  i = !want[i] && i == n;
  n = 0;
  return i;
}

#define GUARD(c) __attribute__((cleanup(note))) char c##_ = (#c)[0]

struct box {
  int v[4];
};

static void
clear(struct box *b)
{
  b->v[0] = -1;
}

static struct box
boxed(void)
{
  __attribute__((cleanup(clear))) struct box b = {{7, 8, 9, 10}};

  return b;
}

static int
early(int x)
{
  GUARD(a);
  if (x) {
    GUARD(b);
    return 1;
  }
  return 2;
}

static int
jumps(int x)
{
  GUARD(o);
  {
    GUARD(i);
    if (x == 1)
      goto out;
    if (x == 2) {
      GUARD(j);
      goto mid;
    }
    n = n;
  mid:;
  }
out:
  return x;
}

static int
again(void)
{
  int i = 0;

top: {
  GUARD(r);
  if (++i < 3)
    goto top;
}
  return i;
}

static int
jumpasm(int x)
{
  {
    GUARD(g);
#ifdef __x86_64__
    __asm__ goto("testl %0, %0\n\tjnz %l1" : : "r"(x) : "cc" : away);
#else
    if (x)
      goto away;
#endif
  }
  return 0;
away:
  return 1;
}

int
main(void)
{
  int i;

  {
    GUARD(a);
    GUARD(b);
  }
  CHECK(same("ba"));
  CHECK(early(1) == 1 && same("ba"));
  CHECK(early(0) == 2 && same("a"));
  for (i = 0; i < 3; i++) {
    GUARD(l);
    if (i == 1)
      continue;
    if (i == 2)
      break;
  }
  CHECK(same("lll"));
  i = 0;
  while (i < 2) {
    GUARD(w);
    i++;
  }
  CHECK(same("ww"));
  do {
    GUARD(d);
    break;
  } while (1);
  CHECK(same("d"));
  for (GUARD(f); i < 4; i++) {
    GUARD(g);
  }
  CHECK(same("ggf"));
  for (GUARD(f);;)
    break;
  CHECK(same("f"));
  switch (i) {
    case 4: {
      GUARD(s);
      break;
    }
    default:
      break;
  }
  CHECK(same("s"));
  CHECK(jumps(0) == 0 && same("io"));
  CHECK(jumps(1) == 1 && same("io"));
  CHECK(jumps(2) == 2 && same("jio"));
  CHECK(again() == 3 && same("rrr"));
  CHECK(jumpasm(1) == 1 && same("g"));
  CHECK(jumpasm(0) == 0 && same("g"));
  CHECK(boxed().v[0] == 7);
  i = ({
    GUARD(e);
    n + 5;
  });
  CHECK(i == 5 && same("e"));
  return 0;
}
