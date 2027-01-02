/* the operands of inline assembly in memory, which the template names as the address it reads.
 * exits with the line of the first failure */
#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c))                                                                                      \
      return __LINE__;                                                                             \
  } while (0)

#if defined(__aarch64__)
#define STORE(m, v) __asm__("str %w1, %0" : "=m"(m) : "r"(v))
#define LOAD(r, m)  __asm__("ldr %w0, %1" : "=r"(r) : "m"(m))
#define ADD(r, m, v)                                                                               \
  __asm__("ldr %w0, %1\n\tadd w9, %w0, %w2\n\tstr w9, %1" : "=&r"(r), "+Q"(m) : "r"(v) : "w9")
#define CLEAR(m) __asm__("str wzr, %0" : "=m"(m))
#else
#define STORE(m, v)  __asm__("sw %1, %0" : "=m"(m) : "r"(v))
#define LOAD(r, m)   __asm__("lw %0, %1" : "=r"(r) : "m"(m))
#define ADD(r, m, v) __asm__("amoadd.w %0, %2, %1" : "=r"(r), "+A"(m) : "r"(v))
#define CLEAR(m)     __asm__("sw zero, %0" : "=m"(m))
#endif

static int global = 5;

static int
through(int *p)
{
  int r, old;

  STORE(*p, 40);
  LOAD(r, *p);
  CHECK(r == 40 && *p == 40);
  ADD(old, *p, 2);
  CHECK(old == 40 && *p == 42);
  CLEAR(*p);
  CHECK(*p == 0);
  return 0;
}

int
main(void)
{
  int local = 7, r, old;

  /* a symbol, a local and what a pointer points to */
  STORE(global, 11);
  LOAD(r, global);
  CHECK(r == 11 && global == 11);
  ADD(old, global, 1);
  CHECK(old == 11 && global == 12);
  CLEAR(global);
  CHECK(global == 0);
  LOAD(r, local);
  CHECK(r == 7);
  return through(&local);
}
