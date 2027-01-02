#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"
#include "pp.h"

struct object {
  unsigned long long offset;
  struct type       *type;
  union {
    struct member     *mem;
    unsigned long long idx;
  } u;
  bool iscur;
  /* how many elements from this one a range designator asked to be alike */
  unsigned long long count;
};

struct initparser {
  /* TODO: keep track of type depth, and allocate maximum possible
   * number of nested objects in initializer */
  struct object obj[32], *cur, *sub;
  struct init  *init, **last;
};

struct init *
mkinit(unsigned long long start, unsigned long long end, struct bitfield bits, struct expr *expr)
{
  struct init *init;

  init        = xmalloc(sizeof(*init));
  init->start = start;
  init->end   = end;
  init->expr  = expr;
  init->bits  = bits;
  init->next  = NULL;
  init->of    = NULL;
  init->value = NULL;

  return init;
}

/* whether a member can be given e without a change of its meaning */
static bool
takes(struct type *t, struct expr *e)
{
  struct type *et = e->type;

  if (typecompatible(t, et))
    return true;
  if (t->kind != TYPEPOINTER || et->kind != TYPEPOINTER)
    return t->kind == TYPEPOINTER && nullpointer(e);
  return t->base == &typevoid || et->base == &typevoid || typecompatible(t->base, et->base);
}

/* the initializer of a union by e, in the first member that takes it */
struct init *
initmember(const struct type *t, struct expr *e)
{
  const struct member *m;

  for (m = t->u.structunion.members; m; m = m->next) {
    if (takes(m->type, e))
      return mkinit(m->offset, m->offset + m->type->size, m->bits, exprassign(e, m->type));
  }
  error(&tok.loc, "no member of the union takes this type");
  /* error does not return */
  return NULL;
}

static void
initadd(struct initparser *p, struct init *new)
{
  struct init **init, *old;

  init = p->last;
  for (; (old = *init); init = &old->next) {
    if (old->end * 8 - old->bits.after <= new->start * 8 + new->bits.before)
      continue;
    /* no overlap, insert before `old` */
    if (new->end * 8 - new->bits.after <= old->start * 8 + old->bits.before)
      break;
    /* replace any initializers that `new` covers */
    if (old->end * 8 - old->bits.after <= new->end * 8 - new->bits.after) {
      do
        old = old->next;
      while (old && old->end * 8 - old->bits.after <= new->end * 8 - new->bits.after);
      break;
    }
    /* `old` covers `new`, keep looking */
  }
  new->next = old;
  *init     = new;
  p->last   = &new->next;
}

/* a compound literal of the member being initialized is its own initializers,
 * which the extensions allow and a static object needs. what was there before goes, as
 * the literal is the whole value */
static void
splice(struct initparser *p, const struct init *i)
{
  unsigned long long start = p->sub->offset, end = start + p->sub->type->size;
  struct init      **link = &p->init;

  while (*link) {
    if ((*link)->start >= start && (*link)->end <= end)
      *link = (*link)->next;
    else
      link = &(*link)->next;
  }
  p->last = &p->init;
  for (; i; i = i->next)
    initadd(p, mkinit(start + i->start, start + i->end, i->bits, i->expr));
}

/* a flexible array member grows the object, so only one that ends the whole
 * object is given an initializer. it is counted in a type of its own */
static struct type *
flexible(const struct initparser *p, const struct type *t)
{
  const struct object *o;

  for (o = p->obj; o < p->sub; ++o) {
    if ((o->type->kind != TYPESTRUCT && o->type->kind != TYPEUNION) || o->u.mem->name)
      error(&tok.loc, "a flexible array member is initialized only in the outermost struct");
  }
  return mkarraytype(t->base, t->qual, 0);
}

static void
subobj(struct initparser *p, struct type *t, unsigned long long off)
{
  if (t->incomplete) {
    if (t->kind != TYPEARRAY || p->sub->type->kind == TYPEARRAY)
      error(&tok.loc, "initializer specified for incomplete type");
    t = flexible(p, t);
  }
  off += p->sub->offset;
  if (++p->sub == p->obj + countof(p->obj))
    fatal("internal error: too many designators");
  p->sub->type   = t;
  p->sub->offset = off;
  p->sub->iscur  = false;
  p->sub->count  = 0;
}

static bool
findmember(struct initparser *p, const char *name)
{
  struct member *m;

  for (m = p->sub->type->u.structunion.members; m; m = m->next) {
    if (m->name) {
      if (strcmp(m->name, name) == 0) {
        p->sub->u.mem = m;
        subobj(p, m->type, m->offset);
        return true;
      }
    } else {
      p->sub->u.mem = m;
      subobj(p, m->type, m->offset);
      if (findmember(p, name))
        return true;
      --p->sub;
    }
  }
  return false;
}

/* gives the other elements of a range what the first one was given */
static void
repeat(struct initparser *p, struct object *o)
{
  unsigned long long size = o->type->size, k;
  struct init       *i, *copy, **v;
  struct array       first = {0};

  for (i = p->init; i && i->start < o->offset + size; i = i->next) {
    if (i->start >= o->offset && i->end <= o->offset + size)
      arrayaddptr(&first, i);
  }
  p->last = &p->init;
  for (k = 1; k < o->count; ++k) {
    for (v = first.val; v != (struct init **)((char *)first.val + first.len); ++v) {
      i    = *v;
      copy = mkinit(i->start + k * size, i->end + k * size, i->bits, i->expr);
      /* evaluated once, wherever it is stored */
      copy->of = i->of ? i->of : i;
      initadd(p, copy);
    }
  }
  free(first.val);
  o->count = 0;
}

/* the ranges designated inside the current braces, once what they were given
 * is whole: when a brace closes or another designator follows, or else when
 * the element itself has just been finished */
static void
ranges(struct initparser *p, bool finished)
{
  struct object *o;

  for (o = p->sub; o > p->cur; --o) {
    if (!o->count)
      continue;
    if (!finished && o != p->sub)
      error(&tok.loc, "a range designator needs braces around its element");
    repeat(p, o);
  }
}

static void
designator(struct scope *s, struct initparser *p)
{
  struct type       *t;
  char              *name;
  unsigned long long lo, hi;

  p->last = &p->init;
  p->sub  = p->cur;
  for (;;) {
    t = p->sub->type;
    switch (tok.kind) {
      case TLBRACK:
        if (t->kind != TYPEARRAY && t->kind != TYPEVECTOR)
          error(
              &tok.loc,
              "index designator is only "
              "valid for array types"
          );
        next();
        lo = hi = intconstexpr(s, false);
        if (consume(TELLIPSIS))
          hi = intconstexpr(s, false);
        if (hi < lo)
          error(&tok.loc, "the range of an index designator is empty");
        /* what comes next follows the last of the range */
        p->sub->u.idx = hi * t->base->size;
        if (p->sub->u.idx >= t->size) {
          if (!t->incomplete)
            error(
                &tok.loc,
                "index designator is larger than "
                "array length"
            );
          t->size = p->sub->u.idx + t->base->size;
        }
        expect(TRBRACK, "for index designator");
        subobj(p, t->base, lo * t->base->size);
        p->sub->count = hi > lo ? hi - lo + 1 : 0;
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
        if (!findmember(p, name))
          error(
              &tok.loc,
              "%s has no member named '%s'",
              t->kind == TYPEUNION ? "union" : "struct",
              name
          );
        break;
      default:
        expect(TASSIGN, "after designator");
        return;
    }
  }
}

static void
focus(struct initparser *p)
{
  struct type *t = NULL;

  switch (p->sub->type->kind) {
    case TYPEARRAY:
    case TYPEVECTOR:
      t             = p->sub->type->base;
      p->sub->u.idx = 0;
      if (p->sub->type->incomplete)
        p->sub->type->size = t->size;
      break;
    case TYPESTRUCT:
    case TYPEUNION:
      p->sub->u.mem = p->sub->type->u.structunion.members;
      t             = p->sub->u.mem->type;
      break;
    default:
      fatal("internal error: init cursor has unexpected type");
  }
  subobj(p, t, 0);
}

static void
advance(struct initparser *p)
{
  struct type *t;

  for (;;) {
    --p->sub;
    t = p->sub->type;
    switch (t->kind) {
      case TYPEARRAY:
      case TYPEVECTOR:
        p->sub->u.idx += t->base->size;
        if (p->sub->u.idx == t->size) {
          if (!t->incomplete)
            break;
          t->size += t->base->size;
        }
        subobj(p, t->base, p->sub->u.idx);
        return;
      case TYPESTRUCT:
        p->sub->u.mem = p->sub->u.mem->next;
        if (p->sub->u.mem) {
          subobj(p, p->sub->u.mem->type, p->sub->u.mem->offset);
          return;
        }
        break;
      default:
        break;
    }
    if (p->sub == p->cur)
      error(&tok.loc, "too many initializers for type");
  }
}

/* 6.7.9 initialization */
struct init *
parseinit(struct scope *s, struct type *t)
{
  struct initparser p;
  struct expr      *expr;
  struct type      *base;
  struct bitfield   bits;

  p.cur         = NULL;
  p.sub         = p.obj;
  p.sub->offset = 0;
  p.sub->type   = t;
  p.sub->iscur  = false;
  p.init        = NULL;
  p.last        = &p.init;
  if (t->incomplete && t->kind != TYPEARRAY)
    error(&tok.loc, "initializer specified for incomplete type");
  if (t->kind == TYPEARRAY && isvla(t->base))
    error(&tok.loc, "initializer specified for variable length array type");
  for (;;) {
    if (p.cur) {
      if (tok.kind == TLBRACK || tok.kind == TPERIOD)
        designator(s, &p);
      else if (p.sub != p.cur)
        advance(&p);
      else if (p.cur->type->kind == TYPESTRUCT || p.cur->type->kind == TYPEUNION)
        focus(&p);
    }
    if (consume(TLBRACE)) {
      /* braces straight inside those of an array or vector are of its first element, also empty */
      if (p.cur && p.cur == p.sub
          && (p.cur->type->kind == TYPEARRAY || p.cur->type->kind == TYPEVECTOR))
        focus(&p);
      if (consume(TRBRACE)) {
        if (p.sub->type->incomplete) {
          if (!ppgnu)
            error(
                &tok.loc,
                "array of unknown size has empty "
                "initializer"
            );
          p.sub->type->incomplete = false;
        }
        goto next;
      }
      /* an aggregate is focused by now, so this is a scalar */
      if (p.cur == p.sub)
        error(
            &tok.loc,
            "nested braces around "
            "scalar initializer"
        );
      p.cur        = p.sub;
      p.cur->iscur = true;
      continue;
    }
    expr = assignexpr(s);
    for (;;) {
      t = p.sub->type;
      switch (t->kind) {
        case TYPEARRAY:
          if (!expr->decayed || expr->base->kind != EXPRSTRING || !(t->base->prop & PROPINT))
            break;
          base = t->base;
          expr = expr->base;
          if (!(base->prop & PROPCHAR && expr->type->base->prop & PROPCHAR)
              && !typecompatible(base, expr->type->base))
            error(
                &tok.loc,
                "cannot initialize array with "
                "string literal of different "
                "width"
            );
          if (t->incomplete)
            t->size = expr->type->size;
          goto add;
        case TYPESTRUCT:
        case TYPEUNION:
          if (typecompatible(expr->type, t))
            goto add;
          break;
        case TYPEVECTOR:
          if (typecompatible(expr->type, t))
            goto add;
          break;
        case TYPECOMPLEX:
          expr = exprassign(expr, t);
          goto add;
        default: /* scalar type */
          assert(t->prop & PROPSCALAR);
          expr = exprassign(expr, t);
          goto add;
      }
      focus(&p);
    }
  add:
    if (p.sub > p.obj && (p.sub[-1].type->kind == TYPESTRUCT || p.sub[-1].type->kind == TYPEUNION))
      bits = p.sub[-1].u.mem->bits;
    else
      bits = (struct bitfield){0};
    t = p.sub->type;
    if ((t->kind == TYPESTRUCT || t->kind == TYPEUNION) && expr->kind == EXPRCOMPOUND
        && !expr->toeval)
      splice(&p, expr->u.compound.init);
    else
      initadd(&p, mkinit(p.sub->offset, p.sub->offset + p.sub->type->size, bits, expr));
    for (;;) {
      if (p.sub->type->incomplete)
        p.sub->type->incomplete = false;
    next:
      if (!p.cur)
        return p.init;
      if (tok.kind == TCOMMA) {
        next();
        if (tok.kind != TRBRACE) {
          ranges(&p, tok.kind == TLBRACK || tok.kind == TPERIOD);
          break;
        }
      } else if (tok.kind != TRBRACE) {
        error(&tok.loc, "expected ',' or '}' after initializer");
      }
      ranges(&p, true);
      next();
      p.sub = p.cur;
      do
        p.cur = p.cur == p.obj ? NULL : p.cur - 1;
      while (p.cur && !p.cur->iscur);
    }
  }
}
