/* the other side of quad.c, and the rounding mode and the exceptions of the machine, which the
 * runtime of cc follows and raises. the exit status is the line of the first failure */
typedef long double q;
struct pair {
  int k;
  q   x;
};

q                    third(void);
q                    quotient(q, q);
struct pair          bump(struct pair);
_Complex long double turned(_Complex long double);
q                    sum(int, ...);
q                    last(q, q, q, q, q, q, q, q, int, q, q);
q                    out(q);

#define CHECK(x)                                                                                   \
  do {                                                                                             \
    if (!(x))                                                                                      \
      return __LINE__ & 255;                                                                       \
  } while (0)

#ifdef __aarch64__
/* fpcr has up before down */
enum { NEAREST = 0, UP = 1, DOWN = 2, ZERO = 3 };
enum { DIVBYZERO = 2, INEXACT = 16 };
static void
rounding(unsigned long m)
{
  __asm__ __volatile__("msr fpcr, %0" : : "r"(m << 22));
}
static unsigned long
flags(void)
{
  unsigned long v;
  __asm__ __volatile__("mrs %0, fpsr" : "=r"(v));
  return v;
}
static void
clear(void)
{
  __asm__ __volatile__("msr fpsr, %0" : : "r"(0ul));
}
#else
enum { NEAREST = 0, ZERO = 1, DOWN = 2, UP = 3 };
enum { DIVBYZERO = 8, INEXACT = 1 };
static void
rounding(unsigned long m)
{
  __asm__ __volatile__("fsrm %0" : : "r"(m));
}
static unsigned long
flags(void)
{
  unsigned long v;
  __asm__ __volatile__("frflags %0" : "=r"(v));
  return v;
}
static void
clear(void)
{
  __asm__ __volatile__("fsflags %0" : : "r"(0ul));
}
#endif

static unsigned long long
word(q x, int high)
{
  unsigned long long w[2];

  __builtin_memcpy(w, &x, sizeof w);
  return w[high];
}

static int bad;

q
take(int one, q x, struct pair p, _Complex long double z, double half, q twice)
{
  bad = one != 1 || x != 7 || p.k != 3 || p.x != 7 || __real__ z != 7 || __imag__ z != 8
        || half != 0.5 || twice != 14;
  return x + 100;
}

int
main(void)
{
  volatile q           one = 1, three = 3, zero = 0, x;
  struct pair          p = {4, 2.5L};
  _Complex long double z = __builtin_complex((q)2, (q)9);

  p = bump(p);
  CHECK(p.k == 5 && p.x == 3.5L);
  z = turned(z);
  CHECK(__real__ z == 9 && __imag__ z == 2);
  CHECK(sum(6, 1, (q)0.5, 2, (q)0.5, 3, (q)0.5, 4, (q)0.5, 5, (q)0.5, 6, (q)0.5) == 24);
  CHECK(last(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11) == 12045);
  CHECK(out(7) == 107 && !bad);

  /* a third is between two values, and each mode takes its side */
  rounding(NEAREST);
  CHECK(word(third(), 0) == 0x5555555555555555ull && third() == quotient(one, three));
  CHECK(word(quotient(one, three), 0) == 0x5555555555555555ull);
  rounding(UP);
  x = quotient(one, three);
  rounding(NEAREST);
  CHECK(word(x, 0) == 0x5555555555555556ull);
  rounding(DOWN);
  x = quotient(-one, three);
  rounding(NEAREST);
  CHECK(word(x, 0) == 0x5555555555555556ull);
  rounding(ZERO);
  x = quotient(-one, three);
  rounding(NEAREST);
  CHECK(word(x, 0) == 0x5555555555555555ull);

  clear();
  x = quotient(one, three);
  CHECK(flags() & INEXACT && !(flags() & DIVBYZERO));
  clear();
  x = quotient(one, zero);
  CHECK(flags() & DIVBYZERO);
  return 0;
}
