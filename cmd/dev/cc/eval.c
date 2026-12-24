#include <stdbool.h>
#include <stddef.h>
#include "util.h"
#include "cc.h"

enum { F = 1 << 8, S = 2 << 8 };

/* two constants under an arithmetic operator, in the precision the target
 * computes it in */
#define FLOATS(o)                                                              \
  (expr->type->size == 8 ? (double)l->u.constant.f o(double) r->u.constant.f    \
                         : l->u.constant.f o r->u.constant.f)

static void
cast(struct expr *expr)
{
  struct type       *t;
  unsigned long long m;

  t = expr->type;
  if (t->prop & PROPFLOAT) {
    if (t->size == 4)
      expr->u.constant.f = (float)expr->u.constant.f;
    else if (t->size == 8)
      expr->u.constant.f = (double)expr->u.constant.f;
  } else if (t->prop & PROPINT) {
    m = 1ull << (t->u.arith.width - 1);
    expr->u.constant.u &= m | (m - 1);
    if (t->u.arith.issigned)
      expr->u.constant.u = (expr->u.constant.u ^ m) - m;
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
      expr->u.constant.u = -l->u.constant.u;
      break;
    case TSUB | F:
      expr->u.constant.f = -l->u.constant.f;
      break;
    default:
      fatal("internal error; unknown unary expression");
  }
  cast(expr);
}

static void
binary(struct expr *expr, enum tokenkind op, struct expr *l, struct expr *r)
{
  expr->kind = EXPRCONST;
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
      expr->u.constant.i = l->u.constant.i / r->u.constant.i;
      break;
    case TDIV | F:
      expr->u.constant.f = FLOATS(/);
      break;
    case TMOD:
      expr->u.constant.u = l->u.constant.u % r->u.constant.u;
      break;
    case TMOD | S:
      expr->u.constant.i = l->u.constant.i % r->u.constant.i;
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

struct expr *
eval(struct expr *expr)
{
  struct expr *l, *r, *c;
  struct decl *d;
  struct type *t;

  t = expr->type;
  switch (expr->kind) {
    case EXPRBUILTIN:
      if (expr->u.builtin.kind < BUILTINCLZ || expr->u.builtin.kind > BUILTINBSWAP)
        break;
      l = eval(expr->base);
      if (l->kind == EXPRCONST) {
        expr->kind = EXPRCONST;
        expr->u.constant.u
            = bitop(expr->u.builtin.kind, l->type->size * 8, l->u.constant.u);
      }
      break;
    case EXPRIDENT:
      d = expr->u.ident.decl;
      if (d->kind != DECLCONST)
        break;
      expr->kind         = EXPRCONST;
      expr->u.constant.u = d->u.enumconst;
      break;
    case EXPRCOMPOUND:
      d = expr->u.compound.decl;
      if (d->u.obj.storage != SDSTATIC)
        break;
      d->value = mkglobal(d);
      emitdata(d, expr->u.compound.init);
      expr->kind         = EXPRIDENT;
      expr->u.ident.decl = d;
      break;
    case EXPRUNARY:
      l = eval(expr->base);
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
          if (l->kind != EXPRCONST)
            break;
          unary(expr, expr->op, l);
          break;
      }
      break;
    case EXPRCAST:
      l = eval(expr->base);
      /* a complex number is not held as a constant */
      if (l->kind == EXPRCONST && t->kind != TYPECOMPLEX && l->type->kind != TYPECOMPLEX) {
        expr->kind = EXPRCONST;
        if (l->type->prop & PROPINT && t->prop & PROPFLOAT) {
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
      switch (expr->op) {
        case TADD:
          if (r->kind == EXPRBINARY)
            c = l, l = r, r = c;
          /* fallthrough */
        case TSUB:
          if (r->kind != EXPRCONST)
            break;
          if (l->kind == EXPRCONST) {
            binary(expr, expr->op, l, r);
          } else if (
              l->kind == EXPRBINARY && !(expr->type->prop & PROPFLOAT) && l->op == TADD
              && l->u.binary.r->kind == EXPRCONST
          ) {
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
          binary(expr, expr->op, l, r);
      }
      break;
    default:
      break;
  }

  return expr;
}
