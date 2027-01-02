/* what real code asks of the compiler: an initializer of struct values copies them and nothing of
 * it is atomic, a pointer to an array may gain the qualifiers of its elements, a void function
 * returns a void call, an array is an operand in memory and a const scalar names its value in a
 * static initializer */
#include "t.h"

struct pair {
  double x, y;
};

struct four {
  struct pair p[4];
  int         k;
};

static unsigned char id[4] = {1, 2, 3, 4};

static const unsigned char *const first = id;
static const int                  width = 6;
static const double               scale = 1.5;

struct named {
  const unsigned char *bytes, *again;
  int                  wide, twice;
  double               scaled;
};

static const struct named named = {
    .bytes  = first,
    .again  = first,
    .wide   = width,
    .twice  = width * 2,
    .scaled = scale * width,
};
static const int *const where = &width;

static int count;
static int total;

static void
once(void)
{
  count++;
}

static void
twice(void)
{
  once();
  return once();
}

static const unsigned char (*constid(void))[4]
{
  return &id;
}

static int
sum(struct four f)
{
  return (int)(f.p[0].x + f.p[1].y + f.p[2].x + f.p[3].y) + f.k;
}

static int
made(struct pair a, struct pair b)
{
  return sum((struct four){{a, a, b, b}, 5});
}

int
main(void)
{
  struct pair a = {1, 2}, b = {3, 4};

  CHECK(made(a, b) == 1 + 2 + 3 + 4 + 5);
  CHECK((*constid())[3] == 4);
  CHECK(named.bytes == id && named.again == id);
  CHECK(named.wide == 6 && named.twice == 12 && named.scaled == 9 && *where == 6);
  CHECK(
      __atomic_add_fetch(&total, 7, __ATOMIC_SEQ_CST) == 7
      && __atomic_sub_fetch(&total, 2, __ATOMIC_SEQ_CST) == 5
  );
  CHECK(
      __atomic_or_fetch(&total, 8, __ATOMIC_SEQ_CST) == 13
      && __atomic_and_fetch(&total, 9, __ATOMIC_SEQ_CST) == 9
  );
  CHECK(__atomic_xor_fetch(&total, 1, __ATOMIC_SEQ_CST) == 8 && total == 8);
  twice();
  CHECK(count == 2);
#ifdef __x86_64__
  {
    int  four[4] = {0, 0, 0, 0};
    int *p       = four;

    __asm__ volatile("movl $7, %0" : "+m"(*(int(*)[4])p));
    CHECK(four[0] == 7);
  }
#endif
  return 0;
}
