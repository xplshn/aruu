/* tf.c: what a compiler calls the arithmetic, comparisons and conversions of __float128, by the names that the
 * libraries it did not build call. quad.c does the work, in the rounding mode of the sse unit, and what it
 * reports is raised there */
#ifdef __SIZEOF_FLOAT128__
#include <stdbool.h>
#include <stdint.h>
#include "quad.h"

/* each program and library links its own copy, so none is exported for another to call */
#pragma GCC visibility push(hidden)

static struct quad
bits(__float128 x)
{
  struct quad q;

  __builtin_memcpy(&q, &x, sizeof q);
  return q;
}

static struct quadenv
enter(void)
{
  struct quadenv env = {0, 0};
  unsigned       csr;

  __asm__ __volatile__("stmxcsr %0" : "=m"(csr));
  env.round = csr >> 13 & 3;
  return env;
}

/* by an operation that raises each, so that a program which traps them is stopped */
static void
leave(const struct quadenv *env)
{
  volatile float x, y, z;

  if (!env->flags)
    return;
  if (env->flags & QUADINVALID)
    x = 0, y = 0, z = x / y;
  if (env->flags & QUADDIVBYZERO)
    x = 1, y = 0, z = x / y;
  if (env->flags & QUADOVERFLOW)
    x = 0x1p127f, z = x * x;
  if (env->flags & QUADUNDERFLOW)
    x = 0x1p-126f, z = x * x;
  if (env->flags & QUADINEXACT)
    x = 1, y = 3, z = x / y;
  (void)z;
}

static __float128
result(struct quad q, const struct quadenv *env)
{
  __float128 x;

  leave(env);
  __builtin_memcpy(&x, &q, sizeof x);
  return x;
}

#define BINARY(name, op)                              \
  __float128 name(__float128 a, __float128 b);        \
  __float128 name(__float128 a, __float128 b)         \
  {                                                   \
    struct quadenv env = enter();                     \
    struct quad    r   = op(bits(a), bits(b), &env);  \
                                                      \
    return result(r, &env);                           \
  }
BINARY(__addtf3, __quad_add)
BINARY(__subtf3, __quad_sub)
BINARY(__multf3, __quad_mul)
BINARY(__divtf3, __quad_div)

static enum quadorder
compare(__float128 a, __float128 b, bool signaling)
{
  struct quadenv env = enter();
  enum quadorder c   = __quad_compare(bits(a), bits(b), signaling, &env);

  leave(&env);
  return c;
}

/* what each returns is compared with zero by its caller, and an unordered pair must fail that test */
#define ORDER(name, signaling, unordered)                                   \
  int name(__float128 a, __float128 b);                                     \
  int name(__float128 a, __float128 b)                                      \
  {                                                                         \
    enum quadorder c = compare(a, b, signaling);                            \
                                                                            \
    return c == QUADUNORDERED ? (unordered) : (int)c;                       \
  }
ORDER(__eqtf2, false, 1)
ORDER(__netf2, false, 1)
ORDER(__lttf2, true, 2)
ORDER(__letf2, true, 2)
ORDER(__gttf2, true, -2)
ORDER(__getf2, true, -2)

int __unordtf2(__float128 a, __float128 b);
int
__unordtf2(__float128 a, __float128 b)
{
  return compare(a, b, false) == QUADUNORDERED;
}

/* the other binary formats, their bits moved as they are */
#define CONVERSIONS(suffix, type, format, size)                                   \
  __float128 __extend##suffix##tf2(type a);                                       \
  __float128 __extend##suffix##tf2(type a)                                        \
  {                                                                               \
    struct quadenv env = enter();                                                 \
    struct quad    q   = {0, 0};                                                  \
                                                                                  \
    __builtin_memcpy(&q, &a, size);                                               \
    q = __quad_extend(q, &format, &env);                                            \
    return result(q, &env);                                                       \
  }                                                                               \
                                                                                  \
  type __trunctf##suffix##2(__float128 a);                                        \
  type __trunctf##suffix##2(__float128 a)                                         \
  {                                                                               \
    struct quadenv env = enter();                                                 \
    struct quad    q   = __quad_truncate(bits(a), &format, &env);                   \
    type           r   = 0;                                                       \
                                                                                  \
    leave(&env);                                                                  \
    __builtin_memcpy(&r, &q, size);                                               \
    return r;                                                                     \
  }
CONVERSIONS(sf, float, __quadbinary32, 4)
CONVERSIONS(df, double, __quadbinary64, 8)
/* ten of the bytes of a long double are its value */
CONVERSIONS(xf, long double, __quadextended, 10)

static struct quad
toint(__float128 a, int width, bool issigned)
{
  struct quadenv env = enter();
  struct quad    r   = __quad_toint(bits(a), width, issigned, &env);

  leave(&env);
  return r;
}

static __float128
fromint(uint64_t hi, uint64_t lo, bool issigned)
{
  struct quadenv env = enter();
  struct quad    v   = {lo, hi};
  struct quad    r   = __quad_fromint(v, issigned, &env);

  return result(r, &env);
}

#define INTEGERS(suffix, type, width)                                                   \
  type          __fixtf##suffix(__float128 a);                                          \
  unsigned type __fixunstf##suffix(__float128 a);                                       \
  __float128    __float##suffix##tf(type a);                                            \
  __float128    __floatun##suffix##tf(unsigned type a);                                 \
                                                                                        \
  type __fixtf##suffix(__float128 a)                                                    \
  {                                                                                     \
    return (type)toint(a, width, true).lo;                                              \
  }                                                                                     \
                                                                                        \
  unsigned type __fixunstf##suffix(__float128 a)                                        \
  {                                                                                     \
    return (unsigned type)toint(a, width, false).lo;                                    \
  }                                                                                     \
                                                                                        \
  __float128 __float##suffix##tf(type a)                                                \
  {                                                                                     \
    return fromint((uint64_t)((long long)a >> 63), (uint64_t)(long long)a, true);       \
  }                                                                                     \
                                                                                        \
  __float128 __floatun##suffix##tf(unsigned type a)                                     \
  {                                                                                     \
    return fromint(0, a, false);                                                        \
  }
INTEGERS(si, int, 32)
INTEGERS(di, long long, 64)

#ifdef __SIZEOF_INT128__
__extension__ typedef unsigned __int128 u128;
__extension__ typedef __int128          s128;

s128       __fixtfti(__float128 a);
u128       __fixunstfti(__float128 a);
__float128 __floattitf(s128 a);
__float128 __floatuntitf(u128 a);

s128
__fixtfti(__float128 a)
{
  struct quad r = toint(a, 128, true);

  return (s128)((u128)r.hi << 64 | r.lo);
}

u128
__fixunstfti(__float128 a)
{
  struct quad r = toint(a, 128, false);

  return (u128)r.hi << 64 | r.lo;
}

__float128
__floattitf(s128 a)
{
  return fromint((uint64_t)((u128)a >> 64), (uint64_t)a, true);
}

__float128
__floatuntitf(u128 a)
{
  return fromint((uint64_t)(a >> 64), (uint64_t)a, false);
}
#endif

#else
/* a translation unit holds a declaration */
typedef int tfnone;
#endif
