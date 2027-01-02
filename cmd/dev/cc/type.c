#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "util.h"
#include "cc.h"

#define INTTYPE(k, n, s, p)                                                                        \
  {                                                                                                \
      .kind    = k,                                                                                \
      .size    = n,                                                                                \
      .align   = n,                                                                                \
      .u.arith = {.issigned = s, .width = n * 8},                                                  \
      .prop    = PROPSCALAR | PROPARITH | PROPREAL | PROPINT | p,                                  \
  }
#define FLTTYPE(k, n)                                                                              \
  {                                                                                                \
      .kind  = k,                                                                                  \
      .size  = n,                                                                                  \
      .align = n,                                                                                  \
      .prop  = PROPSCALAR | PROPARITH | PROPREAL | PROPFLOAT,                                      \
  }

struct type typevoid = {.kind = TYPEVOID, .incomplete = true};

struct type typebool = INTTYPE(TYPEBOOL, 1, false, 0);

struct type typechar  = INTTYPE(TYPECHAR, 1, true, PROPCHAR);
struct type typeschar = INTTYPE(TYPECHAR, 1, true, PROPCHAR);
struct type typeuchar = INTTYPE(TYPECHAR, 1, false, PROPCHAR);

struct type typeshort  = INTTYPE(TYPESHORT, 2, true, 0);
struct type typeushort = INTTYPE(TYPESHORT, 2, false, 0);

struct type typeint  = INTTYPE(TYPEINT, 4, true, 0);
struct type typeuint = INTTYPE(TYPEINT, 4, false, 0);

struct type typelong  = INTTYPE(TYPELONG, 8, true, 0);
struct type typeulong = INTTYPE(TYPELONG, 8, false, 0);

struct type typellong  = INTTYPE(TYPELLONG, 8, true, 0);
struct type typeullong = INTTYPE(TYPELLONG, 8, false, 0);

/* unlike every other arithmetic type, this one never lives in a
 * single qbe scalar register: qbe has no 128-bit type at all, so a
 * value of this type always lives in memory instead, the same way a
 * struct does (funcload/funcstore route TYPEINT128 through the same
 * address-is-the-value path as TYPESTRUCT/TYPEUNION, see qbe.c). that
 * also means it inherits struct/union parameter and return-value
 * passing for free, without needing any abi work of its own */
struct type typeint128  = INTTYPE(TYPEINT128, 16, true, 0);
struct type typeuint128 = INTTYPE(TYPEINT128, 16, false, 0);

struct type typefloat   = FLTTYPE(TYPEFLOAT, 4);
struct type typedouble  = FLTTYPE(TYPEDOUBLE, 8);
struct type typeldouble = FLTTYPE(TYPELDOUBLE, 16);
/* like an __int128 it always lives in memory. it is passed as a vector of 16 bytes is where the
 * machine has registers of that size for it, and its arithmetic is calls of libccrt */
struct type typefloat128 = FLTTYPE(TYPEFLOAT128, 16);

/* a complex value is its real and imaginary parts back to back, and
 * like __int128 always lives in memory rather than a qbe register of
 * its own (funcload/funcstore route it the same way, see qbe.c). not
 * an arithmetic type in this compiler's own sense (no PROPARITH): it
 * never reaches the usual arithmetic conversions expr.c's commonreal
 * applies to real operands, +, -, and unary - between two operands of
 * the same complex type are special-cased directly instead */
struct type typefloatcomplex   = {.kind = TYPECOMPLEX, .size = 8, .align = 4, .base = &typefloat};
struct type typedoublecomplex  = {.kind = TYPECOMPLEX, .size = 16, .align = 8, .base = &typedouble};
struct type typeldoublecomplex = {
    .kind = TYPECOMPLEX, .size = 32, .align = 16, .base = &typeldouble
};
struct type typefloat128complex = {
    .kind = TYPECOMPLEX, .size = 32, .align = 16, .base = &typefloat128
};

struct type typenullptr = {.kind = TYPENULLPTR, .size = 8, .align = 8, .prop = PROPSCALAR};

struct type *typeadjvalist;

/* what size_t and ptrdiff_t are */
struct type *typesize = &typeulong, *typeptrdiff = &typelong;

/* a machine of 32 bits: long and a pointer are a word, and the abi of i386
 * aligns no member to more than 4 */
void
typeilp32(void)
{
  struct type *words[] = {&typelong, &typeulong};
  struct type *fours[] = {&typellong, &typeullong, &typedouble, &typedoublecomplex};
  size_t       i;

  for (i = 0; i < countof(words); ++i) {
    words[i]->size = words[i]->align = 4;
    words[i]->u.arith.width          = 32;
  }
  for (i = 0; i < countof(fours); ++i)
    fours[i]->align = 4;
  typenullptr.size = typenullptr.align = 4;
  typeldouble.size                     = 12;
  typeldouble.align                    = 4;
  typeldoublecomplex.size              = 24;
  typeldoublecomplex.align             = 4;
  typesize                             = &typeuint;
  typeptrdiff                          = &typeint;
}

struct type *
mktype(enum typekind kind, enum typeprop prop)
{
  struct type *t;

  t = xmalloc(sizeof(*t));
  memset(t, 0, sizeof(*t));
  t->kind = kind;
  t->prop = prop;

  return t;
}

struct type *
mkpointertype(struct type *base, enum typequal qual)
{
  struct type *t;

  t        = mktype(TYPEPOINTER, PROPSCALAR);
  t->base  = base;
  t->qual  = qual;
  t->size  = targ->ilp32 ? 4 : 8;
  t->align = t->size;
  if (base)
    t->prop |= base->prop & PROPVM;

  return t;
}

/* an array whose size is known only as the program runs. one of no size may
 * also be of nothing, which the extensions have */
bool
isvla(const struct type *t)
{
  return t->kind == TYPEARRAY && t->prop & PROPVM && t->size == 0;
}

struct type *
mkarraytype(struct type *base, enum typequal qual, unsigned long long len)
{
  struct type *t;

  t                  = mktype(TYPEARRAY, 0);
  t->base            = base;
  t->qual            = qual;
  t->u.array.length  = NULL;
  t->u.array.ptrqual = QUALNONE;
  t->incomplete      = !len;
  if (t->base) {
    t->align = t->base->align;
    t->size  = t->base->size * len; /* XXX: overflow? */
  }

  return t;
}

/* a vector_size of bytes: a power of two whole number of elements of an arithmetic type that is
 * one of the plain ones. it is memory, the way a struct is (see funcload/funcstore in qbe.c), and
 * its alignment is its size, so every lane load and store is naturally aligned */
struct type *
mkvectortype(struct type *elem, unsigned long long bytes, const struct location *loc)
{
  struct type *t;

  switch (elem->kind) {
    case TYPECHAR:
    case TYPESHORT:
    case TYPEINT:
    case TYPELONG:
    case TYPELLONG:
    case TYPEFLOAT:
    case TYPEDOUBLE:
      break;
    default:
      error(loc, "vector_size of a type that is not a plain arithmetic type");
  }
  if (!bytes || (bytes & (bytes - 1)) || bytes % elem->size)
    error(loc, "vector_size %llu is not a power of two of whole elements", bytes);
  t              = mktype(TYPEVECTOR, 0);
  t->base        = elem;
  t->size        = bytes;
  t->align       = bytes;
  t->u.vec.lanes = bytes / elem->size;
  return t;
}

struct type *
ownarray(struct type *t)
{
  struct type *own;

  if (t->kind != TYPEARRAY || !t->incomplete)
    return t;
  own  = xmalloc(sizeof(*own));
  *own = *t;
  return own;
}

struct type *
mkbitinttype(int width, bool sign)
{
  struct type *t;

  t                   = mktype(TYPEBITINT, PROPSCALAR | PROPARITH | PROPREAL | PROPINT);
  t->u.arith.issigned = sign;
  t->u.arith.width    = width;
  if (width < 1 + sign || width > 64)
    error(&tok.loc, "invalid %s _BitInt width %d", sign ? "signed" : "unsigned", width);

  /* calculate byte size */
  t->size = 1;
  while (t->size * 8 < (unsigned long long)width)
    t->size <<= 1;
  t->align = t->size;
  if (t->align > typellong.align)
    t->align = typellong.align;

  return t;
}

/*
 * we define type rank using the number of bits in the type shifted
 * left by 4. the least significant 4 bits are used to establish a
 * ranking between integer types with the same width (such as long and
 * long long on 64-bit platforms)
 */
static int
typerank(struct type *t)
{
  if (t->kind == TYPEENUM)
    t = t->base;
  assert(t->prop & PROPINT);
  switch (t->kind) {
    case TYPEBOOL:
      return 0;
    case TYPECHAR:
      return 0x081;
    case TYPESHORT:
      return 0x101;
    case TYPEINT:
      return 0x201;
    case TYPELONG:
      /* above int where it is as wide */
      return t->size << (3 + 4) | (t->size == typeint.size ? 0x2 : 0x1);
    case TYPELLONG:
      return 0x402;
    case TYPEBITINT:
      return t->u.arith.width << 4;
    case TYPEINT128:
      return 128 << 4;
    default:
      break;
  }
  fatal("internal error; unhandled integer type");
  return -1;
}

/* whether a declaration without a prototype can stand for this one: every
 * argument is then passed as it is promoted */
static bool
promoted(const struct type *f)
{
  const struct decl *p;

  if (f->u.func.isvararg)
    return false;
  for (p = f->u.func.params; p; p = p->next) {
    if (!typecompatible(typepromote(p->type, -1u), p->type))
      return false;
  }
  return true;
}

/* whether two array types may be of one length */
static bool
lengthsagree(const struct type *t1, const struct type *t2)
{
  const struct expr *e1, *e2;

  if (t1->incomplete || t2->incomplete)
    return true;
  e1 = t1->u.array.length;
  e2 = t2->u.array.length;
  return !e1 || !e2 || e1->kind != EXPRCONST || e2->kind != EXPRCONST
         || e1->u.constant.u == e2->u.constant.u;
}

bool
typearraysagree(struct type *t1, struct type *t2, enum typequal *q1, enum typequal *q2)
{
  for (; t1->kind == TYPEARRAY && t2->kind == TYPEARRAY; t1 = t1->base, t2 = t2->base) {
    if (!lengthsagree(t1, t2))
      return false;
    *q1 |= t1->qual;
    *q2 |= t2->qual;
  }
  return typecompatible(t1, t2);
}

static int
registerwords(const struct type *t)
{
  return t->u.func.regparm ? t->u.func.regparm - 1 : regwords;
}

bool
typecompatible(struct type *t1, struct type *t2)
{
  struct decl *p1, *p2;

  if (t1 == t2)
    return true;
  if (t1->kind != t2->kind) {
    /*
     * enum types are compatible with their underlying
     * type, but not with each other (unless they are the
     * same type)
     */
    return (t1->kind == TYPEENUM && t2 == t1->base) || (t2->kind == TYPEENUM && t1 == t2->base);
  }
  switch (t1->kind) {
    case TYPEBITINT:
      return t1->u.arith.width == t2->u.arith.width && t1->u.arith.issigned == t2->u.arith.issigned;
    case TYPEPOINTER:
      goto derived;
    case TYPEVECTOR:
      if (t1->u.vec.lanes != t2->u.vec.lanes)
        return false;
      goto derived;
    case TYPEARRAY:
      if (!lengthsagree(t1, t2))
        return false;
      goto derived;
    case TYPEFUNC:
      if (registerwords(t1) != registerwords(t2))
        return false;
      if (t1->u.func.noproto || t2->u.func.noproto) {
        if ((!t1->u.func.noproto && !promoted(t1)) || (!t2->u.func.noproto && !promoted(t2)))
          return false;
        goto derived;
      }
      if (t1->u.func.isvararg != t2->u.func.isvararg)
        return false;
      for (p1 = t1->u.func.params, p2 = t2->u.func.params; p1 && p2; p1 = p1->next, p2 = p2->next) {
        if (!typecompatible(p1->type, p2->type))
          return false;
      }
      if (p1 || p2)
        return false;
      goto derived;
    derived:
      return t1->qual == t2->qual && typecompatible(t1->base, t2->base);
    default:
      break;
  }
  return false;
}

bool
typesame(struct type *t1, struct type *t2)
{
  /* XXX: implement */
  return typecompatible(t1, t2);
}

struct type *
typecomposite(struct type *t1, struct type *t2)
{
  /* the one that says what it takes */
  if (t1->kind == TYPEFUNC && t2->kind == TYPEFUNC && t1->u.func.noproto && !t2->u.func.noproto)
    return t2;
  /* XXX: implement the rest of 6.2.7 */
  /* XXX: merge with typecompatible? */
  return t1;
}

struct type *
typepromote(struct type *t, unsigned width)
{
  if (t == &typefloat)
    return &typedouble;
  if (t->kind == TYPEBITINT)
    return t;
  if (t->prop & PROPINT && (typerank(t) <= typerank(&typeint) || width <= typeint.size * 8)) {
    if (width == -1u)
      width = t->size * 8;
    return width - t->u.arith.issigned < typeint.size * 8 ? &typeint : &typeuint;
  }
  return t;
}

struct type *
typecommonreal(struct type *t1, unsigned w1, struct type *t2, unsigned w2)
{
  struct type *tmp;

  /* with one side complex, both are, in the wider of the two real types */
  if (t1->kind == TYPECOMPLEX || t2->kind == TYPECOMPLEX) {
    tmp = typecommonreal(
        t1->kind == TYPECOMPLEX ? t1->base : t1, -1, t2->kind == TYPECOMPLEX ? t2->base : t2, -1
    );
    return tmp == &typefloat      ? &typefloatcomplex
           : tmp == &typedouble   ? &typedoublecomplex
           : tmp == &typefloat128 ? &typefloat128complex
                                  : &typeldoublecomplex;
  }
  assert(t1->prop & PROPREAL && t2->prop & PROPREAL);
  if (t1 == &typefloat128 || t2 == &typefloat128)
    return &typefloat128;
  if (t1 == &typeldouble || t2 == &typeldouble)
    return &typeldouble;
  if (t1 == &typedouble || t2 == &typedouble)
    return &typedouble;
  if (t1 == &typefloat || t2 == &typefloat)
    return &typefloat;
  t1 = typepromote(t1, w1);
  t2 = typepromote(t2, w2);
  if (t1 == t2)
    return t1;
  if (t1->u.arith.issigned == t2->u.arith.issigned)
    return typerank(t1) > typerank(t2) ? t1 : t2;
  if (t1->u.arith.issigned) {
    tmp = t1;
    t1  = t2;
    t2  = tmp;
  }
  /* t1 is unsigned and t2 is signed */
  if (typerank(t1) >= typerank(t2))
    return t1;
  /* t1 has a lower rank than t2 */
  if (t1->u.arith.width < t2->u.arith.width)
    return t2;
  switch (t2->kind) {
    case TYPEINT:
      return &typeuint;
    case TYPELONG:
      return &typeulong;
    case TYPELLONG:
      return &typeullong;
    default:
      break;
  }
  fatal("internal error; could not find common real type");
  return NULL;
}

/* function parameter type adjustment (C11 6.7.6.3p7) */
struct type *
typeadjust(struct type *t, enum typequal *tq)
{
  enum typequal ptrqual;

  switch (t->kind) {
    case TYPEARRAY:
      ptrqual = t->u.array.ptrqual;
      t       = mkpointertype(t->base, *tq | t->qual);
      *tq     = ptrqual;
      break;
    case TYPEFUNC:
      assert(*tq == QUALNONE);
      t = mkpointertype(t, QUALNONE);
      break;
    default:
      break;
  }

  return t;
}

struct member *
typemember(struct type *t, const char *name, unsigned long long *offset)
{
  struct member *m, *sub;

  assert(t->kind == TYPESTRUCT || t->kind == TYPEUNION);
  for (m = t->u.structunion.members; m; m = m->next) {
    if (m->name) {
      if (strcmp(m->name, name) == 0) {
        *offset += m->offset;
        return m;
      }
    } else {
      sub = typemember(m->type, name, offset);
      if (sub) {
        *offset += m->offset;
        return sub;
      }
    }
  }
  return NULL;
}

bool
typehasint(struct type *t, unsigned long long i, bool sign)
{
  assert(t->prop & PROPINT);
  if (sign && i >= -1ull << 63)
    return t->u.arith.issigned && i >= -1ull << ((t->size << 3) - 1);
  return i <= 0xffffffffffffffffull >> (((8 - t->size) << 3) + t->u.arith.issigned);
}
