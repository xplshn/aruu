/* the operands of inline assembly in floating and vector registers. exits with the line of the first
 * failure */
#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c))                                                                                      \
      return __LINE__;                                                                             \
  } while (0)

#if defined(__aarch64__)
#define NAMED "d3"
#define SUM(r, a, b) __asm__("fadd %d0, %d1, %d2" : "=w"(r) : "w"(a), "w"(b))
#define NEGF(x) __asm__("fneg %s0, %s0" : "+w"(x))
#define WHOLE(r, a) __asm__("fcvtzs %x0, %d1" : "=r"(r) : "w"(a))
#define REAL(r, a) __asm__("scvtf %d0, %x1" : "=w"(r) : "r"(a))
/* a register a caller keeps, which the template writes */
#define KEPT(r, a) __asm__("fmov d8, %d1\n\tfmov %d0, d8" : "=w"(r) : "w"(a) : "d8")
#define COPY(r, a) __asm__("fmov %d0, %d1" : "=w"(r) : "w"(a))
#else
#define NAMED "fa3"
#define SUM(r, a, b) __asm__("fadd.d %0, %1, %2" : "=f"(r) : "f"(a), "f"(b))
#define NEGF(x) __asm__("fneg.s %0, %0" : "+f"(x))
#define WHOLE(r, a) __asm__("fcvt.l.d %0, %1, rtz" : "=r"(r) : "f"(a))
#define REAL(r, a) __asm__("fcvt.d.l %0, %1" : "=f"(r) : "r"(a))
#define KEPT(r, a) __asm__("fmv.d fs0, %1\n\tfmv.d %0, fs0" : "=f"(r) : "f"(a) : "fs0")
#define COPY(r, a) __asm__("fmv.d %0, %1" : "=f"(r) : "f"(a))
#endif

static volatile double two = 2, three = 3, half = 0.5;

int
main(void)
{
  double a = two, b = three, r, h = half;
  float  f = (float)two;
  long   n;

  SUM(r, a, b);
  CHECK(r == 5);
  /* more operands and values live around them than one register holds */
  SUM(r, r, h);
  CHECK(r == 5.5 && a == 2 && b == 3 && h == 0.5);
  NEGF(f);
  CHECK(f == -2);
  WHOLE(n, r);
  CHECK(n == 5);
  n = 41;
  REAL(r, n);
  CHECK(r == 41);
  KEPT(r, b);
  CHECK(r == 3 && a == 2);
  {
    register double named __asm__(NAMED) = h;

    COPY(r, named);
  }
  CHECK(r == 0.5);
#if defined(__aarch64__)
  /* the register named whole, for the lanes of it */
  __asm__("dup %0.2s, %0.s[0]\n\tfadd %0.2s, %0.2s, %0.2s" : "+w"(f));
  CHECK(f == -4);
#endif
  return 0;
}
