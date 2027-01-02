/* quad.c: see quad.h. a value is unpacked to a sign, an exponent and a significand with its leading one at
 * bit QUADPOINT, worked on, and packed by the one routine that rounds, whatever format it goes to */
#include "quad.h"

/* each program and library links its own copy, so none is exported for another to call */
#pragma GCC visibility push(hidden)

const struct quadformat __quadbinary32  = {8, 23, false};
const struct quadformat __quadbinary64  = {11, 52, false};
const struct quadformat __quadextended  = {15, 63, true};
const struct quadformat __quadbinary128 = {15, 112, false};

enum class {
  ZERO,
  FINITE,
  INFINITE,
  NOTNUMBER,
};

struct unpacked {
  bool       negative;
  enum class class;
  long       exp;
  /* of a nan, its fraction with the top bit at QUADPOINT - 1 */
  struct quad sig;
};

static struct quad
make(uint64_t hi, uint64_t lo)
{
  struct quad q;

  q.lo = lo;
  q.hi = hi;
  return q;
}

static bool
iszero(struct quad a)
{
  return !(a.lo | a.hi);
}

static struct quad
add128(struct quad a, struct quad b)
{
  uint64_t lo = a.lo + b.lo;

  return make(a.hi + b.hi + (lo < a.lo), lo);
}

static struct quad
sub128(struct quad a, struct quad b)
{
  return make(a.hi - b.hi - (a.lo < b.lo), a.lo - b.lo);
}

static int
cmp128(struct quad a, struct quad b)
{
  if (a.hi != b.hi)
    return a.hi < b.hi ? -1 : 1;
  if (a.lo != b.lo)
    return a.lo < b.lo ? -1 : 1;
  return 0;
}

static struct quad
shl128(struct quad a, int n)
{
  if (n == 0)
    return a;
  if (n >= 128)
    return make(0, 0);
  if (n >= 64)
    return make(a.lo << (n - 64), 0);
  return make(a.hi << n | a.lo >> (64 - n), a.lo << n);
}

static struct quad
shr128(struct quad a, int n)
{
  if (n == 0)
    return a;
  if (n >= 128)
    return make(0, 0);
  if (n >= 64)
    return make(0, a.hi >> (n - 64));
  return make(a.hi >> n, a.lo >> n | a.hi << (64 - n));
}

static struct quad
low(int n)
{
  return sub128(shl128(make(0, 1), n), make(0, 1));
}

static struct quad
and128(struct quad a, struct quad b)
{
  return make(a.hi & b.hi, a.lo & b.lo);
}

static struct quad
or128(struct quad a, struct quad b)
{
  return make(a.hi | b.hi, a.lo | b.lo);
}

/* right, with the lowest bit left set when a one was shifted out */
static struct quad
shrsticky(struct quad a, long n)
{
  struct quad r;

  if (n <= 0)
    return a;
  if (n >= 128)
    return make(0, !iszero(a));
  r = shr128(a, (int)n);
  r.lo |= !iszero(and128(a, low((int)n)));
  return r;
}

/* the place of the highest one, -1 for none */
static int
top(struct quad a)
{
  uint64_t w = a.hi ? a.hi : a.lo;
  int      n = a.hi ? 64 : 0, step;

  if (!w)
    return -1;
  for (step = 32; step; step >>= 1) {
    if (w >> step) {
      w >>= step;
      n += step;
    }
  }
  return n;
}

static struct unpacked
unpack(struct quad bits, const struct quadformat *f)
{
  struct unpacked u;
  int             stored = f->fracbits + f->explicitone;
  long            bias = (1l << (f->expbits - 1)) - 1, biased;
  struct quad     frac = and128(bits, low(f->fracbits));

  u.negative = shr128(bits, stored + f->expbits).lo & 1;
  biased     = (long)(shr128(bits, stored).lo & ((1u << f->expbits) - 1));
  if (biased == (1l << f->expbits) - 1) {
    u.class = iszero(frac) ? INFINITE : NOTNUMBER;
    u.exp   = 0;
    u.sig   = shl128(frac, QUADPOINT - f->fracbits);
    return u;
  }
  if (f->explicitone)
    frac = and128(bits, low(stored));
  else if (biased)
    frac = or128(frac, shl128(make(0, 1), f->fracbits));
  if (iszero(frac)) {
    u.class = ZERO;
    u.exp   = 0;
    u.sig   = frac;
    return u;
  }
  u.class = FINITE;
  u.sig   = shl128(frac, QUADPOINT - f->fracbits);
  u.exp   = (biased ? biased : 1) - bias;
  /* a denormal gets its leading one where the others have it */
  while (top(u.sig) < QUADPOINT) {
    u.sig = shl128(u.sig, 1);
    u.exp--;
  }
  return u;
}

static struct quad
encode(bool negative, long biased, struct quad frac, const struct quadformat *f)
{
  int stored = f->fracbits + f->explicitone;

  frac = and128(frac, low(stored));
  frac = or128(frac, shl128(make(0, (uint64_t)biased), stored));
  return or128(frac, shl128(make(0, negative), stored + f->expbits));
}

static struct quad
infinity(bool negative, const struct quadformat *f)
{
  struct quad one = f->explicitone ? shl128(make(0, 1), f->fracbits) : make(0, 0);

  return encode(negative, (1l << f->expbits) - 1, one, f);
}

/* the nan of u in the format f, made quiet, with as much of its fraction as the format holds */
static struct quad
quiet(struct unpacked u, const struct quadformat *f)
{
  struct quad frac = shr128(u.sig, QUADPOINT - f->fracbits);

  frac = or128(frac, shl128(make(0, 1), f->fracbits - 1));
  if (f->explicitone)
    frac = or128(frac, shl128(make(0, 1), f->fracbits));
  return encode(u.negative, (1l << f->expbits) - 1, frac, f);
}

static bool
issignaling(struct unpacked u)
{
  return u.class == NOTNUMBER && !(shr128(u.sig, QUADPOINT - 1).lo & 1);
}

/* what an operation with no value gives: negative, quiet and no payload, as the sse unit does */
static struct quad
invalid(const struct quadformat *f, struct quadenv *env)
{
  struct unpacked u = {true, NOTNUMBER, 0, {0, 0}};

  env->flags |= QUADINVALID;
  return quiet(u, f);
}

static bool
roundsup(bool negative, struct quad kept, struct quad rest, struct quad half, int round)
{
  int c;

  switch (round) {
    case QUADDOWN:
      return negative && !iszero(rest);
    case QUADUP:
      return !negative && !iszero(rest);
    case QUADZERO:
      return false;
  }
  c = cmp128(rest, half);
  return c > 0 || (c == 0 && kept.lo & 1);
}

/* the value sig * 2^(exp - QUADPOINT) in the format f. sig is zero or has its leading one at QUADPOINT */
static struct quad
pack(bool negative, long exp, struct quad sig, const struct quadformat *f, struct quadenv *env)
{
  long        bias = (1l << (f->expbits - 1)) - 1, emin = 1 - bias;
  int         cut  = QUADPOINT - f->fracbits;
  struct quad half = shl128(make(0, 1), cut - 1), full = shl128(make(0, 1), f->fracbits + 1);
  struct quad kept, rest;
  bool        tiny = false;

  if (iszero(sig))
    return encode(negative, 0, sig, f);
  if (exp < emin) {
    /* tiny is what is still below the smallest normal once rounded with no bound on the exponent */
    kept = shr128(sig, cut);
    rest = and128(sig, low(cut));
    tiny = exp < emin - 1
           || !roundsup(negative, kept, rest, half, env->round)
           || cmp128(add128(kept, make(0, 1)), full) != 0;
    sig = shrsticky(sig, emin - exp);
    exp = emin;
  }
  kept = shr128(sig, cut);
  rest = and128(sig, low(cut));
  if (!iszero(rest)) {
    env->flags |= QUADINEXACT;
    if (tiny)
      env->flags |= QUADUNDERFLOW;
    if (roundsup(negative, kept, rest, half, env->round))
      kept = add128(kept, make(0, 1));
  }
  if (cmp128(kept, full) == 0) {
    kept = shr128(kept, 1);
    exp++;
  }
  if (exp > bias) {
    env->flags |= QUADOVERFLOW | QUADINEXACT;
    /* rounding toward zero stops at the largest number */
    if (env->round == QUADZERO || env->round == (negative ? QUADUP : QUADDOWN)) {
      struct quad largest = low(f->fracbits + f->explicitone);

      return encode(negative, (1l << f->expbits) - 2, largest, f);
    }
    return infinity(negative, f);
  }
  /* with no leading one it is a denormal */
  return encode(negative, shr128(kept, f->fracbits).lo & 1 ? exp + bias : 0, kept, f);
}

struct quad
__quad_round(bool negative, long exp, struct quad sig, struct quadenv *env)
{
  return pack(negative, exp, sig, &__quadbinary128, env);
}

static struct quad
packed(struct unpacked u, struct quadenv *env)
{
  if (u.class == INFINITE)
    return infinity(u.negative, &__quadbinary128);
  return pack(u.negative, u.exp, u.sig, &__quadbinary128, env);
}

/* the nan the result of two operands is when either is one. of two, the larger fraction wins, and of two
 * alike the first for + and *, the second for - and /, as the run time of other compilers has it on x86 */
static struct quad
propagate(struct unpacked a, struct unpacked b, bool first, struct quadenv *env)
{
  int c;

  if (issignaling(a) || issignaling(b))
    env->flags |= QUADINVALID;
  if (a.class != NOTNUMBER)
    return quiet(b, &__quadbinary128);
  if (b.class != NOTNUMBER)
    return quiet(a, &__quadbinary128);
  c = cmp128(a.sig, b.sig);
  return quiet(c > 0 || (c == 0 && first) ? a : b, &__quadbinary128);
}

static struct quad
addsigned(struct quad x, struct quad y, bool subtract, struct quadenv *env)
{
  struct unpacked a = unpack(x, &__quadbinary128), b = unpack(y, &__quadbinary128), t;

  if (a.class == NOTNUMBER || b.class == NOTNUMBER)
    return propagate(a, b, !subtract, env);
  b.negative ^= subtract;
  if (a.class == INFINITE) {
    if (b.class == INFINITE && a.negative != b.negative)
      return invalid(&__quadbinary128, env);
    return packed(a, env);
  }
  if (b.class == INFINITE)
    return packed(b, env);
  if (a.class == ZERO && b.class == ZERO) {
    if (a.negative != b.negative)
      a.negative = env->round == QUADDOWN;
    return encode(a.negative, 0, make(0, 0), &__quadbinary128);
  }
  if (a.class == ZERO)
    return packed(b, env);
  if (b.class == ZERO)
    return packed(a, env);
  /* a is the one of the larger magnitude */
  if (a.exp < b.exp || (a.exp == b.exp && cmp128(a.sig, b.sig) < 0)) {
    t = a;
    a = b;
    b = t;
  }
  b.sig = shrsticky(b.sig, a.exp - b.exp);
  if (a.negative == b.negative) {
    a.sig = add128(a.sig, b.sig);
    if (top(a.sig) > QUADPOINT) {
      a.sig = shrsticky(a.sig, 1);
      a.exp++;
    }
  } else {
    a.sig = sub128(a.sig, b.sig);
    if (iszero(a.sig))
      return encode(env->round == QUADDOWN, 0, a.sig, &__quadbinary128);
    while (top(a.sig) < QUADPOINT) {
      a.sig = shl128(a.sig, 1);
      a.exp--;
    }
  }
  return packed(a, env);
}

struct quad
__quad_add(struct quad a, struct quad b, struct quadenv *env)
{
  return addsigned(a, b, false, env);
}

struct quad
__quad_sub(struct quad a, struct quad b, struct quadenv *env)
{
  return addsigned(a, b, true, env);
}

/* the 128 bit product of two words */
static struct quad
mulwords(uint64_t a, uint64_t b)
{
  uint64_t al = a & 0xffffffffu, ah = a >> 32, bl = b & 0xffffffffu, bh = b >> 32;
  uint64_t ll = al * bl, hl = ah * bl + (ll >> 32), lh = al * bh + (hl & 0xffffffffu);

  return make(ah * bh + (hl >> 32) + (lh >> 32), lh << 32 | (ll & 0xffffffffu));
}

struct quad
__quad_mul(struct quad x, struct quad y, struct quadenv *env)
{
  struct unpacked a = unpack(x, &__quadbinary128), b = unpack(y, &__quadbinary128), r;
  struct quad     m, n, high, lower, mid;
  /* the guard places of an operand are zeros */
  int             guard = QUADPOINT - __quadbinary128.fracbits;
  int             cut;

  if (a.class == NOTNUMBER || b.class == NOTNUMBER)
    return propagate(a, b, true, env);
  r.negative = a.negative ^ b.negative;
  if (a.class == INFINITE || b.class == INFINITE) {
    if (a.class == ZERO || b.class == ZERO)
      return invalid(&__quadbinary128, env);
    return infinity(r.negative, &__quadbinary128);
  }
  if (a.class == ZERO || b.class == ZERO)
    return encode(r.negative, 0, make(0, 0), &__quadbinary128);
  m = shr128(a.sig, guard);
  n = shr128(b.sig, guard);
  /* 226 bits, high:lower */
  lower = mulwords(m.lo, n.lo);
  high  = mulwords(m.hi, n.hi);
  mid   = add128(mulwords(m.lo, n.hi), mulwords(m.hi, n.lo));
  lower = add128(lower, make(mid.lo, 0));
  high  = add128(high, make(0, mid.hi + (cmp128(lower, make(mid.lo, 0)) < 0)));
  /* the product of two significands of 112 places has 224, of which QUADPOINT are kept */
  cut   = 2 * __quadbinary128.fracbits - QUADPOINT;
  r.sig = or128(shl128(high, 128 - cut), shr128(lower, cut));
  r.sig.lo |= !iszero(and128(lower, low(cut)));
  r.exp   = a.exp + b.exp;
  r.class = FINITE;
  if (top(r.sig) > QUADPOINT) {
    r.sig = shrsticky(r.sig, 1);
    r.exp++;
  }
  return packed(r, env);
}

struct quad
__quad_div(struct quad x, struct quad y, struct quadenv *env)
{
  struct unpacked a = unpack(x, &__quadbinary128), b = unpack(y, &__quadbinary128), r;
  struct quad     rest;
  int             i;

  if (a.class == NOTNUMBER || b.class == NOTNUMBER)
    return propagate(a, b, false, env);
  r.negative = a.negative ^ b.negative;
  if (a.class == INFINITE) {
    if (b.class == INFINITE)
      return invalid(&__quadbinary128, env);
    return infinity(r.negative, &__quadbinary128);
  }
  if (b.class == INFINITE || (a.class == ZERO && b.class != ZERO))
    return encode(r.negative, 0, make(0, 0), &__quadbinary128);
  if (b.class == ZERO) {
    if (a.class == ZERO)
      return invalid(&__quadbinary128, env);
    env->flags |= QUADDIVBYZERO;
    return infinity(r.negative, &__quadbinary128);
  }
  r.class = FINITE;
  r.exp   = a.exp - b.exp;
  rest    = a.sig;
  if (cmp128(rest, b.sig) < 0) {
    rest = shl128(rest, 1);
    r.exp--;
  }
  /* long division, a bit a turn */
  r.sig = make(0, 0);
  for (i = QUADPOINT; i >= 0; --i) {
    if (cmp128(rest, b.sig) >= 0) {
      rest = sub128(rest, b.sig);
      r.sig = or128(r.sig, shl128(make(0, 1), i));
    }
    rest = shl128(rest, 1);
  }
  r.sig.lo |= !iszero(rest);
  return packed(r, env);
}

bool
__quad_isnan(struct quad a)
{
  return unpack(a, &__quadbinary128).class == NOTNUMBER;
}

enum quadorder
__quad_compare(struct quad x, struct quad y, bool signaling, struct quadenv *env)
{
  struct unpacked a = unpack(x, &__quadbinary128), b = unpack(y, &__quadbinary128);
  struct quad     mx = and128(x, low(127)), my = and128(y, low(127));
  int             c;

  if (a.class == NOTNUMBER || b.class == NOTNUMBER) {
    if (signaling || issignaling(a) || issignaling(b))
      env->flags |= QUADINVALID;
    return QUADUNORDERED;
  }
  if (a.class == ZERO && b.class == ZERO)
    return QUADEQUAL;
  if (a.negative != b.negative)
    return a.negative ? QUADLESS : QUADGREATER;
  c = cmp128(mx, my);
  if (a.negative)
    c = -c;
  return c < 0 ? QUADLESS : c > 0 ? QUADGREATER : QUADEQUAL;
}

struct quad
__quad_extend(struct quad bits, const struct quadformat *f, struct quadenv *env)
{
  struct unpacked u = unpack(bits, f);

  if (u.class == NOTNUMBER) {
    if (issignaling(u))
      env->flags |= QUADINVALID;
    return quiet(u, &__quadbinary128);
  }
  return packed(u, env);
}

struct quad
__quad_truncate(struct quad bits, const struct quadformat *f, struct quadenv *env)
{
  struct unpacked u = unpack(bits, &__quadbinary128);

  if (u.class == NOTNUMBER) {
    if (issignaling(u))
      env->flags |= QUADINVALID;
    return quiet(u, f);
  }
  if (u.class == INFINITE)
    return infinity(u.negative, f);
  return pack(u.negative, u.exp, u.sig, f, env);
}

struct quad
__quad_fromint(struct quad v, bool issigned, struct quadenv *env)
{
  bool negative = issigned && v.hi >> 63;
  int  n;

  if (negative)
    v = sub128(make(0, 0), v);
  n = top(v);
  if (n < 0)
    return make(0, 0);
  v = n > QUADPOINT ? shrsticky(v, n - QUADPOINT) : shl128(v, QUADPOINT - n);
  return pack(negative, n, v, &__quadbinary128, env);
}

struct quad
__quad_toint(struct quad x, int width, bool issigned, struct quadenv *env)
{
  struct unpacked u = unpack(x, &__quadbinary128);
  /* the largest magnitude of the sign the value has */
  struct quad     bound, r;

  if (issigned)
    bound = u.negative ? shl128(make(0, 1), width - 1) : low(width - 1);
  else
    bound = u.negative ? make(0, 0) : width == 128 ? make(~0ull, ~0ull) : low(width);
  if (u.class == FINITE && u.exp < 0) {
    env->flags |= QUADINEXACT;
    return make(0, 0);
  }
  if (u.class == ZERO)
    return make(0, 0);
  if (u.class == FINITE && u.exp < 128) {
    r = u.exp > QUADPOINT ? shl128(u.sig, (int)u.exp - QUADPOINT) : shr128(u.sig, QUADPOINT - (int)u.exp);
    if (cmp128(r, bound) <= 0) {
      if (u.exp < QUADPOINT && !iszero(and128(u.sig, low(QUADPOINT - (int)u.exp))))
        env->flags |= QUADINEXACT;
      return u.negative ? sub128(make(0, 0), r) : r;
    }
  }
  /* nothing that fits: the bound of the sign, in the width */
  env->flags |= QUADINVALID;
  return issigned && u.negative ? sub128(make(0, 0), bound) : bound;
}
