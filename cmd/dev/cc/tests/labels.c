/* the addresses of labels, local labels and the frame of a function */
#include "t.h"

#define HERE                                                                                       \
  ({                                                                                               \
    __label__ here;                                                                                \
  here:                                                                                            \
    (unsigned long)&&here;                                                                         \
  })

static int
interpret(const unsigned char *code)
{
  static const void *const table[] = {&&inc, &&dbl, &&dec, &&stop};
  int                      v       = 0;

  goto *table[*code++];
inc:
  v++;
  goto *table[*code++];
dbl:
  v *= 2;
  goto *table[*code++];
dec:
  v--;
  goto *table[*code++];
stop:
  return v;
}

static int
choose(int i)
{
  void *to = i ? &&yes : &&no;

  goto *to;
yes:
  return 1;
no:
  return 2;
}

static int
twice(int i)
{
  int sum = 0;

  /* the same names mean different places in each block */
  sum += ({
    __label__ out;
    int v = 1;
    if (i)
      goto out;
    v = 2;
  out:
    v;
  });
  {
    __label__ out, other;

    if (i)
      goto other;
    sum += 10;
    goto out;
  other:
    sum += 20;
  out:;
  }
  sum += ({
    __label__ out;
    int v = 100;
    goto out;
  out:
    v;
  });
  return sum;
}

#define NOINLINE __attribute__((noinline))

static void *ret, *frame, *outer;

static NOINLINE void
inner(void)
{
  ret   = __builtin_return_address(0);
  frame = __builtin_frame_address(0);
  outer = __builtin_frame_address(1);
}

static NOINLINE int
middle(void)
{
  void *mine = __builtin_frame_address(0);

  inner();
  CHECK(outer == mine);
  CHECK(frame < mine);
  return 0;
}

int
main(void)
{
  static const unsigned char code[] = {0, 0, 1, 1, 2, 3};
  unsigned long              a, b;

  CHECK(interpret(code) == 7);
  CHECK(choose(1) == 1 && choose(0) == 2);
  CHECK(twice(1) == 121);
  CHECK(twice(0) == 112);
  a = HERE;
  CHECK(interpret(code) == 7);
  b = HERE;
  CHECK(a > (unsigned long)main && a < (unsigned long)main + 4096);
  CHECK(b > a && b < (unsigned long)main + 4096);
  CHECK(middle() == 0);
  /* the call was made from just inside middle */
  CHECK((char *)ret > (char *)middle && (char *)ret < (char *)middle + 256);
  CHECK(__builtin_extract_return_addr(ret) == ret);
  return 0;
}
