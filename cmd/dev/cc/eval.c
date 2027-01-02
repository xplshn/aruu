#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include "util.h"
#include "cc.h"

enum { F = 1 << 8, S = 2 << 8 };

/* two constants under an arithmetic operator, in the precision the target
 * computes it in */
#define FLOATS(o)                                                                                  \
  (expr->type->size == 8 ? (double)l->u.constant.f o(double) r->u.constant.f                       \
                         : l->u.constant.f o       r->u.constant.f)

static struct wide
wide(unsigned long long u, unsigned long long hi)
{
  struct wide w;

  w.u  = u;
  w.hi = hi;
  return w;
}

static struct wide
wideadd(struct wide a, struct wide b)
{
  return wide(a.u + b.u, a.hi + b.hi + (a.u + b.u < a.u));
}

static struct wide
wideneg(struct wide a)
{
  return wideadd(wide(~a.u, ~a.hi), wide(1, 0));
}

static struct wide
wideshl(struct wide a, unsigned n)
{
  if (n >= 64)
    return wide(0, a.u << (n - 64));
  return n ? wide(a.u << n, a.hi << n | a.u >> (64 - n)) : a;
}

static struct wide
wideshr(struct wide a, unsigned n, bool issigned)
{
  unsigned long long fill = issigned && a.hi >> 63 ? -1ull : 0;

  if (n >= 64) {
    a = wide(a.hi, fill);
    n -= 64;
  }
  return n ? wide(a.u >> n | a.hi << (64 - n), a.hi >> n | fill << (64 - n)) : a;
}

static bool
wideless(struct wide a, struct wide b, bool issigned)
{
  unsigned long long bias = issigned ? 1ull << 63 : 0;

  return a.hi != b.hi ? (a.hi ^ bias) < (b.hi ^ bias) : a.u < b.u;
}

/* the low 128 bits of the product, a bit of b at a time */
static struct wide
widemul(struct wide a, struct wide b)
{
  struct wide r = wide(0, 0);

  for (; b.u || b.hi; b = wideshr(b, 1, false), a = wideshl(a, 1)) {
    if (b.u & 1)
      r = wideadd(r, a);
  }
  return r;
}

/* unsigned division by a divisor that is not zero, a bit of the quotient at a time */
static struct wide
widedivide(struct wide n, struct wide d, struct wide *rem)
{
  struct wide q = wide(0, 0), r = wide(0, 0);
  bool        carry;
  int         i;

  for (i = 127; i >= 0; --i) {
    carry = r.hi >> 63;
    r     = wideshl(r, 1);
    r.u |= wideshr(n, i, false).u & 1;
    if (carry || !wideless(r, d, false)) {
      r = wideadd(r, wideneg(d));
      q = wideadd(q, wideshl(wide(1, 0), i));
    }
  }
  *rem = r;
  return q;
}

static long double
widefloat(struct wide a, bool issigned, unsigned long long size)
{
  unsigned long long lost = 0;
  long double        f;
  int                n = 0;

  if (issigned && a.hi >> 63)
    return -widefloat(wideneg(a), false, size);
  /* a float or a double is rounded once more from here: 64 bits of the value, the lowest of which
   * says that more was lost, round as the whole number does */
  if (size < sizeof(long double)) {
    for (; a.hi; a = wideshr(a, 1, false), ++n)
      lost |= a.u & 1;
    a.u |= lost;
  }
  for (f = a.hi * 0x1p64L + a.u; n; --n)
    f *= 2;
  return f;
}

/* of a number that is not below zero and below 2 to the 128 */
static struct wide
widefromfloat(long double f)
{
  unsigned long long hi = f / 0x1p64L;

  return wide(f - hi * 0x1p64L, hi);
}

bool
constzero(const struct expr *e)
{
  if (e->type->kind == TYPEFLOAT128)
    return !e->u.constant.q.lo && !e->u.constant.q.hi;
  return !e->u.constant.u && (e->type->kind != TYPEINT128 || !e->u.constant.w.hi);
}

bool
constnonzero(const struct expr *e)
{
  if (e->type->kind == TYPEFLOAT128)
    return e->u.constant.q.lo || e->u.constant.q.hi << 1;
  return e->u.constant.f != 0;
}

bool
constsign(const struct expr *e)
{
  if (e->type->kind == TYPEFLOAT128)
    return e->u.constant.q.hi >> 63;
  return signbit(e->u.constant.f) != 0;
}

/* the format a floating type of the target has */
static const struct quadformat *
floatformat(const struct type *t)
{
  switch (t->kind) {
    case TYPEFLOAT:
      return &__quadbinary32;
    case TYPEDOUBLE:
      return &__quadbinary64;
    default:
      return &__quadextended;
  }
}

/* an operator on two __float128, rounded to nearest as the other floating constants are */
static void
quadbinary(struct expr *expr, enum tokenkind op, struct expr *l, struct expr *r)
{
  struct quadenv env = {QUADNEAREST, 0};
  struct quad    a = l->u.constant.q, b = r->u.constant.q;
  enum quadorder c;

  switch ((int)op) {
    case TMUL:
      expr->u.constant.q = __quad_mul(a, b, &env);
      return;
    case TDIV:
      expr->u.constant.q = __quad_div(a, b, &env);
      return;
    case TADD:
      expr->u.constant.q = __quad_add(a, b, &env);
      return;
    case TSUB:
      expr->u.constant.q = __quad_sub(a, b, &env);
      return;
    default:
      break;
  }
  c = __quad_compare(a, b, false, &env);
  switch ((int)op) {
    case TEQL:
      expr->u.constant.u = c == QUADEQUAL;
      break;
    case TNEQ:
      expr->u.constant.u = c != QUADEQUAL;
      break;
    case TLESS:
      expr->u.constant.u = c == QUADLESS;
      break;
    case TGREATER:
      expr->u.constant.u = c == QUADGREATER;
      break;
    case TLEQ:
      expr->u.constant.u = c == QUADLESS || c == QUADEQUAL;
      break;
    case TGEQ:
      expr->u.constant.u = c == QUADGREATER || c == QUADEQUAL;
      break;
    default:
      fatal("internal error; unknown binary expression");
  }
}

/* a cast of the constant l from or to __float128 */
static void
quadcast(struct expr *expr, struct expr *l)
{
  struct quadenv env = {QUADNEAREST, 0};
  struct type   *t = expr->type, *from = l->type;
  struct quad    v;

  if (t->kind == from->kind) {
    expr->u.constant = l->u.constant;
  } else if (t->kind == TYPEFLOAT128) {
    if (from->prop & PROPFLOAT) {
      expr->u.constant.q = quadfromlong(l->u.constant.f);
    } else {
      bool issigned = from->prop & PROPINT && from->u.arith.issigned;

      v.lo               = l->u.constant.u;
      v.hi               = from->kind == TYPEINT128          ? l->u.constant.w.hi
                           : issigned && l->u.constant.i < 0 ? -1ull
                                                             : 0;
      expr->u.constant.q = __quad_fromint(v, issigned, &env);
    }
  } else if (t->prop & PROPFLOAT) {
    expr->u.constant.f = quadtolong(l->u.constant.q, floatformat(t));
  } else {
    v = __quad_toint(
        l->u.constant.q, t->kind == TYPEINT128 ? 128 : t->u.arith.width, t->u.arith.issigned, &env
    );
    if (env.flags & QUADINVALID)
      error(
          &tok.loc,
          "a floating constant cannot be represented in the integer type it is converted to"
      );
    expr->u.constant.w.u  = v.lo;
    expr->u.constant.w.hi = v.hi;
  }
}

bool
constnegative(const struct expr *e)
{
  if (!e->type->u.arith.issigned)
    return false;
  return (e->type->kind == TYPEINT128 ? e->u.constant.w.hi : e->u.constant.u) >> 63;
}

bool
constfits(const struct expr *e)
{
  return e->type->kind != TYPEINT128 || e->u.constant.w.hi == (constnegative(e) ? -1ull : 0);
}

unsigned long long
converted(unsigned long long v, const struct type *t)
{
  unsigned long long m = 1ull << (t->u.arith.width - 1);

  v &= m | (m - 1);
  return t->u.arith.issigned ? (v ^ m) - m : v;
}

static void
cast(struct expr *expr)
{
  struct type *t;

  t = expr->type;
  if (t->prop & PROPFLOAT) {
    if (t->size == 4)
      expr->u.constant.f = (float)expr->u.constant.f;
    else if (t->size == 8)
      expr->u.constant.f = (double)expr->u.constant.f;
  } else if (t->kind == TYPEINT128) {
    /* both words are the value: nothing to cut off */
  } else if (t->prop & PROPINT) {
    expr->u.constant.u = converted(expr->u.constant.u, t);
  }
}

static void
unary(struct expr *expr, enum tokenkind op, struct expr *l)
{
  expr->kind = EXPRCONST;
  if (l->type->prop & PROPFLOAT)
    op |= F;
  /* op carries flags beside the token: its cases are not the enum's */
  switch ((int)op) {
    case TSUB:
      if (l->type->kind == TYPEINT128)
        expr->u.constant.w = wideneg(l->u.constant.w);
      else
        expr->u.constant.u = -l->u.constant.u;
      break;
    case TSUB | F:
      if (l->type->kind == TYPEFLOAT128) {
        expr->u.constant.q = l->u.constant.q;
        expr->u.constant.q.hi ^= 1ull << 63;
      } else {
        expr->u.constant.f = -l->u.constant.f;
      }
      break;
    default:
      fatal("internal error; unknown unary expression");
  }
  cast(expr);
}

/* an operator on an __int128. the count of a shift is an int, so only its low word is read there */
static void
widebinary(struct expr *expr, enum tokenkind op, struct expr *l, struct expr *r)
{
  struct wide a = l->u.constant.w, b = r->u.constant.w, v, q, m;
  bool        issigned = l->type->u.arith.issigned, aneg, bneg;
  unsigned    n        = r->u.constant.u & 127;

  switch ((int)op) {
    case TMUL:
      v = widemul(a, b);
      break;
    case TDIV:
    case TMOD:
      aneg = issigned && a.hi >> 63;
      bneg = issigned && b.hi >> 63;
      q    = widedivide(aneg ? wideneg(a) : a, bneg ? wideneg(b) : b, &m);
      if (op == TDIV)
        v = aneg != bneg ? wideneg(q) : q;
      else
        v = aneg ? wideneg(m) : m;
      break;
    case TADD:
      v = wideadd(a, b);
      break;
    case TSUB:
      v = wideadd(a, wideneg(b));
      break;
    case TSHL:
      v = wideshl(a, n);
      break;
    case TSHR:
      v = wideshr(a, n, issigned);
      break;
    case TBAND:
      v = wide(a.u & b.u, a.hi & b.hi);
      break;
    case TBOR:
      v = wide(a.u | b.u, a.hi | b.hi);
      break;
    case TXOR:
      v = wide(a.u ^ b.u, a.hi ^ b.hi);
      break;
    case TLESS:
      v = wide(wideless(a, b, issigned), 0);
      break;
    case TGREATER:
      v = wide(wideless(b, a, issigned), 0);
      break;
    case TLEQ:
      v = wide(!wideless(b, a, issigned), 0);
      break;
    case TGEQ:
      v = wide(!wideless(a, b, issigned), 0);
      break;
    case TEQL:
      v = wide(a.u == b.u && a.hi == b.hi, 0);
      break;
    case TNEQ:
      v = wide(a.u != b.u || a.hi != b.hi, 0);
      break;
    default:
      fatal("internal error; unknown binary expression");
      return;
  }
  expr->u.constant.w = v;
  cast(expr);
}

static void
binary(struct expr *expr, enum tokenkind op, struct expr *l, struct expr *r)
{
  expr->kind = EXPRCONST;
  if (l->type->kind == TYPEINT128) {
    widebinary(expr, op, l, r);
    return;
  }
  if (l->type->kind == TYPEFLOAT128) {
    quadbinary(expr, op, l, r);
    return;
  }
  if (l->type->prop & PROPFLOAT)
    op |= F;
  else if (l->type->prop & PROPINT && l->type->u.arith.issigned)
    op |= S;
  /* op carries flags beside the token: its cases are not the enum's */
  switch ((int)op) {
    case TMUL:
    case TMUL | S:
      expr->u.constant.u = l->u.constant.u * r->u.constant.u;
      break;
    case TMUL | F:
      expr->u.constant.f = FLOATS(*);
      break;
    case TDIV:
      expr->u.constant.u = l->u.constant.u / r->u.constant.u;
      break;
    case TDIV | S:
      /* the least value over -1 traps the machine, and wraps here as a product does */
      if (r->u.constant.i == -1)
        expr->u.constant.u = -l->u.constant.u;
      else
        expr->u.constant.i = l->u.constant.i / r->u.constant.i;
      break;
    case TDIV | F:
      expr->u.constant.f = FLOATS(/);
      break;
    case TMOD:
      expr->u.constant.u = l->u.constant.u % r->u.constant.u;
      break;
    case TMOD | S:
      expr->u.constant.i = r->u.constant.i == -1 ? 0 : l->u.constant.i % r->u.constant.i;
      break;
    case TADD:
    case TADD | S:
      expr->u.constant.u = l->u.constant.u + r->u.constant.u;
      break;
    case TADD | F:
      expr->u.constant.f = FLOATS(+);
      break;
    case TSUB:
    case TSUB | S:
      expr->u.constant.u = l->u.constant.u - r->u.constant.u;
      break;
    case TSUB | F:
      expr->u.constant.f = FLOATS(-);
      break;
    case TSHL:
    case TSHL | S:
      expr->u.constant.u = l->u.constant.u << (r->u.constant.u & 63);
      break;
    case TSHR:
      expr->u.constant.u = l->u.constant.u >> (r->u.constant.u & 63);
      break;
    case TSHR | S:
      expr->u.constant.i = l->u.constant.i >> (r->u.constant.u & 63);
      break;
    case TBAND:
    case TBAND | S:
      expr->u.constant.u = l->u.constant.u & r->u.constant.u;
      break;
    case TBOR:
    case TBOR | S:
      expr->u.constant.u = l->u.constant.u | r->u.constant.u;
      break;
    case TXOR:
    case TXOR | S:
      expr->u.constant.u = l->u.constant.u ^ r->u.constant.u;
      break;
    case TLESS:
      expr->u.constant.u = l->u.constant.u < r->u.constant.u;
      break;
    case TLESS | S:
      expr->u.constant.u = l->u.constant.i < r->u.constant.i;
      break;
    case TLESS | F:
      expr->u.constant.u = l->u.constant.f < r->u.constant.f;
      break;
    case TGREATER:
      expr->u.constant.u = l->u.constant.u > r->u.constant.u;
      break;
    case TGREATER | S:
      expr->u.constant.u = l->u.constant.i > r->u.constant.i;
      break;
    case TGREATER | F:
      expr->u.constant.u = l->u.constant.f > r->u.constant.f;
      break;
    case TLEQ:
      expr->u.constant.u = l->u.constant.u <= r->u.constant.u;
      break;
    case TLEQ | S:
      expr->u.constant.u = l->u.constant.i <= r->u.constant.i;
      break;
    case TLEQ | F:
      expr->u.constant.u = l->u.constant.f <= r->u.constant.f;
      break;
    case TGEQ:
      expr->u.constant.u = l->u.constant.u >= r->u.constant.u;
      break;
    case TGEQ | S:
      expr->u.constant.u = l->u.constant.i >= r->u.constant.i;
      break;
    case TGEQ | F:
      expr->u.constant.u = l->u.constant.f >= r->u.constant.f;
      break;
    case TEQL:
    case TEQL | S:
      expr->u.constant.u = l->u.constant.u == r->u.constant.u;
      break;
    case TEQL | F:
      expr->u.constant.u = l->u.constant.f == r->u.constant.f;
      break;
    case TNEQ:
    case TNEQ | S:
      expr->u.constant.u = l->u.constant.u != r->u.constant.u;
      break;
    case TNEQ | F:
      expr->u.constant.u = l->u.constant.f != r->u.constant.f;
      break;
    default:
      fatal("internal error; unknown binary expression");
  }
  cast(expr);
}

unsigned long long
bitop(enum builtinkind kind, int width, unsigned long long x)
{
  unsigned long long n = 0, mask = width < 64 ? (1ull << width) - 1 : -1ull;
  int                i;

  x &= mask;
  switch (kind) {
    case BUILTINCLRSB:
      if (x >> (width - 1))
        x = ~x & mask;
      /* fallthrough */
    case BUILTINCLZ:
      for (i = width - 1; i >= 0 && !(x >> i & 1); --i)
        ++n;
      return kind == BUILTINCLRSB ? n - 1 : n;
    case BUILTINCTZ:
    case BUILTINFFS:
      if (!x)
        return kind == BUILTINFFS ? 0 : width;
      while (!(x >> n & 1))
        ++n;
      return kind == BUILTINFFS ? n + 1 : n;
    case BUILTINPOPCOUNT:
    case BUILTINPARITY:
      for (; x; x &= x - 1)
        ++n;
      return kind == BUILTINPARITY ? n & 1 : n;
    case BUILTINBSWAP:
      for (i = 0; i < width; i += 8)
        n |= (x >> i & 0xff) << (width - 8 - i);
      return n;
    default:
      fatal("internal error; not a bit operation");
  }
  return 0;
}

/* in a static initializer a const object named is its value. that is not a constant expression to
 * the language, so it is folded nowhere else, but real code writes it */
bool
iscomplexconst(const struct expr *e)
{
  return e->kind == EXPRBUILTIN && e->u.builtin.kind == BUILTINCOMPLEX && e->base->kind == EXPRCONST
         && e->u.builtin.val->kind == EXPRCONST;
}

static void
setcomplex(struct expr *e, struct expr *re, struct expr *im)
{
  e->kind           = EXPRBUILTIN;
  e->u.builtin.kind = BUILTINCOMPLEX;
  e->base           = re;
  e->u.builtin.val  = im;
}

/* an operator on two constants of one real type, whose result is of type t */
static struct expr *
partop(struct type *t, enum tokenkind op, struct expr *l, struct expr *r)
{
  struct expr *e = mkexpr(EXPRBINARY, t, NULL);

  binary(e, op, l, r);
  return e;
}

/* an operator on two complex constants, part by part as the program works them out when it runs */
static void
complexbinary(struct expr *expr, enum tokenkind op, struct expr *l, struct expr *r)
{
  struct expr *a = l->base, *b = l->u.builtin.val, *c = r->base, *d = r->u.builtin.val, *re, *im,
              *n;
  struct type *part = a->type;

  switch ((int)op) {
    case TADD:
    case TSUB:
      re = partop(part, op, a, c);
      im = partop(part, op, b, d);
      break;
    case TMUL:
      re = partop(part, TSUB, partop(part, TMUL, a, c), partop(part, TMUL, b, d));
      im = partop(part, TADD, partop(part, TMUL, a, d), partop(part, TMUL, b, c));
      break;
    case TDIV:
      n  = partop(part, TADD, partop(part, TMUL, c, c), partop(part, TMUL, d, d));
      re = partop(part, TADD, partop(part, TMUL, a, c), partop(part, TMUL, b, d));
      im = partop(part, TSUB, partop(part, TMUL, b, c), partop(part, TMUL, a, d));
      re = partop(part, TDIV, re, n);
      im = partop(part, TDIV, im, n);
      break;
    case TEQL:
    case TNEQ:
      re                 = partop(expr->type, TEQL, a, c);
      im                 = partop(expr->type, TEQL, b, d);
      expr->kind         = EXPRCONST;
      expr->u.constant.u = (re->u.constant.u && im->u.constant.u) == (op == TEQL);
      return;
    default:
      return;
  }
  setcomplex(expr, re, im);
}

/* a conversion of the constant l to or from a complex type. false where neither side is complex */
static bool
complexcast(struct expr *expr, struct expr *l)
{
  struct type *t = expr->type;
  struct expr *re, *im, *next;

  if (t->kind == TYPECOMPLEX && (l->kind == EXPRCONST || iscomplexconst(l))) {
    re = iscomplexconst(l) ? l->base : l;
    im = iscomplexconst(l) ? l->u.builtin.val : mkexpr(EXPRCONST, &typeint, NULL);
    if (!iscomplexconst(l))
      im->u.constant.u = 0;
    setcomplex(expr, eval(exprconvert(re, t->base)), eval(exprconvert(im, t->base)));
    return true;
  }
  if (!iscomplexconst(l) || !(t->prop & PROPARITH))
    return false;
  next = expr->next;
  if (t->kind == TYPEBOOL) {
    expr->kind         = EXPRCONST;
    expr->u.constant.u = constnonzero(l->base) || constnonzero(l->u.builtin.val);
  } else {
    *expr = *eval(exprconvert(l->base, t));
  }
  expr->next = next;
  return true;
}

static bool folding;

struct expr *
evalstatic(struct expr *expr)
{
  bool was = folding;

  folding = true;
  expr    = eval(expr);
  folding = was;
  return expr;
}

struct expr *
eval(struct expr *expr)
{
  struct expr *l, *r, *c;
  struct decl *d;
  struct type *t;

  t = expr->type;
  switch (expr->kind) {
    case EXPRBUILTIN:
      if (expr->u.builtin.kind == BUILTINCOMPLEX) {
        expr->base          = eval(expr->base);
        expr->u.builtin.val = eval(expr->u.builtin.val);
      }
      if (expr->u.builtin.kind < BUILTINCLZ || expr->u.builtin.kind > BUILTINBSWAP)
        break;
      l = eval(expr->base);
      if (l->kind == EXPRCONST) {
        expr->kind         = EXPRCONST;
        expr->u.constant.u = bitop(expr->u.builtin.kind, l->type->size * 8, l->u.constant.u);
      }
      break;
    case EXPRIDENT:
      d = expr->u.ident.decl;
      if (d->kind == DECLCONST) {
        expr->kind         = EXPRCONST;
        expr->u.constant.u = d->u.enumconst;
      } else if (d->kind == DECLOBJECT && d->u.obj.fixed
                 && (d->u.obj.isconstexpr || (folding && d->u.obj.storage == SDSTATIC))) {
        struct expr *next = expr->next;

        *expr      = *d->u.obj.fixed;
        expr->next = next;
      }
      break;
    case EXPRCOMPOUND:
      d = expr->u.compound.decl;
      if (d->u.obj.storage != SDSTATIC)
        break;
      d->value = mkglobal(d);
      emitdata(d, expr->u.compound.init, NULL);
      expr->kind         = EXPRIDENT;
      expr->u.ident.decl = d;
      break;
    case EXPRUNARY:
      /* the operand of & is the object, not its value */
      l = expr->op == TBAND && expr->base->kind == EXPRIDENT ? expr->base : eval(expr->base);
      switch (expr->op) {
        case TBAND:
          switch (l->kind) {
            case EXPRUNARY:
              if (l->op == TMUL)
                expr = eval(l->base);
              break;
            case EXPRSTRING:
              l->u.ident.decl = stringdecl(l);
              l->kind         = EXPRIDENT;
              expr->base      = l;
              break;
            default:
              break;
          }
          break;
        case TMUL:
          break;
        default:
          if (expr->op == TSUB && iscomplexconst(l)) {
            struct expr *re = mkexpr(EXPRUNARY, l->base->type, l->base);
            struct expr *im = mkexpr(EXPRUNARY, l->base->type, l->u.builtin.val);

            unary(re, TSUB, l->base);
            unary(im, TSUB, l->u.builtin.val);
            setcomplex(expr, re, im);
          }
          if (l->kind != EXPRCONST)
            break;
          unary(expr, expr->op, l);
          break;
      }
      break;
    case EXPRCAST:
      l = eval(expr->base);
      if (complexcast(expr, l))
        break;
      if (l->kind == EXPRCONST && t->kind != TYPECOMPLEX) {
        expr->kind = EXPRCONST;
        if (t->kind == TYPEBOOL) {
          /* whether it is zero, which no truncation says */
          expr->u.constant.u = l->type->prop & PROPFLOAT ? constnonzero(l) : !constzero(l);
        } else if (t->kind == TYPEFLOAT128 || l->type->kind == TYPEFLOAT128) {
          quadcast(expr, l);
        } else if (l->type->kind == TYPEINT128 && t->prop & PROPFLOAT) {
          expr->u.constant.f = widefloat(l->u.constant.w, l->type->u.arith.issigned, t->size);
        } else if (l->type->prop & PROPFLOAT && t->kind == TYPEINT128) {
          long double f = l->u.constant.f;

          if (t->u.arith.issigned ? f < -0x1p127L || f >= 0x1p127L : f <= -1 || f >= 0x1p127L * 2)
            error(&tok.loc, "%g cannot be represented in __int128", (double)f);
          expr->u.constant.w = f < 0 ? wideneg(widefromfloat(-f)) : widefromfloat(f);
        } else if (l->type->prop & PROPINT && t->prop & PROPFLOAT) {
          if (l->type->u.arith.issigned)
            expr->u.constant.f = l->u.constant.i;
          else
            expr->u.constant.f = l->u.constant.u;
        } else if (l->type->prop & PROPFLOAT && t->prop & PROPINT) {
          if (t->u.arith.issigned) {
            if (l->u.constant.f < -0x1p63 || l->u.constant.f >= 0x1p63)
              error(
                  &tok.loc,
                  "integer part of "
                  "floating-point constant "
                  "%g cannot be "
                  "represented as signed "
                  "integer",
                  (double)l->u.constant.f
              );
            expr->u.constant.i = l->u.constant.f;
          } else {
            if (l->u.constant.f < 0.0 || l->u.constant.f >= 0x1p64)
              error(
                  &tok.loc,
                  "integer part of "
                  "floating-point constant "
                  "%g cannot be "
                  "represented as unsigned "
                  "integer",
                  (double)l->u.constant.f
              );
            expr->u.constant.u = l->u.constant.f;
          }
        } else {
          expr->u.constant = l->u.constant;
          if (t->kind == TYPEINT128 && l->type->kind != TYPEINT128) {
            bool negative =
                l->type->prop & PROPINT && l->type->u.arith.issigned && l->u.constant.i < 0;

            expr->u.constant.w.hi = negative ? -1ull : 0;
          }
        }
        cast(expr);
      } else if (l->type->kind == TYPEPOINTER) {
        /*
         * a cast from a pointer to integer is not a valid constant
         * expression, but C11 allows implementations to recognize
         * other forms of constant expressions (6.6p10), and some
         * programs expect this functionality
         */
        if (t->kind == TYPEPOINTER || (t->prop & PROPINT && t->size == typelong.size))
          expr = l;
      }
      break;
    case EXPRBINARY:
      l                = eval(expr->u.binary.l);
      r                = eval(expr->u.binary.r);
      expr->u.binary.l = l;
      expr->u.binary.r = r;
      if (iscomplexconst(l) && iscomplexconst(r)) {
        complexbinary(expr, expr->op, l, r);
        break;
      }
      switch (expr->op) {
        case TADD:
          /* an address and a number add in either order, and the number
           * is wanted second */
          if (r->kind == EXPRBINARY || (l->kind == EXPRCONST && r->kind != EXPRCONST)) {
            c = l, l = r, r = c;
            expr->u.binary.l = l;
            expr->u.binary.r = r;
          }
          /* fallthrough */
        case TSUB:
          if (r->kind != EXPRCONST)
            break;
          if (l->kind == EXPRCONST) {
            binary(expr, expr->op, l, r);
          } else if (l->kind == EXPRBINARY && !(expr->type->prop & PROPFLOAT) && l->op == TADD
                     && l->u.binary.r->kind == EXPRCONST) {
            /* (p + C1) C2 -> p + (C1 C2), also of an address kept in an
             * integer */
            binary(expr->u.binary.r, expr->op, l->u.binary.r, r);
            expr->op         = TADD;
            expr->u.binary.l = l->u.binary.l;
          } else if (expr->op == TSUB && l->kind == EXPRUNARY && l->op == TBAND) {
            /* a relocation is only ever added to */
            r->u.constant.u = -r->u.constant.u;
            expr->op        = TADD;
          }
          break;
        case TLOR:
          if (l->kind != EXPRCONST)
            break;
          return l->u.constant.u ? l : r;
        case TLAND:
          if (l->kind != EXPRCONST)
            break;
          return l->u.constant.u ? r : l;
        default:
          if (l->kind != EXPRCONST || r->kind != EXPRCONST)
            break;
          /* the program divides by zero when it runs, not the compiler when it reads it */
          if ((expr->op == TDIV || expr->op == TMOD) && expr->type->prop & PROPINT && constzero(r))
            break;
          binary(expr, expr->op, l, r);
      }
      break;
    default:
      break;
  }

  return expr;
}
