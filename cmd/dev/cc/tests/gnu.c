#include "t.h"

struct none {};
struct between {
  int         a;
  struct none n;
  int         b;
};

static struct none
pass(struct none x)
{
  return x;
}

/* nothing defines these: what names them has to be dropped */
void       nothing_defines_this(void);
extern int nothing_defines_that[];

static void
ignores(int *p)
{
}

static int
dead_references(void)
{
  static int seen;

  ignores(nothing_defines_that);
  ignores((seen++, nothing_defines_that));
  CHECK(seen == 1);
  if (__builtin_strcmp("<", "<") || __builtin_strcmp("a", "b") >= 0
      || __builtin_strncmp("abc", "abd", 2) || __builtin_memcmp("ab\0c", "ab\0d", 4) >= 0)
    nothing_defines_this();
  return 0;
}

static int
empty_structs(void)
{
  struct none a, b;

  a = b;
  a = pass(a);
  CHECK(sizeof(struct none) == 0);
  CHECK(sizeof(struct between) == 2 * sizeof(int));
  {
    /* an array of them has no size either */
    struct none many[4];
    struct {
      struct none nothing[8];
      int         after[3][0];
      int         x;
    } in;

    CHECK(sizeof(many) == 0 && sizeof(in.nothing) == 0 && sizeof(in) == sizeof(int));
  }
  return 0;
}

static int
overflow(void)
{
  volatile int                big   = 2147483647;
  volatile unsigned long      word  = -1ul;
  volatile unsigned long long dword = -1ull;
  volatile long long          low   = -9223372036854775807LL - 1;
  int                         i;
  unsigned long               u;
  long long                   ll;
  signed char                 c;

  CHECK(__builtin_add_overflow(big, 1, &i) && i == -2147483647 - 1);
  {
    /* those that name a type take both operands as it */
    unsigned int       w;
    long               l;
    unsigned long long ull;

    CHECK(__builtin_sadd_overflow(big, 1, &i) && i == -2147483647 - 1);
    CHECK(__builtin_uadd_overflow(word, 1, &w) && w == 0);
    CHECK(__builtin_uaddl_overflow(word, 1, &u) && u == 0);
    CHECK(__builtin_uaddll_overflow(dword, 1, &ull) && ull == 0);
    CHECK(!__builtin_saddl_overflow(2, 3, &l) && l == 5);
    CHECK(__builtin_usub_overflow(0, 1, &w) && w == -1u);
    CHECK(__builtin_ssubll_overflow(low, 1, &ll));
    CHECK(__builtin_smul_overflow(65536, 65536, &i) && i == 0);
    CHECK(!__builtin_umulll_overflow(3, 4, &ull) && ull == 12);
  }
  CHECK(!__builtin_add_overflow(big, -1, &i) && i == 2147483646);
  CHECK(__builtin_add_overflow(word, 1, &u) && u == 0);
  CHECK(__builtin_sub_overflow(0u, 1u, &u) && u == -1ul);
  CHECK(!__builtin_sub_overflow(0u, 1u, &i) && i == -1);
  CHECK(__builtin_mul_overflow(word, 2, &u) && u == -2ul);
  CHECK(__builtin_mul_overflow(low, -1, &ll) && ll == low);
  CHECK(__builtin_mul_overflow(big, big, &i) && i == 1);
  CHECK(__builtin_add_overflow(100, 100, &c) && c == -56);
  CHECK(__builtin_mul_overflow_p(big, 2, (int)0));
  CHECK(!__builtin_mul_overflow_p(big, 2, (long long)0));
  return 0;
}

/* a sum of several words, each step taking the carry or the borrow of the one below */
static int
carries(void)
{
  unsigned char          b, cb;
  unsigned               w, cw;
  unsigned long long     x, cx;
  volatile unsigned long a[2] = {-1ul, 1}, n[2] = {1, 2};
  unsigned long          r[2], c;

  b = __builtin_addcb(200, 55, 1, &cb);
  CHECK(b == 0 && cb == 1);
  b = __builtin_subcb(0, 255, 1, &cb);
  CHECK(b == 0 && cb == 1);
  w = __builtin_addc(0xffffffffu, 0xffffffffu, 1, &cw);
  CHECK(w == 0xffffffffu && cw == 1);
  w = __builtin_subc(5, 3, 1, &cw);
  CHECK(w == 1 && cw == 0);
  x = __builtin_addcll(~0ull, 0, 0, &cx);
  CHECK(x == ~0ull && cx == 0);
  r[0] = __builtin_addcl(a[0], n[0], 0, &c);
  r[1] = __builtin_addcl(a[1], n[1], c, &c);
  CHECK(r[0] == 0 && r[1] == 4 && c == 0);
  r[0] = __builtin_subcl(n[0], n[1], 0, &c);
  r[1] = __builtin_subcl(n[1], n[0], c, &c);
  CHECK(r[0] == -1ul && r[1] == 0 && c == 0);
  return 0;
}

static int folded[__builtin_popcount(7) + __builtin_ctz(8) + __builtin_ffs(16)];

static int
bits(void)
{
  volatile unsigned           x     = 0x00f00000;
  volatile unsigned long long y     = 1ull << 40;
  volatile int                minus = -1;

  CHECK(sizeof(folded) == 11 * sizeof(int));
  CHECK(__builtin_clz(x) == 8 && __builtin_ctz(x) == 20 && __builtin_ffs(x) == 21);
  CHECK(__builtin_popcount(x) == 4 && __builtin_parity(x) == 0);
  CHECK(__builtin_clzll(y) == 23 && __builtin_ctzll(y) == 40);
  CHECK(__builtin_ffs(x - x) == 0 && __builtin_ffsl(minus) == 1);
  CHECK(__builtin_clrsb(minus) == 31 && __builtin_clrsbll(y) == 22);
  CHECK(__builtin_bswap16(x >> 8) == 0x00f0);
  CHECK(__builtin_bswap32(x) == 0x0000f000);
  CHECK(__builtin_bswap64(y) == 0x0000000000010000);
  return 0;
}

static int evaluated;

static int
counted(int v)
{
  ++evaluated;
  return v;
}

/* what a program that is told of a newer compiler goes on to use */
static int
of_its_version(void)
{
  char written[64] = {0};

  __builtin___clear_cache(written, written + sizeof(written));
  CHECK(__FLOAT_WORD_ORDER__ == __ORDER_LITTLE_ENDIAN__);
  /* the typed ones convert what they are given */
  CHECK(__builtin_signbitf(-1) && !__builtin_signbitl(1));
  return 0;
}

/* known sizes are moved in place, others by the library */
static int
memory_builtins(void)
{
  unsigned char a[160], b[160];
  unsigned long n = 7;
  int           i, bad = 0;

  for (i = 0; i < 160; ++i)
    a[i] = i, b[i] = 200;
  CHECK(__builtin_memcpy(b + 1, a + 3, 15) == b + 1);
  CHECK(b[0] == 200 && b[1] == 3 && b[15] == 17 && b[16] == 200);
  CHECK(__builtin_memset(b + 1, 0x1ab, 11) == b + 1);
  CHECK(b[0] == 200 && b[1] == 0xab && b[11] == 0xab && b[12] == 14);
  __builtin_memcpy(b, a, sizeof(a));
  __builtin_memcpy(b, a + 1, n);
  CHECK(b[0] == 1 && b[6] == 7 && b[7] == 7);
  __builtin_memset(b, counted(5), 4);
  __builtin_memset(b + 4, 6, n);
  CHECK(b[3] == 5 && b[4] == 6 && b[10] == 6 && b[11] == 11);
  __builtin_memcpy(b, a, 0);
  for (i = 11; i < 160; ++i)
    bad += b[i] != i;
  CHECK(!bad && b[0] == 5);
  return 0;
}

static int
other_builtins(void)
{
  volatile double zero = 0, one = 1;
  char            buf[8];
  int             i;

  CHECK(__builtin_choose_expr(1, 2, "no") == 2);
  CHECK(sizeof(__builtin_choose_expr(0, 1, 2.0)) == sizeof(double));
  CHECK(__builtin_isnan(zero / zero) && !__builtin_isnan(one));
  CHECK(__builtin_isinf(one / zero) && __builtin_isinf(-one / zero) && !__builtin_isinf(one));
  CHECK(__builtin_isfinite(one) && !__builtin_isfinite(__builtin_inf()));
  __builtin_memcpy(buf, "seven", 6);
  CHECK(__builtin_strlen(buf) == 5 && __builtin_memcmp(buf, "seven", 5) == 0);
  CHECK(__builtin_expect(counted(3), 3) == 3 && evaluated == 1);
  __builtin_prefetch(buf + counted(0), 0, 1);
  CHECK(evaluated == 2);
  CHECK(__builtin_object_size(buf, 0) == (__SIZE_TYPE__)-1 || __builtin_object_size(buf, 0) == 8);
  /* a loop over temporaries of 128 bits takes no new stack each round */
  for (i = 0; i < 1000000; ++i) {
    unsigned long r;

    if (__builtin_mul_overflow((unsigned long)i, 3ul, &r))
      return 1;
  }
  return 0;
}

typedef struct {
  int         token;
  const char *pattern;
} table_t[];

static const table_t two  = {{1, "a"}, {2, "b"}};
static const table_t four = {{1, "a"}, {2, "b"}, {3, "c"}, {4, 0}};

static int
declarations(void)
{
  static const int            named = "lit" ? sizeof("lit") - 1 : 0, none = (void *)0 ? 7 : 3;
  int __attribute__((unused)) a = 1, __attribute__((unused)) b = 2;
#ifdef __SIZEOF_INT128__
  __uint128_t wide = (__uint128_t)0xffffffffu * 0xffffffffu * 16;

  CHECK((unsigned long)(wide >> 64) == 15);

  /* a step of a value held by address gives the old or the new one, as of any other */
  __int128 step = (__int128)1 << 64, old;

  old = step++;
  CHECK(old == (__int128)1 << 64 && step == old + 1);
  old = step--;
  CHECK(old - step == 1 && --step == ((__int128)1 << 64) - 1 && ++step == (__int128)1 << 64);
#endif
  _Complex double turning = 2.0 + 3.0i, turned = turning++;

  CHECK(__real__ turned == 2 && __real__ turning == 3 && __imag__ turning == 3);

  /* each object of an array type of unknown length has its own length */
  CHECK(sizeof(two) / sizeof(two[0]) == 2 && sizeof(four) / sizeof(four[0]) == 4);
  CHECK(sizeof((table_t){{0, 0}}) == sizeof(two[0]));
  CHECK(named == 3 && none == 3 && a + b == 3);
  return 0;
}

/* what a kernel without a feature is made of: a test that is constant through
 * inline functions, one of which grows past what is copied by its size, and
 * behind it a function that is nowhere */
extern int nowhere(int);

static inline __attribute__((always_inline)) int
spread(const unsigned long *p, int n)
{
  unsigned long a = p[0] ^ n, b = p[0] + n, c = p[0] * n, d = p[0] - n;

  a += b << 3, b ^= c >> 5, c += d * 7, d ^= a << 9;
  a ^= c >> 2, b += d << 4, c ^= a * 5, d += b >> 6;
  a += d * 3, b ^= a >> 7, c += b << 8, d ^= c * 9;
  return (a + b + c + d) != 0;
}

static inline int
never(const unsigned long *p)
{
  return 0 && spread(p, 22);
}

static inline int
never_either(const unsigned long *p)
{
  return never(p + 1);
}

static int
pruned(void)
{
  unsigned long words[2] = {1, 2};

  /* asked twice, so that neither is copied as what one call names */
  if (never_either(words))
    return nowhere(1);
  if (never_either(words) || never(words))
    return nowhere(2);
  return 0;
}

int
main(void)
{
  int r;

  if ((r = empty_structs()) || (r = overflow()) || (r = carries()) || (r = bits())
      || (r = other_builtins()) || (r = memory_builtins()) || (r = dead_references())
      || (r = declarations()) || (r = pruned()) || (r = of_its_version()))
    return r;
  return 0;
}
