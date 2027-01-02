/* what is copied into its callers, and what is then known there: the patterns
 * a kernel leans on */
#include "t.h"

/* gcc knows none of this unoptimized: "sh run.sh gcc -O2" checks the test */
#ifdef __NO_INLINE__
int
main(void)
{
  return 0;
}
#else

#define always_inline inline __attribute__((__always_inline__))

/* called only where the optimizer failed to see a constant: no definition */
extern void not_a_constant(void);
extern void too_large(void);

static always_inline unsigned
roundup(unsigned n)
{
  if (__builtin_constant_p(n)) {
    if (n > 64)
      too_large();
    return n <= 1 ? 1 : n <= 2 ? 2 : n <= 4 ? 4 : 8;
  }
  return n * 2;
}

static always_inline void
check(unsigned n)
{
  if (!__builtin_constant_p(n))
    not_a_constant();
}

static inline int
twice(int x)
{
  return x + x;
}
static __attribute__((noinline)) int
apart(int x)
{
  return x + 1;
}
static always_inline int
together(int x)
{
  return __builtin_constant_p(x);
}
static inline int
unused(void)
{
  not_a_constant();
  return 0;
}
static inline int
seven(void)
{
  return 7;
}

struct pair {
  long a, b;
};
static inline struct pair
flip(struct pair p)
{
  struct pair r = {p.b, p.a};
  p.a           = 0;
  return r;
}

inline int
plain_inline(int x)
{
  return x + 1;
}
extern int plain_inline(int);

/* an address that an inline function never reads is not named, so what it is of is not written and
 * this is never linked */
extern void missing(void);
struct ops {
  void (*run)(void);
};
static const struct ops unread = {missing};
static inline int
pick(const struct ops *unused, int v)
{
  return v;
}
static inline int
quiet(const struct ops *o, int v)
{
  (void)o;
  return v;
}
static inline void
stub(const struct ops *o)
{
}

#if defined __x86_64__ && !defined NOASM
static always_inline long
immediate(long v)
{
  long r;

  __asm__("movq %1, %0" : "=r"(r) : "i"(v));
  return r;
}

static int flag;

static always_inline int *
address(int *p)
{
  int *r;

  __asm__("leaq %c1(%%rip), %0" : "=r"(r) : "i"(p));
  return r;
}
#endif

int (*table[])(void) = {seven};

int
main(int argc, char **argv)
{
  struct pair p = {1, 2}, q;

  check(3);
  check(1 << 4);
  CHECK(roundup(3) == 4);
  CHECK(roundup(argc + 4) == 10);
  CHECK(twice(argc) == 2);
  CHECK(apart(argc) == 2);
  /* argc is a known number to gcc by now, argv never is */
  CHECK(together(5) == 1 && together((int)(long)argv) == 0);
  CHECK(table[0]() == 7);
  q = flip(p);
  CHECK(q.a == 2 && q.b == 1 && p.a == 1);
  CHECK(plain_inline(argc) == 2);
  {
    int calls = 0;

    stub(&unread);
    CHECK(pick(&unread, ++calls) == 1 && quiet(&unread, ++calls) == 2);
  }
  CHECK(__builtin_constant_p(12) && !__builtin_constant_p(argv));
#if defined __x86_64__ && !defined NOASM
  CHECK(immediate(42) == 42 && immediate(-1) == -1);
  CHECK(address(&flag) == &flag);
#endif
  return 0;
}
#endif
