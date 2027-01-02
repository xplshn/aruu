/* the floating point flags of comparisons with a quiet nan: ==, != and the quiet builtins take it
 * quietly, a relation raises invalid. exits with the line of the first failure */
#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c))                                                                                      \
      return __LINE__;                                                                             \
  } while (0)

#if defined(__aarch64__)
#define CLEAR()  __asm__ volatile("msr fpsr, %0" : : "r"(0L))
#define FLAGS(f) __asm__ volatile("mrs %0, fpsr" : "=r"(f))
#define INVALID  1
#else
#define CLEAR()  __asm__ volatile("csrw fflags, %0" : : "r"(0L))
#define FLAGS(f) __asm__ volatile("csrr %0, fflags" : "=r"(f))
#define INVALID  16
#endif

static volatile double quiet = __builtin_nan(""), one = 1;
static volatile float  quietf = __builtin_nanf(""), onef = 1;

int
main(void)
{
  double a = quiet, b = one;
  float  c = quietf, d = onef;
  long   flags;
  /* volatile, so that a compare is done before the flags are read */
  volatile int r;

  CLEAR();
  r = (a == b) + 2 * (a != a) + 4 * (c == d) + 8 * (c != c) + 16 * !a;
  FLAGS(flags);
  CHECK(r == 10);
  CHECK(!(flags & INVALID));
  CLEAR();
  r = a < b;
  FLAGS(flags);
  CHECK(!r && (flags & INVALID));
  CLEAR();
  r = c >= d;
  FLAGS(flags);
  CHECK(!r && (flags & INVALID));
  CLEAR();
  r = __builtin_isless(a, b) + __builtin_isgreater(a, b) + __builtin_islessequal(a, b)
      + __builtin_isgreaterequal(c, d) + __builtin_islessgreater(c, d);
  FLAGS(flags);
  CHECK(!r && !(flags & INVALID));
  CHECK(__builtin_isless(b, 2.0) && __builtin_islessgreater(b, 2.0) && !__builtin_isgreater(b, b));
  return 0;
}
