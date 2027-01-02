/* the checks of ops.c's atomic accesses, compiled by the host's clang for the target and linked
 * with ops.c, which cc compiled. the program needs no libc: it writes with the write system call,
 * and it exits with the number of checks that failed. a second thread, made with clone, adds to a
 * counter that the first one adds to, so a lost update of the inline sequences shows as a wrong
 * total */

#define ITER 20000

#define DECL(T, N)                                                                                 \
  T    ld##N(T *);                                                                                 \
  void st##N(T *, T);                                                                              \
  T    xchg##N(T *, T);                                                                            \
  int  cas##N(T *, T *, T);                                                                        \
  T    fadd##N(T *, T);                                                                            \
  T    fsub##N(T *, T);                                                                            \
  T    fand##N(T *, T);                                                                            \
  T for##N(T *, T);                                                                                \
  T fxor##N(T *, T);                                                                               \
  T cadd##N(T *, T);

DECL(signed char, 1)
DECL(short, 2)
DECL(int, 4)
DECL(long, 8)

int *ldp(int **);
#define REAL(T, N)                                                                                 \
  T    ld##N(T *);                                                                                 \
  void st##N(T *, T);                                                                              \
  T    cadd##N(T *, T);                                                                            \
  T    inc##N(T *);
REAL(float, f)
REAL(double, d)
int  cmul4(int *, int);
int *addp(int **, long);

/* the system calls of the start stub, by number and up to six arguments */
long sys6(long n, long a0, long a1, long a2, long a3, long a4, long a5);
/* a thread of clone's flags, on stack, that runs fn(arg) and exits */
long thread_start(long flags, void *stack, void (*fn)(void *), void *arg);

#define WRITE 64
#define EXIT  93

static long fails;

static void
put(const char *s)
{
  long n = 0;

  while (s[n])
    n++;
  sys6(WRITE, 1, (long)s, n, 0, 0, 0);
}

static void
putnum(long v)
{
  char          b[24];
  int           i = 23;
  unsigned long u = v < 0 ? -(unsigned long)v : (unsigned long)v;

  b[i] = 0;
  do {
    b[--i] = '0' + u % 10;
    u /= 10;
  } while (u);
  if (v < 0)
    b[--i] = '-';
  put(b + i);
}

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      fails++;                                                                                     \
      put("atomic-run: failed at line ");                                                          \
      putnum(__LINE__);                                                                            \
      put("\n");                                                                                   \
    }                                                                                              \
  } while (0)

/* every operation on a width, from a value that is set, through each result that the
 * operation leaves, to the one that a failed compare and exchange leaves */
#define CHECKS(T, N)                                                                               \
  static void checks##N(void)                                                                      \
  {                                                                                                \
    T x = 0, e = 0;                                                                                \
    st##N(&x, 7);                                                                                  \
    CHECK(ld##N(&x) == 7);                                                                         \
    CHECK(xchg##N(&x, 9) == 7 && x == 9);                                                          \
    e = 9;                                                                                         \
    CHECK(cas##N(&x, &e, 4) == 1 && x == 4 && e == 9);                                             \
    e = 3;                                                                                         \
    CHECK(cas##N(&x, &e, 6) == 0 && x == 4 && e == 4);                                             \
    CHECK(fadd##N(&x, 5) == 4 && x == 9);                                                          \
    CHECK(fsub##N(&x, 2) == 9 && x == 7);                                                          \
    CHECK(fand##N(&x, 6) == 7 && x == 6);                                                          \
    CHECK(for##N(&x, 9) == 6 && x == 15);                                                          \
    CHECK(fxor##N(&x, 3) == 15 && x == 12);                                                        \
    CHECK(cadd##N(&x, 1) == 13 && x == 13);                                                        \
    CHECK(fadd##N(&x, -20) == 13 && x == -7);                                                      \
    CHECK(ld##N(&x) == -7);                                                                        \
  }

CHECKS(signed char, 1)
CHECKS(short, 2)
CHECKS(int, 4)
CHECKS(long, 8)

static int arr[8];

static void
checkptr(void)
{
  int *ap = arr;

  {
    float  f = 1.5f;
    double d = 2;
    int    i = 6;

    CHECK(ldf(&f) == 1.5f && caddf(&f, 2) == 3.5f && incf(&f) == 3.5f && f == 4.5f);
    stf(&f, 8);
    CHECK(f == 8);
    CHECK(ldd(&d) == 2 && caddd(&d, 0.25) == 2.25 && incd(&d) == 2.25 && d == 3.25);
    std(&d, -1);
    CHECK(d == -1);
    CHECK(cmul4(&i, 7) == 42 && i == 42);
  }
  CHECK(addp(&ap, 2) == arr + 2 && ap == arr + 2);
  CHECK(ldp(&ap) == arr + 2);
  CHECK(addp(&ap, -1) == arr + 1);
}

/* the counter that two threads add to, and the flag the second one sets when it is done */
static long counter;
static long finished;
static char stack[1 << 16] __attribute__((aligned(16)));

/* CLONE_VM, CLONE_FS, CLONE_FILES, CLONE_SIGHAND, CLONE_THREAD and CLONE_SYSVSEM */
#define THREADFLAGS 0x50f00

static void
worker(void *arg)
{
  long i;

  (void)arg;
  for (i = 0; i < ITER; i++)
    fadd8(&counter, 1);
  st8(&finished, 1);
}

long
main(void)
{
  long i;

  checks1();
  checks2();
  checks4();
  checks8();
  checkptr();

  thread_start(THREADFLAGS, stack + sizeof stack, worker, 0);
  for (i = 0; i < ITER; i++)
    fadd8(&counter, 1);
  /* a thread that never starts leaves the flag clear: the wait is bounded, so that is a failed
   * check */
  for (i = 0; i < 10000000 && ld8(&finished) == 0; i++)
    ;
  CHECK(ld8(&finished) == 1);
  CHECK(ld8(&counter) == 2 * ITER);

  if (fails) {
    put("atomic-run: ");
    putnum(fails);
    put(" checks failed\n");
    return fails;
  }
  put("atomic-run: ok\n");
  return 0;
}
