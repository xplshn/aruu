/* quadconst.c: what the compiler itself needs of __float128 and libccrt does not: reading a
 * literal, rounded once from all of its digits, and moving a constant to and from the long double
 * it holds the others in */
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "util.h"
#include "cc.h"

/* a whole number of any size, the lowest word first */
struct big {
  uint32_t *word;
  size_t    len, cap;
};

static void
bigpush(struct big *a, uint32_t w)
{
  if (a->len == a->cap) {
    a->cap  = a->cap ? a->cap * 2 : 16;
    a->word = xreallocarray(a->word, a->cap, sizeof(a->word[0]));
  }
  a->word[a->len++] = w;
}

/* a = a * by + add */
static void
bigmuladd(struct big *a, uint32_t by, uint32_t add)
{
  uint64_t carry = add;
  size_t   i;

  for (i = 0; i < a->len; ++i) {
    carry += (uint64_t)a->word[i] * by;
    a->word[i] = (uint32_t)carry;
    carry >>= 32;
  }
  if (carry)
    bigpush(a, (uint32_t)carry);
}

static long
bigbits(const struct big *a)
{
  uint32_t w;
  long     n;

  if (!a->len)
    return 0;
  n = (long)(a->len - 1) * 32;
  for (w = a->word[a->len - 1]; w; w >>= 1)
    ++n;
  return n;
}

static int
bigbit(const struct big *a, long i)
{
  return i >= 0 && (size_t)i / 32 < a->len && a->word[i / 32] >> i % 32 & 1;
}

static void
bigset(struct big *a, long i)
{
  while (a->len <= (size_t)i / 32)
    bigpush(a, 0);
  a->word[i / 32] |= 1u << i % 32;
}

static int
bigcmp(const struct big *a, const struct big *b)
{
  size_t i;

  if (a->len != b->len)
    return a->len < b->len ? -1 : 1;
  for (i = a->len; i-- > 0;) {
    if (a->word[i] != b->word[i])
      return a->word[i] < b->word[i] ? -1 : 1;
  }
  return 0;
}

/* a -= b, which is not above it */
static void
bigsub(struct big *a, const struct big *b)
{
  uint64_t borrow = 0;
  size_t   i;

  for (i = 0; i < a->len; ++i) {
    uint64_t d = (uint64_t)a->word[i] - (i < b->len ? b->word[i] : 0) - borrow;

    a->word[i] = (uint32_t)d;
    borrow     = d >> 63;
  }
  while (a->len && !a->word[a->len - 1])
    --a->len;
}

/* num * 2^scale / den rounded to binary128. den is null for one */
static struct quad
bigquad(const struct big *num, long scale, const struct big *den)
{
  struct quadenv    env      = {QUADNEAREST, 0};
  struct big        quotient = {0}, rest = {0};
  const struct big *value = num;
  struct quad       sig   = {0, 0};
  long              i, bits, extra = 0;
  bool              lost = false;

  if (!num->len)
    return sig;
  if (den) {
    /* enough places of the quotient for the significand and the bits that round it */
    extra = bigbits(den) - bigbits(num) + QUADPOINT + 3;
    if (extra < 0)
      extra = 0;
    for (i = bigbits(num) + extra - 1; i >= 0; --i) {
      int bit = bigbit(num, i - extra);

      bigmuladd(&rest, 2, bit);
      if (bigcmp(&rest, den) >= 0) {
        bigsub(&rest, den);
        bigset(&quotient, i);
      }
    }
    lost  = rest.len != 0;
    value = &quotient;
  }
  bits = bigbits(value);
  for (i = 0; i <= QUADPOINT; ++i) {
    if (bigbit(value, bits - 1 - QUADPOINT + i)) {
      if (i < 64)
        sig.lo |= 1ull << i;
      else
        sig.hi |= 1ull << (i - 64);
    }
  }
  for (i = bits - 2 - QUADPOINT; i >= 0 && !lost; --i)
    lost = bigbit(value, i);
  sig.lo |= lost;
  free(quotient.word);
  free(rest.word);
  return __quad_round(false, bits - 1 - extra + scale, sig, &env);
}

/* the literal of a floating constant, up to its suffix */
struct quad
quadliteral(const char *s)
{
  struct big  num = {0}, den = {0};
  struct quad q;
  bool        hex = s[0] == '0' && (s[1] == 'x' || s[1] == 'X'), point = false;
  uint32_t    base = hex ? 16 : 10;
  long        exp = 0, places = 0, digits = 0, e;

  if (hex)
    s += 2;
  for (; (hex ? isxdigit((unsigned char)*s) : isdigit((unsigned char)*s)) || *s == '.'; ++s) {
    if (*s == '.') {
      point = true;
      continue;
    }
    if (num.len || *s != '0') {
      bigmuladd(&num, base, isdigit((unsigned char)*s) ? *s - '0' : (*s | 32) - 'a' + 10);
      ++digits;
    }
    if (point)
      ++places;
  }
  if (*s && strchr(hex ? "pP" : "eE", *s)) {
    e = strtol(s + 1, NULL, 10);
    /* far outside of every format, so that the sums below cannot overflow */
    exp = e > 1000000 ? 1000000 : e < -1000000 ? -1000000 : e;
  }
  if (hex) {
    q = bigquad(&num, exp - 4 * places, NULL);
  } else {
    exp -= places;
    /* a value of more than 5000 digits is infinite, and one below 10^-5000 is zero */
    if (num.len && exp + digits > 5000) {
      q = bigquad(&num, 100000, NULL);
    } else if (num.len && exp + digits < -5000) {
      q = bigquad(&num, -100000, NULL);
    } else if (exp >= 0) {
      while (num.len && exp--)
        bigmuladd(&num, 10, 0);
      q = bigquad(&num, 0, NULL);
    } else {
      bigpush(&den, 1);
      while (num.len && exp++)
        bigmuladd(&den, 10, 0);
      q = bigquad(&num, 0, &den);
    }
  }
  free(num.word);
  free(den.word);
  return q;
}

struct quad
quadfromlong(long double f)
{
  struct quadenv env = {QUADNEAREST, 0};
  struct quad    sig = {0, 0}, q = {0, 0};
  bool           negative = signbit(f) != 0;
  long double    mantissa;
  int            exp;

  if (isnan(f) || isinf(f)) {
    q.hi = 0x7fffull << 48 | (isnan(f) ? 1ull << 47 : 0) | (uint64_t)negative << 63;
    return q;
  }
  if (f == 0) {
    q.hi = (uint64_t)negative << 63;
    return q;
  }
  /* 128 places of it, of which a long double has no more than 113 */
  mantissa = ldexpl(frexpl(negative ? -f : f, &exp), 64);
  sig.hi   = (uint64_t)mantissa;
  sig.lo   = (uint64_t)ldexpl(mantissa - sig.hi, 64);
  q.lo     = (sig.lo >> 12 | sig.hi << 52) | ((sig.lo & 0xfff) != 0);
  q.hi     = sig.hi >> 12;
  return __quad_round(negative, exp - 1, q, &env);
}

/* q rounded to the format f, as a long double holds it. every value of one up to the 80 bits of the
 * x87 is exact in the 64 bits read here */
long double
quadtolong(struct quad q, const struct quadformat *f)
{
  struct quadenv env = {QUADNEAREST, 0};
  struct quad    b   = __quad_extend(__quad_truncate(q, f, &env), f, &env);
  int            exp = (int)(b.hi >> 48 & 0x7fff);
  uint64_t       mantissa;
  long double    v;

  mantissa = (b.hi << 15 | b.lo >> 49) | (uint64_t)(exp != 0) << 63;
  if (exp == 0x7fff)
    v = b.lo | b.hi << 16 ? NAN : INFINITY;
  else
    v = ldexpl(mantissa, (exp ? exp : 1) - 16383 - 63);
  return b.hi >> 63 ? -v : v;
}
