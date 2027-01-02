#include <stddef.h>
#include "t.h"

struct __attribute__((packed)) p1 {
  char  a;
  int   b;
  short c;
};
struct p2 {
  char a;
  int  b __attribute__((packed));
};
struct p3 {
  char a;
  int  b;
} __attribute__((packed, aligned(4)));
struct a1 {
  int a;
} __attribute__((__aligned__(64)));
struct m1 {
  char a;
  char b __attribute__((aligned(8)));
};
struct __attribute__((packed)) idt {
  unsigned short ist : 3, zero : 5, type : 5, dpl : 2, p : 1;
};
struct __attribute__((packed)) bf {
  char     x;
  unsigned a : 4, b : 4;
  unsigned c : 3;
  char     y;
};
enum __attribute__((packed))                           small { S0, S1 = 200 };
enum __attribute__((packed))                           neg { N0 = -1, N1 = 100 };
enum __attribute__((packed))                           wide { W1 = 60000 };
typedef int __attribute__((mode(QI)))                  qi;
typedef unsigned __attribute__((__mode__(__DI__)))     udi;
typedef unsigned long long __attribute__((aligned(4))) compat_u64;
struct c1 {
  int        a;
  compat_u64 b;
};
struct [[gnu::packed]] s1 {
  char a;
  int  b;
};
static int                        sx [[gnu::aligned(128)]] = 1, sy [[maybe_unused]];
[[deprecated("old")]] static void told(void);
static void                       after(void) [[deprecated("old")]];
[[nodiscard("why")]] static int
used(int v[static 2] [[maybe_unused]])
{
  return 1;
}

static int  x __attribute__((aligned(256)))       = 1;
int         sec __attribute__((section("mysec"))) = 42;
extern int  __start_mysec[];
extern void missing(void) __attribute__((weak));
int
real(void)
{
  return 5;
}
int other(void) __attribute__((alias("real")));
static int
aliased(void)
{
  return 9;
}
extern int viaalias(void) __attribute__((alias("aliased")));
__attribute__((weak)) int
weakdef(void)
{
  return 1;
}
static int ctor;
static void __attribute__((constructor))
init(void)
{
  ctor += 1;
}
__attribute__((constructor(200))) static void
init2(void)
{
  ctor = 10;
}
static int __attribute__((used))
kept(void)
{
  return 3;
}
static inline int
unusedfn(void)
{
  extern int nowhere(void);
  return nowhere();
}
static inline int
chain2(void)
{
  return 2;
}
static inline int
chain1(void)
{
  return chain2();
}
static int
table(void)
{
  return 4;
}
static int (*tab[])(void) = {table};

#ifdef __x86_64__
/* a callee of the windows x64 convention: the fifth and sixth arguments are
 * past the 32 bytes the caller leaves for the first four. the one in c calls
 * it from the same convention */
__asm__(".text\n"
        "msweigh:\n"
        "	imul $2, %rdx\n"
        "	imul $3, %r8\n"
        "	imul $4, %r9\n"
        "	lea (%rcx,%rdx), %rax\n"
        "	add %r8, %rax\n"
        "	add %r9, %rax\n"
        "	imul $5, 40(%rsp), %rcx\n"
        "	imul $6, 48(%rsp), %rdx\n"
        "	add %rcx, %rax\n"
        "	add %rdx, %rax\n"
        "	ret\n");
typedef long(__attribute__((ms_abi)) weigh)(long, long, long, long, long, long);
extern weigh msweigh;

static __attribute__((ms_abi)) long
msdefined(long a, long b, long c, long d, long e, long f)
{
  return msweigh(a, b, c, d, e, f) + msweigh(f, e, d, c, b, a);
}

static int
msabi(weigh *volatile through, long one)
{
  weigh *volatile own = msdefined;
  long kept           = one * 100;

  CHECK(msweigh(one, 2, 3, 4, 5, 6) == 91);
  CHECK(own(one, 2, 3, 4, 5, 6) == 91 + 56);
  CHECK(through(one, 2, 3, 4, 5, 6) + kept == 191);
  return 0;
}
#endif

int
main(void)
{
  compat_u64 v = 3;
  struct bf  b = {0};
  struct idt i = {0};

  CHECK(sizeof(struct p1) == 7 && offsetof(struct p1, b) == 1);
  CHECK(sizeof(struct p2) == 5);
  CHECK(sizeof(struct p3) == 8 && offsetof(struct p3, b) == 1);
  CHECK(sizeof(struct a1) == 64 && _Alignof(struct a1) == 64);
  CHECK(sizeof(struct m1) == 16 && offsetof(struct m1, b) == 8);
  CHECK(sizeof(struct idt) == 2);
  i.p    = 1;
  i.ist  = 5;
  i.type = 14;
  i.dpl  = 3;
  CHECK(*(unsigned short *)&i == (5 | 14 << 8 | 3 << 13 | 1 << 15));
  CHECK(sizeof(struct bf) == 4);
  b.x = 1;
  b.a = 2;
  b.b = 3;
  b.c = 5;
  b.y = 7;
  CHECK(b.x == 1 && b.a == 2 && b.b == 3 && b.c == 5 && b.y == 7);
  CHECK(sizeof(enum small) == 1 && sizeof(enum neg) == 1 && sizeof(enum wide) == 2);
  CHECK((enum neg) - 1 < 0 && S1 == 200);
  CHECK(sizeof(qi) == 1 && (qi)-1 < 0 && sizeof(udi) == 8);
  CHECK(sizeof(struct c1) == 12 && offsetof(struct c1, b) == 4);
  CHECK(v == 3);
  CHECK(((unsigned long)&x & 255) == 0);
  {
    int *volatile p = &sec;
    CHECK(*p == 42 && p == __start_mysec);
  }
  CHECK(&missing == 0);
  CHECK(other() == 5 && viaalias() == 9 && weakdef() == 1);
  CHECK(ctor == 11);
  CHECK(chain1() == 2 && tab[0]() == 4);
  CHECK(
      sizeof(struct s1) == 5 && __alignof__(sx) == 128 && ((unsigned long)&sx & 127) == 0 && sx == 1
      && sy == 0
  );
#ifdef __x86_64__
  {
    int r = msabi(msweigh, 1);

    if (r)
      return r;
  }
#endif
  return 0;
}
