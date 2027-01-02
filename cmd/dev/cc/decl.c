#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"
#include "pp.h"

/* __auto_type: the type is that of the initializer */
static struct type typeauto = {.kind = TYPEVOID, .incomplete = true};

static struct decl *tentativedefns, **tentativedefnsend = &tentativedefns;

/* what a program that may be anywhere defines is its own, and a weak symbol
 * this unit defines is somewhere, so neither needs the got */
static void
definedhere(struct decl *d)
{
  if (d->linkage == LINKEXTERN && (pieflag || (direct && d->attrs & ATTRWEAK)))
    valueextern(d->value, false);
}

bool msextensions;

struct qualtype {
  struct type  *type;
  enum typequal qual;
  struct expr  *expr;
  /* what the typedef it was named by asked for, 0 for the type */
  int align;
};

enum storageclass {
  SCNONE,

  SCTYPEDEF     = 1 << 1,
  SCEXTERN      = 1 << 2,
  SCSTATIC      = 1 << 3,
  SCAUTO        = 1 << 4,
  SCREGISTER    = 1 << 5,
  SCTHREADLOCAL = 1 << 6,
  SCCONSTEXPR   = 1 << 7,
};

enum typespec {
  SPECNONE,

  SPECVOID     = 1 << 1,
  SPECCHAR     = 1 << 2,
  SPECBOOL     = 1 << 3,
  SPECINT      = 1 << 4,
  SPECFLOAT    = 1 << 5,
  SPECDOUBLE   = 1 << 6,
  SPECSHORT    = 1 << 7,
  SPECLONG     = 1 << 8,
  SPECLONG2    = 1 << 9,
  SPECSIGNED   = 1 << 10,
  SPECUNSIGNED = 1 << 11,
  SPECCOMPLEX  = 1 << 12,
  SPECBITINT   = 1 << 13,
  SPECINT128   = 1 << 14,
  SPECFLOAT128 = 1 << 15,

  SPECLONGLONG = SPECLONG | SPECLONG2,
};

enum funcspec {
  FUNCNONE,

  FUNCINLINE   = 1 << 1,
  FUNCNORETURN = 1 << 2,
};

/* a member as it was written: the layout waits for the closing brace, since
 * an attribute after it may pack the whole */
struct field {
  struct qualtype type;
  char           *name;
  /* of _Alignas and of the aligned attribute */
  int                specalign, aligned;
  unsigned long long width;
  bool               packed;
  struct location    loc;
};

struct structbuilder {
  struct type    *type;
  struct member **last;
  unsigned        bits; /* number of bits remaining in the last byte */
  bool            pack;
  struct array    fields;
  /* of "#pragma pack" where the members end */
  int limit;
  /* a flexible array member was declared */
  bool flex;
};

/* an atomic object of 2, 4 or 8 bytes is aligned to its size, so that one instruction moves it
 * whole */
static int
objectalign(struct type *t, enum typequal tq)
{
  struct type *e = t;

  while (e->kind == TYPEARRAY) {
    tq |= e->qual;
    e = e->base;
  }
  if ((tq & QUALATOMIC) && (e->size == 2 || e->size == 4 || e->size == 8))
    return e->size;
  return t->align;
}

struct decl *
mkdecl(char *name, enum declkind k, struct type *t, enum typequal tq, enum linkage linkage)
{
  struct decl *d;

  d = xmalloc(sizeof(*d));
  memset(d, 0, sizeof(*d));
  d->name    = name;
  d->kind    = k;
  d->linkage = linkage;
  d->type    = t;
  d->qual    = tq;
  if (k == DECLOBJECT && t)
    d->u.obj.align = objectalign(t, tq);

  return d;
}

/* 6.7.1 storage-class specifiers */
static int
storageclass(enum storageclass *sc)
{
  enum storageclass allowed, new;

  switch (tok.kind) {
    case TTYPEDEF:
      new = SCTYPEDEF;
      break;
    case TEXTERN:
      new = SCEXTERN;
      break;
    case TSTATIC:
      new = SCSTATIC;
      break;
    case TTHREAD_LOCAL:
      new = SCTHREADLOCAL;
      break;
    case TAUTO:
      new = SCAUTO;
      break;
    case TREGISTER:
      new = SCREGISTER;
      break;
    case TCONSTEXPR:
      new = SCCONSTEXPR;
      break;
    default:
      return 0;
  }
  if (!sc)
    error(&tok.loc, "storage class not allowed in this declaration");
  /* what each one that is there already may stand with. auto goes with static where the type is
   * inferred, which the declaration checks */
  allowed = (enum storageclass) ~SCNONE;
  if (*sc & SCTYPEDEF)
    allowed = SCNONE;
  if (*sc & SCEXTERN)
    allowed &= SCTHREADLOCAL;
  if (*sc & SCSTATIC)
    allowed &= SCTHREADLOCAL | SCAUTO | SCCONSTEXPR;
  if (*sc & SCAUTO)
    allowed &= SCSTATIC | SCCONSTEXPR;
  if (*sc & SCREGISTER)
    allowed &= SCCONSTEXPR;
  if (*sc & SCTHREADLOCAL)
    allowed &= SCSTATIC | SCEXTERN;
  if (*sc & SCCONSTEXPR)
    allowed &= SCSTATIC | SCAUTO | SCREGISTER;
  if (new & ~allowed)
    error(&tok.loc, "invalid combination of storage class specifiers");
  *sc |= new;
  next();

  return 1;
}

/* 6.7.3 type qualifiers */
static int
typequal(enum typequal *tq)
{
  switch (tok.kind) {
    case TCONST:
      *tq |= QUALCONST;
      break;
    case TVOLATILE:
      *tq |= QUALVOLATILE;
      break;
    case TRESTRICT:
      *tq |= QUALRESTRICT;
      break;
    case T_ATOMIC:
      /* the qualifier form, _Atomic int x; the specifier form,
       * _Atomic(int), is in declspecs. a plain access to the object is
       * atomic, see qbe.c's funcload and funcstore */
      *tq |= QUALATOMIC;
      break;
    default:
      return 0;
  }
  next();

  return 1;
}

/* 6.7.4 function specifiers */
static int
funcspec(enum funcspec *fs)
{
  enum funcspec new;

  switch (tok.kind) {
    case TINLINE:
      new = FUNCINLINE;
      break;
    case T_NORETURN:
      new = FUNCNORETURN;
      break;
    default:
      return 0;
  }
  if (!fs)
    error(&tok.loc, "function specifier not allowed in this declaration");
  *fs |= new;
  next();

  return 1;
}

static void structdecl(struct scope *, struct structbuilder *);
static void addmember(struct structbuilder *, const struct field *);
static struct qualtype
declspecs(struct scope *, enum storageclass *, enum funcspec *, int *, struct attr *);

/* the integer of a width, for the mode attribute and packed enums */
static struct type *
inttype(unsigned long long size, bool sign, const struct location *loc)
{
  switch (size) {
    case 1:
      return sign ? &typeschar : &typeuchar;
    case 2:
      return sign ? &typeshort : &typeushort;
    case 4:
      return sign ? &typeint : &typeuint;
    case 8:
      if (typelong.size == 8)
        return sign ? &typelong : &typeulong;
      return sign ? &typellong : &typeullong;
    case 16:
      if (targ->ilp32)
        break;
      return sign ? &typeint128 : &typeuint128;
  }
  error(loc, "no integer of %llu bytes", size);
  return NULL;
}

/* the floating type a mode names: the bytes of what it holds, 10 for the 80 bits of the x87 */
static struct type *
floattype(int size, bool complex, const struct location *loc)
{
  switch (size) {
    case 4:
      return complex ? &typefloatcomplex : &typefloat;
    case 8:
      return complex ? &typedoublecomplex : &typedouble;
    case 10:
      if (targ->x87)
        return complex ? &typeldoublecomplex : &typeldouble;
      break;
    case 16:
      if (targ->float128)
        return complex ? &typefloat128complex : &typefloat128;
      return complex ? &typeldoublecomplex : &typeldouble;
  }
  error(loc, "no floating type of that mode on this target");
  return NULL;
}

/* the type a declarator is given by its attributes: a vector_size makes it a vector of the type it
 * had, and a mode makes an integer of that size */
static void
applytype(struct qualtype *t, const struct attr *a)
{
  if (a->kind & ATTRVECTOR)
    t->type = mkvectortype(t->type, a->vector, &a->loc);
  if (!(a->kind & ATTRMODE))
    return;
  if (a->modekind == MODEFLOAT || a->modekind == MODECOMPLEX) {
    bool complex = a->modekind == MODECOMPLEX;

    if (complex ? t->type->kind != TYPECOMPLEX : !(t->type->prop & PROPFLOAT))
      error(&a->loc, "this attribute 'mode' is for %s type", complex ? "a complex" : "a floating");
    t->type = floattype(a->mode, complex, &a->loc);
    return;
  }
  if (t->type->kind == TYPEPOINTER && a->mode == (int)t->type->size)
    return;
  if (!(t->type->prop & PROPINT))
    error(&a->loc, "attribute 'mode' is supported on integers only");
  t->type = inttype(a->mode, t->type->u.arith.issigned, &a->loc);
}

/* what follows a tag keyword or a closing brace: the type keeps its layout,
 * the rest goes to the declaration around it */
/* the flag of "transparent_union" on the type it was written on */
static void
transparent(struct type *t, unsigned kind)
{
  if (!(kind & ATTRTRANSPARENT))
    return;
  if (t->kind != TYPEUNION)
    error(&tok.loc, "only a union is transparent");
  t->u.structunion.transparent = true;
}

static void
tagattrs(struct scope *s, struct attr *type, struct attr *decl)
{
  struct attr a = {0};

  if (!attributes(s, &a))
    return;
  if (a.kind & (ATTRALIGNED | ATTRPACKED | ATTRTRANSPARENT)) {
    a.kind &= ATTRALIGNED | ATTRPACKED | ATTRTRANSPARENT;
    attrmerge(type, &a);
  } else {
    attrmerge(decl, &a);
  }
}

static struct type *
tagspec(struct scope *s, struct attr *declattr)
{
  static struct type *const inttypes[][2] = {
      {&typeuint, &typeint},
      {&typeulong, &typelong},
      {&typeullong, &typellong},
  };
  struct type         *t, *et;
  char                *tag, *name;
  enum typekind        kind = 0;
  struct decl         *d, *enumconsts;
  struct expr         *e;
  struct attr          a = {0};
  struct structbuilder b;
  unsigned long long   value, max, min;
  bool                 sign;
  int                  i;

  switch (tok.kind) {
    case TSTRUCT:
      kind = TYPESTRUCT;
      break;
    case TUNION:
      kind = TYPEUNION;
      break;
    case TENUM:
      kind = TYPEENUM;
      break;
    default:
      fatal("internal error: unknown tag kind");
  }
  next();
  tagattrs(s, &a, declattr);
  tag = 0;
  t   = NULL;
  et  = NULL;
  if (tok.kind >= TIDENT) {
    tag = tokenstr(tok.kind);
    next();
  }
  if (kind == TYPEENUM && consume(TCOLON)) {
    et = declspecs(s, NULL, NULL, NULL, NULL).type;
    if (!et)
      error(&tok.loc, "no type in enum type specifier");
  }
  if (tag)
    t = scopegettag(s, tag, tok.kind != TLBRACE && tok.kind != TSEMICOLON);
  if (t) {
    if (t->kind != kind)
      error(&tok.loc, "redeclaration of tag '%s' with different kind", tag);
  } else {
    if (kind == TYPEENUM) {
      t       = mktype(kind, PROPSCALAR | PROPARITH | PROPREAL | PROPINT);
      t->base = et;
    } else {
      t                        = mktype(kind, 0);
      t->size                  = 0;
      t->align                 = 0;
      t->u.structunion.tag     = tag;
      t->u.structunion.members = NULL;
    }
    t->incomplete = true;
    if (tag)
      scopeputtag(s, tag, t);
  }
  if (tok.kind != TLBRACE)
    return t;
  if (!t->incomplete)
    error(&tok.loc, "redefinition of tag '%s'", tag);
  next();
  switch (t->kind) {
    case TYPESTRUCT:
    case TYPEUNION:
      b.type   = t;
      b.last   = &t->u.structunion.members;
      b.bits   = 0;
      b.flex   = false;
      b.fields = (struct array){0};
      while (tok.kind != TRBRACE)
        structdecl(s, &b);
      b.limit = packlimit;
      next();
      tagattrs(s, &a, declattr);
      b.pack = a.kind & ATTRPACKED;
      {
        struct field *m, *end;

        end = (struct field *)((char *)b.fields.val + b.fields.len);
        for (m = b.fields.val; m != end; ++m)
          addmember(&b, m);
      }
      free(b.fields.val);
      /* the extensions have structs of nothing, the kernel leaves them behind its options */
      if (!t->u.structunion.members && !ppgnu)
        error(&tok.loc, "struct/union has no members");
      if (!t->align)
        t->align = 1;
      if (a.align > t->align)
        t->align = a.align;
      t->size = ALIGNUP(t->size, t->align);
      transparent(t, a.kind);
      break;
    case TYPEENUM:
      enumconsts = NULL;
      if (et) {
        t->size             = t->base->size;
        t->align            = t->base->align;
        t->u.arith.issigned = t->base->u.arith.issigned;
        t->u.arith.width    = t->base->u.arith.width;
        t->incomplete       = false;
        et                  = t;
      } else {
        et = &typeint;
      }
      max = 0;
      min = 0;
      for (value = 0; tok.kind >= TIDENT; ++value) {
        name = tokenstr(tok.kind);
        next();
        {
          struct attr ea = {0};

          attributes(s, &ea);
          attrallow(&ea, 0, "on an enumerator");
        }
        if (consume(TASSIGN)) {
          e = eval(condexpr(s));
          if (e->kind != EXPRCONST || !(e->type->prop & PROPINT))
            error(
                &tok.loc,
                "expected integer "
                "constant expression"
            );
          if (!constfits(e))
            error(&tok.loc, "enumerator value does not fit in 64 bits");
          value = e->u.constant.u;
          if (!t->base)
            et = typehasint(&typeint, value, e->type->u.arith.issigned) ? &typeint : e->type;
          else if (!typehasint(et, value, e->type->u.arith.issigned))
            goto invalid;
        } else if (
            /* the value before was the last one of 64 bits */
            enumconsts && value == (et->u.arith.issigned ? 1ull << 63 : 0)
        ) {
          error(
              &tok.loc,
              "no %ssigned integer type can represent "
              "enumerator value",
              et->u.arith.issigned ? "" : "un"
          );
        } else if (!typehasint(et, value, et->u.arith.issigned)) {
          if (t->base) {
          invalid:
            /* fixed underlying type */
            error(
                &tok.loc,
                "enumerator '%s' value cannot be "
                "represented in underlying type",
                name
            );
          }
          sign = et->u.arith.issigned;
          for (i = 0; (size_t)i < countof(inttypes); ++i) {
            et = inttypes[i][sign];
            if (typehasint(et, value, sign))
              break;
          }
          assert((size_t)i < countof(inttypes));
        }
        d              = mkdecl(name, DECLCONST, et, QUALNONE, LINKNONE);
        d->u.enumconst = value;
        d->value       = mkintconst(value);
        d->next        = enumconsts;
        enumconsts     = d;
        if (et->u.arith.issigned && value >= 1ull << 63) {
          if (-value > min)
            min = -value;
        } else if (value > max) {
          max = value;
        }
        scopeputdecl(s, d);
        if (!consume(TCOMMA))
          break;
      }
      expect(TRBRACE, "to close enum specifier");
      tagattrs(s, &a, declattr);
      if (a.kind & ATTRPACKED && !t->base) {
        /* the smallest integer that holds every value */
        for (i = 1; i < 8; i *= 2) {
          if (min ? min <= 1ull << (i * 8 - 1) && max < 1ull << (i * 8 - 1) : max < 1ull << i * 8)
            break;
        }
        t->base = inttype(i, min != 0, &a.loc);
        for (d = enumconsts; d; d = d->next)
          d->type = t;
      }
      if (!t->base) {
        if (min <= 0x80000000 && max <= 0x7fffffff) {
          t->base = min ? &typeint : &typeuint;
        } else {
          sign = min > 0;
          for (i = 0; (size_t)i < countof(inttypes); ++i) {
            et = inttypes[i][sign];
            if (typehasint(et, max, false) && typehasint(et, -min, true))
              break;
          }
          if (i == countof(inttypes))
            error(
                &tok.loc,
                "no integer type can represent "
                "all enumerator values"
            );
          t->base = et;
          for (d = enumconsts; d; d = d->next)
            d->type = t;
        }
      }
      if (t->incomplete) {
        t->size             = t->base->size;
        t->align            = t->base->align;
        t->u.arith.issigned = t->base->u.arith.issigned;
        t->u.arith.width    = t->base->u.arith.width;
      }
    default:
      break;
  }
  t->incomplete = false;

  return t;
}

/* 6.7 declarations */
static struct qualtype
declspecs(struct scope *s, enum storageclass *sc, enum funcspec *fs, int *align, struct attr *a)
{
  struct type       *t, *other;
  struct decl       *d;
  struct expr       *e;
  enum typespec      ts = SPECNONE;
  enum typequal      tq = QUALNONE;
  enum tokenkind     op;
  int                ntypes    = 0;
  int                typealign = 0;
  unsigned long long i, bits;
  struct expr       *typeofexpr = NULL;
  struct attr        none       = {0};

  t = NULL;
  if (sc)
    *sc = SCNONE;
  if (fs)
    *fs = FUNCNONE;
  if (align)
    *align = 0;
  /* where the grammar takes no attributes, one is caught at the end */
  if (!a)
    a = &none;
  for (;;) {
    /* _Atomic(type-name) is a specifier; a bare _Atomic is a qualifier (typequal). peek
     * consumes the '(' only when it is there */
    if (tok.kind == T_ATOMIC && peek(TLPAREN)) {
      enum typequal aq = QUALNONE;
      struct expr  *vm = NULL;

      t = typename(s, &aq, &vm);
      if (!t || aq || vm)
        error(&tok.loc, "_Atomic takes an unqualified type that is not variably modified");
      tq |= QUALATOMIC;
      ++ntypes;
      expect(TRPAREN, "to close '_Atomic'");
      continue;
    }
    if (typequal(&tq) || storageclass(sc) || funcspec(fs))
      continue;
    if (attributes(s, a))
      continue;
    op = tok.kind;
    switch (op) {
      /* 6.7.2 type specifiers */
      case T__AUTO_TYPE:
        t = &typeauto;
        ++ntypes;
        next();
        break;
      case TVOID:
        t = &typevoid;
        ++ntypes;
        next();
        break;
      case TCHAR:
        ts |= SPECCHAR;
        ++ntypes;
        next();
        break;
      case TSHORT:
        if (ts & SPECSHORT)
          error(&tok.loc, "duplicate 'short'");
        ts |= SPECSHORT;
        next();
        break;
      case TINT:
        ts |= SPECINT;
        ++ntypes;
        next();
        break;
      case TLONG:
        if (ts & SPECLONG2)
          error(&tok.loc, "too many 'long'");
        if (ts & SPECLONG)
          ts |= SPECLONG2;
        ts |= SPECLONG;
        next();
        break;
      case TFLOAT:
        ts |= SPECFLOAT;
        ++ntypes;
        next();
        break;
      case TDOUBLE:
        ts |= SPECDOUBLE;
        ++ntypes;
        next();
        break;
      case TSIGNED:
        if (ts & SPECSIGNED)
          error(&tok.loc, "duplicate 'signed'");
        ts |= SPECSIGNED;
        next();
        break;
      case TUNSIGNED:
        if (ts & SPECUNSIGNED)
          error(&tok.loc, "duplicate 'unsigned'");
        ts |= SPECUNSIGNED;
        next();
        break;
      case T_BITINT:
        ts |= SPECBITINT;
        ++ntypes;
        next();
        expect(TLPAREN, "after _BitInt");
        bits = intconstexpr(s, false);
        expect(TRPAREN, "after _BitInt width");
        break;
      case TBOOL:
        t = &typebool;
        ++ntypes;
        next();
        break;
      case T_FLOAT128:
        if (!targ->float128)
          error(&tok.loc, "__float128 is not supported on this target");
        ts |= SPECFLOAT128;
        ++ntypes;
        next();
        break;
      case T_INT128:
        if (targ->ilp32)
          error(&tok.loc, "__int128 is not supported on this target");
        ts |= SPECINT128;
        ++ntypes;
        next();
        break;
      case T_COMPLEX:
        if (ts & SPECCOMPLEX)
          error(&tok.loc, "duplicate '_Complex'");
        ts |= SPECCOMPLEX;
        next();
        break;
      case TSTRUCT:
      case TUNION:
      case TENUM:
        t = tagspec(s, a);
        ++ntypes;
        break;
      case TTYPEOF:
      case TTYPEOF_UNQUAL:
        next();
        expect(TLPAREN, "after 'typeof'");
        t = typename(s, &tq, &typeofexpr);
        if (!t) {
          e = expr(s);
          if (e->decayed)
            e = e->base;
          t = e->type;
          if (op == TTYPEOF)
            tq |= e->qual;
          if (t->prop & PROPVM)
            typeofexpr = e;
        }
        ++ntypes;
        expect(TRPAREN, "to close 'typeof'");
        break;

      /* 6.7.5 alignment specifier */
      case TALIGNAS:
        if (!align)
          error(
              &tok.loc,
              "alignment specifier not "
              "allowed in this declaration"
          );
        next();
        expect(TLPAREN, "after 'alignas'");
        other = typename(s, NULL, NULL);
        i     = other ? (uint64_t)other->align : intconstexpr(s, false);
        if ((i & (i - 1)) || i > INT_MAX)
          error(&tok.loc, "invalid alignment: %llu", i);
        if (i > (unsigned long long)*align)
          *align = i;
        expect(TRPAREN, "to close 'alignas' specifier");
        break;

      default:
        if (op < TIDENT || t || ts)
          goto done;
        d = scopegetdecl(s, tokenstr(tok.kind), 1);
        if (!d || d->kind != DECLTYPE)
          goto done;
        t = d->type;
        tq |= d->qual;
        typealign = d->u.typealign;
        ++ntypes;
        next();
        break;
    }
    if (ntypes > 1 || (t && ts))
      error(&tok.loc, "multiple types in declaration specifiers");
  }
done:
  switch ((int)ts) {
    case SPECNONE:
      break;
    case SPECCHAR:
      t = &typechar;
      break;
    case SPECSIGNED | SPECCHAR:
      t = &typeschar;
      break;
    case SPECUNSIGNED | SPECCHAR:
      t = &typeuchar;
      break;
    case SPECSHORT:
    case SPECSHORT | SPECINT:
    case SPECSIGNED | SPECSHORT:
    case SPECSIGNED | SPECSHORT | SPECINT:
      t = &typeshort;
      break;
    case SPECUNSIGNED | SPECSHORT:
    case SPECUNSIGNED | SPECSHORT | SPECINT:
      t = &typeushort;
      break;
    case SPECINT:
    case SPECSIGNED:
    case SPECSIGNED | SPECINT:
      t = &typeint;
      break;
    case SPECUNSIGNED:
    case SPECUNSIGNED | SPECINT:
      t = &typeuint;
      break;
    case SPECLONG:
    case SPECLONG | SPECINT:
    case SPECSIGNED | SPECLONG:
    case SPECSIGNED | SPECLONG | SPECINT:
      t = &typelong;
      break;
    case SPECUNSIGNED | SPECLONG:
    case SPECUNSIGNED | SPECLONG | SPECINT:
      t = &typeulong;
      break;
    case SPECLONGLONG:
    case SPECLONGLONG | SPECINT:
    case SPECSIGNED | SPECLONGLONG:
    case SPECSIGNED | SPECLONGLONG | SPECINT:
      t = &typellong;
      break;
    case SPECUNSIGNED | SPECLONGLONG:
    case SPECUNSIGNED | SPECLONGLONG | SPECINT:
      t = &typeullong;
      break;
    case SPECBITINT:
    case SPECBITINT | SPECSIGNED:
      t = mkbitinttype(bits, true);
      break;
    case SPECBITINT | SPECUNSIGNED:
      t = mkbitinttype(bits, false);
      break;
    case SPECINT128:
    case SPECINT128 | SPECSIGNED:
      t = &typeint128;
      break;
    case SPECINT128 | SPECUNSIGNED:
      t = &typeuint128;
      break;
    case SPECFLOAT:
      t = &typefloat;
      break;
    case SPECDOUBLE:
      t = &typedouble;
      break;
    case SPECLONG | SPECDOUBLE:
      t = &typeldouble;
      break;
    case SPECFLOAT128:
      t = &typefloat128;
      break;
    case SPECFLOAT128 | SPECCOMPLEX:
      t = &typefloat128complex;
      break;
    case SPECFLOAT | SPECCOMPLEX:
      t = &typefloatcomplex;
      break;
    case SPECDOUBLE | SPECCOMPLEX:
      t = &typedoublecomplex;
      break;
    case SPECLONG | SPECDOUBLE | SPECCOMPLEX:
      t = &typeldoublecomplex;
      break;
    default:
      error(&tok.loc, "invalid combination of type specifiers");
  }
  if (tq & QUALRESTRICT) {
    /* C23 6.7.4.1p2 */
    other = t;
    while (other->kind == TYPEARRAY)
      other = other->base;
    if (!other || other->kind != TYPEPOINTER)
      error(&tok.loc, "'restrict' applied to non-pointer type");
    if (other->base->kind == TYPEFUNC)
      error(&tok.loc, "'restrict' applied to function pointer");
  }
  /* 6.7.3p3: _Atomic does not apply to an array or a function type */
  if ((tq & QUALATOMIC) && t && (t->kind == TYPEARRAY || t->kind == TYPEFUNC))
    error(&tok.loc, "_Atomic takes neither an array nor a function type");
  /* c23 infers the type of an auto declaration that names none */
  if (!t && sc && *sc & SCAUTO && ppstd >= 202311L)
    t = &typeauto;
  if (!t && (tq || (sc && *sc) || (fs && *fs)))
    error(&tok.loc, "declaration has no type specifier");
  attrallow(&none, 0, "here");

  return (struct qualtype){t, tq, typeofexpr, typealign};
}

/* 6.7.6 declarators */
static struct decl *parameter(struct scope *);
static void         krdecls(struct scope *, struct type *);

static bool
istypename(struct scope *s, const char *name)
{
  struct decl *d;

  d = scopegetdecl(s, name, 1);
  return d && d->kind == DECLTYPE;
}

/*
 * when parsing a declarator, qualifiers for derived types are temporarily
 * stored in the `qual` field of the type itself (elsewhere this field
 * is used for the qualifiers of the base type). this is corrected in
 * declarator()
 */
static void
declaratortypes(
    struct scope  *s,
    struct list   *result,
    char         **name,
    struct attr   *a,
    struct scope **funcscope,
    bool           allowabstract
)
{
  struct list  *ptr;
  struct type  *t;
  struct decl  *d, **paramend;
  struct expr  *e;
  enum typequal tq;
  bool          kr;

  while (consume(TMUL)) {
    tq = QUALNONE;
    while (typequal(&tq) || attributes(s, a))
      ;
    t = mkpointertype(NULL, tq);
    listinsert(result, &t->link);
  }
  if (name)
    *name = NULL;
  ptr = result->next;
  switch (tok.kind) {
    case TLPAREN:
      next();
      attributes(s, a);
      if (allowabstract) {
        switch (tok.kind) {
          case TMUL:
          case TLPAREN:
            break;
          default:
            if (tok.kind >= TIDENT && !istypename(s, tokenstr(tok.kind)))
              break;
            goto func;
        }
      }
      declaratortypes(s, result, name, a, funcscope, allowabstract);
      expect(TRPAREN, "after parenthesized declarator");
      break;
    default:
      if (tok.kind >= TIDENT) {
        if (!name)
          error(
              &tok.loc,
              "identifier not allowed in "
              "abstract declarator"
          );
        *name = tokenstr(tok.kind);
        next();
      } else if (!allowabstract) {
        error(&tok.loc, "expected '(' or identifier");
      }
  }
  for (;;) {
    switch (tok.kind) {
      case TLPAREN: /* function declarator */
        next();
      func:
        t                  = mktype(TYPEFUNC, 0);
        t->qual            = QUALNONE;
        t->u.func.isvararg = false;
        t->u.func.msabi    = false;
        t->u.func.regparm  = 0;
        t->u.func.noproto  = tok.kind == TRPAREN && ppstd < 202311L;
        t->u.func.params   = NULL;
        t->u.func.nparam   = 0;
        paramend           = &t->u.func.params;
        s                  = mkscope(s);
        d                  = NULL;
        kr                 = false;
        do {
          if (consume(TELLIPSIS)) {
            t->u.func.isvararg = true;
            break;
          }
          if (tok.kind == TRPAREN)
            break;
          if (tok.kind >= TIDENT && !istypename(s, tokenstr(tok.kind))
              && (kr || t->u.func.nparam == 0)) {
            /* 6.7.5.3p3 an identifier list: the types come from the declaration list of a
             * definition */
            kr               = true;
            d                = mkdecl(tokenstr(tok.kind), DECLOBJECT, NULL, QUALNONE, LINKNONE);
            d->u.obj.storage = SDAUTO;
            next();
          } else {
            if (kr)
              error(&tok.loc, "identifier list mixed with parameter declarations");
            d = parameter(s);
          }
          if (d->name)
            scopeputdecl(s, d);
          *paramend = d;
          paramend  = &d->next;
          ++t->u.func.nparam;
        } while (consume(TCOMMA));
        expect(TRPAREN, "to close function declarator");
        if (kr) {
          krdecls(s, t);
          if (tok.kind != TLBRACE)
            error(&tok.loc, "identifier list outside a function definition");
        }
        if (funcscope && ptr->prev == result) {
          /* we may need to re-open the scope later if
           * this is a function definition */
          *funcscope = s;
          s          = s->parent;
        } else {
          s = delscope(s);
        }
        if (t->u.func.nparam == 1 && !t->u.func.isvararg && d->type->kind == TYPEVOID && !d->name) {
          t->u.func.params = NULL;
          t->u.func.nparam = 0;
        }
        listinsert(ptr->prev, &t->link);
        break;
      case TLBRACK: /* array declarator */
        /* what stands here is either [[ of an attribute, which peek takes, or [ of an array */
        if (peek(TLBRACK)) {
          stdattrlist(s, a);
          break;
        }
        next();
        t = mkarraytype(NULL, QUALNONE, 0);
        while (consume(TSTATIC) || typequal(&t->u.array.ptrqual))
          ;
        if (tok.kind == TMUL && peek(TRBRACK)) {
          t->prop |= PROPVM;
          t->incomplete = false;
        } else if (!consume(TRBRACK)) {
          e = assignexpr(s);
          if (!(e->type->prop & PROPINT))
            error(
                &tok.loc,
                "array length expression must "
                "have integer type"
            );
          t->u.array.length = e;
          t->incomplete     = false;
          expect(TRBRACK, "after array length");
        }
        listinsert(ptr->prev, &t->link);
        break;
      case T__ATTRIBUTE__:
        attributes(s, a);
        break;
      default:
        return;
    }
  }
}

/* t with the functions in it of the convention asked for. what a typedef names
 * is shared, so it is copied */
static struct type *
conventiontype(const struct type *t, bool msabi, int regparm)
{
  struct type *n;

  if (t->kind != TYPEPOINTER && t->kind != TYPEARRAY && t->kind != TYPEFUNC)
    return (struct type *)t;
  n  = xmalloc(sizeof(*n));
  *n = *t;
  if (t->kind == TYPEFUNC) {
    n->u.func.msabi |= msabi;
    if (regparm)
      n->u.func.regparm = regparm;
  } else {
    n->base = conventiontype(t->base, msabi, regparm);
  }
  return n;
}

/* a redeclaration that says nothing of the registers keeps what was said */
static struct type *
keepconvention(struct type *t, const struct type *prior)
{
  if (t->kind != TYPEFUNC || prior->kind != TYPEFUNC || t->u.func.regparm)
    return t;
  return prior->u.func.regparm ? conventiontype(t, false, prior->u.func.regparm) : t;
}

static struct qualtype
declarator(
    struct scope   *s,
    struct qualtype base,
    char          **name,
    struct attr    *a,
    struct scope  **funcscope,
    bool            allowabstract
)
{
  struct type  *t;
  enum typequal tq;
  struct expr  *e;
  struct list   result = {&result, &result}, *l, *prev;

  if (funcscope)
    *funcscope = NULL;
  declaratortypes(s, &result, name, a, funcscope, allowabstract);
  if (result.prev != &result)
    base.align = 0;
  for (l = result.prev; l != &result; l = prev) {
    prev    = l->prev;
    t       = listelement(l, struct type, link);
    tq      = t->qual;
    t->base = base.type;
    t->qual = base.qual;
    t->prop |= base.type->prop & PROPVM;
    switch (t->kind) {
      case TYPEFUNC:
        if (base.type->kind == TYPEFUNC)
          error(
              &tok.loc,
              "function declarator specifies "
              "function return type"
          );
        if (base.type->kind == TYPEARRAY)
          error(
              &tok.loc,
              "function declarator specifies "
              "array return type"
          );
        break;
      case TYPEARRAY:
        if (base.type->incomplete)
          error(&tok.loc, "array element has incomplete type");
        if (base.type->kind == TYPEFUNC)
          error(&tok.loc, "array element has function type");
        if (t->u.array.ptrqual) {
          /* TODO: check if we are in a function prototype
           * if (?)
           * error(&tok.loc, "array type has
           * qualifiers outside of a function prototype");
           */
          if (prev != &result)
            error(
                &tok.loc,
                "nested array type has "
                "qualifiers"
            );
        }
        t->align = base.type->align;
        t->size  = 0;
        if (t->u.array.length) {
          e = eval(t->u.array.length);
          if (e->kind == EXPRCONST && !isvla(base.type)) {
            if (constnegative(e))
              error(
                  &tok.loc,
                  "array length must be "
                  "non-negative"
              );
            if (!constfits(e)
                || (base.type->size && e->u.constant.u > ULLONG_MAX / base.type->size))
              error(
                  &tok.loc,
                  "array length "
                  "is too large"
              );
            t->size = base.type->size * e->u.constant.u;
          } else {
            t->prop |= PROPVM;
            t->u.array.length = e;
            t->u.array.size   = NULL;
          }
        }
        break;
      default:
        break;
    }
    base.type = t;
    base.qual = tq;
  }

  if (a && a->kind & (ATTRMSABI | ATTRREGPARM)) {
    /* told apart so that a call or a definition can be refused, and a type
     * that is only declared can be taken */
    base.type = conventiontype(base.type, a->kind & ATTRMSABI, a->regparm);
    a->kind &= ~(ATTRMSABI | ATTRREGPARM);
    a->regparm = 0;
  }
  return base;
}

static struct decl *
parameter(struct scope *s)
{
  struct decl      *d;
  char             *name;
  struct qualtype   t;
  enum storageclass sc;
  struct attr       a = {0};

  t = declspecs(s, &sc, NULL, NULL, &a);
  if (!t.type)
    error(&tok.loc, "no type in parameter declaration");
  if (sc && sc != SCREGISTER)
    error(
        &tok.loc,
        "parameter declaration has invalid "
        "storage-class specifier"
    );
  t = declarator(s, t, &name, &a, NULL, true);
  attrallow(&a, ATTRMODE | ATTRVECTOR | ATTRALIGNED | ATTRNORETURN | ATTRUSED, "on a parameter");
  applytype(&t, &a);
  t.type           = typeadjust(t.type, &t.qual);
  d                = mkdecl(name, DECLOBJECT, t.type, t.qual, LINKNONE);
  d->u.obj.storage = SDAUTO;
  return d;
}

/* the declaration list of a definition whose parameters are an identifier list (6.9.1p6): each name
 * takes its type here, promoted as an argument is, since the call passes it so (6.9.1p7). a name
 * that is not declared, declared twice or not a parameter is an error */
static void
krdecls(struct scope *s, struct type *t)
{
  struct qualtype   qt, base;
  enum storageclass sc;
  struct attr       a;
  struct decl      *d;
  char             *name;
  bool              any = false;

  for (;;) {
    a    = (struct attr){0};
    base = declspecs(s, &sc, NULL, NULL, &a);
    if (!base.type)
      break;
    any = true;
    if (sc && sc != SCREGISTER)
      error(&tok.loc, "parameter declaration has invalid storage-class specifier");
    for (;;) {
      qt = declarator(s, base, &name, &a, NULL, false);
      if (!name)
        error(&tok.loc, "parameter declaration without a name");
      for (d = t->u.func.params; d; d = d->next)
        if (d->name && strcmp(d->name, name) == 0)
          break;
      if (!d)
        error(&tok.loc, "'%s' is declared but is not a parameter", name);
      if (d->type)
        error(&tok.loc, "parameter '%s' is declared twice", name);
      attrallow(
          &a, ATTRMODE | ATTRVECTOR | ATTRALIGNED | ATTRNORETURN | ATTRUSED, "on a parameter"
      );
      applytype(&qt, &a);
      qt.type        = typeadjust(qt.type, &qt.qual);
      d->type        = typepromote(qt.type, -1u);
      d->qual        = qt.qual;
      d->u.obj.align = objectalign(d->type, d->qual);
      if (!consume(TCOMMA))
        break;
    }
    expect(TSEMICOLON, "after a parameter declaration");
  }
  if (!any && tok.kind != TLBRACE)
    error(&tok.loc, "identifier list outside a function definition");
  for (d = t->u.func.params; d; d = d->next)
    if (!d->type)
      error(&tok.loc, "parameter '%s' is not declared", d->name);
}

static void
addmember(struct structbuilder *b, const struct field *f)
{
  struct qualtype    mt    = f->type;
  char              *name  = f->name;
  int                align = f->specalign, natural;
  unsigned long long width = f->width;
  int                limit = b->limit;
  /* a limit of one byte packs bit-fields too */
  bool           pack = b->pack || f->packed || limit == 1;
  struct type   *t    = b->type;
  struct member *m;
  size_t         end;

  /* a struct that ends in such an array may itself be followed, as the extensions do
   * has it, so only the one declared here counts */
  if (t->kind == TYPESTRUCT && b->flex)
    error(&f->loc, "struct has member '%s' after flexible array member", name);
  if (mt.type->incomplete) {
    if (mt.type->kind != TYPEARRAY)
      error(&f->loc, "struct member '%s' has incomplete type", name);
    b->flex = true;
  }
  if (mt.type->kind == TYPEFUNC)
    error(&f->loc, "struct member '%s' has function type", name);
  if (mt.type->prop & PROPVM)
    error(&f->loc, "struct member '%s' has variably modified type", name);
  assert(mt.type->align > 0);
  if (name || width == -1ull) {
    m        = xmalloc(sizeof(*m));
    m->type  = mt.type;
    m->qual  = mt.qual;
    m->name  = name;
    m->next  = NULL;
    *b->last = m;
    b->last  = &m->next;
  } else {
    m = NULL;
  }
  if (width == -1ull) {
    m->bits.before = 0;
    m->bits.after  = 0;
    natural        = mt.align ? mt.align : objectalign(mt.type, mt.qual);
    if (align && align < natural)
      error(
          &f->loc,
          "specified alignment of struct member "
          "'%s' is less strict than is required by "
          "type",
          name
      );
    if (!align)
      align = pack ? 1 : natural;
    if (align < f->aligned)
      align = f->aligned;
    if (limit && align > limit)
      align = limit;
    if (t->kind == TYPESTRUCT) {
      m->offset = ALIGNUP(t->size, align);
      t->size   = m->offset + mt.type->size;
    } else {
      m->offset = 0;
      if (t->size < mt.type->size)
        t->size = mt.type->size;
    }
    b->bits = 0;
  } else { /* bit-field */
    if (!(mt.type->prop & PROPINT))
      error(&f->loc, "bit-field '%s' has invalid type", name);
    /* 6.7.2.1p5: a bit-field is not an atomic object, and its bits cannot be read atomically */
    if (mt.qual & QUALATOMIC)
      error(&f->loc, "bit-field '%s' is _Atomic", name);
    if (align || f->aligned)
      error(&f->loc, "alignment specified for bit-field '%s'", name);
    if (!width && name)
      error(
          &f->loc,
          "bit-field '%s' with zero width must not have "
          "declarator",
          name
      );
    if (width > (unsigned long long)mt.type->u.arith.width)
      error(&f->loc, "bit-field '%s' exceeds width of underlying type", name);
    align = pack ? 1 : objectalign(mt.type, mt.qual);
    if (limit && align > limit)
      align = limit;
    if (pack && t->kind == TYPESTRUCT) {
      /* a packed field takes the next bit: it is read through the unit of
       * its type that holds it, which the struct must not end inside */
      end = t->size * 8 - b->bits;
      if (!width)
        end = ALIGNUP(end, mt.type->size * 8);
      if (m) {
        m->offset = ALIGNDOWN(end / 8, mt.type->size);
        if (end + width > (m->offset + mt.type->size) * 8)
          m->offset = end / 8;
        m->bits.before = end - m->offset * 8;
        if (m->bits.before + width > mt.type->size * 8)
          error(&f->loc, "packed bit-field '%s' straddles its type", name);
        m->bits.after = mt.type->size * 8 - width - m->bits.before;
      }
      end += width;
      t->size = (end + 7) / 8;
      b->bits = t->size * 8 - end;
    } else if (t->kind == TYPESTRUCT) {
      /* calculate end of the storage-unit for this bit-field
       */
      end = ALIGNUP(t->size, mt.type->size);
      if (!width || width > (end - t->size) * 8 + b->bits) {
        /* no room, allocate a new storage-unit */
        t->size = end;
        b->bits = 0;
      }
      if (m) {
        m->offset      = ALIGNDOWN(t->size - !!b->bits, mt.type->size);
        m->bits.before = (t->size - m->offset) * 8 - b->bits;
        m->bits.after  = mt.type->size * 8 - width - m->bits.before;
      }
      t->size += (width - b->bits + 7) / 8;
      b->bits = (b->bits - width) % 8;
    } else if (m) {
      m->offset      = 0;
      m->bits.before = 0;
      m->bits.after  = mt.type->size * 8 - width;
      if (t->size < mt.type->size)
        t->size = mt.type->size;
    }
  }
  if (m && t->align < align)
    t->align = align;
}

static bool
staticassert(struct scope *s)
{
  struct stringlit   msg;
  unsigned long long c;

  if (!consume(TSTATIC_ASSERT))
    return false;
  expect(TLPAREN, "after static_assert");
  c = truthconstexpr(s);
  if (consume(TCOMMA)) {
    tokencheck(&tok, TSTRINGLIT, "after static assertion expression");
    stringconcat(&msg, true);
    if (!c)
      error(&tok.loc, "static assertion failed: %.*s", (int)(msg.size - 1), (char *)msg.data);
  } else if (!c) {
    error(&tok.loc, "static assertion failed");
  }
  expect(TRPAREN, "after static assertion");
  expect(TSEMICOLON, "after static assertion");
  return true;
}

static void
structdecl(struct scope *s, struct structbuilder *b)
{
  struct qualtype    base, mt;
  char              *name;
  unsigned long long width;
  int                align;
  struct attr        specattr = {0}, a;
  struct field       f;

  /* the extensions have empty members, as a macro that ends its own leaves */
  if (consume(TSEMICOLON) || staticassert(s))
    return;
  base = declspecs(s, NULL, NULL, &align, &specattr);
  if (!base.type)
    error(&tok.loc, "no type in struct member declaration");
  if (tok.kind == TSEMICOLON) {
    if ((base.type->kind != TYPESTRUCT && base.type->kind != TYPEUNION)
        || (base.type->u.structunion.tag && !msextensions))
      error(
          &tok.loc,
          "struct declaration must declare at "
          "least one member"
      );
    attrallow(&specattr, ATTRPACKED | ATTRALIGNED, "on a member");
    f                                               = (struct field){.type      = base,
                                                                     .specalign = align,
                                                                     .width     = -1,
                                                                     .aligned   = specattr.align,
                                                                     .packed    = specattr.kind & ATTRPACKED,
                                                                     .loc       = tok.loc};
    *(struct field *)arrayadd(&b->fields, sizeof f) = f;
    next();
    return;
  }
  for (;;) {
    a = specattr;
    if (tok.kind == TCOLON) {
      width = 0, mt = base, name = NULL;
    } else {
      mt = declarator(s, base, &name, &a, NULL, false);
    }
    f     = (struct field){.specalign = align, .name = name, .loc = tok.loc};
    width = -1;
    if (consume(TCOLON)) {
      width = intconstexpr(s, false);
      attributes(s, &a);
    }
    attrallow(
        &a,
        ATTRPACKED | ATTRALIGNED | ATTRMODE | ATTRVECTOR | ATTRNORETURN | ATTRUSED,
        "on a member"
    );
    applytype(&mt, &a);
    f.type                                          = mt;
    f.width                                         = width;
    f.aligned                                       = a.align;
    f.packed                                        = a.kind & ATTRPACKED;
    *(struct field *)arrayadd(&b->fields, sizeof f) = f;
    if (tok.kind == TSEMICOLON)
      break;
    expect(TCOMMA, "or ';' after declarator");
  }
  next();
}

/* 6.7.7 type names */
struct type *typename(struct scope *s, enum typequal *tq, struct expr **toeval)
{
  struct qualtype t;
  struct attr     a = {0};

  t = declspecs(s, NULL, NULL, NULL, &a);
  if (t.type) {
    t = declarator(s, t, NULL, &a, NULL, true);
    attrallow(&a, ATTRALIGNED | ATTRMODE | ATTRVECTOR | ATTRNORETURN | ATTRUSED, "on a type name");
    applytype(&t, &a);
    if (tq)
      *tq |= t.qual;
    if (toeval)
      *toeval = t.expr;
  }
  return t.type;
}

static enum linkage
getlinkage(enum declkind kind, enum storageclass sc, struct decl *prior, bool filescope)
{
  if (sc & SCSTATIC)
    return filescope ? LINKINTERN : LINKNONE;
  if (sc & SCEXTERN || kind == DECLFUNC)
    return prior ? prior->linkage : LINKEXTERN;
  return filescope ? LINKEXTERN : LINKNONE;
}

static struct decl *
declcommon(
    struct scope     *s,
    enum declkind     kind,
    char             *name,
    char             *asmname,
    struct type      *t,
    enum typequal     tq,
    enum storageclass sc,
    struct decl      *prior
)
{
  struct decl *d;
  enum linkage linkage;
  const char  *kindstr = kind == DECLFUNC ? "function" : "object";

  if (prior) {
    if (prior->linkage == LINKNONE)
      error(&tok.loc, "%s '%s' with no linkage redeclared", kindstr, name);
    linkage = getlinkage(kind, sc, prior, s == &filescope);
    if (prior->linkage != linkage)
      error(&tok.loc, "%s '%s' redeclared with different linkage", kindstr, name);
    t = keepconvention(t, prior->type);
    if (!typecompatible(t, prior->type) || tq != prior->qual)
      error(&tok.loc, "%s '%s' redeclared with incompatible type", kindstr, name);
    /* a later declaration may name it for the assembler, as the C libraries do */
    if (asmname && prior->asmname && strcmp(prior->asmname, asmname) != 0)
      error(
          &tok.loc,
          "%s '%s' redeclared with different assembler "
          "name",
          kindstr,
          name
      );
    if (asmname)
      prior->asmname = asmname;
    prior->type = typecomposite(t, prior->type);
    return prior;
  }
  if (s->parent)
    prior = scopegetdecl(s->parent, name, true);
  linkage = getlinkage(kind, sc, prior, s == &filescope);
  if (linkage != LINKNONE && s->parent) {
    /* XXX: should maintain map of identifiers with linkage to their
     * declaration, and use that */
    if (s->parent != &filescope)
      prior = scopegetdecl(&filescope, name, false);
    if (prior && prior->linkage != LINKNONE) {
      if (prior->kind != kind)
        error(&tok.loc, "'%s' redeclared with different kind", name);
      if (prior->linkage != linkage)
        error(
            &tok.loc,
            "%s '%s' redeclared with different "
            "linkage",
            kindstr,
            name
        );
      t = keepconvention(t, prior->type);
      if (!typecompatible(t, prior->type) || tq != prior->qual)
        error(
            &tok.loc,
            "%s '%s' redeclared with incompatible "
            "type",
            kindstr,
            name
        );
      if (!asmname)
        asmname = prior->asmname;
      else if (prior->asmname && strcmp(prior->asmname, asmname) != 0)
        error(
            &tok.loc,
            "%s '%s' redeclared with different "
            "assembler name",
            kindstr,
            name
        );
      t = typecomposite(t, prior->type);
    }
  }
  d          = mkdecl(name, kind, t, tq, linkage);
  d->asmname = asmname;
  scopeputdecl(s, d);
  return d;
}

static void symbolattrs(struct decl *, const struct attr *);

static void
addcleanup(struct scope *s, struct decl *object, const char *name)
{
  struct cleanup *c;
  struct decl    *function;

  function = scopegetdecl(s, name, true);
  if (!function || function->kind != DECLFUNC)
    error(&tok.loc, "cleanup of '%s' wants a function, not '%s'", object->name, name);
  c           = xmalloc(sizeof(*c));
  c->object   = object;
  c->function = function;
  c->next     = s->cleanups;
  s->cleanups = c;
}

static void
defineobj(struct decl *d, struct init *init, bool hasinit, struct func *f)
{
  if (d->type->incomplete)
    error(&tok.loc, "object '%s' has incomplete type", d->name);
  if (d->u.obj.align < objectalign(d->type, d->qual))
    d->u.obj.align = objectalign(d->type, d->qual);
  if (d->u.obj.storage == SDAUTO)
    funcinit(f, d, init, hasinit);
  else
    emitdata(d, init, f);
  d->defined = true;
}

/* the initializer of a constexpr object is constant, and a scalar one is its value wherever it is
 * named */
static void
constexprinit(struct decl *d, struct init *init)
{
  struct init *i;

  for (i = init; i; i = i->next) {
    i->expr = eval(i->expr);
    if (i->expr->kind != EXPRCONST && i->expr->kind != EXPRSTRING)
      error(&tok.loc, "the initializer of the constexpr object '%s' is not constant", d->name);
  }
  d->u.obj.isconstexpr = true;
  if (d->type->prop & PROPSCALAR && init && !init->next)
    d->u.obj.fixed = init->expr;
}

static uint64_t
unnamedparams(const struct type *t)
{
  const struct decl *p;
  uint64_t           set = 0;
  int                i;

  for (p = t->u.func.params, i = 0; p && i < 64; p = p->next, i++)
    if (!p->name || !p->u.obj.uses)
      set |= UINT64_C(1) << i;
  return set;
}

bool
decl(struct scope *s, struct func *f)
{
  struct qualtype   base, qt;
  struct type      *t;
  enum typequal     tq;
  enum storageclass sc;
  enum funcspec     fs;
  struct attr       specattr = {0}, a;
  struct init      *init;
  bool              hasinit;
  char             *name, *asmname;
  struct expr      *autoinit;
  int               allowfunc = !f;
  struct decl      *d, *prior;
  enum declkind     kind;
  struct scope     *funcscope;
  int               align;
  bool              final;

  if (staticassert(s))
    return true;
  /* an attribute declaration, or the fallthrough statement */
  if (attributes(s, &specattr) && consume(TSEMICOLON)) {
    attrallow(&specattr, 0, "as a statement");
    return true;
  }
  base = declspecs(s, &sc, &fs, &align, &specattr);
  if (!base.type) {
    attrallow(&specattr, 0, "on a statement");
    return false;
  }
  if (sc & SCAUTO) {
    /* where auto infers the type it is no storage class, and it goes with static there alone */
    if (base.type == &typeauto)
      sc &= ~SCAUTO;
    else if (sc & (SCSTATIC | SCTHREADLOCAL))
      error(&tok.loc, "invalid combination of storage class specifiers");
  }
  if (f) {
    if (sc == SCTHREADLOCAL)
      error(
          &tok.loc,
          "block scope declaration containing "
          "'thread_local' must contain 'static' "
          "or 'extern'"
      );
  } else {
    /* 6.9p2 */
    if (sc & SCAUTO)
      error(&tok.loc, "external declaration must not contain 'auto'");
  }
  if (consume(TSEMICOLON)) {
    /* XXX 6.7p2 error unless in function parameter/struct/union, or
     * tag/enum members are declared */
    return true;
  }
  for (;;) {
    a = specattr;
    /* one of a list may have attributes of its own, before its name */
    attributes(s, &a);
    qt = declarator(s, base, &name, &a, &funcscope, false);
    if (consume(T__ASM__)) {
      struct stringlit lit;

      expect(TLPAREN, "after __asm__");
      tokencheck(&tok, TSTRINGLIT, "after __asm__");
      stringconcat(&lit, true);
      asmname = lit.data;
      expect(TRPAREN, "after assembler name");
      allowfunc = 0;
    } else {
      asmname = NULL;
    }
    if (!f && sc & SCREGISTER) {
      /* the one register that is the same in every function */
      if (!asmname || !stackpointer(asmname))
        error(&tok.loc, "a 'register' outside a function is the stack pointer");
    }
    attributes(s, &a);
    autoinit = NULL;
    if (sc & SCCONSTEXPR) {
      if (qt.type->kind == TYPEFUNC)
        error(&tok.loc, "a function cannot be constexpr");
      if (tok.kind != TASSIGN)
        error(&tok.loc, "a constexpr object is declared with an initializer");
      qt.qual |= QUALCONST;
    }
    if (base.type == &typeauto) {
      if (qt.type != &typeauto || sc & (SCTYPEDEF | SCEXTERN))
        error(&tok.loc, "an inferred type declares a plain object with an initializer");
      expect(TASSIGN, "after a name whose type is inferred");
      autoinit = assignexpr(s);
      if (autoinit->kind == EXPRBITFIELD)
        autoinit = exprpromote(autoinit);
      qt.type = autoinit->type;
    }
    kind = sc & SCTYPEDEF ? DECLTYPE : qt.type->kind == TYPEFUNC ? DECLFUNC : DECLOBJECT;
    if (kind != DECLFUNC)
      applytype(&qt, &a);
    t     = qt.type;
    tq    = qt.qual;
    prior = scopegetdecl(s, name, false);
    if (prior && prior->kind != kind)
      error(&tok.loc, "'%s' redeclared with different kind", name);
    switch (kind) {
      case DECLTYPE:
        if (align)
          error(
              &tok.loc,
              "typedef '%s' declared with alignment "
              "specifier",
              name
          );
        if (asmname)
          error(
              &tok.loc,
              "typedef '%s' declared with assembler "
              "label",
              name
          );
        attrallow(
            &a,
            ATTRALIGNED | ATTRPACKED | ATTRMODE | ATTRVECTOR | ATTRNORETURN | ATTRTRANSPARENT,
            "on a typedef"
        );
        transparent(t, a.kind);
        if (!prior) {
          d              = mkdecl(name, DECLTYPE, t, tq, LINKNONE);
          d->u.typealign = a.kind & ATTRPACKED ? 1 : qt.align;
          if (a.align)
            d->u.typealign = a.align;
          scopeputdecl(s, d);
        } else if (!typesame(prior->type, t) || prior->qual != tq)
          error(
              &tok.loc,
              "typedef '%s' redefined with different "
              "type",
              name
          );
        break;
      case DECLOBJECT:
        if (align && align < t->align)
          error(
              &tok.loc,
              "object '%s' requires alignment %d, "
              "which is stricter than specified "
              "alignment %d",
              name,
              t->align,
              align
          );
        d = declcommon(s, kind, name, asmname, t, tq, sc, prior);
        if (qt.align)
          d->u.obj.align = qt.align;
        if (d->u.obj.align < align)
          d->u.obj.align = align;
        if (d->u.obj.align < a.align)
          d->u.obj.align = a.align;
        if (d->linkage == LINKNONE && !(sc & SCSTATIC)) {
          d->u.obj.storage = SDAUTO;
        } else {
          d->u.obj.storage = sc & SCTHREADLOCAL ? SDTHREAD : SDSTATIC;
          if (t->prop & PROPVM)
            error(
                &tok.loc,
                "object '%s' with %s storage "
                "duration cannot have variably "
                "modified type",
                name,
                d->u.obj.storage == SDSTATIC ? "static" : "thread"
            );
          d->value = mkglobal(d);
        }
        d->reg = sc & SCREGISTER && asmname;
        if (d->reg && !f) {
          /* there is nothing of it to define */
          d->defined = true;
          break;
        }
        if (d->linkage == LINKNONE && !(sc & SCSTATIC)) {
          attrallow(
              &a,
              ATTRALIGNED | ATTRPACKED | ATTRMODE | ATTRVECTOR | ATTRNORETURN | ATTRCLEANUP
                  | ATTRUSED | ATTRRETAIN,
              "on a local object"
          );
        } else {
          attrallow(
              &a,
              ATTRALIGNED | ATTRPACKED | ATTRMODE | ATTRVECTOR | ATTRNORETURN | ATTRSECTION
                  | ATTRWEAK | ATTRHIDDEN | ATTRVISDEFAULT | ATTRPROTECTED | ATTRALIAS | ATTRUSED
                  | ATTRRETAIN,
              "on a static object"
          );
          symbolattrs(d, &a);
        }

        if (base.expr)
          funcexpr(f, base.expr);
        init    = NULL;
        hasinit = false;
        if (a.kind & ATTRALIAS) {
          /* it names another object, so it is never one itself */
          d->defined = true;
          break;
        }
        if (autoinit || consume(TASSIGN)) {
          if (f && d->linkage != LINKNONE)
            error(
                &tok.loc,
                "object '%s' with block scope "
                "and %s linkage cannot have "
                "initializer",
                name,
                d->linkage == LINKEXTERN ? "external" : "internal"
            );
          if (d->defined)
            error(&tok.loc, "object '%s' redefined", name);
          if (autoinit) {
            if (d->u.obj.storage != SDAUTO)
              autoinit = eval(autoinit);
            init = mkinit(0, d->type->size, (struct bitfield){0}, exprassign(autoinit, d->type));
          } else {
            /* the initializer may name the address of what it initializes, in
             * code that is emitted as it is read */
            if (f && d->u.obj.storage == SDAUTO && !d->type->incomplete
                && !(d->type->prop & PROPVM))
              funcalloc(f, d);
            d->type = ownarray(d->type);
            init    = parseinit(s, d->type);
          }
          hasinit = true;
          definedhere(d);
          if (sc & SCCONSTEXPR)
            constexprinit(d, init);
        } else if (sc & SCEXTERN) {
          break;
        } else if (d->linkage != LINKNONE && d->u.obj.storage == SDSTATIC) {
          definedhere(d);
          if (!d->defined && !d->tentative) {
            d->tentative       = true;
            *tentativedefnsend = d;
            tentativedefnsend  = &d->next;
          }
          break;
        }
        defineobj(d, init, hasinit, f);
        if (a.kind & ATTRCLEANUP)
          addcleanup(s, d, a.cleanup);
        break;
      case DECLFUNC:
        if (align)
          error(
              &tok.loc,
              "function '%s' declared with alignment "
              "specifier",
              name
          );
        if (f && sc && sc != SCEXTERN) /* 6.7.1p7 */
          error(
              &tok.loc,
              "function '%s' with block scope may only "
              "have storage class 'extern'",
              name
          );
        attrallow(
            &a,
            ATTRALIGNED | ATTRNORETURN | ATTRSECTION | ATTRCONSTRUCTOR | ATTRDESTRUCTOR | ATTRWEAK
                | ATTRHIDDEN | ATTRVISDEFAULT | ATTRPROTECTED | ATTRALIAS | ATTRUSED | ATTRRETAIN
                | ATTRGNUINLINE | ATTRALWAYSINLINE | ATTRNOINLINE | ATTRNOGUARD,
            "on a function"
        );
        d        = declcommon(s, kind, name, asmname, t, tq, sc, prior);
        d->value = mkglobal(d);
        symbolattrs(d, &a);
        if (a.kind & (ATTRCONSTRUCTOR | ATTRDESTRUCTOR)) {
          d->priority = a.priority;
        }
        /* gnu_inline turns the meaning of extern around */
        d->u.func.inlinedefn = d->linkage == LINKEXTERN && fs & FUNCINLINE
                               && !(sc & SCEXTERN) == !(d->attrs & ATTRGNUINLINE)
                               && (!prior || prior->u.func.inlinedefn);
        d->u.func.isnoreturn |= fs & FUNCNORETURN || a.kind & ATTRNORETURN;
        d->u.func.isinline |= !!(fs & FUNCINLINE);
        if (tok.kind == TLBRACE) {
          if (!allowfunc)
            error(
                &tok.loc,
                "function definition "
                "not allowed"
            );
          if (d->defined)
            error(&tok.loc, "function '%s' redefined", name);
          if (t->u.func.msabi && t->u.func.isvararg)
            error(&tok.loc, "a variadic function of the ms_abi convention is not compiled yet");
          definedhere(d);
          /* re-open scope from function declarator */
          assert(funcscope);
          s = funcscope;
          /* what was declared before may have said more than the definition does */
          t = keepconvention(t, d->type);
          f = mkfunc(d, name, t, s);
          /* nothing else can be linked in its place */
          final = !(d->attrs & ATTRWEAK)
                  && (d->linkage == LINKINTERN || direct || pieflag
                      || d->attrs & (ATTRHIDDEN | ATTRPROTECTED));
          if (peek(TRBRACE))
            d->u.func.isempty = t->base == &typevoid && final;
          else
            stmt(f, s);
          d->u.func.ignored = final && !d->u.func.inlinedefn ? unnamedparams(t) : 0;
          if (d->u.func.isnoreturn)
            funchlt(f);
          funcgotos(f);
          /* XXX: need to keep track of function in case a
           * later declaration specifies extern */
          s = delscope(s);
          defunc(f);
          d->defined = true;
          return true;
        } else if (funcscope) {
          delscope(funcscope);
        }
        break;
      default:
        break;
    }
    if (consume(TSEMICOLON))
      return true;
    expect(TCOMMA, "or ';' after declarator");
    allowfunc = 0;
  }
}

/* weak and hidden hold from whichever declaration says so */
static void
symbolattrs(struct decl *d, const struct attr *a)
{
  if (a->kind & (ATTRWEAK | ATTRHIDDEN | ATTRALIAS) && !(d->attrs & ATTRSYMBOL))
    addsymbol(d);
  d->attrs |= a->kind;
  /* a declaration that says default keeps it, whatever the pragma or the flag says */
  if ((pragmahidden || defaulthidden) && d->linkage == LINKEXTERN
      && !(d->attrs & (ATTRVISDEFAULT | ATTRPROTECTED)))
    d->attrs |= ATTRHIDDEN;
  if (a->section)
    d->section = a->section;
  if (a->alias)
    d->alias = a->alias;
  /* a weak symbol may be nowhere, which only the got can say, and a hidden
   * or protected one is in this program, so is reached directly */
  if (direct && d->linkage == LINKEXTERN && a->kind & ATTRWEAK)
    valueextern(d->value, true);
  else if (d->linkage == LINKEXTERN && d->attrs & (ATTRHIDDEN | ATTRPROTECTED)
           && !(d->attrs & ATTRWEAK))
    valueextern(d->value, false);
}

struct decl *
stringdecl(struct expr *expr)
{
  /* one for each size of element: the same bytes of wider elements are aligned
   * to their width, which a narrower literal is not */
  static struct map maps[3];
  struct map       *strings;
  struct mapkey     key;
  struct decl      *d;
  struct expr      *copy;
  size_t            i;

  assert(expr->kind == EXPRSTRING);
  strings = &maps[expr->type->base->size / 2];
  if (!strings->len)
    mapinit(strings, 64);
  mapkey(&key, expr->u.string.data, expr->u.string.size * expr->type->base->size);
  if (mapput(strings, &key, &i)) {
    /* a literal is never written to, so it is kept with what is const */
    d        = mkdecl("string", DECLOBJECT, expr->type, QUALCONST, LINKNONE);
    d->value = mkglobal(d);
    /* the data may be written after the expression it came from is freed */
    copy  = xmalloc(sizeof(*copy));
    *copy = *expr;
    emitdata(d, mkinit(0, expr->type->size, (struct bitfield){0}, copy), NULL);
    strings->vals[i].p = d;
  } else {
    d = strings->vals[i].p;
  }
  return d;
}

void
emittentativedefns(void)
{
  struct decl *d;

  for (d = tentativedefns; d; d = d->next) {
    if (!d->defined)
      defineobj(d, NULL, false, NULL);
  }
}
