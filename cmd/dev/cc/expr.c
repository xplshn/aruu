#include "util.h"
#include "cc.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "pp.h"
#include "utf.h"

/* above zero while what is read has to be a constant */
static int needconstant;

struct expr *
mkexpr(enum exprkind k, struct type *t, struct expr *b)
{
  struct expr *e;

  e          = xmalloc(sizeof(*e));
  e->qual    = QUALNONE;
  e->type    = t;
  e->lvalue  = false;
  e->decayed = false;
  e->kind    = k;
  e->base    = b;
  e->next    = NULL;
  e->toeval  = NULL;

  return e;
}

void
delexpr(struct expr *e)
{
  struct expr *sub;

  switch (e->kind) {
    case EXPRTEMP:
      /* named from more than one place */
      return;
    case EXPRCALL:
      delexpr(e->base);
      while ((sub = e->u.call.args)) {
        e->u.call.args = sub->next;
        delexpr(sub);
      }
      break;
    case EXPRBITFIELD:
    case EXPRINCDEC:
    case EXPRUNARY:
    case EXPRCAST:
      delexpr(e->base);
      break;
    case EXPRBINARY:
      delexpr(e->u.binary.l);
      delexpr(e->u.binary.r);
      break;
    case EXPRCOND:
      delexpr(e->base);
      if (e->u.cond.t != e->base)
        delexpr(e->u.cond.t);
      delexpr(e->u.cond.f);
      break;
    /*
     * XXX: compound assignment causes some reuse of expressions,
     * so we cant free them without risk of a double-free
     *
     * case EXPRASSIGN:
     * delexpr(e->assign.l);
     * delexpr(e->assign.r);
     * break;
     */
    case EXPRCOMMA:
      while ((sub = e->base)) {
        e->base = sub->next;
        delexpr(sub);
      }
      break;
    default:
      break;
  }
  free(e);
}

static struct expr *
mkconstexpr(struct type *t, unsigned long long n)
{
  struct expr *e;

  e                  = mkexpr(EXPRCONST, t, NULL);
  e->u.constant.w.u  = n;
  e->u.constant.w.hi = 0;

  return e;
}

/* the value of a floating constant of any type */
static void
setfloat(struct expr *e, long double d)
{
  if (e->type->kind == TYPEFLOAT128)
    e->u.constant.q = quadfromlong(d);
  else
    e->u.constant.f = d;
}

static struct expr *mkunaryexpr(enum tokenkind, struct expr *);

/* 6.3.2.1 conversion of arrays and function designators */
static struct expr *
decay(struct expr *e)
{
  struct type  *t;
  enum typequal tq;

  /* XXX: combine with decl.c:adjust in some way? */
  t  = e->type;
  tq = e->qual;
  switch (t->kind) {
    case TYPEARRAY:
      /*
       * XXX: qualifiers should be applied to the element
       * type of array types, not the array type itself
       *
       * assert(tq == QUALNONE);
       */
      e          = mkunaryexpr(TBAND, e);
      e->type    = mkpointertype(t->base, t->qual | tq);
      e->decayed = true;
      break;
    case TYPEFUNC:
      e          = mkunaryexpr(TBAND, e);
      e->decayed = true;
      break;
    default:
      break;
  }

  return e;
}

static struct expr *
mkunaryexpr(enum tokenkind op, struct expr *base)
{
  struct expr *expr;
  struct type *type;

  switch (op) {
    case TBAND:
      if (base->decayed) {
        expr = base;
        base = base->base;
        free(expr);
      }
      /*
       * allow struct and union types even if they are not lvalues,
       * since we take their address when compiling member access
       */
      if (!base->lvalue && base->type->kind != TYPEFUNC && base->type->kind != TYPESTRUCT
          && base->type->kind != TYPEUNION)
        error(
            &tok.loc,
            "'&' operand is not an lvalue or "
            "function designator"
        );
      if (base->kind == EXPRBITFIELD)
        error(&tok.loc, "cannot take address of bit-field");
      expr     = mkexpr(EXPRUNARY, mkpointertype(base->type, base->qual), base);
      expr->op = op;
      return expr;
    case TMUL:
      if (base->type->kind != TYPEPOINTER)
        error(&tok.loc, "cannot dereference non-pointer");
      if (base->kind == EXPRUNARY && base->op == TBAND && base->base->kind != EXPRSTRING) {
        type       = base->type->base;
        expr       = base->base;
        expr->type = type;
      } else {
        expr         = mkexpr(EXPRUNARY, base->type->base, base);
        expr->qual   = base->type->qual;
        expr->lvalue = true;
        expr->op     = op;
      }
      return decay(expr);
    default:
      break;
  }
  /* other unary operators get compiled as equivalent binary ones */
  fatal("internal error: unknown unary operator %d", op);
  return NULL;
}

static unsigned
bitfieldwidth(struct expr *e)
{
  if (e->kind != EXPRBITFIELD)
    return -1;
  return e->type->size * 8 - e->u.bitfield.bits.before - e->u.bitfield.bits.after;
}

struct expr *
exprconvert(struct expr *e, struct type *t)
{
  if (typecompatible(e->type, t))
    return e;
  return mkexpr(EXPRCAST, t, e);
}

bool
nullpointer(struct expr *e)
{
  if (e->kind != EXPRCONST)
    return false;
  if (e->type->kind == TYPENULLPTR)
    return true;
  if (!(e->type->prop & PROPINT) && (e->type->kind != TYPEPOINTER || e->type->base != &typevoid))
    return false;
  return constzero(e);
}

/* the extensions only warn where the sign is all that differs */
static bool
signonly(const struct type *a, const struct type *b)
{
  return a->prop & b->prop & PROPINT && a->kind == b->kind && a->size == b->size
         && a->kind != TYPEENUM;
}

/* a complex number has no PROPSCALAR, so that none of the integer paths takes it, and is scalar all
 * the same where a condition is asked of it */
bool
isscalar(const struct type *t)
{
  return t->prop & PROPSCALAR || t->kind == TYPECOMPLEX;
}

/* a real or a complex number */
static bool
isnumber(const struct type *t)
{
  return t->prop & PROPREAL || t->kind == TYPECOMPLEX;
}

/* whether a pointer of type from may be a value of the pointer type to, and what that loses. the
 * qualifiers of an array are those of its elements, so a pointer to one may gain them since C23 */
static void
pointerqualcheck(const struct type *to, const struct type *from)
{
  struct type  *a = to->base, *b = from->base;
  enum typequal gained = to->qual, had = from->qual;
  bool          arrays = a->kind == TYPEARRAY && b->kind == TYPEARRAY;

  if (a != &typevoid && b != &typevoid
      && !(arrays ? typearraysagree(a, b, &gained, &had) : typecompatible(a, b))
      && !(ppgnu && signonly(a, b)))
    error(&tok.loc, "base types of pointer assignment must be compatible or void");
  if ((had & gained) != had)
    warnat(&tok.loc, "assignment to pointer discards qualifiers");
  else if (arrays && had != gained && ppstd < 202311L)
    ppextension(
        &tok.loc, "pointers to arrays that differ in qualifiers are incompatible before C23"
    );
}

struct expr *
exprassign(struct expr *e, struct type *t)
{
  struct type *et;

  et = e->type;
  switch (t->kind) {
    case TYPEBOOL:
      if (!(et->prop & PROPARITH) && et->kind != TYPECOMPLEX && et->kind != TYPEPOINTER
          && et->kind != TYPENULLPTR)
        error(
            &tok.loc,
            "assignment to bool must be from arithmetic, "
            "pointer, or nullptr_t type"
        );
      break;
    case TYPEPOINTER:
      if (et->kind == TYPENULLPTR || nullpointer(e))
        break;
      if (et->kind != TYPEPOINTER)
        error(
            &tok.loc,
            "assignment to pointer must be from "
            "pointer or null pointer constant"
        );
      pointerqualcheck(t, et);
      break;
    case TYPENULLPTR:
      if (et->kind != TYPENULLPTR && !nullpointer(e))
        error(
            &tok.loc,
            "assignment to nullptr_t must be from "
            "null pointer constant or expression "
            "with type nullptr_t"
        );
      break;
    case TYPESTRUCT:
    case TYPEUNION:
      if (!typecompatible(t, et))
        error(
            &tok.loc,
            "assignment to %s type must be from compatible "
            "type",
            t->kind == TYPEUNION ? "union" : "struct"
        );
      break;
    case TYPECOMPLEX:
      if (!isnumber(et))
        error(&tok.loc, "assignment to complex type must be from a number");
      break;
    case TYPEVECTOR:
      if (!typecompatible(t, et))
        error(&tok.loc, "assignment to vector type must be from a vector of the same type");
      break;
    default:
      assert(t->prop & PROPARITH);
      if (!(et->prop & PROPARITH) && et->kind != TYPECOMPLEX)
        error(
            &tok.loc,
            "assignment to arithmetic type must be "
            "from arithmetic type"
        );
      break;
  }
  return exprconvert(e, t);
}

/* a union made of the one member that takes e */
static struct expr *
mkunion(struct scope *s, struct expr *e, struct type *t)
{
  struct expr *u;
  struct decl *d;

  u                  = mkexpr(EXPRCOMPOUND, t, NULL);
  u->lvalue          = true;
  d                  = mkdecl(NULL, DECLOBJECT, t, QUALNONE, LINKNONE);
  d->u.obj.storage   = s == &filescope ? SDSTATIC : SDAUTO;
  u->u.compound.decl = d;
  u->u.compound.init = initmember(t, e);
  return decay(u);
}

/* what a parameter is given */
static struct expr *
exprargument(struct scope *s, struct expr *e, struct type *t)
{
  if (t->kind == TYPEUNION && t->u.structunion.transparent && !typecompatible(t, e->type))
    return mkunion(s, e, t);
  return exprassign(e, t);
}

struct expr *
exprpromote(struct expr *e)
{
  struct type *t;

  t = typepromote(e->type, bitfieldwidth(e));
  return exprconvert(e, t);
}

static struct type *
commonreal(struct expr **e1, struct expr **e2)
{
  struct type *t;

  t   = typecommonreal((*e1)->type, bitfieldwidth(*e1), (*e2)->type, bitfieldwidth(*e2));
  *e1 = exprconvert(*e1, t);
  *e2 = exprconvert(*e2, t);

  return t;
}

/* the extensions count a pointer to void or to a function in bytes */
static bool
bytewise(struct type *t)
{
  return ppgnu && (t->kind == TYPEVOID || t->kind == TYPEFUNC);
}

static struct expr *
mksizeofexpr(struct type *t)
{
  struct expr *e;

  if (bytewise(t))
    return mkconstexpr(typesize, 1);

  if (isvla(t)) {
    e              = mkexpr(EXPRSIZEOF, typesize, NULL);
    e->u.szof.type = t;
  } else {
    e = mkconstexpr(typesize, t->size);
  }

  return e;
}

/* the signed integer of the width of an element, which is the element type of the lanes a
 * comparison makes: all ones where it holds, as the extensions define it */
static struct type *
vectorint(unsigned long long size)
{
  switch (size) {
    case 1:
      return &typechar;
    case 2:
      return &typeshort;
    case 4:
      return &typeint;
    default:
      return &typellong;
  }
}

/* a scalar operand of a vector operator is the same value in every lane, so it is converted to
 * the element type once, here */
static struct expr *
vectorscalar(struct location *loc, enum tokenkind op, struct expr *e, struct type *et)
{
  if (!(e->type->prop & PROPARITH))
    error(loc, "operand of '%s' with a vector must be a vector or arithmetic", tokenstr(op));
  return exprconvert(e, et);
}

/* an operator on vectors works lane by lane. the operands are vectors of one type, or one of
 * them is a scalar that every lane takes. a comparison gives a vector of the signed integers of
 * the element width */
static struct expr *
vectorbinary(struct location *loc, enum tokenkind op, struct expr *l, struct expr *r)
{
  struct type *vt, *et, *t;
  struct expr *e;

  if (l->type->kind == TYPEVECTOR && r->type->kind == TYPEVECTOR) {
    if (!typecompatible(l->type, r->type))
      error(loc, "vector operands of '%s' must have the same type", tokenstr(op));
    vt = l->type;
  } else if (l->type->kind == TYPEVECTOR) {
    vt = l->type;
    r  = vectorscalar(loc, op, r, vt->base);
  } else {
    vt = r->type;
    l  = vectorscalar(loc, op, l, vt->base);
  }
  et = vt->base;
  switch (op) {
    case TADD:
    case TSUB:
    case TMUL:
    case TDIV:
      if (!(et->prop & PROPARITH))
        error(loc, "vector operands of '%s' must be arithmetic", tokenstr(op));
      t = vt;
      break;
    case TMOD:
    case TSHL:
    case TSHR:
    case TBAND:
    case TBOR:
    case TXOR:
      if (!(et->prop & PROPINT))
        error(loc, "vector operands of '%s' must be integer", tokenstr(op));
      t = vt;
      break;
    case TEQL:
    case TNEQ:
    case TLESS:
    case TGREATER:
    case TLEQ:
    case TGEQ:
      if (!(et->prop & PROPARITH))
        error(loc, "vector operands of '%s' must be arithmetic", tokenstr(op));
      t = mkvectortype(vectorint(et->size), vt->size, loc);
      break;
    default:
      error(loc, "operator '%s' is not defined for vectors", tokenstr(op));
      return NULL;
  }
  e             = mkexpr(EXPRBINARY, t, NULL);
  e->op         = op;
  e->u.binary.l = l;
  e->u.binary.r = r;
  return e;
}

/* complex has no PROPARITH nor PROPREAL (see type.c), so every operator that takes it asks for it
 * first, and converts both sides to the common complex type */
static int
iscomplexop(struct expr *l, struct expr *r)
{
  return l->type->kind == TYPECOMPLEX || r->type->kind == TYPECOMPLEX;
}

static struct expr *
mkbinaryexpr(struct location *loc, enum tokenkind op, struct expr *l, struct expr *r)
{
  struct expr  *e;
  struct type  *t = NULL;
  enum typeprop lp, rp;

  if (l->type->kind == TYPEVECTOR || r->type->kind == TYPEVECTOR)
    return vectorbinary(loc, op, l, r);

  lp = l->type->prop;
  rp = r->type->prop;
  switch (op) {
    case TLOR:
    case TLAND:
      if (!isscalar(l->type))
        error(loc, "left operand of '%s' operator must be scalar", tokenstr(op));
      if (!isscalar(r->type))
        error(loc, "right operand of '%s' operator must be scalar", tokenstr(op));
      t = &typeint;
      break;
    case TEQL:
    case TNEQ:
      t = &typeint;
      if (iscomplexop(l, r)) {
        if (!isnumber(l->type) || !isnumber(r->type))
          error(loc, "'%s' wants numbers", tokenstr(op));
        commonreal(&l, &r);
        break;
      }
      if (lp & PROPARITH && rp & PROPARITH) {
        commonreal(&l, &r);
        break;
      }
      /* a value of nullptr_t compares as a null pointer of any type */
      if (l->type->kind == TYPENULLPTR || r->type->kind == TYPENULLPTR) {
        struct type *ptr = mkpointertype(&typevoid, QUALNONE);

        e = l->type->kind == TYPENULLPTR ? r : l;
        if (e->type->kind != TYPEPOINTER && e->type->kind != TYPENULLPTR && !nullpointer(eval(e)))
          error(loc, "invalid operands to '%s' operator", tokenstr(op));
        if (l->type->kind == TYPENULLPTR)
          l = exprconvert(l, ptr);
        if (r->type->kind == TYPENULLPTR)
          r = exprconvert(r, ptr);
      }
      if (l->type->kind != TYPEPOINTER)
        e = l, l = r, r = e;
      if (l->type->kind != TYPEPOINTER)
        error(loc, "invalid operands to '%s' operator", tokenstr(op));
      if (nullpointer(eval(r))) {
        r = exprconvert(r, l->type);
        break;
      }
      if (nullpointer(eval(l))) {
        l = exprconvert(l, r->type);
        break;
      }
      if (r->type->kind != TYPEPOINTER)
        error(loc, "invalid operands to '%s' operator", tokenstr(op));
      if (l->type->base->kind == TYPEVOID)
        e = l, l = r, r = e;
      if (r->type->base->kind == TYPEVOID && l->type->base->kind != TYPEFUNC)
        r = exprconvert(r, l->type);
      else if (!typecompatible(l->type->base, r->type->base) && !ppgnu)
        /* the extensions only warn, as for a void pointer against a function */
        error(
            loc,
            "pointer operands to '%s' operator are to "
            "incompatible types",
            tokenstr(op)
        );
      break;
    case TLESS:
    case TGREATER:
    case TLEQ:
    case TGEQ:
      t = &typeint;
      if (lp & PROPREAL && rp & PROPREAL) {
        commonreal(&l, &r);
      } else if (l->type->kind == TYPEPOINTER && r->type->kind == TYPEPOINTER) {
        if (!typecompatible(l->type->base, r->type->base) || l->type->base->kind == TYPEFUNC)
          error(
              loc,
              "pointer operands to '%s' operator must "
              "be to compatible object types",
              tokenstr(op)
          );
      } else {
        error(loc, "invalid operands to '%s' operator", tokenstr(op));
      }
      break;
    case TBOR:
    case TXOR:
    case TBAND:
      t = commonreal(&l, &r);
      break;
    case TADD:
      if (iscomplexop(l, r)) {
        if (!isnumber(l->type) || !isnumber(r->type))
          error(loc, "'%s' wants numbers", tokenstr(op));
        t = commonreal(&l, &r);
        break;
      }
      if (lp & PROPARITH && rp & PROPARITH) {
        t = commonreal(&l, &r);
        break;
      }
      if (r->type->kind == TYPEPOINTER)
        e = l, l = r, r = e, rp = lp;
      if (l->type->kind != TYPEPOINTER || !(rp & PROPINT))
        error(loc, "invalid operands to '+' operator");
      t = l->type;
      if ((t->base->incomplete || t->base->kind == TYPEFUNC) && !bytewise(t->base))
        error(
            loc,
            "pointer operand to '+' must be to complete "
            "object type"
        );
      r = mkbinaryexpr(loc, TMUL, exprconvert(r, &typeulong), mksizeofexpr(t->base));
      break;
    case TSUB:
      if (iscomplexop(l, r)) {
        if (!isnumber(l->type) || !isnumber(r->type))
          error(loc, "'%s' wants numbers", tokenstr(op));
        t = commonreal(&l, &r);
        break;
      }
      if (lp & PROPARITH && rp & PROPARITH) {
        t = commonreal(&l, &r);
        break;
      }
      if (l->type->kind != TYPEPOINTER || (!(rp & PROPINT) && r->type->kind != TYPEPOINTER))
        error(loc, "invalid operands to '-' operator");
      if ((l->type->base->incomplete || l->type->base->kind == TYPEFUNC)
          && !bytewise(l->type->base))
        error(
            loc,
            "pointer operand to '-' must be to complete "
            "object type"
        );
      if (rp & PROPINT) {
        t = l->type;
        r = mkbinaryexpr(loc, TMUL, exprconvert(r, &typeulong), mksizeofexpr(t->base));
      } else {
        if (!typecompatible(l->type->base, r->type->base))
          error(
              &tok.loc,
              "pointer operands to '-' are "
              "to incompatible types"
          );
        op = TDIV;
        t  = typeptrdiff;
        e  = mkbinaryexpr(loc, TSUB, exprconvert(l, typeptrdiff), exprconvert(r, typeptrdiff));
        r  = mksizeofexpr(l->type->base);
        l  = e;
      }
      break;
    case TMOD:
      if (!(lp & PROPINT) || !(rp & PROPINT))
        error(loc, "operands to '%%' operator must be integer");
      t = commonreal(&l, &r);
      break;
    case TMUL:
    case TDIV:
      if (iscomplexop(l, r)) {
        if (!isnumber(l->type) || !isnumber(r->type))
          error(loc, "'%s' wants numbers", tokenstr(op));
        t = commonreal(&l, &r);
        break;
      }
      if (!(lp & PROPARITH) || !(rp & PROPARITH))
        error(loc, "operands to '%s' operator must be arithmetic", tokenstr(op));
      t = commonreal(&l, &r);
      break;
    case TSHL:
    case TSHR:
      if (!(lp & PROPINT) || !(rp & PROPINT))
        error(loc, "operands to '%s' operator must be integer", tokenstr(op));
      l = exprpromote(l);
      r = exprpromote(r);
      t = l->type;
      break;
    default:
      fatal("internal error: unknown binary operator %d", op);
  }
  e             = mkexpr(EXPRBINARY, t, NULL);
  e->op         = op;
  e->u.binary.l = l;
  e->u.binary.r = r;

  return e;
}

static struct type *
inttype(unsigned long long val, bool decimal, char *suffix)
{
  enum {
    U  = 1,
    L  = 2,
    LL = 4,
    WB = 8,
  };
  static struct type *const types[] = {
      &typeint,
      &typeuint,   /* u */
      &typelong,   /* l */
      &typeulong,  /* ul */
      &typellong,  /* ll */
      &typeullong, /* ull */
  };
  int          flags, i, step;
  bool         sign;
  char        *s;
  struct type *t;

  /* parse suffix */
  flags = 0;
  for (s = suffix; *s; ++s) {
    int new = 0;

    switch (*s) {
      case 'u':
      case 'U':
        new = U;
        break;
      case 'l':
      case 'L':
        new = s[1] == s[0] ? (++s, LL) : L;
        break;
      case 'w':
        if (s[1] != 'b')
          goto invalid;
        ++s, new = WB;
        break;
      case 'W':
        if (s[1] != 'B')
          goto invalid;
        ++s, new = WB;
        break;
      default:
      invalid:
        error(&tok.loc, "invalid integer constant suffix '%s'", suffix);
    }
    if (flags & new || (flags & ~U && new & ~U))
      goto invalid;
    flags |= new;
  }

  /* find integer type */
  sign = !(flags & U);
  if (flags & WB) {
    for (i = 1;; ++i) {
      if (i > 64 - sign)
        goto notype;
      if (val <= 0xffffffffffffffff >> (64 - i))
        break;
    }
    return mkbitinttype(i + sign, sign);
  }
  assert((size_t)flags < countof(types));
  step = !sign || decimal ? 2 : 1;
  for (i = flags; (size_t)i < countof(types); i += step) {
    t = types[i];
    if (typehasint(t, val, false))
      return t;
  }
notype:
  error(&tok.loc, "no suitable type for constant '%s'", tok.lit);
  /* error does not return */
  return NULL;
}

static int
octval(int c)
{
  if ('0' <= c && c <= '7')
    return c - '0';
  return -1;
}

static int
hexval(int c)
{
  if ('0' <= c && c <= '9')
    return c - '0';
  if ('a' <= c && c <= 'f')
    return c - 'a' + 10;
  if ('A' <= c && c <= 'F')
    return c - 'A' + 10;
  return -1;
}

size_t
decodechar(
    const char *src, uint_least32_t *chr, bool *hexoct, const char *desc, struct location *loc
)
{
  uint_least32_t       c;
  size_t               n;
  int                  i, v;
  const unsigned char *s = (const unsigned char *)src;

  *hexoct = false;
  if (*s == '\\') {
    ++s;
    switch (*s) {
      case '\'':
      case '"':
      case '?':
      case '\\':
        c = *s;
        ++s;
        break;
      case 'a':
        c = '\a';
        ++s;
        break;
      case 'b':
        c = '\b';
        ++s;
        break;
      case 'e': /* the extensions, the escape of a terminal */
        c = 27;
        ++s;
        break;
      case 'f':
        c = '\f';
        ++s;
        break;
      case 'n':
        c = '\n';
        ++s;
        break;
      case 'r':
        c = '\r';
        ++s;
        break;
      case 't':
        c = '\t';
        ++s;
        break;
      case 'v':
        c = '\v';
        ++s;
        break;
      case 'u':
      case 'U':
        /* a universal character name names a code point, written as a
         * character of the literal's encoding would be */
        n = *s == 'u' ? 4 : 8;
        ++s;
        c = 0;
        while (n-- > 0) {
          v = hexval(*s++);
          assert(v >= 0);
          c = c * 16 + v;
        }
        if (c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff))
          error(loc, "%s names %#lx, which is no character", desc, (unsigned long)c);
        break;
      case 'x':
        ++s;
        c = 0;
        v = hexval(*s);
        if (v < 0)
          error(loc, "%s has a \\x with no digits", desc);
        do {
          if (c > 0xffffffff / 16)
            error(
                &tok.loc,
                "character constant escape is "
                "out of range"
            );
          c = c * 16 + v;
          v = hexval(*++s);
        } while (v >= 0);
        *hexoct = true;
        break;
      default:
        c = 0;
        v = octval(*s);
        if (v < 0)
          error(loc, "%s has an unknown escape '\\%c'", desc, *s);
        i = 0;
        do {
          if (c > 0xffffffff / 8)
            error(
                &tok.loc,
                "character constant escape is "
                "out of range"
            );
          c = c * 8 + v;
          v = octval(*++s);
        } while (v >= 0 && ++i < 3);
        *hexoct = true;
    }
  } else {
    n = utf8dec(&c, s, 4);
    if (n == (size_t)-1)
      error(loc, "%s contains invalid UTF-8", desc);
    s += n;
  }
  *chr = c;
  return s - (const unsigned char *)src;
}

static size_t
encodechar8(void *dst, uint_least32_t chr, bool hexoct)
{
  if (!hexoct)
    return utf8enc(dst, chr);
  *(unsigned char *)dst = chr;
  return 1;
}

static size_t
encodechar16(void *dst, uint_least32_t chr, bool hexoct)
{
  if (!hexoct)
    return utf16enc(dst, chr) * sizeof(uint_least16_t);
  *(uint_least16_t *)dst = chr;
  return sizeof(uint_least16_t);
}

static size_t
encodechar32(void *dst, uint_least32_t chr, bool hexoct)
{
  (void)hexoct;
  *(uint_least32_t *)dst = chr;
  return sizeof(uint_least32_t);
}

struct type *
stringconcat(struct stringlit *str, bool forceutf8)
{
  static struct array parts;
  struct {
    struct location loc;
    char           *str;
  }           *p;
  int          kind, newkind;
  struct type *t;
  size_t (*encodechar)(void *, uint_least32_t, bool);
  char          *src;
  unsigned char *buf, *dst;
  uint_least32_t chr;
  bool           hexoct;
  size_t         len, width;

  assert(tok.kind == TSTRINGLIT);
  parts.len = 0;
  len       = 0;
  kind      = 0;
  do {
    src = tok.lit;
    switch (*src) {
      case 'u':
        if (src[1] == '8')
          ++src; /* fallthrough */
      case 'L':
      case 'U':
        newkind = *src, ++src;
        break;
      case '"':
        newkind = 0;
        break;
      default:
        assert(0);
    }
    if (kind != newkind && kind && newkind)
      error(
          &tok.loc,
          "adjacent string literals have "
          "differing prefixes"
      );
    if (newkind)
      kind = newkind;
    p      = arrayadd(&parts, sizeof(*p));
    p->loc = tok.loc;
    p->str = src + 1;
    len += strlen(src) - 2;
    next();
  } while (tok.kind == TSTRINGLIT);
  if (forceutf8)
    kind = '8';
  ++len; /* null byte */
  switch (kind) {
    case 0:
      t = &typechar;
      break;
    case '8':
      t = &typeuchar;
      break;
    case 'u':
      t = &typeushort;
      break;
    case 'U':
      t = &typeuint;
      break;
    case 'L':
      t = targ->typewchar;
      break;
    default:
      assert(0);
  }
  switch (t->size) {
    case 1:
      width      = 1;
      encodechar = encodechar8;
      break;
    case 2:
      width      = sizeof(uint_least16_t);
      encodechar = encodechar16;
      break;
    case 4:
      width      = sizeof(uint_least32_t);
      encodechar = encodechar32;
      break;
    default:
      assert(0);
  }
  buf       = xreallocarray(NULL, len, width);
  str->data = buf;
  dst       = buf;
  arrayforeach(&parts, p)
  {
    src = p->str;
    while (*src != '"') {
      src += decodechar(src, &chr, &hexoct, "string literal", &p->loc);
      dst += encodechar(dst, chr, hexoct);
    }
  }
  dst += encodechar(dst, 0, false);
  str->size = (dst - buf) / width;
  return t;
}

static struct expr *
generic(struct scope *s)
{
  struct expr  *e, *match = NULL, *def = NULL;
  struct type  *t, *want;
  enum typequal qual;

  next();
  expect(TLPAREN, "after '_Generic'");
  e = assignexpr(s);
  expect(TCOMMA, "after generic selector expression");
  want = e->type;
  delexpr(e);
  do {
    if (consume(TDEFAULT)) {
      if (def)
        error(
            &tok.loc,
            "multiple default expressions "
            "in generic association list"
        );
      expect(TCOLON, "after 'default'");
      def = assignexpr(s);
    } else {
      qual = QUALNONE;
      t    = typename(s, &qual, NULL);
      if (!t)
        error(
            &tok.loc,
            "expected typename for generic "
            "association"
        );
      if (t->kind == TYPEFUNC)
        error(
            &tok.loc,
            "generic association must have "
            "object type"
        );
      if (t->incomplete)
        error(
            &tok.loc,
            "generic association must have "
            "complete type"
        );
      if (t->prop & PROPVM)
        error(
            &tok.loc,
            "generic association has "
            "variably modified type"
        );
      expect(TCOLON, "after type name");
      e = assignexpr(s);
      if (typecompatible(t, want) && qual == QUALNONE) {
        if (match)
          error(
              &tok.loc,
              "generic selector matches "
              "multiple associations"
          );
        match = e;
      } else {
        delexpr(e);
      }
    }
  } while (consume(TCOMMA));
  expect(TRPAREN, "after generic assocation list");
  if (!match) {
    if (!def)
      error(
          &tok.loc,
          "generic selector matches no associations and no "
          "default was specified"
      );
    match = def;
  } else if (def) {
    delexpr(def);
  }
  return match;
}

/* the complex number with these two parts, both of one floating type */
static struct expr *
mkcomplex(struct expr *re, struct expr *im)
{
  struct expr *e;

  e                 = mkexpr(EXPRBUILTIN, typecommonreal(re->type, -1, &typefloatcomplex, -1), re);
  e->u.builtin.kind = BUILTINCOMPLEX;
  e->u.builtin.val  = im;
  return e;
}

/* 6.5 expressions */
static struct expr *
primaryexpr(struct scope *s)
{
  struct expr       *e = NULL;
  struct decl       *d;
  struct type       *t;
  char              *src, *end;
  uint_least32_t     chr;
  unsigned long long val;
  bool               hexoct, ordinary;
  int                base;

  switch (tok.kind) {
    case TSTRINGLIT:
      e         = mkexpr(EXPRSTRING, NULL, NULL);
      t         = stringconcat(&e->u.string, false);
      e->type   = mkarraytype(t, QUALNONE, e->u.string.size);
      e->lvalue = true;
      e         = decay(e);
      break;
    case TCHARCONST:
      src      = tok.lit;
      ordinary = false;
      switch (*src) {
        case 'L':
          ++src;
          t = targ->typewchar;
          break;
        case 'u':
          ++src;
          t = *src == '8' ? ++src, &typeuchar : &typeushort;
          break;
        case 'U':
          ++src;
          t = &typeuint;
          break;
        default:
          t = &typeuchar, ordinary = true;
      }
      assert(*src == '\'');
      ++src;
      src += decodechar(src, &chr, &hexoct, "character constant", &tok.loc);
      if (hexoct && !typehasint(t, chr, false))
        error(&tok.loc, "character constant escape is out of range");
      val = chr;
      if (ordinary) {
        if (typechar.u.arith.issigned)
          val = (val ^ 0x80) - 0x80;
        t = &typeint;
      }
      e = mkconstexpr(t, val);
      if (*src != '\'')
        error(
            &tok.loc,
            "character constant contains more than one "
            "character: %c",
            *src
        );
      next();
      break;
    case TNUMBER:
      e = mkexpr(EXPRCONST, NULL, NULL);
      if (tok.lit[0] == '0') {
        switch (tok.lit[1]) {
          case 'x':
          case 'X':
            base = 16;
            break;
          case 'b':
          case 'B':
            base = 2;
            break;
          default:
            base = 8;
            break;
        }
      } else {
        base = 10;
      }
      if (strpbrk(tok.lit, base == 16 ? ".pP" : ".eE")) {
        /* floating constant */
        char  suffix[4] = "";
        bool  imaginary = false;
        char *p;

        e->u.constant.f = strtod(tok.lit, &end);
        if (end == tok.lit)
          error(&tok.loc, "invalid floating constant '%s'", tok.lit);
        /* the extensions mark an imaginary one with an i or a j beside the other */
        for (p = end; *p && strlen(suffix) < sizeof(suffix) - 1; p++) {
          if (strchr("iIjJ", *p) && !imaginary)
            imaginary = true;
          else
            suffix[strlen(suffix)] = *p;
        }
        if (!*p && !suffix[0])
          e->type = &typedouble;
        else if (!*p && (suffix[0] == 'f' || suffix[0] == 'F') && !suffix[1])
          e->type = &typefloat;
        else if (!*p && (suffix[0] == 'l' || suffix[0] == 'L') && !suffix[1]) {
          /* read once more, with all its digits */
          if (typeldouble.kind == TYPEFLOAT128)
            e->u.constant.q = quadliteral(tok.lit);
          else
            e->u.constant.f = strtold(tok.lit, NULL);
          e->type = &typeldouble;
        } else if (!*p && (suffix[0] == 'q' || suffix[0] == 'Q') && !suffix[1]
                   && (targ->float128 || typeldouble.kind == TYPEFLOAT128)) {
          /* rounded once, from all of its digits. where long double is binary128 it is that */
          e->u.constant.q = quadliteral(tok.lit);
          e->type         = targ->float128 ? &typefloat128 : &typeldouble;
        } else {
          error(&tok.loc, "invalid floating constant suffix '%s'", end);
        }
        if (imaginary) {
          struct expr *zero = mkexpr(EXPRCONST, e->type, NULL);

          setfloat(zero, 0);
          e = mkcomplex(zero, e);
        }
      } else {
        src = tok.lit;
        if (base == 2)
          src += 2;
        /* integer constant */
        e->u.constant.u = strtoull(src, &end, base);
        if (end == src)
          error(&tok.loc, "invalid integer constant '%s'", tok.lit);
        e->type = inttype(e->u.constant.u, base == 10, end);
      }
      next();
      break;
    case TTRUE:
    case TFALSE:
      e               = mkexpr(EXPRCONST, &typebool, NULL);
      e->u.constant.u = tok.kind == TTRUE;
      next();
      break;
    case TNULLPTR:
      e               = mkexpr(EXPRCONST, &typenullptr, NULL);
      e->u.constant.u = 0;
      next();
      break;
    case TLPAREN:
      next();
      e = tok.kind == TLBRACE ? stmtexpr(s) : expr(s);
      expect(TRPAREN, "after expression");
      break;
    case T_GENERIC:
      e = generic(s);
      break;
    default:
      if (tok.kind >= TIDENT) {
        d = scopegetdecl(s, tokenstr(tok.kind), 1);
        if (!d)
          d = libbuiltin(tokenstr(tok.kind));
        if (!d)
          error(&tok.loc, "undeclared identifier: %s", tokenstr(tok.kind));
        e               = mkexpr(EXPRIDENT, d->type, NULL);
        e->qual         = d->qual;
        e->lvalue       = d->kind == DECLOBJECT;
        e->u.ident.decl = d;
        if (d->kind == DECLOBJECT)
          d->u.obj.uses++;
        if (d->kind != DECLBUILTIN)
          e = decay(e);
        next();
        break;
      }
      error(&tok.loc, "expected primary expression");
  }

  return e;
}

/* TODO: merge with init.c:designator() */
/* what follows the member of "offsetof". an index that is no constant is
 * summed apart, which the extensions allow */
static struct expr *
designator(struct scope *s, struct type *t, unsigned long long *offset)
{
  char          *name;
  struct member *m;
  struct expr   *i, *var = NULL;

  for (;;) {
    switch (tok.kind) {
      case TLBRACK:
        if (t->kind != TYPEARRAY)
          error(
              &tok.loc,
              "index designator is only "
              "valid for array types"
          );
        next();
        i = eval(expr(s));
        expect(TRBRACK, "for index designator");
        t = t->base;
        if (i->kind == EXPRCONST) {
          *offset += i->u.constant.u * t->size;
          break;
        }
        if (!(i->type->prop & PROPINT))
          error(&tok.loc, "an index is an integer");
        i = mkbinaryexpr(
            &tok.loc, TMUL, exprassign(i, &typeulong), mkconstexpr(&typeulong, t->size)
        );
        var = var ? mkbinaryexpr(&tok.loc, TADD, var, i) : i;
        break;
      case TPERIOD:
        if (t->kind != TYPESTRUCT && t->kind != TYPEUNION)
          error(
              &tok.loc,
              "member designator only valid "
              "for struct/union types"
          );
        next();
        name = expect(TIDENT, "for member designator");
        m    = typemember(t, name, offset);
        if (!m)
          error(
              &tok.loc,
              "%s has no member named '%s'",
              t->kind == TYPEUNION ? "union" : "struct",
              name
          );
        t = m->type;
        break;
      default:
        return var;
    }
  }
}

/* every atomic builtin's first argument is a pointer whose pointee
 * type drives the rest of the call, checked the same way regardless
 * of which builtin is asking */
static struct expr *
atomicptrarg(struct scope *s, const char *msg)
{
  struct expr *ptr = assignexpr(s);
  if (ptr->type->kind != TYPEPOINTER)
    error(&tok.loc, "%s must be a pointer", msg);
  expect(TCOMMA, "after pointer argument");
  return ptr;
}

/* every access is sequentially consistent, so the n memory orders of an __atomic call are read and
 * dropped. a __sync call takes none, and ignores whatever follows its operands */
static void
atomicorders(struct scope *s, int n, bool sync)
{
  if (sync) {
    while (consume(TCOMMA))
      delexpr(assignexpr(s));
    return;
  }
  while (n--) {
    expect(TCOMMA, "before a memory order");
    delexpr(assignexpr(s));
  }
}

/* ptr as a pointer to the type of the atomic object of obj, unqualified, which is how the forms
 * that take their values by pointer reach one: the bytes are moved, and the access of them is a
 * plain one */
static struct expr *
atomicplain(struct expr *ptr, const struct expr *obj)
{
  return exprconvert(ptr, mkpointertype(obj->type->base, QUALNONE));
}

static struct expr *
atomicnode(enum builtinkind kind, struct expr *ptr, struct expr *val, struct type *t)
{
  struct expr *e;

  e                 = mkexpr(EXPRBUILTIN, t, ptr);
  e->u.builtin.kind = kind;
  e->u.builtin.val  = val;
  return e;
}

/* a value computed once and named where it is needed */
static struct expr *
tempexpr(struct type *t)
{
  struct expr *e;

  e         = mkexpr(EXPRTEMP, t, NULL);
  e->lvalue = true;
  e->u.temp = NULL;
  return e;
}

static struct expr *
mkcomma(struct expr *first, struct expr *value)
{
  first->next = value;
  return mkexpr(EXPRCOMMA, value->type, first);
}

static struct expr *mkassignexpr(struct expr *, struct expr *);

/* an object that holds the value, so that its bytes can be read: a compound literal of it */
static struct expr *
inmemory(struct scope *s, struct expr *e)
{
  struct expr *obj;
  struct decl *d;

  obj                  = mkexpr(EXPRCOMPOUND, e->type, NULL);
  obj->lvalue          = true;
  d                    = mkdecl(NULL, DECLOBJECT, e->type, QUALNONE, LINKNONE);
  d->u.obj.storage     = s == &filescope ? SDSTATIC : SDAUTO;
  obj->u.compound.decl = d;
  obj->u.compound.init = mkinit(0, e->type->size, (struct bitfield){0}, e);
  return obj;
}

/* the top bit of the value is its sign: of the 32 or 64 bits of a float or a double, of the
 * last two bytes of the ten of an x87 long double, and of the second half of a __float128 */
static struct expr *
signbitexpr(struct expr *v)
{
  struct type *word;
  struct expr *p, *bits;
  unsigned     size = v->type->size;

  word = size == 4                                    ? &typeuint
         : size == 8 || v->type->kind == TYPEFLOAT128 ? &typeullong
                                                      : &typeushort;
  p    = exprconvert(mkunaryexpr(TBAND, v), mkpointertype(word, QUALNONE));
  if (size > 8)
    p = mkbinaryexpr(&tok.loc, TADD, p, mkconstexpr(&typeint, word == &typeullong ? 1 : 4));
  bits = mkunaryexpr(TMUL, p);
  return mkbinaryexpr(&tok.loc, TSHR, bits, mkconstexpr(&typeint, word->size * 8 - 1));
}

/* a comparison that is false on a nan, and raises nothing for a quiet one. where the relational
 * operators raise on it, none is done before both are known to be ordered */
static struct expr *
quietcompare(struct location *loc, enum builtinkind kind, struct expr *a, struct expr *b)
{
  static const enum tokenkind op[] = {
      [BUILTINISGREATER - BUILTINISGREATER]      = TGREATER,
      [BUILTINISGREATEREQUAL - BUILTINISGREATER] = TGEQ,
      [BUILTINISLESS - BUILTINISGREATER]         = TLESS,
      [BUILTINISLESSEQUAL - BUILTINISGREATER]    = TLEQ,
  };
  struct expr *x, *y, *e;

  if (!((a->type->prop | b->type->prop) & PROPFLOAT) || !isnumber(a->type) || !isnumber(b->type))
    error(loc, "argument must have floating type");
  x = tempexpr(a->type);
  y = tempexpr(b->type);
  if (kind == BUILTINISUNORDERED)
    e = mkbinaryexpr(loc, TLOR, mkbinaryexpr(loc, TNEQ, x, x), mkbinaryexpr(loc, TNEQ, y, y));
  else if (kind == BUILTINISLESSGREATER)
    e = mkbinaryexpr(loc, TLOR, mkbinaryexpr(loc, TLESS, x, y), mkbinaryexpr(loc, TGREATER, x, y));
  else
    e = mkbinaryexpr(loc, op[kind - BUILTINISGREATER], x, y);
  /* the relations of __float128 raise on every target */
  if (kind != BUILTINISUNORDERED
      && (!targ->quietrelations || typecommonreal(a->type, -1, b->type, -1)->kind == TYPEFLOAT128
      )) {
    struct expr *ordered =
        mkbinaryexpr(loc, TLAND, mkbinaryexpr(loc, TEQL, x, x), mkbinaryexpr(loc, TEQL, y, y));

    e = mkbinaryexpr(loc, TLAND, ordered, e);
  }
  return mkcomma(mkassignexpr(x, a), mkcomma(mkassignexpr(y, b), e));
}

static struct expr *
fetchthen(struct expr *, struct expr *, struct expr *, enum builtinkind, struct expr *, enum tokenkind, struct expr *, struct type *);

/* a vector is subscripted through a pointer to its first lane. an rvalue is first kept in a
 * temporary, so that it has an address to read the lanes from */
static struct expr *
vectorelems(struct expr *v)
{
  struct expr *p;

  if (v->lvalue) {
    p = mkunaryexpr(TBAND, v);
  } else {
    struct expr *tmp = tempexpr(v->type);
    p                = mkcomma(mkassignexpr(tmp, v), mkunaryexpr(TBAND, tmp));
  }
  return mkexpr(EXPRCAST, mkpointertype(v->type->base, v->qual), p);
}

static struct expr *
choose(struct type *t, struct expr *c, struct expr *yes, struct expr *no)
{
  struct expr *e = mkexpr(EXPRCOND, t, eval(c));

  e->u.cond.t = yes;
  e->u.cond.f = no;
  return e;
}

/* the lane i from the pointer p to the lanes */
static struct expr *
lane(struct expr *p, struct expr *i)
{
  return mkunaryexpr(TMUL, mkbinaryexpr(&tok.loc, TADD, p, i));
}

/* a pointer to the lanes of the value, which is kept once in an object of its own, and what has to
 * be done before it is read */
static struct expr *
keptlanes(struct scope *s, struct expr *v, struct expr **before)
{
  struct expr *p = tempexpr(mkpointertype(v->type->base, QUALNONE));

  *before = mkassignexpr(p, exprconvert(mkunaryexpr(TBAND, inmemory(s, v)), p->type));
  return p;
}

/* __builtin_shuffle: lane i of the result is the one that lane i of the mask names, of the first
 * vector or, counting past it, of the second. written as a literal of the lanes, which every
 * machine runs */
static struct expr *
shuffleexpr(struct scope *s, struct expr *first, struct expr *second, struct expr *mask)
{
  struct type       *t = first->type, *el = t->base;
  unsigned long long i, n = t->u.vec.lanes, among = second ? 2 * n : n;
  struct expr       *pa, *pb = NULL, *pm, *before[3] = {NULL}, *lit, *value;
  struct init      **tail;
  struct decl       *d;
  int                k;

  pa = keptlanes(s, first, &before[0]);
  pm = keptlanes(s, mask, &before[1]);
  if (second)
    pb = keptlanes(s, second, &before[2]);

  lit                  = mkexpr(EXPRCOMPOUND, t, NULL);
  lit->lvalue          = true;
  d                    = mkdecl(NULL, DECLOBJECT, t, QUALNONE, LINKNONE);
  d->u.obj.storage     = s == &filescope ? SDSTATIC : SDAUTO;
  lit->u.compound.decl = d;
  tail                 = &lit->u.compound.init;

/* the lane named by the mask, as often as it is read */
#define NAMED                                                                                      \
  mkbinaryexpr(                                                                                    \
      &tok.loc,                                                                                    \
      TBAND,                                                                                       \
      exprconvert(lane(pm, mkconstexpr(&typeint, i)), &typeint),                                   \
      mkconstexpr(&typeint, among - 1)                                                             \
  )
  for (i = 0; i < n; ++i) {
    value = lane(pa, NAMED);
    if (second)
      value = choose(
          el,
          mkbinaryexpr(&tok.loc, TLESS, NAMED, mkconstexpr(&typeint, n)),
          value,
          lane(pb, mkbinaryexpr(&tok.loc, TSUB, NAMED, mkconstexpr(&typeint, n)))
      );
    *tail = mkinit(i * el->size, (i + 1) * el->size, (struct bitfield){0}, value);
    tail  = &(*tail)->next;
  }
#undef NAMED
  for (k = 2; k >= 0; --k)
    if (before[k])
      lit = mkcomma(before[k], lit);
  return lit;
}

/* the sign bit of each byte lane, lane i at bit i, as an int: the value that the x86
 * instructions pmovmskb and vpmovmskb give. it is written with lanes and shifts, which every
 * machine runs, so the builtins name the same value wherever they are used */
static struct expr *
pmovmskbexpr(struct location *loc, struct expr *v)
{
  struct expr       *tmp = tempexpr(v->type), *acc = NULL, *lane, *bit;
  unsigned long long i;

  for (i = 0; i < v->type->u.vec.lanes; i++) {
    lane = mkunaryexpr(TMUL, mkbinaryexpr(loc, TADD, vectorelems(tmp), mkconstexpr(&typeulong, i)));
    bit  = mkbinaryexpr(loc, TSHR, exprconvert(lane, &typeuint), mkconstexpr(&typeint, 7));
    bit  = mkbinaryexpr(loc, TBAND, bit, mkconstexpr(&typeuint, 1));
    bit  = mkbinaryexpr(loc, TSHL, bit, mkconstexpr(&typeint, i));
    acc  = acc ? mkbinaryexpr(loc, TBOR, acc, bit) : bit;
  }
  return exprconvert(mkcomma(mkassignexpr(tmp, v), acc), &typeint);
}

/* in[0] op in[1] op in[2] of the unsigned type t, and at res whether it carried out of t, or
 * borrowed. the third is a carry or a borrow in, and at most one of the two steps can carry where
 * it is 0 or 1 */
static struct expr *
carryexpr(enum tokenkind op, struct type *t, struct expr **in, struct expr *res)
{
  struct expr *v[3], *part = tempexpr(t), *sum = tempexpr(t), *first, *second, *e, *out;
  int          i;

  for (i = 0; i < 3; i++)
    v[i] = tempexpr(t);
  first  = op == TADD ? mkbinaryexpr(&tok.loc, TLESS, part, v[0])
                      : mkbinaryexpr(&tok.loc, TLESS, v[0], v[1]);
  second = op == TADD ? mkbinaryexpr(&tok.loc, TLESS, sum, part)
                      : mkbinaryexpr(&tok.loc, TLESS, part, v[2]);
  out    = mkassignexpr(
      mkunaryexpr(TMUL, res), exprconvert(mkbinaryexpr(&tok.loc, TBOR, first, second), t)
  );
  e = mkcomma(out, sum);
  e = mkcomma(mkassignexpr(sum, exprconvert(mkbinaryexpr(&tok.loc, op, part, v[2]), t)), e);
  e = mkcomma(mkassignexpr(part, exprconvert(mkbinaryexpr(&tok.loc, op, v[0], v[1]), t)), e);
  for (i = 2; i >= 0; i--)
    e = mkcomma(mkassignexpr(v[i], in[i]), e);
  return e;
}

/* computes in a type wide enough to be exact, stores what fits and says
 * whether that lost anything */
static struct expr *
overflowexpr(enum tokenkind op, struct expr *a, struct expr *b, struct type *r, struct expr *res)
{
  struct expr *x, *stored, *lost, *e;
  struct type *w;

  if (!(a->type->prop & PROPINT) || !(b->type->prop & PROPINT) || !(r->prop & PROPINT))
    error(&tok.loc, "overflow builtins take integers");
  if (r->size > 8)
    error(&tok.loc, "overflow builtins with a 128 bit result are not supported");
  a = exprpromote(a);
  b = exprpromote(b);
  if (a->type->size <= 4 && b->type->size <= 4) {
    w = op == TMUL && !a->type->u.arith.issigned && !b->type->u.arith.issigned ? &typeullong
                                                                               : &typellong;
  } else {
    w = op != TSUB && !a->type->u.arith.issigned && !b->type->u.arith.issigned ? &typeuint128
                                                                               : &typeint128;
  }
  x      = tempexpr(w);
  e      = mkassignexpr(x, mkbinaryexpr(&tok.loc, op, exprconvert(a, w), exprconvert(b, w)));
  stored = exprconvert(x, r);
  if (res)
    stored = mkassignexpr(mkunaryexpr(TMUL, res), stored);
  else
    stored = exprconvert(stored, &typevoid);
  lost = mkbinaryexpr(&tok.loc, TNEQ, exprconvert(exprconvert(x, r), w), x);
  /* a conversion to a type of the same width and other sign loses nothing but
   * the sign */
  if (r->size == w->size && r->u.arith.issigned != w->u.arith.issigned) {
    lost = mkbinaryexpr(
        &tok.loc,
        TBOR,
        lost,
        mkbinaryexpr(&tok.loc, TLESS, exprconvert(x, &typellong), mkconstexpr(&typellong, 0))
    );
  }
  return mkcomma(e, mkcomma(stored, exprconvert(lost, &typebool)));
}

/* whether a value is a whole number or an address that can be had again with
 * nothing happening */
static bool
plain(const struct expr *e)
{
  if (!(e->type->prop & PROPINT) && e->type->kind != TYPEPOINTER)
    return false;
  if (e->type->size > 8)
    return false;
  switch (e->kind) {
    case EXPRCONST:
      return true;
    case EXPRIDENT:
      return !(e->qual & QUALVOLATILE);
    case EXPRCAST:
      return plain(e->base);
    case EXPRUNARY:
      return e->op != TMUL && plain(e->base);
    case EXPRBINARY:
      return plain(e->u.binary.l) && plain(e->u.binary.r);
    default:
      return false;
  }
}

/* the most bytes a memory builtin of a known size moves without a call */
#define INLINEMEM 128

/* __builtin_memcpy and __builtin_memset: stores in place for a small known
 * size, which code that may not call the library counts on, else the call */
static struct expr *
membuiltin(struct scope *s, enum builtinkind kind)
{
  int          copy = kind == BUILTINMEMCPY;
  struct decl *d    = libbuiltin(copy ? "__builtin_memcpy" : "__builtin_memset");
  struct type *ptr  = mkpointertype(&typevoid, QUALNONE);
  struct expr *dst, *src, *len, *n, *e, *callee;

  dst = exprassign(assignexpr(s), ptr);
  expect(TCOMMA, "after the destination");
  src = exprassign(assignexpr(s), copy ? mkpointertype(&typevoid, QUALCONST) : &typeint);
  expect(TCOMMA, "after the second argument");
  len = exprassign(assignexpr(s), &typeulong);
  n   = eval(len);
  if (n->kind == EXPRCONST && n->u.constant.u <= INLINEMEM
      && (copy || (src = eval(src))->kind == EXPRCONST)) {
    e                 = mkexpr(EXPRBUILTIN, ptr, dst);
    e->u.builtin.kind = kind;
    e->u.builtin.val  = src;
    e->u.builtin.val2 = n;
    return e;
  }
  callee               = mkexpr(EXPRIDENT, d->type, NULL);
  callee->u.ident.decl = d;
  e                    = mkexpr(EXPRCALL, d->type->base, decay(callee));
  dst->next            = src;
  src->next            = n;
  n->next              = NULL;
  e->u.call.args       = dst;
  e->u.call.nargs      = 3;
  return e;
}

/* the type classes of __builtin_classify_type, numbered as gcc numbers them, of a value after the
 * default promotions */
static int
typeclass(const struct type *t)
{
  switch (t->kind) {
    case TYPEPOINTER:
    case TYPENULLPTR:
    case TYPEARRAY:
    case TYPEFUNC:
      return 5;
    case TYPECOMPLEX:
      return 9;
    case TYPESTRUCT:
      return 12;
    case TYPEUNION:
      return 13;
    case TYPEVECTOR:
      return 19;
    case TYPEVOID:
      error(&tok.loc, "__builtin_classify_type of a void expression");
      break;
    default:
      break;
  }
  return t->prop & PROPFLOAT ? 8 : 1;
}

/* a floating constant of the type t */
static struct expr *
floatconst(struct type *t, long double d)
{
  struct expr *e = mkexpr(EXPRCONST, t, NULL);

  setfloat(e, d);
  return e;
}

/* a temporary or a constant once more. a temporary is its node, which is never freed, and a
 * constant is freed with the tree it is in, so each place has its own */
static struct expr *
again(struct expr *x)
{
  struct expr *e;

  if (x->kind == EXPRTEMP)
    return x;
  e       = xmalloc(sizeof(*e));
  *e      = *x;
  e->next = NULL;
  return e;
}

static struct expr *
compare(enum tokenkind op, struct expr *x, long double d)
{
  return mkbinaryexpr(&tok.loc, op, again(x), floatconst(x->type, d));
}

/* the builtins that say what kind of number val is, in its own type and by comparisons that are
 * quiet on a nan, so that asking raises nothing. answer is the five results of __builtin_fpclassify
 */
static struct expr *
classifyexpr(enum builtinkind kind, struct expr *val, struct expr **answer)
{
  struct location *loc = &tok.loc;
  struct expr     *x, *set = NULL, *e;
  struct type     *t   = val->type;
  long double      inf = strtold("inf", NULL), least;

  if (!(t->prop & PROPFLOAT))
    error(loc, "argument must have floating type");
  val = eval(val);
  /* a constant is read as often as it is wanted, and anything else once */
  if (val->kind == EXPRCONST) {
    x = val;
  } else {
    x   = tempexpr(t);
    set = mkassignexpr(x, val);
  }
  /* the least normal number of the format */
  least = t->kind == TYPEFLOAT ? 0x1p-126L : t->kind == TYPEDOUBLE ? 0x1p-1022L : 0x1p-16382L;

#define NOTNAN mkbinaryexpr(loc, TEQL, again(x), again(x))
#define ISINF  mkbinaryexpr(loc, TLOR, compare(TEQL, x, inf), compare(TEQL, x, -inf))
#define FINITE mkbinaryexpr(loc, TEQL, ISINF, mkconstexpr(&typeint, 0))
/* asked only of what is not a nan */
#define LARGE mkbinaryexpr(loc, TLOR, compare(TGEQ, x, least), compare(TLEQ, x, -least))
  switch (kind) {
    case BUILTINISNAN:
      e = mkbinaryexpr(loc, TNEQ, again(x), again(x));
      break;
    case BUILTINISINF:
      e = ISINF;
      break;
    case BUILTINISFINITE:
      e = mkbinaryexpr(loc, TLAND, NOTNAN, FINITE);
      break;
    case BUILTINISNORMAL:
      e = mkbinaryexpr(loc, TLAND, mkbinaryexpr(loc, TLAND, NOTNAN, LARGE), FINITE);
      break;
    case BUILTINISINFSIGN:
      e = mkbinaryexpr(loc, TSUB, compare(TEQL, x, inf), compare(TEQL, x, -inf));
      break;
    default:
      e = choose(&typeint, compare(TEQL, x, 0), answer[4], answer[3]);
      e = choose(&typeint, LARGE, answer[2], e);
      e = choose(&typeint, ISINF, answer[1], e);
      e = choose(&typeint, mkbinaryexpr(loc, TNEQ, again(x), again(x)), answer[0], e);
      break;
  }
#undef NOTNAN
#undef ISINF
#undef FINITE
#undef LARGE
  return set ? mkcomma(set, e) : e;
}

static struct expr *
builtinfunc(struct scope *s, enum builtinkind kind, struct type *operand, bool sync)
{
  struct expr       *e = NULL, *toeval;
  struct expr       *ptr, *val, *val2;
  struct type       *t, *pointee;
  struct member     *m;
  char              *name;
  unsigned long long offset;
  int                which;

  switch (kind) {
    case BUILTINMEMCPY:
    case BUILTINMEMSET:
      e = membuiltin(s, kind);
      break;
    case BUILTINCOMPLEX:
      val = assignexpr(s);
      expect(TCOMMA, "after the real part");
      val2 = assignexpr(s);
      if (!(val->type->prop & PROPFLOAT) || val2->type != val->type)
        error(&tok.loc, "__builtin_complex wants two of the same floating type");
      e = mkcomplex(val, val2);
      break;
    case BUILTINATOMICLOAD:
      ptr     = atomicptrarg(s, "first argument to __atomic_load_n");
      pointee = ptr->type->base;
      delexpr(assignexpr(s)); /* memorder */
      e = atomicnode(kind, ptr, NULL, pointee);
      break;
    case BUILTINATOMICSTORE:
      ptr     = atomicptrarg(s, "first argument to __atomic_store_n");
      pointee = ptr->type->base;
      val     = exprassign(assignexpr(s), pointee);
      atomicorders(s, 1, sync);
      e = atomicnode(kind, ptr, val, &typevoid);
      break;
    case BUILTINATOMICEXCHANGE:
      ptr     = atomicptrarg(s, "first argument to __atomic_exchange_n");
      pointee = ptr->type->base;
      val     = exprassign(assignexpr(s), pointee);
      atomicorders(s, 1, sync);
      e = atomicnode(kind, ptr, val, pointee);
      break;
    case BUILTINATOMICCOMPAREEXCHANGE:
      ptr     = atomicptrarg(s, "first argument to __atomic_compare_exchange_n");
      pointee = ptr->type->base;
      val2    = atomicptrarg(s, "second argument to __atomic_compare_exchange_n"); /* &expected */
      val     = exprassign(assignexpr(s), pointee);                                /* desired */
      atomicorders(s, 3, sync); /* weak and the two orders */
      e                 = atomicnode(kind, ptr, val, &typebool);
      e->u.builtin.val2 = val2;
      break;
    case BUILTINATOMICFETCHADD:
    case BUILTINATOMICFETCHSUB:
    case BUILTINATOMICFETCHAND:
    case BUILTINATOMICFETCHOR:
    case BUILTINATOMICFETCHXOR:
    case BUILTINATOMICFETCHNAND:
    case BUILTINC11FETCHADD:
    case BUILTINC11FETCHSUB:
    case BUILTINATOMICADDFETCH:
    case BUILTINATOMICSUBFETCH:
    case BUILTINATOMICANDFETCH:
    case BUILTINATOMICORFETCH:
    case BUILTINATOMICXORFETCH:
    case BUILTINATOMICNANDFETCH: {
      static const enum tokenkind ops[] = {TADD, TSUB, TBAND, TBOR, TXOR, TBAND};
      bool                        c11   = kind == BUILTINC11FETCHADD || kind == BUILTINC11FETCHSUB;
      bool         after = kind >= BUILTINATOMICADDFETCH && kind <= BUILTINATOMICNANDFETCH;
      struct expr *by;

      if (c11)
        kind = BUILTINATOMICFETCHADD + (kind - BUILTINC11FETCHADD);
      ptr     = atomicptrarg(s, "first argument to atomic fetch builtin");
      pointee = ptr->type->base;
      /* a pointer is worked on as the integer of its address: in bytes, but for c11, which steps by
       * objects */
      t = pointee->kind == TYPEPOINTER ? pointee : NULL;
      if (t) {
        ptr     = exprconvert(ptr, mkpointertype(&typeulong, QUALNONE));
        pointee = &typeulong;
      }
      val = exprassign(assignexpr(s), pointee);
      if (t && c11)
        val = exprassign(
            mkbinaryexpr(&tok.loc, TMUL, val, mkconstexpr(&typeulong, t->base->size)), pointee
        );
      atomicorders(s, 1, sync);
      if (after) {
        which = kind - BUILTINATOMICADDFETCH;
        by    = tempexpr(pointee);
        val   = mkassignexpr(by, val);
        e = fetchthen(val, val, ptr, BUILTINATOMICFETCHADD + which, by, ops[which], by, pointee);
      } else {
        e = atomicnode(kind, ptr, val, pointee);
      }
      if (t)
        e = exprconvert(e, t);
      break;
    }
    case BUILTINATOMICLOADP:
      ptr  = atomicptrarg(s, "first argument to __atomic_load");
      val2 = atomicplain(atomicptrarg(s, "second argument to __atomic_load"), ptr);
      delexpr(assignexpr(s)); /* memorder */
      val = atomicnode(BUILTINATOMICLOAD, ptr, NULL, ptr->type->base);
      e   = exprconvert(mkassignexpr(mkunaryexpr(TMUL, val2), val), &typevoid);
      break;
    case BUILTINATOMICSTOREP:
      ptr = atomicptrarg(s, "first argument to __atomic_store");
      val = atomicplain(atomicptrarg(s, "second argument to __atomic_store"), ptr);
      delexpr(assignexpr(s)); /* memorder */
      e = atomicnode(BUILTINATOMICSTORE, ptr, mkunaryexpr(TMUL, val), &typevoid);
      break;
    case BUILTINATOMICEXCHANGEP:
      ptr  = atomicptrarg(s, "first argument to __atomic_exchange");
      val  = atomicplain(atomicptrarg(s, "second argument to __atomic_exchange"), ptr);
      val2 = atomicplain(atomicptrarg(s, "third argument to __atomic_exchange"), ptr);
      delexpr(assignexpr(s)); /* memorder */
      val = atomicnode(BUILTINATOMICEXCHANGE, ptr, mkunaryexpr(TMUL, val), ptr->type->base);
      e   = exprconvert(mkassignexpr(mkunaryexpr(TMUL, val2), val), &typevoid);
      break;
    case BUILTINATOMICCOMPAREEXCHANGEP:
      ptr  = atomicptrarg(s, "first argument to __atomic_compare_exchange");
      val2 = atomicplain(atomicptrarg(s, "second argument to __atomic_compare_exchange"), ptr);
      val  = atomicplain(atomicptrarg(s, "third argument to __atomic_compare_exchange"), ptr);
      delexpr(assignexpr(s)); /* weak */
      atomicorders(s, 2, sync);
      e = atomicnode(BUILTINATOMICCOMPAREEXCHANGE, ptr, mkunaryexpr(TMUL, val), &typebool);
      e->u.builtin.val2 = val2;
      break;
    case BUILTINATOMICTESTANDSET:
      ptr = atomicptrarg(s, "first argument to __atomic_test_and_set");
      ptr = exprconvert(ptr, mkpointertype(&typeuchar, QUALNONE));
      delexpr(assignexpr(s)); /* memorder */
      e = exprconvert(
          atomicnode(BUILTINATOMICEXCHANGE, ptr, mkconstexpr(&typeuchar, 1), &typeuchar), &typebool
      );
      break;
    case BUILTINATOMICCLEAR:
      ptr = atomicptrarg(s, "first argument to __atomic_clear");
      ptr = exprconvert(ptr, mkpointertype(&typeuchar, QUALNONE));
      delexpr(assignexpr(s)); /* memorder */
      e = atomicnode(BUILTINATOMICSTORE, ptr, mkconstexpr(&typeuchar, 0), &typevoid);
      break;
    case BUILTINATOMICLOCKFREE:
      offset = intconstexpr(s, false);
      expect(TCOMMA, "after the size");
      delexpr(assignexpr(s)); /* the object, whose alignment is that of its type */
      e = mkconstexpr(&typebool, offset == 1 || offset == 2 || offset == 4 || offset == 8);
      break;
    case BUILTINSYNCBOOLCAS:
    case BUILTINSYNCVALCAS: {
      struct expr *old;

      ptr     = atomicptrarg(s, "first argument to __sync compare and swap");
      pointee = ptr->type->base;
      old     = exprassign(assignexpr(s), pointee);
      expect(TCOMMA, "after the old value");
      val = exprassign(assignexpr(s), pointee);
      atomicorders(s, 0, sync);
      /* the old one stays a value: it has no address until it is lowered */
      e = atomicnode(kind, ptr, val, kind == BUILTINSYNCBOOLCAS ? &typebool : pointee);
      e->u.builtin.val2 = old;
      break;
    }
    case BUILTINSYNCRELEASE:
      ptr = assignexpr(s);
      if (ptr->type->kind != TYPEPOINTER)
        error(&tok.loc, "first argument to __sync_lock_release must be a pointer");
      atomicorders(s, 0, sync);
      /* a release of the lock word writes the zero of its size */
      e = atomicnode(
          BUILTINATOMICSTORE, ptr, exprconvert(mkconstexpr(&typeint, 0), ptr->type->base), &typevoid
      );
      break;
    case BUILTINALLOCA:
      e                 = exprassign(assignexpr(s), &typeulong);
      e                 = mkexpr(EXPRBUILTIN, mkpointertype(&typevoid, QUALNONE), e);
      e->u.builtin.kind = BUILTINALLOCA;
      break;
    case BUILTINFRAMEADDRESS:
    case BUILTINRETURNADDRESS:
      val               = mkconstexpr(&typeulong, intconstexpr(s, false));
      e                 = mkexpr(EXPRBUILTIN, mkpointertype(&typevoid, QUALNONE), NULL);
      e->u.builtin.kind = kind;
      e->u.builtin.val  = val;
      break;
    case BUILTINEXTRACTRETURNADDRESS:
      e = exprassign(assignexpr(s), mkpointertype(&typevoid, QUALNONE));
      break;
    case BUILTINCONSTANTP:
      val = eval(condexpr(s));
      /* in a function a value may be known only once it is copied into a
       * caller, unless a constant is asked for right here */
      if (val->kind != EXPRCONST && s != &filescope && !needconstant && plain(val)) {
        e                 = mkexpr(EXPRBUILTIN, &typeint, val);
        e->u.builtin.kind = kind;
      } else {
        e = mkconstexpr(&typeint, val->kind == EXPRCONST);
      }
      break;
    case BUILTINEXPECT:
      /* just a no-op for now */
      /* TODO: check that the expression and the expected value have
       * type 'long' */
      e = assignexpr(s);
      expect(TCOMMA, "after expression");
      delexpr(assignexpr(s));
      if (consume(TCOMMA))
        delexpr(assignexpr(s));
      break;
    case BUILTINADDC:
    case BUILTINSUBC: {
      struct expr *in[3];
      int          i;

      for (i = 0; i < 3; i++) {
        in[i] = exprassign(assignexpr(s), operand);
        expect(TCOMMA, "after an operand");
      }
      ptr = exprassign(assignexpr(s), mkpointertype(operand, QUALNONE));
      e   = carryexpr(kind == BUILTINADDC ? TADD : TSUB, operand, in, ptr);
      break;
    }
    case BUILTINADDOVERFLOW:
    case BUILTINSUBOVERFLOW:
    case BUILTINMULOVERFLOW:
    case BUILTINADDOVERFLOWP:
    case BUILTINSUBOVERFLOWP:
    case BUILTINMULOVERFLOWP: {
      enum tokenkind op;
      bool           pred = kind >= BUILTINADDOVERFLOWP;

      op  = kind == BUILTINADDOVERFLOW || kind == BUILTINADDOVERFLOWP   ? TADD
            : kind == BUILTINSUBOVERFLOW || kind == BUILTINSUBOVERFLOWP ? TSUB
                                                                        : TMUL;
      val = assignexpr(s);
      expect(TCOMMA, "after first operand");
      val2 = assignexpr(s);
      expect(TCOMMA, "after second operand");
      ptr = assignexpr(s);
      /* a builtin that names a type takes its operands and result as that */
      if (operand) {
        val  = exprassign(val, operand);
        val2 = exprassign(val2, operand);
        ptr  = exprassign(ptr, mkpointertype(operand, QUALNONE));
      }
      if (pred) {
        t = ptr->type;
        e = overflowexpr(op, val, val2, t, NULL);
      } else {
        if (ptr->type->kind != TYPEPOINTER)
          error(&tok.loc, "the result of an overflow builtin is a pointer");
        e = overflowexpr(op, val, val2, ptr->type->base, ptr);
      }
      break;
    }
    case BUILTINCHOOSEEXPR:
      offset = intconstexpr(s, true);
      expect(TCOMMA, "after the condition");
      e = assignexpr(s);
      expect(TCOMMA, "after the first choice");
      val = assignexpr(s);
      if (!offset)
        e = val;
      break;
    case BUILTINPREFETCH:
      e = exprconvert(assignexpr(s), &typevoid);
      while (consume(TCOMMA))
        delexpr(assignexpr(s));
      break;
    case BUILTINOBJECTSIZE:
      /* the size is never known here, which the builtin may answer */
      delexpr(assignexpr(s));
      expect(TCOMMA, "after the pointer");
      offset = intconstexpr(s, false);
      e      = mkconstexpr(&typeulong, offset & 2 ? 0 : -1);
      break;
    case BUILTINASSUMEALIGNED:
      e = exprassign(assignexpr(s), mkpointertype(&typevoid, QUALNONE));
      while (consume(TCOMMA))
        delexpr(assignexpr(s));
      break;
    case BUILTINSIGNALFENCE:
    case BUILTINTHREADFENCE:
      /* the order, which __sync_synchronize has none of */
      if (tok.kind != TRPAREN)
        delexpr(assignexpr(s));
      e                 = mkexpr(EXPRBUILTIN, &typevoid, NULL);
      e->u.builtin.kind = kind;
      break;
    case BUILTINPMOVMSKB:
      val = assignexpr(s);
      if (val->type->kind != TYPEVECTOR || val->type->base->size != 1
          || !(val->type->base->prop & PROPINT) || val->type->u.vec.lanes > 32)
        error(&tok.loc, "pmovmskb wants a vector of at most 32 bytes");
      e = pmovmskbexpr(&tok.loc, val);
      break;
    case BUILTINPAUSE:
      if (!targ->pause)
        error(&tok.loc, "__builtin_ia32_pause is of an x86 machine");
      e                 = mkexpr(EXPRBUILTIN, &typevoid, NULL);
      e->u.builtin.kind = BUILTINPAUSE;
      break;
    case BUILTINTRAP:
      e                 = mkexpr(EXPRBUILTIN, &typevoid, NULL);
      e->u.builtin.kind = BUILTINUNREACHABLE;
      break;
    case BUILTINISNAN:
    case BUILTINISINF:
    case BUILTINISFINITE:
    case BUILTINISNORMAL:
    case BUILTINISINFSIGN:
      val = assignexpr(s);
      e   = classifyexpr(kind, val, NULL);
      break;
    case BUILTINFPCLASSIFY: {
      /* what it gives for a nan, an infinity, a normal number, a subnormal one and zero, and then
       * the value */
      struct expr *answer[5];

      for (which = 0; which < 5; ++which) {
        answer[which] = exprassign(assignexpr(s), &typeint);
        expect(TCOMMA, "between the operands");
      }
      val = assignexpr(s);
      e   = classifyexpr(kind, val, answer);
      break;
    }
    case BUILTINSHUFFLE: {
      struct expr *mask;

      val = assignexpr(s);
      expect(TCOMMA, "after the first vector");
      val2 = assignexpr(s);
      mask = consume(TCOMMA) ? assignexpr(s) : NULL;
      if (!mask) {
        mask = val2;
        val2 = NULL;
      }
      if (val->type->kind != TYPEVECTOR || (val2 && val2->type->size != val->type->size))
        error(&tok.loc, "__builtin_shuffle wants one vector or two of the same type, and a mask");
      if (mask->type->kind != TYPEVECTOR || !(mask->type->base->prop & PROPINT)
          || mask->type->u.vec.lanes != val->type->u.vec.lanes
          || mask->type->size != val->type->size)
        error(
            &tok.loc,
            "the mask of __builtin_shuffle is a vector of integers with the lanes of the others"
        );
      e = shuffleexpr(s, val, val2, mask);
      break;
    }
    case BUILTINCLEARCACHE:
      val = exprassign(assignexpr(s), mkpointertype(&typevoid, QUALNONE));
      expect(TCOMMA, "between the ends of what was written");
      val2              = exprassign(assignexpr(s), mkpointertype(&typevoid, QUALNONE));
      e                 = mkexpr(EXPRBUILTIN, &typevoid, eval(val));
      e->u.builtin.kind = BUILTINCLEARCACHE;
      e->u.builtin.val  = eval(val2);
      break;
    case BUILTINCLASSIFYTYPE:
      val = assignexpr(s);
      e   = mkconstexpr(&typeint, typeclass(val->type));
      delexpr(val);
      break;
    case BUILTINSIGNBIT:
      val = assignexpr(s);
      if (operand)
        val = exprassign(val, operand);
      if (!(val->type->prop & PROPFLOAT))
        error(&tok.loc, "argument must have floating type");
      val = eval(val);
      e   = val->kind == EXPRCONST ? mkconstexpr(&typeint, constsign(val))
                                   : signbitexpr(inmemory(s, val));
      break;
    case BUILTINISUNORDERED:
    case BUILTINISGREATER:
    case BUILTINISGREATEREQUAL:
    case BUILTINISLESS:
    case BUILTINISLESSEQUAL:
    case BUILTINISLESSGREATER:
      val = assignexpr(s);
      expect(TCOMMA, "between the operands");
      val2 = assignexpr(s);
      e    = quietcompare(&tok.loc, kind, val, val2);
      break;
    case BUILTININF:
      if (operand == &typefloat128 && !targ->float128)
        error(&tok.loc, "__float128 is not supported on this target");
      e = mkexpr(EXPRCONST, operand, NULL);
      setfloat(e, strtod("inf", NULL));
      break;
    case BUILTINNAN:
    case BUILTINNANSQ:
      e = assignexpr(s);
      if (!e->decayed || e->base->kind != EXPRSTRING || e->base->u.string.size > 1)
        error(&tok.loc, "__builtin_nan takes an empty string literal");
      if (operand == &typefloat128 && !targ->float128)
        error(&tok.loc, "__float128 is not supported on this target");
      e = mkexpr(EXPRCONST, operand, NULL);
      setfloat(e, strtod("nan", NULL));
      /* the bit below the quiet one, in place of it */
      if (kind == BUILTINNANSQ)
        e->u.constant.q.hi ^= 3ull << 46;
      break;
    case BUILTINFABSQ:
    case BUILTINCOPYSIGNQ:
      if (!targ->float128)
        error(&tok.loc, "__float128 is not supported on this target");
      val = exprassign(assignexpr(s), &typefloat128);
      if (kind == BUILTINCOPYSIGNQ) {
        expect(TCOMMA, "between the operands");
        val2 = exprassign(assignexpr(s), &typefloat128);
      } else {
        val2 = mkexpr(EXPRCONST, &typefloat128, NULL);
        setfloat(val2, 0);
      }
      e                 = mkexpr(EXPRBUILTIN, &typefloat128, val);
      e->u.builtin.kind = BUILTINCOPYSIGNQ;
      e->u.builtin.val  = val2;
      break;
    case BUILTINCLZ:
    case BUILTINCTZ:
    case BUILTINFFS:
    case BUILTINCLRSB:
    case BUILTINPOPCOUNT:
    case BUILTINPARITY:
    case BUILTINBSWAP:
      val               = exprassign(assignexpr(s), operand);
      e                 = mkexpr(EXPRBUILTIN, kind == BUILTINBSWAP ? operand : &typeint, val);
      e->u.builtin.kind = kind;
      break;
    case BUILTININFF:
      e = mkexpr(EXPRCONST, &typefloat, NULL);
      /* TODO: use INFINITY here when we can handle musl's math.h */
      e->u.constant.f = strtod("inf", NULL);
      break;
    case BUILTINNANF:
      e = assignexpr(s);
      if (!e->decayed || e->base->kind != EXPRSTRING || e->base->u.string.size > 1)
        error(
            &tok.loc,
            "__builtin_nanf currently only "
            "supports empty string literals"
        );
      e = mkexpr(EXPRCONST, &typefloat, NULL);
      /* TODO: use NAN here when we can handle musl's math.h */
      e->u.constant.f = strtod("nan", NULL);
      break;
    case BUILTINOFFSETOF:
      t = typename(s, NULL, NULL);
      expect(TCOMMA, "after type name");
      name = expect(TIDENT, "after ','");
      if (t->kind != TYPESTRUCT && t->kind != TYPEUNION)
        error(&tok.loc, "type is not a struct/union type");
      offset = 0;
      m      = typemember(t, name, &offset);
      if (!m)
        error(&tok.loc, "struct/union has no member named '%s'", name);
      val = designator(s, m->type, &offset);
      e   = mkconstexpr(typesize, offset);
      if (val)
        e = mkbinaryexpr(&tok.loc, TADD, val, e);
      break;
    case BUILTINTYPESCOMPATIBLEP:
      t = typename(s, NULL, NULL);
      expect(TCOMMA, "after type name");
      e = mkconstexpr(&typeint, typecompatible(t, typename(s, NULL, NULL)));
      break;
    case BUILTINUNREACHABLE:
      e                 = mkexpr(EXPRBUILTIN, &typevoid, NULL);
      e->u.builtin.kind = BUILTINUNREACHABLE;
      break;
    case BUILTINVAARG:
      e                 = mkexpr(EXPRBUILTIN, NULL, assignexpr(s));
      e->u.builtin.kind = BUILTINVAARG;
      if (!typesame(e->base->type, typeadjvalist))
        error(&tok.loc, "va_arg argument must have type va_list");
      if (typeadjvalist == targ->typevalist)
        e->base = mkunaryexpr(TBAND, e->base);
      expect(TCOMMA, "after va_list");
      e->type   = typename(s, &e->qual, &toeval);
      e->toeval = toeval;
      break;
    case BUILTINVACOPY:
      e             = mkexpr(EXPRASSIGN, &typevoid, NULL);
      e->u.assign.l = assignexpr(s);
      if (!typesame(e->u.assign.l->type, typeadjvalist))
        error(&tok.loc, "va_copy destination must have type va_list");
      if (typeadjvalist != targ->typevalist)
        e->u.assign.l = mkunaryexpr(TMUL, e->u.assign.l);
      expect(TCOMMA, "after target va_list");
      e->u.assign.r = assignexpr(s);
      if (!typesame(e->u.assign.r->type, typeadjvalist))
        error(&tok.loc, "va_copy source must have type va_list");
      if (typeadjvalist != targ->typevalist)
        e->u.assign.r = mkunaryexpr(TMUL, e->u.assign.r);
      break;
    case BUILTINVAEND:
      e = assignexpr(s);
      if (!typesame(e->type, typeadjvalist))
        error(&tok.loc, "va_end argument must have type va_list");
      e = mkexpr(EXPRCAST, &typevoid, e);
      break;
    case BUILTINVASTART:
      e                 = mkexpr(EXPRBUILTIN, &typevoid, assignexpr(s));
      e->u.builtin.kind = BUILTINVASTART;
      if (!typesame(e->base->type, typeadjvalist))
        error(&tok.loc, "va_start argument must have type va_list");
      if (typeadjvalist == targ->typevalist)
        e->base = mkunaryexpr(TBAND, e->base);
      if (consume(TCOMMA))
        delexpr(assignexpr(s));
      break;
    default:
      fatal("internal error; unknown builtin");
  }
  return e;
}

/* whether one fetch works on an atomic object of t: an integer that is not _Bool, which has to stay
 * 0 or 1, or a pointer */
static bool
fetchable(const struct type *t)
{
  return t->kind == TYPEPOINTER || ((t->prop & PROPINT) && t->kind != TYPEBOOL && t->size <= 8);
}

/* E1 op= E2 where no one instruction does it: the value is worked out from the one read and written
 * back only if that is still there, until it is. post gives the old value, as of E1++ */
static struct expr *
atomicupdate(struct expr *l, enum tokenkind op, struct expr *r, bool post)
{
  struct expr *old = tempexpr(l->type), *by = tempexpr(r->type), *e;

  e                 = mkexpr(EXPRBUILTIN, l->type, mkunaryexpr(TBAND, l));
  e->u.builtin.kind = post ? BUILTINATOMICUPDATEPOST : BUILTINATOMICUPDATE;
  e->u.builtin.val  = exprassign(mkbinaryexpr(&tok.loc, op, old, by), l->type);
  e->u.builtin.val2 = old;
  return mkcomma(mkassignexpr(by, r), e);
}

static struct expr *
mkincdecexpr(enum tokenkind op, struct expr *base, bool post)
{
  struct expr *e;

  if (!base->lvalue)
    error(&tok.loc, "operand of '%s' operator must be an lvalue", tokenstr(op));
  if (base->qual & QUALCONST)
    error(&tok.loc, "operand of '%s' operator is const qualified", tokenstr(op));
  if ((base->qual & QUALATOMIC) && !fetchable(base->type))
    return atomicupdate(base, op == TINC ? TADD : TSUB, mkconstexpr(&typeint, 1), post);
  e                = mkexpr(EXPRINCDEC, base->type, base);
  e->op            = op;
  e->u.incdec.post = post;
  return e;
}

static bool
isfunc(const struct expr *e, const char *name)
{
  if (e->decayed)
    e = e->base;
  return e->kind == EXPRIDENT && e->u.ident.decl->linkage == LINKEXTERN && e->u.ident.decl->name
         && strcmp(e->u.ident.decl->name, name) == 0;
}

/* the bytes of the literal of char that e is, if it is one */
static const struct stringlit *
literal(const struct expr *e)
{
  if (e->kind == EXPRCAST)
    e = e->base;
  if (!e->decayed || e->base->kind != EXPRSTRING || e->base->type->base->size != 1)
    return NULL;
  return &e->base->u.string;
}

/* what a comparison of two literals comes to, so that a test of one can be
 * dropped with all it guards */
static struct expr *
foldcompare(const struct expr *call)
{
  const struct expr      *arg = call->u.call.args;
  const struct stringlit *a, *b;
  const unsigned char    *x, *y;
  unsigned long long      n = -1, i;
  bool                    str;

  str = !isfunc(call->base, "memcmp");
  if (str && !isfunc(call->base, "strcmp") && !isfunc(call->base, "strncmp"))
    return NULL;
  if (call->u.call.nargs != (isfunc(call->base, "strcmp") ? 2 : 3))
    return NULL;
  if (!(a = literal(arg)) || !(b = literal(arg->next)))
    return NULL;
  if (call->u.call.nargs == 3) {
    struct expr *len = eval(arg->next->next);

    if (len->kind != EXPRCONST)
      return NULL;
    n = len->u.constant.u;
  }
  x = (const unsigned char *)a->data;
  y = (const unsigned char *)b->data;
  for (i = 0; i < n; ++i) {
    if (i >= a->size || i >= b->size)
      return NULL;
    if (x[i] != y[i])
      return mkconstexpr(call->type, x[i] < y[i] ? -1ull : 1);
    if (str && !x[i])
      break;
  }
  return mkconstexpr(call->type, 0);
}

static struct expr *
postfixexpr(struct scope *s, struct expr *r)
{
  const struct stringlit *lit;
  struct expr            *e, *arr, *idx, *tmp, **end, *folded;
  struct type            *t;
  struct decl            *p;
  struct member          *m;
  unsigned long long      offset;
  enum typequal           tq;
  enum tokenkind          op;
  bool                    lvalue;

  if (!r)
    r = primaryexpr(s);
  for (;;) {
    switch (tok.kind) {
      case TLBRACK: /* subscript */
        next();
        arr = r;
        idx = expr(s);
        if (arr->type->kind == TYPEVECTOR)
          arr = vectorelems(arr);
        if (arr->type->kind != TYPEPOINTER) {
          if (idx->type->kind != TYPEPOINTER)
            error(
                &tok.loc,
                "either array or index "
                "must be pointer type"
            );
          tmp = arr;
          arr = idx;
          idx = tmp;
        }
        if (arr->type->base->incomplete)
          error(&tok.loc, "array is pointer to incomplete type");
        if (!(idx->type->prop & PROPINT))
          error(&tok.loc, "index is not an integer type");
        e = mkunaryexpr(TMUL, mkbinaryexpr(&tok.loc, TADD, arr, idx));
        expect(TRBRACK, "after array index");
        break;
      case TLPAREN: /* function call */
        next();
        if (r->kind == EXPRIDENT && r->u.ident.decl->kind == DECLBUILTIN) {
          e = builtinfunc(
              s,
              r->u.ident.decl->u.builtin,
              r->u.ident.decl->type,
              strncmp(r->u.ident.decl->name, "__sync_", 7) == 0
          );
          expect(TRPAREN, "after builtin parameters");
          break;
        }
        if (r->type->kind != TYPEPOINTER || r->type->base->kind != TYPEFUNC)
          error(&tok.loc, "called object is not a function");
        t               = r->type->base;
        e               = mkexpr(EXPRCALL, t->base, r);
        e->u.call.args  = NULL;
        e->u.call.nargs = 0;
        p               = t->u.func.params;
        end             = &e->u.call.args;
        while (tok.kind != TRPAREN) {
          if (e->u.call.args)
            expect(
                TCOMMA,
                "or ')' after function "
                "call argument"
            );
          if (!p && !t->u.func.isvararg && !t->u.func.noproto)
            error(
                &tok.loc,
                "too many arguments "
                "for function call"
            );
          *end = assignexpr(s);
          if ((t->u.func.isvararg || t->u.func.noproto) && !p)
            *end = exprpromote(*end);
          else
            *end = exprargument(s, *end, p->type);
          end = &(*end)->next;
          ++e->u.call.nargs;
          if (p)
            p = p->next;
        }
        if (p && !t->u.func.isvararg)
          error(&tok.loc, "not enough arguments for function call");
        /* the length of a literal is known, and a constant may need it */
        if (e->u.call.nargs == 1 && isfunc(r, "strlen") && (lit = literal(e->u.call.args)))
          e = mkconstexpr(t->base, strnlen(lit->data, lit->size));
        else if ((folded = foldcompare(e)))
          e = folded;
        e = decay(e);
        next();
        break;
      case TPERIOD:
        r = mkunaryexpr(TBAND, r);
        /* fallthrough */
      case TARROW:
        op = tok.kind;
        if (r->type->kind != TYPEPOINTER)
          error(
              &tok.loc,
              "'%s' operator must be applied to "
              "pointer to struct/union",
              tokenstr(op)
          );
        t  = r->type->base;
        tq = r->type->qual;
        if (t->kind != TYPESTRUCT && t->kind != TYPEUNION)
          error(
              &tok.loc,
              "'%s' operator must be applied to "
              "pointer to struct/union",
              tokenstr(op)
          );
        /* 6.5.2.3p5: a member read or written alone would not be atomic with the rest */
        if (tq & QUALATOMIC)
          error(&tok.loc, "a member of an _Atomic struct or union is reached by copying the whole");
        next();
        if (tok.kind < TIDENT)
          error(&tok.loc, "expected identifier after '%s' operator", tokenstr(op));
        lvalue = op == TARROW || r->base->lvalue;
        offset = 0;
        m      = typemember(t, tokenstr(tok.kind), &offset);
        if (!m)
          error(&tok.loc, "struct/union has no member named '%s'", tokenstr(tok.kind));
        r = mkbinaryexpr(
            &tok.loc, TADD, exprconvert(r, &typeulong), mkconstexpr(&typeulong, offset)
        );
        r->type   = mkpointertype(m->type, tq | m->qual);
        r         = mkunaryexpr(TMUL, r);
        r->lvalue = lvalue;
        if (m->bits.before || m->bits.after) {
          e                  = mkexpr(EXPRBITFIELD, r->type, r);
          e->lvalue          = lvalue;
          e->u.bitfield.bits = m->bits;
        } else {
          e = r;
        }
        next();
        break;
      case TINC:
      case TDEC:
        e = mkincdecexpr(tok.kind, r, true);
        next();
        break;
      default:
        return r;
    }
    r = e;
  }
}

static struct expr *castexpr(struct scope *);

/* __real__ and __imag__ name a part of a complex number, an object when the number is one. a real
 * number is its own real part and has a zero imaginary one */
static struct expr *
mkpartexpr(enum tokenkind op, struct expr *e)
{
  struct type *t = e->type;
  struct expr *p, *part;

  if (t->kind != TYPECOMPLEX) {
    if (!(t->prop & PROPARITH))
      error(&tok.loc, "operand of '%s' must have arithmetic type", tokenstr(op));
    return op == T__REAL__ ? e : mkcomma(e, exprconvert(mkconstexpr(&typeint, 0), t));
  }
  /* a complex value is held by its address, so one that is no object has parts too. the address and
   * what it points at are made here, as mkunaryexpr folds *&e into e and gives e the type of the
   * part */
  p     = mkexpr(EXPRUNARY, mkpointertype(t->base, e->qual), e);
  p->op = TBAND;
  if (op == T__IMAG__)
    p = mkbinaryexpr(&tok.loc, TADD, p, mkconstexpr(&typeint, 1));
  part         = mkexpr(EXPRUNARY, t->base, p);
  part->op     = TMUL;
  part->qual   = e->qual;
  part->lvalue = e->lvalue;
  return part;
}

static struct expr *
unaryexpr(struct scope *s)
{
  enum tokenkind op;
  struct expr   *e, *l;
  struct type   *t = NULL;
  int            align;

  op = tok.kind;
  switch (op) {
    case TINC:
    case TDEC:
      next();
      l = unaryexpr(s);
      e = mkincdecexpr(op, l, false);
      break;
    case TBAND:
    case TMUL:
      next();
      return mkunaryexpr(op, castexpr(s));
    case TLAND: {
      struct decl *d;

      next();
      if (!s->func)
        error(&tok.loc, "the address of a label outside a function");
      d               = funclabeladdr(s->func, scopelabel(s, expect(TIDENT, "after '&&'")));
      e               = mkexpr(EXPRIDENT, d->type, NULL);
      e->lvalue       = true;
      e->u.ident.decl = d;
      return mkunaryexpr(TBAND, e);
    }
    case TADD:
      next();
      e = castexpr(s);
      if (e->type->kind == TYPEVECTOR) {
        if (!(e->type->base->prop & PROPARITH))
          error(&tok.loc, "operand of unary '+' operator must be a vector of arithmetic type");
      } else if (e->type->kind != TYPECOMPLEX) {
        if (!(e->type->prop & PROPARITH))
          error(
              &tok.loc,
              "operand of unary '+' operator must "
              "have arithmetic type"
          );
        if (e->type->prop & PROPINT)
          e = exprpromote(e);
      }
      break;
    case TSUB:
      next();
      e = castexpr(s);
      if (e->type->kind == TYPEVECTOR) {
        if (!(e->type->base->prop & PROPARITH))
          error(&tok.loc, "operand of unary '-' operator must be a vector of arithmetic type");
      } else if (e->type->kind != TYPECOMPLEX) {
        if (!(e->type->prop & PROPARITH))
          error(
              &tok.loc,
              "operand of unary '-' operator must "
              "have arithmetic type"
          );
        if (e->type->prop & PROPINT)
          e = exprpromote(e);
      }
      e     = mkexpr(EXPRUNARY, e->type, e);
      e->op = op;
      break;
    case T__REAL__:
    case T__IMAG__:
      next();
      e = mkpartexpr(op, castexpr(s));
      break;
    case TBNOT:
      next();
      e = castexpr(s);
      if (e->type->kind == TYPEVECTOR) {
        if (!(e->type->base->prop & PROPINT))
          error(&tok.loc, "operand of '~' operator must be a vector of integer type");
        e = mkbinaryexpr(&tok.loc, TXOR, e, exprconvert(mkconstexpr(&typeint, -1), e->type->base));
        break;
      }
      if (!(e->type->prop & PROPINT))
        error(&tok.loc, "operand of '~' operator must have integer type");
      e = exprpromote(e);
      e = mkbinaryexpr(&tok.loc, TXOR, e, exprconvert(mkconstexpr(&typeint, -1), e->type));
      break;
    case TLNOT:
      next();
      e = castexpr(s);
      if (!isscalar(e->type))
        error(&tok.loc, "operator '!' must have scalar operand");
      e = mkbinaryexpr(&tok.loc, TEQL, e, mkconstexpr(&typeint, 0));
      break;
    case TSIZEOF:
    case TALIGNOF:
    case T__ALIGNOF__:
      next();
      if (consume(TLPAREN)) {
        t = typename(s, NULL, NULL);
        if (t) {
          expect(TRPAREN, "after type name");
          /* might be part of a compound literal */
          if (op == TSIZEOF && tok.kind == TLBRACE)
            parseinit(s, t);
          e = NULL;
        } else {
          e = expr(s);
          expect(TRPAREN, "after expression");
          if (op != TALIGNOF)
            e = postfixexpr(s, e);
        }
      } else if (op != TALIGNOF) {
        /* the spelling of the extension takes an expression bare, as sizeof does */
        t = NULL;
        e = unaryexpr(s);
      } else {
        error(&tok.loc, "expected ')' after 'alignof'");
      }
      if (!t) {
        if (e->decayed)
          e = e->base;
        if (e->kind == EXPRBITFIELD)
          error(
              &tok.loc,
              "%s operator applied to bitfield "
              "expression",
              tokenstr(op)
          );
        t = e->type;
      }
      if (op == TSIZEOF && bytewise(t)) {
        e = mkconstexpr(typesize, 1);
        break;
      }
      /* an array of unknown length has the alignment of its elements */
      if (t->incomplete && !(op != TSIZEOF && t->kind == TYPEARRAY))
        error(&tok.loc, "%s operator applied to incomplete type", tokenstr(op));
      if (t->kind == TYPEFUNC)
        error(&tok.loc, "%s operator applied to function type", tokenstr(op));
      if (isvla(t) && op == TSIZEOF) {
        e              = mkexpr(EXPRSIZEOF, typesize, e);
        e->u.szof.type = t;
      } else {
        /*
         * XXX: __alignof__ is not the same as alignof on 32-bit
         * archs this needs to be considered if we gain support for
         * those archs
         */
        align = t->align;
        /* an object may be declared stricter than its type, which its own alignment says */
        if (e && e->kind == EXPRIDENT && e->u.ident.decl->kind == DECLOBJECT
            && e->u.ident.decl->u.obj.align > align)
          align = e->u.ident.decl->u.obj.align;
        e = mkconstexpr(typesize, op == TSIZEOF ? t->size : (uint64_t)align);
      }
      break;
    default:
      e = postfixexpr(s, NULL);
  }

  return e;
}

static struct expr *
castexpr(struct scope *s)
{
  struct type  *t, *ct;
  struct decl  *d;
  enum typequal tq;
  struct expr  *r, *e, **end, *toeval;

  ct  = NULL;
  end = &r;
  while (consume(TLPAREN)) {
    tq = QUALNONE;
    t  = typename(s, &tq, &toeval);
    if (!t) {
      e = tok.kind == TLBRACE ? stmtexpr(s) : expr(s);
      expect(TRPAREN, "after expression to match '('");
      e = postfixexpr(s, e);
      goto done;
    }
    expect(TRPAREN, "after type name");
    if (tok.kind == TLBRACE) {
      t                  = ownarray(t);
      e                  = mkexpr(EXPRCOMPOUND, t, NULL);
      e->toeval          = toeval;
      e->qual            = tq;
      e->lvalue          = true;
      d                  = mkdecl(NULL, DECLOBJECT, t, tq, LINKNONE);
      d->u.obj.storage   = s == &filescope ? SDSTATIC : SDAUTO;
      e->u.compound.decl = d;
      e->u.compound.init = parseinit(s, t);
      e                  = postfixexpr(s, decay(e));
      goto done;
    }
    /* the extensions cast a struct or union to itself and a member to its union */
    if (t->kind == TYPEUNION || t->kind == TYPESTRUCT) {
      e = castexpr(s);
      if (!typecompatible(t, e->type)) {
        if (t->kind != TYPEUNION)
          error(&tok.loc, "cast type must be scalar");
        e = mkunion(s, e, t);
      }
      goto done;
    }
    if (t->kind == TYPEVECTOR) {
      e = castexpr(s);
      if (e->type->kind != TYPEVECTOR || e->type->size != t->size)
        error(&tok.loc, "a vector is cast only to a vector of the same size");
      e = mkexpr(EXPRCAST, t, e);
      goto done;
    }
    if (t != &typevoid && t->kind != TYPECOMPLEX && !(t->prop & PROPSCALAR))
      error(&tok.loc, "cast type must be scalar");
    e         = mkexpr(EXPRCAST, t, NULL);
    e->toeval = toeval;
    *end      = e;
    end       = &e->base;
    ct        = t;
  }
  e = unaryexpr(s);

done:
  if (ct && ct != &typevoid && e->type->kind != TYPECOMPLEX && !(e->type->prop & PROPSCALAR))
    error(&tok.loc, "cast operand must have scalar type");
  /* (void)x says that x is not used, which is no use of it */
  if (ct == &typevoid && e->kind == EXPRIDENT && e->u.ident.decl->kind == DECLOBJECT)
    e->u.ident.decl->u.obj.uses--;
  *end = e;
  return r;
}

static int
precedence(enum tokenkind t)
{
  switch (t) {
    case TLOR:
      return 0;
    case TLAND:
      return 1;
    case TBOR:
      return 2;
    case TXOR:
      return 3;
    case TBAND:
      return 4;
    case TEQL:
    case TNEQ:
      return 5;
    case TLESS:
    case TGREATER:
    case TLEQ:
    case TGEQ:
      return 6;
    case TSHL:
    case TSHR:
      return 7;
    case TADD:
    case TSUB:
      return 8;
    case TMUL:
    case TDIV:
    case TMOD:
      return 9;
    default:
      break;
  }
  return -1;
}

static struct expr *
binaryexpr(struct scope *s, struct expr *l, int i)
{
  struct expr    *r;
  struct location loc;
  enum tokenkind  op;
  int             j, k;

  if (!l)
    l = castexpr(s);
  while ((j = precedence(tok.kind)) >= i) {
    op  = tok.kind;
    loc = tok.loc;
    next();
    r = castexpr(s);
    while ((k = precedence(tok.kind)) > j)
      r = binaryexpr(s, r, k);
    l = mkbinaryexpr(&loc, op, l, r);
  }
  return l;
}

/* whether a condition is known where it stands: a constant of any scalar, or
 * the address of something that cannot be missing, as a string is. else -1 */
static int
truth(const struct expr *e)
{
  const struct decl *d;

  if (e->kind == EXPRCONST && !(e->type->prop & PROPFLOAT))
    return !constzero(e);
  if (e->kind != EXPRUNARY || e->op != TBAND || e->base->kind != EXPRIDENT)
    return -1;
  d = e->base->u.ident.decl;
  return d->attrs & ATTRWEAK ? -1 : 1;
}

struct expr *
condexpr(struct scope *s)
{
  int           known;
  struct expr  *e, *l, *r;
  struct type  *t = NULL, *lt, *rt;
  enum typequal tq;

  e = binaryexpr(s, NULL, 0);
  if (!consume(TQUESTION))
    return e;
  l = tok.kind == TCOLON ? e : expr(s);
  expect(TCOLON, "in conditional expression");
  r = condexpr(s);

  lt = l->type;
  rt = r->type;
  if (lt == rt) {
    t = lt;
  } else if ((lt->prop & PROPARITH || lt->kind == TYPECOMPLEX)
             && (rt->prop & PROPARITH || rt->kind == TYPECOMPLEX)) {
    t = typecommonreal(lt, bitfieldwidth(l), rt, bitfieldwidth(r));
  } else if ((lt->kind == TYPEVOID && rt->kind == TYPEVOID)
             || (ppgnu && (lt->kind == TYPEVOID || rt->kind == TYPEVOID))) {
    /* the extensions take one side of nothing, and then so is the whole */
    t = &typevoid;
  } else {
    l = eval(l);
    r = eval(r);
    if ((nullpointer(l) || lt->kind == TYPENULLPTR) && rt->kind == TYPEPOINTER) {
      t = rt;
    } else if ((nullpointer(r) || rt->kind == TYPENULLPTR) && lt->kind == TYPEPOINTER) {
      t = lt;
    } else if (lt->kind == TYPEPOINTER && rt->kind == TYPEPOINTER) {
      tq = lt->qual | rt->qual;
      lt = lt->base;
      rt = rt->base;
      if (lt == &typevoid || rt == &typevoid) {
        t = &typevoid;
      } else if (typecompatible(lt, rt)) {
        t = typecomposite(lt, rt);
      } else if (ppgnu) {
        /* which the extensions only warn of */
        t = &typevoid;
      } else {
        error(
            &tok.loc,
            "operands of conditional operator must "
            "have compatible types"
        );
      }
      t = mkpointertype(t, tq);
    } else {
      error(&tok.loc, "invalid operands to conditional operator");
    }
  }
  e = eval(e);
  if ((known = truth(e)) >= 0)
    return exprconvert(known ? l : r, t);
  e           = mkexpr(EXPRCOND, t, e);
  e->u.cond.t = l;
  e->u.cond.f = r;
  return e;
}

static struct expr *
integerconstant(struct scope *s)
{
  struct expr *e;

  needconstant++;
  e = eval(condexpr(s));
  needconstant--;
  if (e->kind != EXPRCONST || !(e->type->prop & PROPINT))
    error(&tok.loc, "not an integer constant expression");
  return e;
}

bool
truthconstexpr(struct scope *s)
{
  return !constzero(integerconstant(s));
}

unsigned long long
intconstexpr(struct scope *s, bool allowneg)
{
  struct expr *e = integerconstant(s);

  if (!allowneg && constnegative(e))
    error(&tok.loc, "integer constant expression cannot be negative");
  if (!constfits(e))
    error(&tok.loc, "integer constant expression does not fit in 64 bits");
  return e->u.constant.u;
}

/* the value of a case label of a switch on t. the words of an __int128 are compared by themselves
 * (funcswitch), so its labels are those a 64 bit word says whole: the range of long long, or of
 * unsigned long long for an unsigned t */
unsigned long long
caseconstexpr(struct scope *s, struct type *t)
{
  struct expr *e;
  bool         negative;

  /* a case is converted to the type of what is switched on */
  if (t->kind != TYPEINT128)
    return converted(intconstexpr(s, true), t);
  e        = integerconstant(s);
  negative = constnegative(e);
  if (!constfits(e) || (t->u.arith.issigned ? negative != (e->u.constant.u >> 63 != 0) : negative))
    error(&tok.loc, "a case of an __int128 switch beyond 64 bits is not supported");
  return e->u.constant.u;
}

static struct expr *
mkassignexpr(struct expr *l, struct expr *r)
{
  struct expr *e;

  e             = mkexpr(EXPRASSIGN, l->type, NULL);
  e->u.assign.l = l;
  e->u.assign.r = exprassign(r, l->type);
  return e;
}

/* first..last run, then the fetch builtin, and the value is what it left behind: the old value
 * with by applied again */
static struct expr *
fetchthen(
    struct expr     *first,
    struct expr     *last,
    struct expr     *ptr,
    enum builtinkind kind,
    struct expr     *val,
    enum tokenkind   op,
    struct expr     *by,
    struct type     *t
)
{
  struct expr *old, *fetch, *now;

  old                   = tempexpr(t);
  fetch                 = mkexpr(EXPRBUILTIN, t, ptr);
  fetch->u.builtin.kind = kind;
  fetch->u.builtin.val  = val;
  last->next            = mkassignexpr(old, fetch);
  now                   = mkbinaryexpr(&tok.loc, op, old, by);
  if (kind == BUILTINATOMICFETCHNAND)
    now = mkbinaryexpr(&tok.loc, TXOR, now, mkconstexpr(t, -1));
  last->next->next = exprassign(now, t);
  return mkexpr(EXPRCOMMA, t, first);
}

/* E1 op= E2 on an atomic object. one fetch does +, -, &, | and ^ of integers and steps a pointer:
 * t = E2, o = fetch(&E1, t), and the value is o OP t. a pointer steps by the size of its pointee,
 * so t is E2 times that size and the value is o OP E2. every other one is a loop of
 * compare-exchange */
static struct expr *
atomicassign(struct expr *l, enum tokenkind op, struct expr *r)
{
  struct expr     *ti, *tv, *first, *last;
  enum builtinkind kind = 0;
  bool             ptr  = l->type->kind == TYPEPOINTER;

  switch (op) {
    case TADD:
      kind = BUILTINATOMICFETCHADD;
      break;
    case TSUB:
      kind = BUILTINATOMICFETCHSUB;
      break;
    case TBAND:
      kind = BUILTINATOMICFETCHAND;
      break;
    case TBOR:
      kind = BUILTINATOMICFETCHOR;
      break;
    case TXOR:
      kind = BUILTINATOMICFETCHXOR;
      break;
    default:
      break;
  }
  if (ptr) {
    if (op != TADD && op != TSUB)
      error(&tok.loc, "a pointer on an _Atomic object takes only += and -=");
    if (isvla(l->type->base) || !l->type->base->size)
      error(&tok.loc, "arithmetic on a pointer to an incomplete or variable size type");
    if (!(r->type->prop & PROPINT))
      error(&tok.loc, "compound assignment on an _Atomic pointer takes an integer operand");
  } else if (!kind || !fetchable(l->type) || !(r->type->prop & PROPINT)) {
    return atomicupdate(l, op, r, false);
  }
  ti    = tempexpr(ptr ? &typelong : l->type);
  tv    = ptr ? tempexpr(&typelong) : ti;
  first = mkassignexpr(ti, r);
  last  = first;
  if (ptr) {
    last->next = mkassignexpr(
        tv, mkbinaryexpr(&tok.loc, TMUL, ti, mkconstexpr(&typelong, l->type->base->size))
    );
    last = last->next;
  }
  return fetchthen(first, last, mkunaryexpr(TBAND, l), kind, tv, op, ti, l->type);
}

struct expr *
assignexpr(struct scope *s)
{
  struct expr   *e, *l, *r, *tmp, *bit;
  enum tokenkind op;

  l = condexpr(s);
  if (l->kind == EXPRBINARY || l->kind == EXPRCOMMA || l->kind == EXPRCAST)
    return l;
  switch (tok.kind) {
    case TASSIGN:
      op = TNONE;
      break;
    case TMULASSIGN:
      op = TMUL;
      break;
    case TDIVASSIGN:
      op = TDIV;
      break;
    case TMODASSIGN:
      op = TMOD;
      break;
    case TADDASSIGN:
      op = TADD;
      break;
    case TSUBASSIGN:
      op = TSUB;
      break;
    case TSHLASSIGN:
      op = TSHL;
      break;
    case TSHRASSIGN:
      op = TSHR;
      break;
    case TBANDASSIGN:
      op = TBAND;
      break;
    case TXORASSIGN:
      op = TXOR;
      break;
    case TBORASSIGN:
      op = TBOR;
      break;
    default:
      return l;
  }
  if (!l->lvalue)
    error(&tok.loc, "left side of assignment expression is not an lvalue");
  next();
  r = assignexpr(s);
  if (!op)
    return mkassignexpr(l, r);
  if (l->qual & QUALATOMIC)
    return atomicassign(l, op, r);
  /* rewrite `E1 OP= E2` as `t = &E1, *t = *t OP E2`, where t is a
   * temporary slot */
  if (l->kind == EXPRBITFIELD) {
    bit = l;
    l   = l->base;
  } else {
    bit = NULL;
  }
  tmp = tempexpr(mkpointertype(l->type, l->qual));
  e   = mkassignexpr(tmp, mkunaryexpr(TBAND, l));
  l   = mkunaryexpr(TMUL, tmp);
  if (bit) {
    bit->base = l;
    l         = bit;
  }
  r       = mkbinaryexpr(&tok.loc, op, l, r);
  e->next = mkassignexpr(l, r);
  return mkexpr(EXPRCOMMA, l->type, e);
}

struct expr *
expr(struct scope *s)
{
  struct expr *r, *e, **end;

  end = &r;
  for (;;) {
    e    = assignexpr(s);
    *end = e;
    end  = &e->next;
    if (tok.kind != TCOMMA)
      break;
    next();
  }
  if (!r->next)
    return r;
  return mkexpr(EXPRCOMMA, e->type, r);
}
