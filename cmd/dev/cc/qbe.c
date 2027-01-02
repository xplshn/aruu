#include "util.h"
#include "cc.h"
#include "gen.h"
#include <assert.h>
#include <ctype.h>
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct value {
  enum {
    VALUE_NONE,
    VALUE_GLOBAL,
    VALUE_INTCONST,
    VALUE_FLTCONST,
    VALUE_DBLCONST,
    VALUE_TEMP,
    VALUE_TYPE,
    VALUE_LABEL,

    VALUE_EXTERN = 1 << 4,
    VALUE_THREAD = 1 << 5,
    VALUE_QUOTE  = 1 << 6,
  } kind;
  unsigned id;
  /* something that was written names this global */
  bool named;
  union {
    const char        *name;
    unsigned long long i;
    double             f;
  } u;
};

struct lvalue {
  struct value   *addr;
  struct bitfield bits;
  /* every access happens as written */
  bool vol;
  /* every access is atomic, seq_cst */
  bool atomic;
};

struct qbetype {
  char          base, data;
  enum instkind load, store;
};

struct inst {
  enum instkind kind;
  bool          vol;
  /* of an IASM */
  const struct asmstmt *code;
  int class;
  struct value res, *arg[2];
};

struct jump {
  enum {
    JUMP_NONE,
    JUMP_JMP,
    JUMP_JNZ,
    JUMP_RET,
    JUMP_HLT,
  } kind;
  struct value *arg;
  struct block *blk[2];
};

struct block {
  struct value label;
  struct array insts;
  struct {
    int class;
    struct block *blk[2];
    struct value *val[2];
    struct value  res;
  } phi;
  struct jump jump;

  struct block *next;
};

/* the node is keyed by the first value of the case, last is its last */
struct switchcase {
  struct treenode    node;
  unsigned long long last;
  struct block      *body;
};

struct funcjump {
  struct block     *tramp;
  struct cleanup   *from;
  struct gotolabel *to;
  /* of a computed goto, which has no to */
  struct value    *value;
  struct location  loc;
  struct funcjump *next;
};

struct func {
  struct decl  *decl;
  char         *name;
  struct value *paramtemps;
  struct type  *type;
  struct block *start, *end;
  struct map    gotos;
  /* every goto, to run cleanups and to refuse a jump past one */
  struct funcjump *jumps;
  /* the labels whose address is used, where a computed goto may go */
  struct gotolabel *taken;
  unsigned          lastid;
  /* the stack of the temporaries (struct temp), and how many statements are open */
  struct array temps;
  unsigned     depth;
  /* what it keeps whatever names it, a struct deferreddata, written where the function is */
  struct array kept;
};

/* a static object held until it is known to be wanted */
struct deferreddata {
  struct decl *d;
  struct init *init;
};

/* the stack of a temporary. held is the depth of the statement that took it, and 0 when it is free
 */
struct temp {
  struct value      *slot;
  unsigned long long size;
  enum instkind      op;
  unsigned           held;
};

/* the symbols the unit names, what it defines in the order of its source, and
 * the symbols whose declarations asked something of the assembler */
static struct map   referenced;
static struct array defs, symbols;

/* a function or assembly at the top level. it is written when the unit ends:
 * a function comes after those it calls then, which is when qbe can copy them
 * into it, and one that nothing reaches is not written at all */
struct def {
  struct func *f; /* or 0 */
  const char  *text;
  bool         live;
};

static void
insertcase(struct switchcases *cases, unsigned long long lo, unsigned long long hi, struct block *b)
{
  struct switchcase *c;

  c = treeinsert(&cases->root, lo, sizeof(*c));
  if (!c->node.new)
    error(&tok.loc, "multiple 'case' labels with same value");
  c->last = hi;
  c->body = b;
}

void
switchcase(struct switchcases *cases, unsigned long long lo, unsigned long long hi, struct block *b)
{
  if (lo <= hi) {
    insertcase(cases, lo, hi, b);
  } else if (cases->type->u.arith.issigned && (long long)lo <= (long long)hi) {
    /* values are searched as unsigned, where a range across zero is two */
    insertcase(cases, lo, -1, b);
    insertcase(cases, 0, hi, b);
  } else {
    warnat(&tok.loc, "empty case range");
  }
}

/* values */

struct block *
mkblock(char *name)
{
  static unsigned id;
  struct block   *b;

  b               = xmalloc(sizeof(*b));
  b->label.kind   = VALUE_LABEL;
  b->label.u.name = name;
  b->label.id     = ++id;
  b->insts        = (struct array){0};
  b->jump.kind    = JUMP_NONE;
  b->phi.res.kind = VALUE_NONE;
  b->next         = NULL;

  return b;
}

struct value *
mkglobal(struct decl *d)
{
  static unsigned id;
  struct value   *v;

  v        = xmalloc(sizeof(*v));
  v->kind  = VALUE_GLOBAL;
  v->named = false;
  if (d->linkage == LINKEXTERN && !direct)
    v->kind |= VALUE_EXTERN;
  if (d->kind == DECLOBJECT && d->u.obj.storage == SDTHREAD)
    v->kind |= VALUE_THREAD;
  if (d->asmname) {
    v->kind |= VALUE_QUOTE;
    v->u.name = d->asmname;
    v->id     = 0;
  } else {
    v->u.name = d->name;
    v->id     = d->linkage == LINKNONE ? ++id : 0;
  }

  return v;
}

/* extern reference to a plain-named runtime symbol with no struct decl
 * behind it, since nothing in the translation unit ever declares one:
 * the linker resolves it against the runtime of the compiler
 * (shared/libccrt), which every link gets */
static struct value *
mkextfn(const char *name)
{
  struct value *v = xmalloc(sizeof(*v));
  v->kind         = VALUE_GLOBAL | (direct ? 0 : VALUE_EXTERN);
  v->id           = 0;
  v->u.name       = name;
  return v;
}

void
valueextern(struct value *v, bool got)
{
  v->kind = got ? v->kind | VALUE_EXTERN : v->kind & ~VALUE_EXTERN;
}

struct value *
mkintconst(unsigned long long n)
{
  struct value *v;

  v       = xmalloc(sizeof(*v));
  v->kind = VALUE_INTCONST;
  v->u.i  = n;

  return v;
}

static struct value *
mkfltconst(int kind, double n)
{
  struct value *v;

  v       = xmalloc(sizeof(*v));
  v->kind = kind;
  v->u.f  = n;

  return v;
}

static struct qbetype
qbetype(struct type *t)
{
  static const struct qbetype ub = {'w', 'b', ILOADUB, ISTOREB}, sb = {'w', 'b', ILOADSB, ISTOREB},
                              uh = {'w', 'h', ILOADUH, ISTOREH}, sh = {'w', 'h', ILOADSH, ISTOREH},
                              w = {'w', 'w', ILOADW, ISTOREW}, l = {'l', 'l', ILOADL, ISTOREL},
                              s = {'s', 's', ILOADS, ISTORES}, d = {'d', 'd', ILOADD, ISTORED},
                              v = {0};

  if (t == &typevoid)
    return v;
  if (t->kind == TYPELDOUBLE) {
    return targ->ilp32 ? w : l;
  }
  /* __int128 is arithmetic (PROPSCALAR) but, like a struct, has no
   * qbe class of its own: every __int128 value is an address (see
   * funcload/funcstore), so it takes the same l class an aggregate
   * gets below */
  if (!(t->prop & PROPSCALAR) || t->kind == TYPEINT128 || t->kind == TYPEFLOAT128)
    return targ->ilp32 ? w : l;
  switch (t->size) {
    case 1:
      return t->u.arith.issigned ? sb : ub;
    case 2:
      return t->u.arith.issigned ? sh : uh;
    case 4:
      return t->prop & PROPFLOAT ? s : w;
    case 8:
      return t->prop & PROPFLOAT ? d : l;
  }
  assert(0);
}

/* functions */

static void emittype(struct type *);
static void emitname(struct value *);
static void emitvalue(struct value *);

static void
functemp(struct func *f, struct value *v)
{
  v->kind   = VALUE_TEMP;
  v->u.name = NULL;
  v->id     = ++f->lastid;
}

static const char *const instname[] = {
#define OP(op, name) [op] = name,
#include "ops.h"
#undef OP
};

/* the block that goes on to what follows. after a call that never returns that
 * is a new one, which nothing reaches: a phi may name only what jumps to it */
static struct block *
funcopen(struct func *f)
{
  if (f->end->jump.kind)
    funclabel(f, mkblock("dead"));
  return f->end;
}

static struct inst *
mkinst(struct func *f, int op, int class, struct value *arg0, struct value *arg1)
{
  struct inst *inst;

  inst         = xmalloc(sizeof(*inst));
  inst->kind   = op;
  inst->vol    = false;
  inst->code   = NULL;
  inst->class  = class;
  inst->arg[0] = arg0;
  inst->arg[1] = arg1;
  if (class && op != IARG)
    functemp(f, &inst->res);
  else
    inst->res.kind = VALUE_NONE;
  return inst;
}

struct value *
funcinst(struct func *f, int op, int class, struct value *arg0, struct value *arg1)
{
  struct inst *inst;

  funcopen(f);
  inst = mkinst(f, op, class, arg0, arg1);
  arrayaddptr(&f->end->insts, inst);
  return &inst->res;
}

static void
marked(struct func *f, bool vol)
{
  struct array *a = &f->end->insts;

  if (vol)
    ((struct inst **)a->val)[a->len / sizeof(struct inst *) - 1]->vol = true;
}

static struct value *
funcbits(struct func *f, struct type *t, struct value *v, struct bitfield b)
{
  int class, bits;

  class = t->size <= 4 ? 'w' : 'l';
  bits  = b.after;
  if (!bits && t->kind == TYPEBITINT)
    bits = t->size * 8 - t->u.arith.width;
  if (bits) {
    bits += (((t->size + 3) & -4) - t->size) << 3;
    v = funcinst(f, ISHL, class, v, mkintconst(bits));
  }
  bits += b.before;
  if (bits)
    v = funcinst(f, t->u.arith.issigned ? ISAR : ISHR, class, v, mkintconst(bits));
  return v;
}

struct int128parts {
  struct value *lo, *hi;
};

/* a __int128 value is always an address (see funcload/funcstore), so
 * every operator on one starts by pulling its two 64 bit words out
 * of memory */
static struct int128parts
load128(struct func *f, struct value *addr)
{
  struct int128parts p;
  p.lo = funcinst(f, ILOADL, 'l', addr, NULL);
  p.hi = funcinst(f, ILOADL, 'l', funcinst(f, IADD, ptrclass, addr, mkintconst(8)), NULL);
  return p;
}

void
funchold(struct func *f)
{
  ++f->depth;
}

/* a temporary lasts as long as its full expression, so when a statement ends what it took may be
 * used again. what a statement expression is worth is computed outside its statements, and so is
 * not among them */
void
funcrelease(struct func *f)
{
  struct temp *t;

  arrayforeach(&f->temps, t)
  {
    if (t->held >= f->depth)
      t->held = 0;
  }
  --f->depth;
}

/* stack for a value that is in no object */
struct value *
funcslot(struct func *f, int align, unsigned long long size)
{
  struct block *end = f->end;
  enum instkind op  = align <= 4 ? IALLOC4 : align <= 8 ? IALLOC8 : IALLOC16;
  struct temp  *t;
  struct value *v;

  arrayforeach(&f->temps, t)
  {
    if (!t->held && t->op == op && t->size == size) {
      t->held = f->depth;
      return t->slot;
    }
  }
  f->end  = f->start;
  v       = funcinst(f, op, ptrclass, mkintconst(size), NULL);
  f->end  = end;
  t       = arrayadd(&f->temps, sizeof(*t));
  t->slot = v;
  t->size = size;
  t->op   = op;
  t->held = f->depth;
  return v;
}

static struct value *
store128(struct func *f, struct value *lo, struct value *hi)
{
  struct value *addr = funcslot(f, 16, 16);
  funcinst(f, ISTOREL, 0, lo, addr);
  funcinst(f, ISTOREL, 0, hi, funcinst(f, IADD, ptrclass, addr, mkintconst(8)));
  return addr;
}

struct int128cmp {
  struct value *lt, *eq; /* both 0 or 1, 'l' class */
};

/* branchless 128 bit compare: compares the high words first (signed
 * or unsigned per issigned) and only falls back to an unsigned low
 * word compare when the high words are equal, the standard technique
 * for ordering a multi-word integer with no way to chain a carry/
 * borrow flag between two independent qbe compare instructions */
static struct int128cmp
cmp128(struct func *f, struct int128parts a, struct int128parts b, int issigned)
{
  struct int128cmp c;
  struct value    *hi_lt, *hi_eq, *lo_ult;
  hi_lt  = funcinst(f, issigned ? ICSLTL : ICULTL, 'l', a.hi, b.hi);
  hi_eq  = funcinst(f, ICEQL, 'l', a.hi, b.hi);
  lo_ult = funcinst(f, ICULTL, 'l', a.lo, b.lo);
  c.lt   = funcinst(f, IOR, 'l', hi_lt, funcinst(f, IAND, 'l', hi_eq, lo_ult));
  c.eq   = funcinst(f, IAND, 'l', hi_eq, funcinst(f, ICEQL, 'l', a.lo, b.lo));
  return c;
}

/* __int128 multiply and divide both lower to a call into
 * shared/libccrt/wide_amd64.s: qbe has neither a widening multiply
 * nor any divide wider than 64 bits, and a real division needs a bit
 * serial long-division loop no ir-level codegen could express, so
 * both are out of line */
/* the high half of the product of two unsigned words, from their halves */
static struct value *
funcumulh(struct func *f, struct value *a, struct value *b)
{
  struct value *half = mkintconst(32), *low = mkintconst(0xffffffff);
  struct value *al, *ah, *bl, *bh, *hl, *lh, *mid;

  al  = funcinst(f, IAND, 'l', a, low);
  ah  = funcinst(f, ISHR, 'l', a, half);
  bl  = funcinst(f, IAND, 'l', b, low);
  bh  = funcinst(f, ISHR, 'l', b, half);
  hl  = funcinst(f, IMUL, 'l', ah, bl);
  lh  = funcinst(f, IMUL, 'l', al, bh);
  mid = funcinst(f, ISHR, 'l', funcinst(f, IMUL, 'l', al, bl), half);
  mid = funcinst(f, IADD, 'l', mid, funcinst(f, IAND, 'l', hl, low));
  mid = funcinst(f, IADD, 'l', mid, funcinst(f, IAND, 'l', lh, low));
  mid = funcinst(f, ISHR, 'l', mid, half);
  mid = funcinst(f, IADD, 'l', mid, funcinst(f, ISHR, 'l', hl, half));
  mid = funcinst(f, IADD, 'l', mid, funcinst(f, ISHR, 'l', lh, half));
  return funcinst(f, IADD, 'l', mid, funcinst(f, IMUL, 'l', ah, bh));
}

/* counts the ones of a word */
static struct value *
funcpopcount(struct func *f, struct value *x)
{
  struct value *t;

  t = funcinst(
      f, IAND, 'l', funcinst(f, ISHR, 'l', x, mkintconst(1)), mkintconst(0x5555555555555555)
  );
  x = funcinst(f, ISUB, 'l', x, t);
  t = funcinst(
      f, IAND, 'l', funcinst(f, ISHR, 'l', x, mkintconst(2)), mkintconst(0x3333333333333333)
  );
  x = funcinst(f, IAND, 'l', x, mkintconst(0x3333333333333333));
  x = funcinst(f, IADD, 'l', x, t);
  x = funcinst(f, IADD, 'l', x, funcinst(f, ISHR, 'l', x, mkintconst(4)));
  x = funcinst(f, IAND, 'l', x, mkintconst(0x0f0f0f0f0f0f0f0f));
  x = funcinst(f, IMUL, 'l', x, mkintconst(0x0101010101010101));
  return funcinst(f, ISHR, 'l', x, mkintconst(56));
}

/* qbe has none of these, so they are made of what it has */
static struct value *
funcbitop(struct func *f, enum builtinkind kind, int width, struct value *x)
{
  struct value *r, *nonzero;
  int           i;

  if (width < 64)
    x = funcinst(f, width == 32 ? IEXTUW : IEXTUH, 'l', x, NULL);
  switch (kind) {
    case BUILTINBSWAP:
      r = mkintconst(0);
      for (i = 0; i < width; i += 8) {
        nonzero = funcinst(f, ISHR, 'l', x, mkintconst(i));
        nonzero = funcinst(f, IAND, 'l', nonzero, mkintconst(0xff));
        nonzero = funcinst(f, ISHL, 'l', nonzero, mkintconst(width - 8 - i));
        r       = funcinst(f, IOR, 'l', r, nonzero);
      }
      return r;
    case BUILTINCLRSB:
      r = funcinst(f, ISHL, 'l', x, mkintconst(64 - width));
      r = funcinst(f, ISAR, 'l', r, mkintconst(63));
      r = funcinst(f, IAND, 'l', r, mkintconst(width < 64 ? (1ull << width) - 1 : -1ull));
      x = funcinst(f, IXOR, 'l', x, r);
      /* fallthrough */
    case BUILTINCLZ:
      for (i = 1; i < width; i *= 2)
        x = funcinst(f, IOR, 'l', x, funcinst(f, ISHR, 'l', x, mkintconst(i)));
      r = funcinst(f, ISUB, 'l', mkintconst(width), funcpopcount(f, x));
      if (kind == BUILTINCLRSB)
        r = funcinst(f, ISUB, 'l', r, mkintconst(1));
      return r;
    case BUILTINCTZ:
    case BUILTINFFS:
      /* the ones below the lowest one */
      r = funcinst(f, IXOR, 'l', x, mkintconst(-1ull));
      r = funcinst(f, IAND, 'l', r, funcinst(f, ISUB, 'l', x, mkintconst(1)));
      r = funcpopcount(f, r);
      if (kind == BUILTINFFS) {
        nonzero = funcinst(f, ICNEL, 'l', x, mkintconst(0));
        r       = funcinst(f, IADD, 'l', r, mkintconst(1));
        r       = funcinst(f, IMUL, 'l', r, nonzero);
      }
      return r;
    case BUILTINPOPCOUNT:
      return funcpopcount(f, x);
    case BUILTINPARITY:
      return funcinst(f, IAND, 'l', funcpopcount(f, x), mkintconst(1));
    default:
      fatal("internal error; not a bit operation");
  }
  return NULL;
}

static struct value *
funcmul128(struct func *f, struct value *l, struct value *r)
{
  struct int128parts a, b;
  struct value      *lo, *hi;

  a  = load128(f, l);
  b  = load128(f, r);
  lo = funcinst(f, IMUL, 'l', a.lo, b.lo);
  hi = funcumulh(f, a.lo, b.lo);
  hi = funcinst(f, IADD, 'l', hi, funcinst(f, IMUL, 'l', a.lo, b.hi));
  hi = funcinst(f, IADD, 'l', hi, funcinst(f, IMUL, 'l', a.hi, b.lo));
  return store128(f, lo, hi);
}

/* x + mask, then xor mask again: negates a two's complement value
 * when mask is all-ones, leaves it unchanged when mask is zero. used
 * both to take a signed __int128's absolute value (mask = its own
 * sign, replicated across both words) and, afterward, to flip a
 * division result's sign back without branching on it */
static struct int128parts
condneg128(struct func *f, struct int128parts a, struct value *mask)
{
  struct value      *sum_lo, *carry, *sum_hi;
  struct int128parts r;
  sum_lo = funcinst(f, IADD, 'l', a.lo, mask);
  carry  = funcinst(f, ICULTL, 'l', sum_lo, a.lo);
  sum_hi = funcinst(f, IADD, 'l', funcinst(f, IADD, 'l', a.hi, mask), carry);
  r.lo   = funcinst(f, IXOR, 'l', sum_lo, mask);
  r.hi   = funcinst(f, IXOR, 'l', sum_hi, mask);
  return r;
}

/* / and % on __int128 both call __udivmodti4, which only ever
 * operates on magnitudes: a signed division negates both operands to
 * their absolute value first (branchless, the standard mask = hi>>63
 * trick, reused afterward to flip the quotient's sign when the
 * operands' signs differed and the remainder's sign to match the
 * dividend, c's own rule for truncating division) */
static struct value *
funcdiv128(struct func *f, struct type *t, struct value *l, struct value *r, int want_remainder)
{
  struct int128parts a, b, ua, ub, qp, rp, res;
  struct value      *fn, *remslot, *uaaddr, *ubaddr, *q, *qmask, *rmask;

  a = load128(f, l);
  b = load128(f, r);
  if (t->u.arith.issigned) {
    struct value *amask = funcinst(f, ISAR, 'l', a.hi, mkintconst(63));
    struct value *bmask = funcinst(f, ISAR, 'l', b.hi, mkintconst(63));
    ua                  = condneg128(f, a, amask);
    ub                  = condneg128(f, b, bmask);
    qmask               = funcinst(f, IXOR, 'l', amask, bmask);
    rmask               = amask;
  } else {
    ua    = a;
    ub    = b;
    qmask = rmask = mkintconst(0);
  }

  emittype(&typeuint128);
  /* every value the call arguments reference must be computed before
   * the icall itself: emitinst's own call-printing groups an icall
   * with whatever iargs immediately follow it in the block's
   * instruction list, so nothing (store128's own alloc/store
   * instructions included) may land between them */
  remslot = funcslot(f, 16, 16);
  uaaddr  = store128(f, ua.lo, ua.hi);
  ubaddr  = store128(f, ub.lo, ub.hi);
  fn      = mkextfn("__udivmodti4");
  q       = funcinst(f, ICALL, 'l', fn, typeuint128.value);
  funcinst(f, IARG, ptrclass, uaaddr, typeuint128.value);
  funcinst(f, IARG, ptrclass, ubaddr, typeuint128.value);
  funcinst(f, IARG, ptrclass, remslot, NULL);

  if (!want_remainder) {
    qp  = load128(f, q);
    res = condneg128(f, qp, qmask);
  } else {
    rp  = load128(f, remslot);
    res = condneg128(f, rp, rmask);
  }
  return store128(f, res.lo, res.hi);
}

/* variable count << and >> on __int128: n is a plain 64 bit count (the
 * shift count keeps its own promoted type instead of converting to
 * match the shifted operand, per c's own rule for shift operators, so
 * the caller widens it to 'l' before this point). qbe's shl/shr/sar
 * mask their count the same way real x86 does, so a shift by exactly
 * 64 (the one count where "shift the other word by 64-n" would itself
 * mean shift-by-zero, silently wrong) and a shift by zero (where the
 * complementary cross-word shift would itself mean shift-by-64) both
 * need to be routed around the general n-in-1..63 formula rather than
 * folded into it: two real branches, not a branchless trick */
static struct value *
funcshift128(struct func *f, struct type *t, struct value *l, struct value *n, int isleft)
{
  struct int128parts a = load128(f, l);
  struct block      *bzero, *bnz, *bsmall, *blarge, *bnzjoin, *bjoin;
  enum instkind      shrop = t->u.arith.issigned ? ISAR : ISHR;

  bzero = mkblock(isleft ? "shl128_zero" : "shr128_zero");
  bnz   = mkblock(isleft ? "shl128_nz" : "shr128_nz");
  bjoin = mkblock(isleft ? "shl128_join" : "shr128_join");
  funcjnz(f, funcinst(f, ICEQL, 'w', n, mkintconst(0)), NULL, bzero, bnz);

  funclabel(f, bzero);
  bjoin->phi.val[0] = l; /* shift by 0: reuse the operand's own address unchanged */
  bjoin->phi.blk[0] = f->end;
  funcjmp(f, bjoin);

  funclabel(f, bnz);
  bsmall  = mkblock(isleft ? "shl128_small" : "shr128_small");
  blarge  = mkblock(isleft ? "shl128_large" : "shr128_large");
  bnzjoin = mkblock(isleft ? "shl128_nzjoin" : "shr128_nzjoin");
  funcjnz(f, funcinst(f, ICULTL, 'w', n, mkintconst(64)), NULL, bsmall, blarge);

  funclabel(f, bsmall);
  {
    /* n in 1..63 here: the complementary shift (64-n) is 1..63 too,
     * never the 0-or-64 counts qbe/x86 would mask away */
    struct value *inv = funcinst(f, ISUB, 'l', mkintconst(64), n);
    struct value *lo, *hi;
    if (isleft) {
      hi =
          funcinst(f, IOR, 'l', funcinst(f, ISHL, 'l', a.hi, n), funcinst(f, ISHR, 'l', a.lo, inv));
      lo = funcinst(f, ISHL, 'l', a.lo, n);
    } else {
      lo =
          funcinst(f, IOR, 'l', funcinst(f, ISHR, 'l', a.lo, n), funcinst(f, ISHL, 'l', a.hi, inv));
      hi = funcinst(f, shrop, 'l', a.hi, n);
    }
    bnzjoin->phi.val[0] = store128(f, lo, hi);
    bnzjoin->phi.blk[0] = f->end;
    funcjmp(f, bnzjoin);
  }

  funclabel(f, blarge);
  {
    /* n in 64..127 (n >= 128 is ub, same as any other integer type's
     * shift by more than its width): the whole low word has already
     * shifted entirely into, or out of, the high word's position, so
     * only a single n-64 shift (0..63, safe) is needed */
    struct value *nn = funcinst(f, ISUB, 'l', n, mkintconst(64));
    struct value *lo, *hi;
    if (isleft) {
      hi = funcinst(f, ISHL, 'l', a.lo, nn);
      lo = mkintconst(0);
    } else {
      lo = funcinst(f, shrop, 'l', a.hi, nn);
      hi = t->u.arith.issigned ? funcinst(f, ISAR, 'l', a.hi, mkintconst(63)) : mkintconst(0);
    }
    bnzjoin->phi.val[1] = store128(f, lo, hi);
    bnzjoin->phi.blk[1] = f->end;
    funcjmp(f, bnzjoin);
  }

  funclabel(f, bnzjoin);
  bnzjoin->phi.class = 'l';
  functemp(f, &bnzjoin->phi.res);

  bjoin->phi.val[1] = &bnzjoin->phi.res;
  bjoin->phi.blk[1] = bnzjoin;
  funclabel(f, bjoin);
  bjoin->phi.class = 'l';
  functemp(f, &bjoin->phi.res);
  return &bjoin->phi.res;
}

struct complexparts {
  struct value *re, *im;
};

/* same reasoning as load128: a complex value is always an address
 * (see funcload/funcstore), so every operator on one starts by
 * pulling its real and imaginary parts, back to back in memory, out
 * of it. unlike __int128 the two halves are the underlying real
 * type's own qbe class ('s' or 'd'), not always 'l' */
static bool
isx87(const struct type *t)
{
  return t->kind == TYPELDOUBLE && targ->x87;
}

static struct value *funcload(struct func *, struct type *, struct lvalue);
static struct value *
funcstore(struct func *, struct type *, enum typequal, struct lvalue, struct value *);
static struct value *funcload(struct func *, struct type *, struct lvalue);
static struct value *atomicread(struct func *, struct type *, struct value *);
static void          atomicwrite(struct func *, struct type *, struct value *, struct value *);
static struct value *
atomiccas(struct func *, struct type *, struct value *, struct value *, struct value *);

static struct complexparts
loadcomplex(struct func *f, struct type *t, struct value *addr)
{
  struct value       *at = funcinst(f, IADD, ptrclass, addr, mkintconst(t->base->size));
  struct complexparts p;

  p.re = funcload(f, t->base, (struct lvalue){.addr = addr});
  p.im = funcload(f, t->base, (struct lvalue){.addr = at});
  return p;
}

/* mirror of loadcomplex: stores re/im into a fresh slot sized and
 * aligned for t and returns its address, the result every complex
 * operator produces */
static struct value *
storecomplex(struct func *f, struct type *t, struct value *re, struct value *im)
{
  struct value *addr = funcslot(f, t->align, t->size);
  struct value *at   = funcinst(f, IADD, ptrclass, addr, mkintconst(t->base->size));

  funcstore(f, t->base, QUALNONE, (struct lvalue){.addr = addr}, re);
  funcstore(f, t->base, QUALNONE, (struct lvalue){.addr = at}, im);
  return addr;
}

/* a call of libccrt. y is null where the function takes one value */
static struct value *
runtimecall(
    struct func  *f,
    const char   *name,
    struct type  *ret,
    struct type  *a,
    struct value *x,
    struct type  *b,
    struct value *y
)
{
  struct value *v;

  emittype(ret);
  emittype(a);
  if (b)
    emittype(b);
  v = funcinst(f, ICALL, qbetype(ret).base, mkextfn(name), ret->value);
  funcinst(f, IARG, qbetype(a).base, x, a->value);
  if (b)
    funcinst(f, IARG, qbetype(b).base, y, b->value);
  return v;
}

/* from or to a __float128, where the other type is real */
static struct value *
quadconvert(struct func *f, struct type *dst, struct type *src, struct value *l)
{
  struct type *quad = &typefloat128, *word;
  const char  *name;
  bool         issigned;

  if (dst->kind == src->kind)
    return l;
  if (dst->kind == TYPEBOOL) {
    struct value *zero = store128(f, mkintconst(0), mkintconst(0));

    return funcinst(
        f, ICNEW, 'w', runtimecall(f, "__netf2", &typeint, quad, l, quad, zero), mkintconst(0)
    );
  }
  if (dst->kind == TYPEFLOAT128) {
    if (src->prop & PROPFLOAT) {
      name = src->kind == TYPEFLOAT    ? "__extendsftf2"
             : src->kind == TYPEDOUBLE ? "__extenddftf2"
                                       : "__extendxftf2";
      return runtimecall(f, name, quad, src, l, NULL, NULL);
    }
    issigned = src->u.arith.issigned;
    if (src->kind == TYPEINT128)
      return runtimecall(f, issigned ? "__floattitf" : "__floatuntitf", quad, src, l, NULL, NULL);
    if (src->size < 4) {
      l        = funcconvert(f, &typeint, src, l);
      src      = &typeint;
      issigned = true;
    }
    if (src->size == 4)
      name = issigned ? "__floatsitf" : "__floatunsitf";
    else
      name = issigned ? "__floatditf" : "__floatunditf";
    return runtimecall(f, name, quad, src, l, NULL, NULL);
  }
  if (dst->prop & PROPFLOAT) {
    name = dst->kind == TYPEFLOAT    ? "__trunctfsf2"
           : dst->kind == TYPEDOUBLE ? "__trunctfdf2"
                                     : "__trunctfxf2";
    return runtimecall(f, name, dst, quad, l, NULL, NULL);
  }
  issigned = dst->u.arith.issigned;
  if (dst->kind == TYPEINT128)
    return runtimecall(f, issigned ? "__fixtfti" : "__fixunstfti", dst, quad, l, NULL, NULL);
  /* a narrower type holds the low bits of what an int does */
  if (dst->size < 4)
    return runtimecall(f, "__fixtfsi", &typeint, quad, l, NULL, NULL);
  if (dst->size == 4) {
    name = issigned ? "__fixtfsi" : "__fixunstfsi";
    word = issigned ? &typeint : &typeuint;
  } else {
    name = issigned ? "__fixtfdi" : "__fixunstfdi";
    word = issigned ? &typellong : &typeullong;
  }
  return runtimecall(f, name, word, quad, l, NULL, NULL);
}

/* an operator on two __float128. a comparison is of what its function returns with zero */
static struct value *
quadbinary(struct func *f, enum tokenkind op, int class, struct value *l, struct value *r)
{
  struct type  *quad = &typefloat128;
  enum instkind test = INONE;
  const char   *name = NULL;

  switch (op) {
    case TMUL:
      name = "__multf3";
      break;
    case TDIV:
      name = "__divtf3";
      break;
    case TADD:
      name = "__addtf3";
      break;
    case TSUB:
      name = "__subtf3";
      break;
    case TLESS:
      name = "__lttf2", test = ICSLTW;
      break;
    case TGREATER:
      name = "__gttf2", test = ICSGTW;
      break;
    case TLEQ:
      name = "__letf2", test = ICSLEW;
      break;
    case TGEQ:
      name = "__getf2", test = ICSGEW;
      break;
    case TEQL:
      name = "__eqtf2", test = ICEQW;
      break;
    case TNEQ:
      name = "__netf2", test = ICNEW;
      break;
    default:
      fatal("internal error; unimplemented binary expression");
  }
  if (test == INONE)
    return runtimecall(f, name, quad, quad, l, quad, r);
  return funcinst(f, test, class, runtimecall(f, name, &typeint, quad, l, quad, r), mkintconst(0));
}

struct value *
funcconvert(struct func *f, struct type *dst, struct type *src, struct value *l)
{
  enum instkind op = 0;
  struct value *r  = NULL;
  int class;

  if (src == dst)
    return l;
  /* a vector cast keeps the bits, so the same memory is the value of the new type */
  if (dst->kind == TYPEVECTOR && src->kind == TYPEVECTOR)
    return l;
  /* a nullptr_t is a null pointer */
  if (src->kind == TYPEPOINTER || src->kind == TYPENULLPTR)
    src = &typeulong;
  if (dst->kind == TYPEPOINTER || dst->kind == TYPENULLPTR)
    dst = &typeulong;
  if (dst->kind == TYPEVOID)
    return NULL;
  if ((dst->kind == TYPEFLOAT128 || src->kind == TYPEFLOAT128) && dst->kind != TYPECOMPLEX
      && src->kind != TYPECOMPLEX)
    return quadconvert(f, dst, src, l);
  if (dst->kind == TYPEINT128 && src->kind == TYPEINT128)
    return l; /* signed <-> unsigned __int128: identical representation */
  if (dst->kind == TYPEINT128) {
    struct value *lo, *hi;
    int           issigned;
    if (src->prop & PROPFLOAT) {
      /* truncate toward zero through a 64 bit intermediate: magnitude
       * beyond 64 bits is lost, a documented gap rather than a
       * crash, the same treatment this compiler already gives any
       * other out-of-range float-to-int conversion */
      l        = funcconvert(f, dst->u.arith.issigned ? &typellong : &typeullong, src, l);
      issigned = dst->u.arith.issigned;
    } else {
      issigned = src->u.arith.issigned;
      if (src->size < 8)
        l = funcconvert(f, issigned ? &typellong : &typeullong, src, l);
    }
    lo = l;
    hi = issigned ? funcinst(f, ISAR, 'l', l, mkintconst(63)) : mkintconst(0);
    return store128(f, lo, hi);
  }
  if (src->kind == TYPEINT128) {
    struct int128parts p = load128(f, l);
    if (dst->kind == TYPEBOOL)
      return funcinst(f, ICNEL, 'w', funcinst(f, IOR, 'l', p.lo, p.hi), mkintconst(0));
    /* every other destination depends only on the low word: exact for
     * any value that fits, a documented magnitude loss otherwise,
     * left to the same implementation-defined narrowing this compiler
     * already leaves unchecked for every other lossy int conversion */
    return funcconvert(f, dst, src->u.arith.issigned ? &typellong : &typeullong, p.lo);
  }
  if (dst->kind == TYPECOMPLEX && src->kind == TYPECOMPLEX) {
    /* float _Complex <-> double _Complex: convert each component on
     * its own, same as converting two independent reals */
    struct complexparts p = loadcomplex(f, src, l);
    return storecomplex(
        f,
        dst,
        funcconvert(f, dst->base, src->base, p.re),
        funcconvert(f, dst->base, src->base, p.im)
    );
  }
  if (dst->kind == TYPECOMPLEX) {
    /* real -> complex: imaginary part is exactly 0 */
    return storecomplex(
        f,
        dst,
        funcconvert(f, dst->base, src, l),
        funcconvert(f, dst->base, &typeint, mkintconst(0))
    );
  }
  if (src->kind == TYPECOMPLEX) {
    /* complex -> real: the imaginary part is simply discarded, the
     * same implementation-defined narrowing real compilers warn about
     * and this one does not */
    struct complexparts p = loadcomplex(f, src, l);

    /* to bool it is whether either part is not zero */
    if (dst->kind == TYPEBOOL)
      return funcinst(
          f, IOR, 'w', funcconvert(f, dst, src->base, p.re), funcconvert(f, dst, src->base, p.im)
      );
    return funcconvert(f, dst, src->base, p.re);
  }
  if (!(src->prop & PROPREAL) || !(dst->prop & PROPREAL))
    fatal("internal error; unsupported conversion");
  if (isx87(src) || isx87(dst))
    return x87convert(f, dst, src, l);
  if (dst->kind == TYPEBOOL) {
    class = 'w';
    if (src->prop & PROPINT) {
      /* the flag a macro declares starts as a constant, and qbe can only
       * see where it leads if it stays one */
      if (l->kind == VALUE_INTCONST)
        return mkintconst((src->size < 8 ? l->u.i & ((1ull << 8 * src->size) - 1) : l->u.i) != 0);
      r = mkintconst(0);
      switch (src->size) {
        case 1:
          op = ICNEW;
          if (src->kind != TYPEBITINT)
            l = funcinst(f, IEXTUB, 'w', l, NULL);
          break;
        case 2:
          op = ICNEW;
          if (src->kind != TYPEBITINT)
            l = funcinst(f, IEXTUH, 'w', l, NULL);
          break;
        case 4:
          op = ICNEW;
          break;
        case 8:
          op = ICNEL;
          break;
        default:
          fatal("internal error; unknown integer "
                "conversion");
      }
    } else {
      assert(src->prop & PROPFLOAT);
      switch (src->size) {
        case 4:
          op = ICNES, r = mkfltconst(VALUE_FLTCONST, 0);
          break;
        case 8:
          op = ICNED, r = mkfltconst(VALUE_DBLCONST, 0);
          break;
        default:
          fatal("internal error; unknown floating point "
                "conversion");
      }
    }
  } else if (dst->prop & PROPINT) {
    class = dst->size == 8 ? 'l' : 'w';
    if (src->prop & PROPINT) {
      if (dst->u.arith.width <= src->u.arith.width) {
        if (dst->kind == TYPEBITINT)
          return funcbits(f, dst, l, (struct bitfield){0});
        return l;
      }
      if (src->kind == TYPEBITINT && (src->size == 8 || dst->size == 4))
        return l;
      switch (src->size) {
        case 4:
          op = src->u.arith.issigned ? IEXTSW : IEXTUW;
          break;
        case 2:
          op = src->u.arith.issigned ? IEXTSH : IEXTUH;
          break;
        case 1:
          op = src->u.arith.issigned ? IEXTSB : IEXTUB;
          break;
        default:
          fatal("internal error; unknown integer "
                "conversion");
      }
    } else {
      if (dst->u.arith.issigned)
        op = src->size == 8 ? IDTOSI : ISTOSI;
      else
        op = src->size == 8 ? IDTOUI : ISTOUI;
    }
  } else {
    class = dst->size == 8 ? 'd' : 's';
    if (src->prop & PROPINT) {
      if (src->size < 4)
        l = funcconvert(f, src->u.arith.issigned ? &typeint : &typeuint, src, l);
      if (src->u.arith.issigned)
        op = src->size == 8 ? ISLTOF : ISWTOF;
      else
        op = src->size == 8 ? IULTOF : IUWTOF;
    } else {
      assert(src->prop & PROPFLOAT);
      if (src->size == dst->size)
        return l;
      op = src->size < dst->size ? IEXTS : ITRUNCD;
    }
  }

  return funcinst(f, op, class, l, r);
}

/* two values of the arithmetic type t under a binary operator, class is that
 * of the result */
static struct value *
funcarith(
    struct func *f, struct type *t, enum tokenkind op, int class, struct value *l, struct value *r
)
{
  enum instkind kind = INONE;
  bool          real = t->prop & PROPFLOAT, narrow = t->size <= 4;
  bool          usigned = !real && !t->u.arith.issigned;

  if (isx87(t))
    return x87binary(f, op, l, r);
  if (t->kind == TYPEFLOAT128)
    return quadbinary(f, op, class, l, r);
#define BY(s, d, sw, uw, sl, ul)                                                                   \
  (real ? narrow ? s : d : narrow ? usigned ? uw : sw : usigned ? ul : sl)
  switch (op) {
    case TMUL:
      kind = IMUL;
      break;
    case TDIV:
      kind = usigned ? IUDIV : IDIV;
      break;
    case TMOD:
      kind = usigned ? IUREM : IREM;
      break;
    case TADD:
      kind = IADD;
      break;
    case TSUB:
      kind = ISUB;
      break;
    case TSHL:
      kind = ISHL;
      break;
    case TSHR:
      kind = usigned ? ISHR : ISAR;
      break;
    case TBOR:
      kind = IOR;
      break;
    case TBAND:
      kind = IAND;
      break;
    case TXOR:
      kind = IXOR;
      break;
    case TLESS:
      kind = BY(ICLTS, ICLTD, ICSLTW, ICULTW, ICSLTL, ICULTL);
      break;
    case TGREATER:
      kind = BY(ICGTS, ICGTD, ICSGTW, ICUGTW, ICSGTL, ICUGTL);
      break;
    case TLEQ:
      kind = BY(ICLES, ICLED, ICSLEW, ICULEW, ICSLEL, ICULEL);
      break;
    case TGEQ:
      kind = BY(ICGES, ICGED, ICSGEW, ICUGEW, ICSGEL, ICUGEL);
      break;
    case TEQL:
      kind = BY(ICEQS, ICEQD, ICEQW, ICEQW, ICEQL, ICEQL);
      break;
    case TNEQ:
      kind = BY(ICNES, ICNED, ICNEW, ICNEW, ICNEL, ICNEL);
      break;
    default:
      fatal("internal error; unimplemented binary expression");
  }
#undef BY
  return funcinst(f, kind, class, l, r);
}

static struct value *
funcneg(struct func *f, struct type *t, struct value *v)
{
  if (t->kind == TYPEFLOAT128) {
    struct int128parts p = load128(f, v);

    return store128(f, p.lo, funcinst(f, IXOR, 'l', p.hi, mkintconst(1ull << 63)));
  }
  return isx87(t) ? x87negate(f, v) : funcinst(f, INEG, qbetype(t).base, v, NULL);
}

/* the address of lane i of a vector at addr, whose lanes are of type et */
static struct value *
funclane(struct func *f, struct value *addr, struct type *et, unsigned long long i)
{
  if (i == 0)
    return addr;
  return funcinst(f, IADD, ptrclass, addr, mkintconst(i * et->size));
}

/* a vector is an address, like a struct (see funcload/funcstore), so an operator on one takes each
 * lane out of memory, applies the scalar operator to it, and stores the result in a slot of its
 * own. a scalar operand is the same value in every lane: the frontend has already converted it to
 * the element type. a comparison's lane is all ones where it holds: the 0 or 1 of the scalar
 * comparison, negated to the width of the lane */
static struct value *
funcvectorbinary(struct func *f, struct expr *e)
{
  struct expr       *le = e->u.binary.l, *re = e->u.binary.r;
  struct type       *vt = e->type, *et, *rt;
  struct qbetype     qe, qr;
  struct value      *l, *r, *res, *a, *b, *v;
  unsigned long long i;
  bool               cmp;

  cmp = e->op == TEQL || e->op == TNEQ || e->op == TLESS || e->op == TGREATER || e->op == TLEQ
        || e->op == TGEQ;
  et  = (le->type->kind == TYPEVECTOR ? le->type : re->type)->base;
  rt  = vt->base;
  qe  = qbetype(et);
  qr  = qbetype(rt);
  l   = funcexpr(f, le);
  r   = funcexpr(f, re);
  res = funcslot(f, vt->align, vt->size);
  for (i = 0; i < vt->u.vec.lanes; i++) {
    a = le->type->kind == TYPEVECTOR ? funcinst(f, qe.load, qe.base, funclane(f, l, et, i), NULL)
                                     : l;
    b = re->type->kind == TYPEVECTOR ? funcinst(f, qe.load, qe.base, funclane(f, r, et, i), NULL)
                                     : r;
    if (cmp) {
      v = funcarith(f, et, e->op, 'w', a, b);
      if (qr.base == 'l')
        v = funcinst(f, IEXTSW, 'l', v, NULL);
      v = funcinst(f, ISUB, qr.base, mkintconst(0), v);
    } else {
      v = funcarith(f, et, e->op, qe.base, a, b);
    }
    funcinst(f, qr.store, 0, v, funclane(f, res, rt, i));
  }
  return res;
}

static struct value *
funcvectorneg(struct func *f, struct type *vt, struct value *src)
{
  struct type       *et  = vt->base;
  struct qbetype     qe  = qbetype(et);
  struct value      *res = funcslot(f, vt->align, vt->size), *a;
  unsigned long long i;

  for (i = 0; i < vt->u.vec.lanes; i++) {
    a = funcinst(f, qe.load, qe.base, funclane(f, src, et, i), NULL);
    funcinst(f, qe.store, 0, funcneg(f, et, a), funclane(f, res, et, i));
  }
  return res;
}

static void
calcvla(struct func *f, struct type *t)
{
  struct value *length, *basesize;

  if (!(t->prop & PROPVM))
    return;
  if (t->base)
    calcvla(f, t->base);
  if (t->kind == TYPEFUNC || t->size)
    return;
  assert(t->kind == TYPEARRAY);
  if (!t->u.array.size) {
    assert(t->base->size || t->base->kind == TYPEARRAY);
    assert(t->u.array.length);
    length   = funcconvert(f, typesize, t->u.array.length->type, funcexpr(f, t->u.array.length));
    basesize = t->base->size ? mkintconst(t->base->size) : t->base->u.array.size;
    t->u.array.size = funcinst(f, IMUL, ptrclass, length, basesize);
  }
}

void
funcalloc(struct func *f, struct decl *d)
{
  enum instkind op;
  struct block *end;
  struct value *v;
  int           align;

  assert(!d->type->incomplete);
  calcvla(f, d->type);
  end = f->end;
  if (!(d->type->prop & PROPVM) || d->type->kind != TYPEARRAY) {
    /* a size of zero is a size too */
    f->end = f->start;
    v      = mkintconst(d->type->size);
  } else {
    assert(d->type->u.array.size);
    v = d->type->u.array.size;
  }
  align = d->u.obj.align;
  switch (align) {
    case 1:
    case 2:
    case 4:
      op = IALLOC4;
      break;
    case 8:
      op = IALLOC8;
      break;
    default:
      v = funcinst(f, IADD, ptrclass, v, mkintconst(align - 16)); /* fallthrough */
    case 16:
      op = IALLOC16;
      break;
  }
  v = funcinst(f, op, ptrclass, v, NULL);
  if (align > 16) {
    /* TODO: implement alloc32 in QBE and use that instead */
    v = funcinst(f, IADD, ptrclass, v, mkintconst(align - 16));
    v = funcinst(f, IAND, ptrclass, v, mkintconst(-align));
  }
  d->value = v;
  f->end   = end;
}

static void
funccopy(
    struct func       *f,
    struct value      *dst,
    struct value      *src,
    unsigned long long size,
    int                align,
    bool               vol
)
{
  enum instkind load, store;
  int class;
  struct value      *tmp, *inc;
  unsigned long long off;

  assert((align & (align - 1)) == 0);
  if (!size)
    return;
  class = 'w';
  switch (align) {
    case 1:
      load = ILOADUB, store = ISTOREB;
      break;
    case 2:
      load = ILOADUH, store = ISTOREH;
      break;
    case 4:
      load = ILOADW, store = ISTOREW;
      break;
    default:
      load = ILOADL, store = ISTOREL, align = 8, class = 'l';
      break;
  }
  inc = mkintconst(align);
  off = 0;
  for (;;) {
    tmp = funcinst(f, load, class, src, NULL);
    marked(f, vol);
    funcinst(f, store, 0, tmp, dst);
    marked(f, vol);
    off += align;
    if (off >= size)
      break;
    src = funcinst(f, IADD, ptrclass, src, inc);
    dst = funcinst(f, IADD, ptrclass, dst, inc);
  }
}

static struct value *
funcstore(struct func *f, struct type *t, enum typequal tq, struct lvalue lval, struct value *v)
{
  struct value      *r;
  enum typeprop      tp;
  unsigned long long mask;
  struct qbetype     qt;
  int                bits;

  if (tq & QUALCONST)
    error(&tok.loc, "cannot store to 'const' object");
  if (lval.atomic) {
    atomicwrite(f, t, lval.addr, v);
    return v;
  }
  tp = t->prop;
  assert((!lval.bits.before && !lval.bits.after) || (tp & PROPINT));
  r = v;
  switch (t->kind) {
    case TYPESTRUCT:
    case TYPEUNION:
    case TYPEARRAY:
    case TYPEINT128:
    case TYPECOMPLEX:
    case TYPEVECTOR:
    case TYPELDOUBLE:
    case TYPEFLOAT128:
      funccopy(f, lval.addr, v, t->size, t->align, lval.vol);
      break;
    case TYPEPOINTER:
      t = &typeulong;
      /* fallthrough */
    default:
      assert(tp & PROPSCALAR);
      qt   = qbetype(t);
      bits = lval.bits.before + lval.bits.after;
      if (bits) {
        mask = 0xffffffffffffffffu >> (64 - t->size * 8 + bits) << lval.bits.before;
        v    = funcinst(f, ISHL, qt.base, v, mkintconst(lval.bits.before));
        r    = funcbits(f, t, v, lval.bits);
        v    = funcinst(f, IAND, qt.base, v, mkintconst(mask));
        {
          struct value *old = funcinst(f, qt.load, qt.base, lval.addr, NULL);

          marked(f, lval.vol);
          v = funcinst(f, IOR, qt.base, v, funcinst(f, IAND, qt.base, old, mkintconst(~mask)));
        }
      }
      funcinst(f, qt.store, 0, v, lval.addr);
      marked(f, lval.vol);
      break;
  }
  return r;
}

static struct value *
funcload(struct func *f, struct type *t, struct lvalue lval)
{
  struct value  *v;
  struct qbetype qt;

  if (lval.atomic)
    return atomicread(f, t, lval.addr);
  switch (t->kind) {
    case TYPEARRAY:
      return lval.addr;
    case TYPESTRUCT:
    case TYPEUNION:
    case TYPEINT128:
    case TYPECOMPLEX:
    case TYPEVECTOR:
    case TYPEFLOAT128:
      /* the value is an address, so the object is read here, once */
      if (!lval.vol)
        return lval.addr;
      v = funcslot(f, t->align, t->size);
      funccopy(f, v, lval.addr, t->size, t->align, true);
      return v;
    case TYPELDOUBLE:
      /* it may change before it is used, so it is a copy */
      v = funcslot(f, t->align, t->size);
      funccopy(f, v, lval.addr, t->size, t->align, lval.vol);
      return v;
    default:
      break;
  }
  qt = qbetype(t);
  v  = funcinst(f, qt.load, qt.base, lval.addr, NULL);
  marked(f, lval.vol);
  return funcbits(f, t, v, lval.bits);
}

struct func *
mkfunc(struct decl *decl, char *name, struct type *t, struct scope *s)
{
  struct func  *f;
  struct decl  *d;
  struct value *v;
  struct expr  *e;

  f        = xmalloc(sizeof(*f));
  f->decl  = decl;
  f->name  = name;
  f->type  = t;
  f->start = f->end = mkblock("start");
  f->lastid         = 0;
  f->temps          = (struct array){0};
  f->kept           = (struct array){0};
  /* a slot taken outside every statement is held to the end */
  f->depth = 1;
  mapinit(&f->gotos, 8);
  emittype(t->base);

  /* allocate space for parameters */
  f->paramtemps = xreallocarray(NULL, t->u.func.nparam, sizeof *f->paramtemps);
  for (d = t->u.func.params, v = f->paramtemps; d; d = d->next, ++v) {
    emittype(d->type);
    functemp(f, v);
    if (!d->name)
      continue;
    if (d->type->value) {
      d->value = v;
    } else {
      funcalloc(f, d);
      funcstore(f, d->type, QUALNONE, (struct lvalue){.addr = d->value}, v);
    }
  }

  t                = mkarraytype(&typechar, QUALCONST, strlen(name) + 1);
  d                = mkdecl("__func__", DECLOBJECT, t, QUALNONE, LINKNONE);
  d->u.obj.storage = SDSTATIC;
  d->value         = mkglobal(d);
  scopeputdecl(s, d);
  /* held like any static of the function, and written if code or an initializer names it */
  e                = mkexpr(EXPRSTRING, t, NULL);
  e->u.string.data = name;
  e->u.string.size = strlen(name) + 1;
  emitdata(d, mkinit(0, t->size, (struct bitfield){0}, e), NULL);
  /* the two older names of the same, which headers use once told of gcc */
  scopeputname(s, "__FUNCTION__", d);
  scopeputname(s, "__PRETTY_FUNCTION__", d);

  funclabel(f, mkblock("body"));

  f->jumps = NULL;
  f->taken = NULL;
  s->func  = f;

  return f;
}

void
delfunc(struct func *f)
{
  struct block *b;
  struct inst **inst;

  free(f->temps.val);
  free(f->kept.val);
  while ((b = f->start)) {
    f->start = b->next;
    arrayforeach(&b->insts, inst) free(*inst);
    free(b->insts.val);
    free(b);
  }
  mapfree(&f->gotos, free);
  free(f);
}

struct type *
functype(struct func *f)
{
  return f->type;
}

struct block *
funcdetach(struct func *f, struct block **start)
{
  struct block *end = f->end;

  f->end = *start = mkblock("statements");
  return end;
}

struct block *
funcattach(struct func *f, struct block *end)
{
  struct block *last = f->end;

  f->end = end;
  return last;
}

void
funclabel(struct func *f, struct block *b)
{
  f->end->next = b;
  f->end       = b;
}

void
funcjmp(struct func *f, struct block *l)
{
  struct block *b = f->end;

  if (!b->jump.kind) {
    b->jump.kind   = JUMP_JMP;
    b->jump.blk[0] = l;
  }
}

void
funcjnz(struct func *f, struct value *v, struct type *t, struct block *l1, struct block *l2)
{
  struct block *b = f->end;

  if (b->jump.kind)
    return;
  if (t) {
    assert(isscalar(t));
    /*
     * ideally we would just do this conversion unconditionally,
     * but QBE is not currently able to optimize the conversion
     * away for int
     */
    if (t->prop & PROPINT && t->size < 4)
      v = funcconvert(f, &typeint, t, v);
    else if (t->prop & PROPFLOAT || t->size > 4 || t->kind == TYPECOMPLEX)
      v = funcconvert(f, &typebool, t, v);
  }
  b->jump.kind   = JUMP_JNZ;
  b->jump.arg    = v;
  b->jump.blk[0] = l1;
  b->jump.blk[1] = l2;
}

/* whether a result of t is the two words of a long and not an aggregate in memory, as i386 has a
 * float complex come back in eax and edx */
static bool
pairreturned(const struct type *t)
{
  return targ->ilp32 && t->kind == TYPECOMPLEX && t->base == &typefloat;
}

void
funcret(struct func *f, struct value *v)
{
  struct block *b = f->end;

  if (!b->jump.kind) {
    if (v && pairreturned(f->type->base))
      v = funcinst(f, ILOADL, 'l', v, NULL);
    b->jump.kind = JUMP_RET;
    b->jump.arg  = v;
  }
}

/* main returns 0 when its end is reached, the others nothing */
static void
implicitreturn(struct func *f)
{
  struct value *v = NULL;

  if (f->end->jump.kind)
    return;
  if (strcmp(f->name, "main") == 0 && f->type->base == &typeint)
    v = mkintconst(0);
  funcret(f, v);
}

void
funccleanup(struct func *f, struct cleanup *from, struct cleanup *to)
{
  for (; from && from != to && !f->end->jump.kind; from = from->next) {
    funcinst(f, ICALL, 0, from->function->value, NULL);
    funcinst(f, IARG, ptrclass, from->object->value, NULL);
  }
}

struct value *
funckeep(struct func *f, struct type *t, struct value *v)
{
  struct value *slot;

  if (t->kind != TYPESTRUCT && t->kind != TYPEUNION && t->kind != TYPEINT128
      && t->kind != TYPECOMPLEX && t->kind != TYPEFLOAT128)
    return v;
  slot = funcslot(f, t->align, t->size);
  funccopy(f, slot, v, t->size, t->align, false);
  return slot;
}

struct block *
funcgotoblock(struct func *f, struct cleanup *from, struct gotolabel *to)
{
  struct funcjump *j = xmalloc(sizeof(*j));

  j->tramp = from ? mkblock("goto_cleanup") : NULL;
  j->from  = from;
  j->to    = to;
  j->value = NULL;
  j->loc   = tok.loc;
  j->next  = f->jumps;
  f->jumps = j;
  return from ? j->tramp : to->label;
}

void
funccomputedgoto(struct func *f, struct cleanup *from, struct value *v)
{
  struct funcjump *j = xmalloc(sizeof(*j));

  j->tramp = mkblock("goto_computed");
  j->from  = from;
  j->to    = NULL;
  j->value = v;
  j->loc   = tok.loc;
  j->next  = f->jumps;
  f->jumps = j;
  funcjmp(f, j->tramp);
}

struct decl *
funclabeladdr(struct func *f, struct gotolabel *g)
{
  struct decl *d;

  if (!g->addr) {
    d                = mkdecl("label", DECLOBJECT, &typevoid, QUALNONE, LINKNONE);
    d->u.obj.storage = SDSTATIC;
    d->value         = mkglobal(d);
    g->addr          = d;
    g->nexttaken     = f->taken;
    f->taken         = g;
  }
  return g->addr;
}

/* the address is named where the block of the label begins */
static void
namelabel(struct gotolabel *g)
{
  struct array *a = &g->label->insts;
  struct inst **v, *inst;

  inst = mkinst(NULL, ILABEL, 0, g->addr->value, NULL);
  arrayaddptr(a, inst);
  v = a->val;
  memmove(v + 1, v, a->len - sizeof(*v));
  v[0] = inst;
}

/* an il jump goes to a block it names, so a computed goto asks of each label
 * that could be meant whether it is the one */
static void
dispatch(struct func *f, struct funcjump *j)
{
  struct gotolabel *g;
  struct block     *next;
  struct value     *is;

  funclabel(f, j->tramp);
  for (g = f->taken; g; g = g->nexttaken) {
    if (g->cleanups != j->from)
      error(&j->loc, "a computed goto into or out of the scope of a variable with a cleanup");
    next = mkblock("goto_next");
    is   = funcinst(f, targ->ilp32 ? ICEQW : ICEQL, 'w', j->value, g->addr->value);
    funcjnz(f, is, NULL, g->label, next);
    funclabel(f, next);
  }
  funchlt(f);
}

void
funcgotos(struct func *f)
{
  struct funcjump  *j;
  struct gotolabel *g;
  struct cleanup   *c;

  for (g = f->taken; g; g = g->nexttaken) {
    if (!g->defined)
      error(&tok.loc, "the address of a label that is not defined");
    namelabel(g);
  }
  if (f->jumps)
    implicitreturn(f);
  for (j = f->jumps; j; j = j->next) {
    if (!j->to) {
      dispatch(f, j);
      continue;
    }
    if (!j->to->defined)
      error(&j->loc, "goto to a label that is not defined");
    for (c = j->from; c && c != j->to->cleanups; c = c->next)
      ;
    if (c != j->to->cleanups)
      error(&j->loc, "a jump into the scope of a variable with a cleanup");
    if (j->tramp) {
      funclabel(f, j->tramp);
      funccleanup(f, j->from, j->to->cleanups);
      funcjmp(f, j->to->label);
    }
  }
}

void
funchlt(struct func *f)
{
  struct block *b = f->end;

  if (!b->jump.kind)
    b->jump.kind = JUMP_HLT;
}

struct gotolabel *
mklabel(char *name)
{
  struct gotolabel *g = xmalloc(sizeof(*g));

  *g = (struct gotolabel){.label = mkblock(name)};
  return g;
}

struct gotolabel *
funcgoto(struct func *f, char *name)
{
  struct mapkey key;
  size_t        idx;

  mapkey(&key, name, strlen(name));
  if (mapput(&f->gotos, &key, &idx))
    f->gotos.vals[idx].p = mklabel(name);

  return f->gotos.vals[idx].p;
}

static void
wholeobject(const struct decl *d)
{
  if (d->kind == DECLOBJECT && d->reg && d->linkage != LINKNONE)
    error(&tok.loc, "'%s' is a register, only an operand of inline assembly", d->name);
}

static struct lvalue
funclval(struct func *f, struct expr *e)
{
  struct lvalue lval = {0};
  struct decl  *d;

  lval.vol    = e->qual & QUALVOLATILE;
  lval.atomic = (e->qual & QUALATOMIC) != 0;
  if (e->kind == EXPRBITFIELD) {
    lval.bits = e->u.bitfield.bits;
    e         = e->base;
    lval.vol |= (e->qual & QUALVOLATILE) != 0;
  }
  switch (e->kind) {
    case EXPRIDENT:
      d = e->u.ident.decl;
      wholeobject(d);
      if (d->kind != DECLOBJECT && d->kind != DECLFUNC)
        error(&tok.loc, "identifier '%s' is not an object or function", d->name);
      lval.addr = d->value;
      break;
    case EXPRSTRING:
      d         = stringdecl(e);
      lval.addr = d->value;
      break;
    case EXPRCOMPOUND:
      if (e->toeval)
        funcexpr(f, e->toeval);
      d = e->u.compound.decl;
      funcinit(f, d, e->u.compound.init, true);
      lval.addr = d->value;
      break;
    case EXPRUNARY:
      if (e->op != TMUL)
        error(&tok.loc, "expression is not an object");
      lval.addr = funcexpr(f, e->base);
      break;
    default:
      if (e->type->kind != TYPESTRUCT && e->type->kind != TYPEUNION && e->type->kind != TYPEVECTOR
          && e->type->kind != TYPECOMPLEX)
        error(&tok.loc, "expression is not an object");
      lval.addr = funcexpr(f, e);
  }
  return lval;
}

/* returns the expression value in the true branch */
struct value *
funcbranch(struct func *f, struct expr *e, struct block *bt, struct block *bf)
{
  static struct value one = {.kind = VALUE_INTCONST, .u.i = 1};
  struct expr        *l, *r;
  struct value       *v;
  struct block       *b;

  /* maybe we we could do something for EXPRCOND as well */
  switch (e->kind) {
    case EXPRBINARY:
      l = e->u.binary.l;
      r = e->u.binary.r;
      switch (e->op) {
        case TEQL:
        case TNEQ:
          r = eval(r);
          if (r->kind == EXPRCONST && r->type->prop & PROPINT && constzero(r)) {
            if (e->op == TEQL)
              b = bt, bt = bf, bf = b;
            funcbranch(f, l, bt, bf);
            return &one;
          }
          break;
        case TLOR:
        case TLAND:
          if (e->op == TLOR) {
            b = mkblock("logic_or");
            funcbranch(f, l, bt, b);
          } else {
            b = mkblock("logic_and");
            funcbranch(f, l, b, bf);
          }
          funclabel(f, b);
          funcbranch(f, r, bt, bf);
          return &one;
        default:
          break;
      }
      break;
    case EXPRCOMMA:
      for (e = e->base; e->next; e = e->next)
        funcexpr(f, e);
      return funcbranch(f, e, bt, bf);
    default:
      break;
  }
  v = funcexpr(f, e);
  funcjnz(f, v, e->type, bt, bf);
  return v;
}

static void
quoted(const char *s)
{
  putchar('"');
  for (; *s; s++)
    if (*s == '"' || *s == '\\' || !isprint((unsigned char)*s))
      printf("\\%03o", (unsigned char)*s);
    else
      putchar(*s);
  putchar('"');
}

void
emitasmfile(const char *text)
{
  struct def *def = arrayadd(&defs, sizeof(*def));
  size_t      len = strlen(text) + 1;

  *def = (struct def){.text = memcpy(xmalloc(len), text, len)};
}

static void mark(struct value *);

char *
asmconst(const struct expr *e)
{
  const struct decl *d;
  struct value      *v;
  long long          off = 0;
  char              *out;
  const char        *quote, *local;
  size_t             len;
  int                shift;

  if (e->kind == EXPRCONST) {
    shift = 64 - 8 * (int)e->type->size;
    out   = xmalloc(24);
    snprintf(out, 24, "%lld", (long long)(e->u.constant.u << shift) >> shift);
    return out;
  }
  if (e->kind == EXPRBINARY && (e->op == TADD || e->op == TSUB)
      && e->u.binary.r->kind == EXPRCONST) {
    off = e->op == TADD ? e->u.binary.r->u.constant.i : -e->u.binary.r->u.constant.i;
    e   = e->u.binary.l;
  }
  if (e->kind != EXPRUNARY || e->op != TBAND || e->base->kind != EXPRIDENT)
    return NULL;
  d = e->base->u.ident.decl;
  if (d->kind != DECLFUNC && (d->kind != DECLOBJECT || d->u.obj.storage != SDSTATIC))
    return NULL;
  v = d->value;
  /* the name as emitname gives it to qbe, which writes it as it is */
  mark(v);
  quote = v->kind & VALUE_QUOTE ? "\"" : "";
  local = v->id ? ".L" : "";
  len   = strlen(v->u.name) + 64;
  out   = xmalloc(len);
  if (v->id)
    snprintf(out, len, "%s%s%s%s.%u", local, quote, v->u.name, quote, v->id);
  else
    snprintf(out, len, "%s%s%s", quote, v->u.name, quote);
  if (off)
    snprintf(out + strlen(out), len - strlen(out), "%+lld", off);
  return out;
}

/* how a memory operand spells an object which needs nothing computed to be
 * reached, or null */
char *
asmmemory(struct expr *e)
{
  struct expr *c, *a;

  c = xmalloc(sizeof(*c));
  memset(c, 0, sizeof(*c));
  c->kind = EXPRUNARY;
  c->op   = TBAND;
  c->type = mkpointertype(e->type, e->qual);
  c->base = e;
  c       = eval(c);
  a       = c->kind == EXPRBINARY ? c->u.binary.l : c;
  if (a->kind != EXPRUNARY || a->op != TBAND || a->base->kind != EXPRIDENT
      || a->base->u.ident.decl->kind != DECLOBJECT
      || a->base->u.ident.decl->u.obj.storage != SDSTATIC
      || a->base->u.ident.decl->value->kind & VALUE_EXTERN)
    return NULL;
  return asmconst(c);
}

/* the block of the operands is filled, the assembly run and the outputs
 * taken back. a label it jumped to is told by the last slot */
void
funcasm(struct func *f, const struct asmstmt *a)
{
  const struct asmoperand *op;
  struct lvalue           *out;
  struct block            *next;
  struct value            *block, *slot, *v, *addr;
  struct inst             *inst;
  struct type             *t;
  struct qbetype           qt;
  struct expr             *e;
  size_t                   i;

  block = funcslot(f, 8, 8 * (a->nop + 1));
  out   = xreallocarray(NULL, a->nop + 1, sizeof(*out));
  for (i = 0; i < a->nop; i++) {
    op = &a->op[i];
    e  = op->expr;
    t  = e->type;
    if (op->imm
        || (e->kind == EXPRIDENT && e->u.ident.decl->kind == DECLOBJECT && e->u.ident.decl->reg
            && e->u.ident.decl->linkage != LINKNONE))
      continue;
    slot = i ? funcinst(f, IADD, ptrclass, block, mkintconst(8 * i)) : block;
    if (op->mem) {
      if (e->lvalue && !e->decayed) {
        out[i] = funclval(f, e);
        if (out[i].bits.before || out[i].bits.after)
          error(&tok.loc, "a bit-field is not in memory of its own");
        addr = out[i].addr;
      } else if (e->decayed || t->kind == TYPESTRUCT || t->kind == TYPEUNION) {
        addr = funcexpr(f, e);
      } else {
        v    = funcexpr(f, e);
        addr = funcslot(f, t->align, t->size);
        funcstore(f, t, QUALNONE, (struct lvalue){.addr = addr}, v);
      }
      funcinst(f, ptrstore, 0, addr, slot);
      continue;
    }
    if (op->out) {
      out[i] = funclval(f, e);
      if (!op->in)
        continue;
      v = funcload(f, t, out[i]);
    } else {
      v = funcexpr(f, e);
    }
    if (t->kind == TYPESTRUCT || t->kind == TYPEUNION)
      funccopy(f, slot, v, t->size, t->align, false);
    else
      funcinst(f, qbetype(t).store, 0, v, slot);
  }

  /* in the order of the operands, right before what takes them */
  for (i = 0; i < a->nop; i++) {
    if (!a->op[i].defer)
      continue;
    e           = a->op[i].expr;
    out[i].addr = funcexpr(f, e);
    if (e->type->size < 8)
      out[i].addr = funcinst(f, IEXTSW, 'l', out[i].addr, NULL);
  }
  for (i = 0; i < a->nop; i++) {
    if (a->op[i].defer)
      funcinst(f, IASMARG, 0, out[i].addr, NULL);
  }

  funcinst(f, IASM, 0, block, NULL);
  inst       = ((struct inst **)f->end->insts.val)[f->end->insts.len / sizeof(inst) - 1];
  inst->code = memcpy(xmalloc(sizeof(*a)), a, sizeof(*a));

  for (i = 0; i < a->nop; i++) {
    op = &a->op[i];
    e  = op->expr;
    t  = e->type;
    if (!op->out || op->mem
        || (e->kind == EXPRIDENT && e->u.ident.decl->reg && e->u.ident.decl->linkage != LINKNONE))
      continue;
    slot = i ? funcinst(f, IADD, ptrclass, block, mkintconst(8 * i)) : block;
    if (t->kind == TYPESTRUCT || t->kind == TYPEUNION) {
      funccopy(f, out[i].addr, slot, t->size, t->align, out[i].vol);
      continue;
    }
    if (op->flag) {
      /* set writes one byte */
      if (!(t->prop & PROPINT) && t->kind != TYPEPOINTER)
        error(&tok.loc, "a flag is put in an integer");
      v = funcinst(f, ILOADUB, 'w', slot, NULL);
      if (t->size == 8)
        v = funcinst(f, IEXTUW, 'l', v, NULL);
    } else {
      qt = qbetype(t);
      v  = funcinst(f, qt.load, qt.base, slot, NULL);
    }
    funcstore(f, t, e->qual, out[i], v);
  }

  if (a->nlabel) {
    slot = funcinst(f, IADD, ptrclass, block, mkintconst(8 * a->nop));
    v    = funcinst(f, ILOADW, 'w', slot, NULL);
    for (i = 0; i < a->nlabel; i++) {
      next = mkblock("asm_next");
      funcjnz(f, funcinst(f, ICEQW, 'w', v, mkintconst(i + 1)), NULL, a->label[i], next);
      funclabel(f, next);
    }
  }
  free(out);
}

/* the values of op in a block, each stored as its store says, then the template, whose operands
 * spec describes. what an output register is left with is in its place in the block, which is
 * returned */
struct value *
funcasmblock(
    struct func         *f,
    const char          *tmpl,
    const char          *spec,
    const char          *clobbers,
    struct value *const *op,
    const enum instkind *store,
    size_t               n
)
{
  struct asmstmt *a     = xmalloc(sizeof(*a));
  struct value   *block = funcslot(f, 8, 8 * (n + 1)), *slot;
  struct inst    *inst;
  size_t          i;

  for (i = 0; i < n; i++) {
    slot = i ? funcinst(f, IADD, ptrclass, block, mkintconst(8 * i)) : block;
    funcinst(f, store[i], 0, op[i], slot);
  }
  *a = (struct asmstmt){.tmpl = (char *)tmpl, .spec = (char *)spec, .clobbers = (char *)clobbers};
  funcinst(f, IASM, 0, block, NULL);
  inst       = ((struct inst **)f->end->insts.val)[f->end->insts.len / sizeof(inst) - 1];
  inst->code = a;
  return block;
}

/* a template whose n operands are the addresses op, each under the constraint letter c */
static void
asmaddresses(
    struct func         *f,
    char                 c,
    const char          *tmpl,
    const char          *clobbers,
    struct value *const *op,
    size_t               n
)
{
  struct array  spec = {0};
  enum instkind store[8];
  size_t        i;

  assert(n <= countof(store));
  for (i = 0; i < n; i++) {
    char one[] = {';', c, ':', '8'};

    store[i] = ptrstore;
    arrayaddbuf(&spec, i ? one : one + 1, i ? 4 : 3);
  }
  arrayaddbuf(&spec, "", 1);
  funcasmblock(f, tmpl, spec.val, clobbers, op, store, n);
}

/* a template whose operands are the memory at the addresses of op */
void
funcasmops(
    struct func *f, const char *tmpl, const char *clobbers, struct value *const *op, size_t n
)
{
  asmaddresses(f, 'm', tmpl, clobbers, op, n);
}

/* a template whose operands are the addresses op in registers, which it reaches memory through
 * itself */
void
funcasmregs(
    struct func *f, const char *tmpl, const char *clobbers, struct value *const *op, size_t n
)
{
  asmaddresses(f, 'r', tmpl, clobbers, op, n);
}

/* __builtin_memcpy and __builtin_memset of a known size, as loads and stores
 * of up to eight bytes. the addresses need not be aligned */
static struct value *
memoryinline(struct func *f, struct expr *e)
{
  static const enum instkind load[] = {
      [1] = ILOADUB,
      [2] = ILOADUH,
      [4] = ILOADW,
      [8] = ILOADL,
  };
  static const enum instkind store[] = {
      [1] = ISTOREB,
      [2] = ISTOREH,
      [4] = ISTOREW,
      [8] = ISTOREL,
  };
  int                copy = e->u.builtin.kind == BUILTINMEMCPY;
  unsigned long long n    = e->u.builtin.val2->u.constant.u, i;
  uint64_t           fill = 0;
  struct value      *dst, *src = NULL, *at, *v;
  unsigned           w;

  dst = funcexpr(f, e->base);
  if (copy)
    src = funcexpr(f, e->u.builtin.val);
  else
    fill = (e->u.builtin.val->u.constant.u & 0xff) * UINT64_C(0x0101010101010101);
  for (i = 0; i < n; i += w) {
    for (w = 8; w > n - i; w >>= 1)
      ;
    if (copy) {
      at = i ? funcinst(f, IADD, ptrclass, src, mkintconst(i)) : src;
      v  = funcinst(f, load[w], w == 8 ? 'l' : 'w', at, NULL);
    } else {
      v = mkintconst(w == 8 ? fill : fill & ((UINT64_C(1) << 8 * w) - 1));
    }
    at = i ? funcinst(f, IADD, ptrclass, dst, mkintconst(i)) : dst;
    funcinst(f, store[w], 0, v, at);
  }
  return dst;
}

/* the function a call names, when it names one */
static const struct decl *
callee(const struct expr *e)
{
  e = e->base;
  if (e->kind != EXPRUNARY || e->op != TBAND || e->base->kind != EXPRIDENT
      || e->base->u.ident.decl->kind != DECLFUNC)
    return NULL;
  return e->base->u.ident.decl;
}

/* an atomic object of 1, 2, 4 or 8 bytes is moved by an instruction, as the unsigned integer of its
 * bits where it is no integer itself. any other takes libccrt, which locks
 * (shared/libccrt/atomic.c) */
static struct type *
atomicbits(const struct type *t)
{
  switch (t->size) {
    case 1:
      return &typeuchar;
    case 2:
      return &typeushort;
    case 4:
      return &typeuint;
    case 8:
      return &typeullong;
    default:
      return NULL;
  }
}

static bool
atomicword(const struct type *t)
{
  return t->kind == TYPEPOINTER || ((t->prop & PROPINT) && atomicbits(t));
}

/* a call of the lock based __atomic_NAME(size, objects.., orders of seq_cst) */
static struct value *
atomiccall(
    struct func *f,
    const char  *name,
    int class,
    struct type   *t,
    struct value **at,
    int            n,
    int            orders
)
{
  struct value *r = funcinst(f, ICALL, class, mkextfn(name), NULL);
  int           i;

  funcinst(f, IARG, ptrclass, mkintconst(t->size), NULL);
  for (i = 0; i < n; i++)
    funcinst(f, IARG, ptrclass, at[i], NULL);
  for (i = 0; i < orders; i++)
    funcinst(f, IARG, 'w', mkintconst(5), NULL);
  return r;
}

/* v of type t in memory of its own */
static struct value *
atomickeep(struct func *f, struct type *t, struct value *v)
{
  struct value *slot = funcslot(f, t->align < 8 ? 8 : t->align, t->size);

  funcstore(f, t, QUALNONE, (struct lvalue){.addr = slot}, v);
  return slot;
}

static struct value *
atomicread(struct func *f, struct type *t, struct value *obj)
{
  struct type  *bits = atomicbits(t);
  struct value *slot;

  if (atomicword(t))
    return atomicop(f, BUILTINATOMICLOAD, t, obj, NULL, NULL);
  slot = funcslot(f, t->align < 8 ? 8 : t->align, t->size);
  if (bits)
    funcstore(
        f,
        bits,
        QUALNONE,
        (struct lvalue){.addr = slot},
        atomicop(f, BUILTINATOMICLOAD, bits, obj, NULL, NULL)
    );
  else
    atomiccall(f, "__atomic_load", 0, t, (struct value *[]){obj, slot}, 2, 1);
  return funcload(f, t, (struct lvalue){.addr = slot});
}

static void
atomicwrite(struct func *f, struct type *t, struct value *obj, struct value *v)
{
  struct type  *bits = atomicbits(t);
  struct value *slot;

  if (atomicword(t)) {
    atomicop(f, BUILTINATOMICSTORE, t, obj, v, NULL);
    return;
  }
  slot = atomickeep(f, t, v);
  if (bits)
    atomicop(
        f, BUILTINATOMICSTORE, bits, obj, funcload(f, bits, (struct lvalue){.addr = slot}), NULL
    );
  else
    atomiccall(f, "__atomic_store", 0, t, (struct value *[]){obj, slot}, 2, 1);
}

static struct value *
atomicswap(struct func *f, struct type *t, struct value *obj, struct value *v)
{
  struct type  *bits = atomicbits(t);
  struct value *slot, *out;

  if (atomicword(t))
    return atomicop(f, BUILTINATOMICEXCHANGE, t, obj, v, NULL);
  slot = atomickeep(f, t, v);
  out  = funcslot(f, t->align < 8 ? 8 : t->align, t->size);
  if (bits)
    funcstore(
        f,
        bits,
        QUALNONE,
        (struct lvalue){.addr = out},
        atomicop(
            f,
            BUILTINATOMICEXCHANGE,
            bits,
            obj,
            funcload(f, bits, (struct lvalue){.addr = slot}),
            NULL
        )
    );
  else
    atomiccall(f, "__atomic_exchange", 0, t, (struct value *[]){obj, slot, out}, 3, 1);
  return funcload(f, t, (struct lvalue){.addr = out});
}

/* writes desired at obj where what is there is what expected holds, comparing bytes, and else
 * copies what is there to expected. 1 where it wrote */
static struct value *
atomiccas(
    struct func *f, struct type *t, struct value *obj, struct value *expected, struct value *desired
)
{
  struct type  *bits = atomicbits(t);
  struct value *slot;

  if (atomicword(t))
    return atomicop(f, BUILTINATOMICCOMPAREEXCHANGE, t, obj, desired, expected);
  slot = atomickeep(f, t, desired);
  if (bits)
    return atomicop(
        f,
        BUILTINATOMICCOMPAREEXCHANGE,
        bits,
        obj,
        funcload(f, bits, (struct lvalue){.addr = slot}),
        expected
    );
  return atomiccall(
      f, "__atomic_compare_exchange", 'w', t, (struct value *[]){obj, expected, slot}, 3, 2
  );
}

static struct value *
funcatomic(struct func *f, struct expr *e)
{
  enum builtinkind kind = e->u.builtin.kind;
  struct type     *t    = e->base->type->base;
  struct value    *obj, *val = NULL, *expected = NULL, *r;

  obj = funcexpr(f, e->base);
  switch (kind) {
    case BUILTINSYNCBOOLCAS:
    case BUILTINSYNCVALCAS: {
      /* a compare-exchange takes the old value in memory, and leaves there the one it found */
      struct lvalue old = {.addr = funcslot(f, t->align, t->size)};

      funcstore(f, t, QUALNONE, old, funcexpr(f, e->u.builtin.val2));
      r = atomiccas(f, t, obj, old.addr, funcexpr(f, e->u.builtin.val));
      return kind == BUILTINSYNCBOOLCAS ? r : funcload(f, t, old);
    }
    case BUILTINATOMICUPDATE:
    case BUILTINATOMICUPDATEPOST: {
      struct lvalue old  = {.addr = funcslot(f, t->align, t->size)};
      struct block *loop = mkblock("atomic_update"), *done = mkblock("atomic_updated");

      funcstore(f, t, QUALNONE, old, atomicread(f, t, obj));
      funclabel(f, loop);
      e->u.builtin.val2->u.temp = funcload(f, t, old);
      r                         = funcexpr(f, e->u.builtin.val);
      funcjnz(f, atomiccas(f, t, obj, old.addr, r), NULL, done, loop);
      funclabel(f, done);
      return kind == BUILTINATOMICUPDATEPOST ? funcload(f, t, old) : r;
    }
    case BUILTINATOMICLOAD:
      return atomicread(f, t, obj);
    case BUILTINATOMICSTORE:
      atomicwrite(f, t, obj, funcexpr(f, e->u.builtin.val));
      return NULL;
    case BUILTINATOMICEXCHANGE:
      return atomicswap(f, t, obj, funcexpr(f, e->u.builtin.val));
    case BUILTINATOMICCOMPAREEXCHANGE:
      expected = funcexpr(f, e->u.builtin.val2);
      return atomiccas(f, t, obj, expected, funcexpr(f, e->u.builtin.val));
    default:
      val = funcexpr(f, e->u.builtin.val);
      return atomicop(f, kind, t, obj, val, NULL);
  }
}

/* whether working a value out does nothing but give it */
static bool
silent(const struct expr *e)
{
  switch (e->kind) {
    case EXPRCONST:
      return true;
    case EXPRIDENT:
      return !(e->qual & QUALVOLATILE);
    case EXPRCAST:
      return silent(e->base);
    case EXPRUNARY:
      if (e->op == TBAND)
        return e->base->kind == EXPRIDENT || e->base->kind == EXPRSTRING;
      return e->op != TMUL && silent(e->base);
    default:
      return false;
  }
}

/* l op r, of operands of the type t, giving one of the type result. count is the type of r, which
 * in a shift is not t */
static struct value *
funcoperate(
    struct func   *f,
    enum tokenkind op,
    struct type   *t,
    struct type   *result,
    struct type   *count,
    struct value  *l,
    struct value  *r
)
{
  struct value *v;

  if (t->kind == TYPEINT128) {
    /* qbe has no 128-bit register or op of its own, so a value
     * of this type always lives in memory (l/r are addresses,
     * see funcload/funcstore) and arithmetic works a word at a
     * time. add/sub need a carry/borrow between the low and high
     * words: (lo <u lo_a) after an add can only be true if the
     * add wrapped past 2**64, the standard software-carry trick
     * given no carry flag is reachable from qbe ir. multiply and
     * divide call out to shared/libccrt (see funcmul128/
     * funcdiv128) */
    struct int128parts a, b;
    struct value      *lo, *hi, *carry;
    if (op == TSHL || op == TSHR) {
      /* the shift count keeps its own promoted type rather than
       * converting to match the shifted operand (c's own rule
       * for shift operators), so r here is a plain scalar, never
       * a __int128 address like every other operand below */
      struct type  *rt = count;
      struct value *n  = r;
      if (rt->kind == TYPEINT128)
        n = load128(f, r).lo;
      else if (rt->size < 8)
        n = funcinst(f, rt->u.arith.issigned ? IEXTSW : IEXTUW, 'l', r, NULL);
      return funcshift128(f, t, l, n, op == TSHL);
    }
    a = load128(f, l);
    b = load128(f, r);
    switch (op) {
      case TADD:
        lo    = funcinst(f, IADD, 'l', a.lo, b.lo);
        carry = funcinst(f, ICULTL, 'l', lo, a.lo);
        hi    = funcinst(f, IADD, 'l', funcinst(f, IADD, 'l', a.hi, b.hi), carry);
        break;
      case TSUB:
        carry = funcinst(f, ICULTL, 'l', a.lo, b.lo);
        lo    = funcinst(f, ISUB, 'l', a.lo, b.lo);
        hi    = funcinst(f, ISUB, 'l', funcinst(f, ISUB, 'l', a.hi, b.hi), carry);
        break;
      case TBAND:
        lo = funcinst(f, IAND, 'l', a.lo, b.lo);
        hi = funcinst(f, IAND, 'l', a.hi, b.hi);
        break;
      case TBOR:
        lo = funcinst(f, IOR, 'l', a.lo, b.lo);
        hi = funcinst(f, IOR, 'l', a.hi, b.hi);
        break;
      case TXOR:
        lo = funcinst(f, IXOR, 'l', a.lo, b.lo);
        hi = funcinst(f, IXOR, 'l', a.hi, b.hi);
        break;
      case TMUL:
        return funcmul128(f, l, r);
      case TDIV:
        return funcdiv128(f, t, l, r, 0);
      case TMOD:
        return funcdiv128(f, t, l, r, 1);
      case TLESS:
      case TGREATER:
      case TLEQ:
      case TGEQ:
      case TEQL:
      case TNEQ: {
        /* result here is plain int (a comparison's own result
         * type), not __int128, so this returns a scalar boolean
         * directly instead of falling through to the store128 at
         * the end of this case, which every arithmetic operator
         * above shares */
        int              issigned = t->u.arith.issigned;
        struct int128cmp c;
        struct value    *res;
        switch (op) {
          case TLESS:
            res = cmp128(f, a, b, issigned).lt;
            break;
          case TGREATER:
            res = cmp128(f, b, a, issigned).lt;
            break;
          case TLEQ:
            c   = cmp128(f, b, a, issigned);
            res = funcinst(f, IXOR, 'l', c.lt, mkintconst(1));
            break;
          case TGEQ:
            c   = cmp128(f, a, b, issigned);
            res = funcinst(f, IXOR, 'l', c.lt, mkintconst(1));
            break;
          case TEQL:
            res = cmp128(f, a, b, issigned).eq;
            break;
          default: /* TNEQ */
            c   = cmp128(f, a, b, issigned);
            res = funcinst(f, IXOR, 'l', c.eq, mkintconst(1));
            break;
        }
        return funcinst(f, ICNEL, 'w', res, mkintconst(0));
      }
      default:
        error(&tok.loc, "this operator is not yet supported for __int128");
        return NULL;
    }
    return store128(f, lo, hi);
  }
  if (t->kind == TYPECOMPLEX) {
    /* complex addition and subtraction are componentwise, no
     * carry propagation of any kind needed between the real and
     * imaginary parts (unlike __int128's words above). multiply
     * and divide use the ordinary cross-term formulas, real
     * scalar mul/add/sub qbe already has, no new runtime or
     * branching needed. == and != (the only orderings c defines
     * for a complex type) compare both components and return a
     * plain int, so those return early instead of falling
     * through to the storecomplex every arithmetic operator above
     * shares */
    struct complexparts a, b;
    struct value       *re, *im;
    struct type        *part = t->base;
    int                 cls  = qbetype(part).base;
#define AT(o, x, y) funcarith(f, part, o, cls, x, y)
    a = loadcomplex(f, t, l);
    b = loadcomplex(f, t, r);
    switch (op) {
      case TADD:
        re = AT(TADD, a.re, b.re);
        im = AT(TADD, a.im, b.im);
        break;
      case TSUB:
        re = AT(TSUB, a.re, b.re);
        im = AT(TSUB, a.im, b.im);
        break;
      case TMUL:
        /* (a.re+a.im*i)(b.re+b.im*i) = (a.re*b.re - a.im*b.im) +
         * (a.re*b.im + a.im*b.re)*i */
        re = AT(TSUB, AT(TMUL, a.re, b.re), AT(TMUL, a.im, b.im));
        im = AT(TADD, AT(TMUL, a.re, b.im), AT(TMUL, a.im, b.re));
        break;
      case TDIV: {
        /* multiply num and denom by conj(b): denom becomes the
         * real scalar b.re^2+b.im^2, num becomes (a.re*b.re +
         * a.im*b.im) + (a.im*b.re - a.re*b.im)*i */
        struct value *denom = AT(TADD, AT(TMUL, b.re, b.re), AT(TMUL, b.im, b.im));
        struct value *numre = AT(TADD, AT(TMUL, a.re, b.re), AT(TMUL, a.im, b.im));
        struct value *numim = AT(TSUB, AT(TMUL, a.im, b.re), AT(TMUL, a.re, b.im));
        re                  = AT(TDIV, numre, denom);
        im                  = AT(TDIV, numim, denom);
        break;
      }
      case TEQL:
      case TNEQ: {
        struct value *req  = funcarith(f, part, TEQL, 'w', a.re, b.re);
        struct value *ieq  = funcarith(f, part, TEQL, 'w', a.im, b.im);
        struct value *both = funcinst(f, IAND, 'w', req, ieq);
        if (op == TNEQ)
          both = funcinst(f, IXOR, 'w', both, mkintconst(1));
        return funcinst(f, ICNEW, 'w', both, mkintconst(0));
      }
      default:
        error(&tok.loc, "this operator is not yet supported for complex types");
        return NULL;
    }
#undef AT
    return storecomplex(f, t, re, im);
  }
  v = funcarith(f, t, op, qbetype(result).base, l, r);
  if (t->kind == TYPEBITINT)
    v = funcbits(f, t, v, (struct bitfield){0});
  return v;
}

struct value *
funcexpr(struct func *f, struct expr *e)
{
  struct decl  *d;
  struct value *l, *r = NULL, *v, **argvals;
  struct lvalue lval;
  struct expr  *arg;
  struct block *b[3];
  struct type  *t, *functype;
  size_t        i;

  calcvla(f, e->type);
  switch (e->kind) {
    case EXPRSTMT:
      if (!e->u.stmt.start)
        error(&tok.loc, "a statement expression is evaluated in two places");
      funclabel(f, e->u.stmt.start);
      f->end          = e->u.stmt.end;
      e->u.stmt.start = NULL;
      return e->u.stmt.value;
    case EXPRIDENT:
      d = e->u.ident.decl;
      /* the one register that is read by name, as a kernel reads it */
      if (d->kind == DECLOBJECT && d->reg && d->linkage != LINKNONE && stackpointer(d->asmname))
        return funcinst(f, ISTACKPTR, ptrclass, NULL, NULL);
      wholeobject(d);
      switch (d->kind) {
        case DECLOBJECT:
          return funcload(
              f,
              e->type,
              (struct lvalue){
                  .addr   = d->value,
                  .vol    = e->qual & QUALVOLATILE,
                  .atomic = (e->qual & QUALATOMIC) != 0,
              }
          );
        case DECLCONST:
          return d->value;
        default:
          fatal("unimplemented declaration kind %d", d->kind);
      }
      break;
    case EXPRCONST:
      t = e->type;
      if (t->kind == TYPEINT128)
        return store128(f, mkintconst(e->u.constant.w.u), mkintconst(e->u.constant.w.hi));
      if (t->kind == TYPEFLOAT128)
        return store128(f, mkintconst(e->u.constant.q.lo), mkintconst(e->u.constant.q.hi));
      if (t->prop & PROPINT || t->kind == TYPEPOINTER || t->kind == TYPENULLPTR)
        return mkintconst(e->u.constant.u);
      assert(t->prop & PROPFLOAT);
      if (isx87(t))
        return x87constant(f, e->u.constant.f);
      return mkfltconst(t->size == 4 ? VALUE_FLTCONST : VALUE_DBLCONST, e->u.constant.f);
    case EXPRBITFIELD:
    case EXPRCOMPOUND:
      lval = funclval(f, e);
      return funcload(f, e->type, lval);
    case EXPRINCDEC:
      lval = funclval(f, e->base);
      /* an atomic object is read by the fetch below, once */
      if (!lval.atomic)
        l = funcload(f, e->base->type, lval);
      t = e->type;
      /* held by address, so the old value of a postfix step is a copy made before the store */
      if (e->u.incdec.post && !lval.atomic)
        l = funckeep(f, e->base->type, l);
      if (t->kind == TYPEPOINTER) {
        if (isvla(t->base)) {
          r = t->base->u.array.size;
        } else {
          /* ++ and -- step a pointer to void or to a function by one */
          r = mkintconst(t->base->size ? t->base->size : 1);
        }
      } else if (t->kind == TYPEINT128 || t->kind == TYPEFLOAT128 || t->kind == TYPECOMPLEX) {
        r = funcconvert(f, t, &typeint, mkintconst(1));
      } else if (t->prop & PROPINT) {
        r = mkintconst(1);
      } else if (t->prop & PROPFLOAT) {
        r = isx87(t) ? x87constant(f, 1)
                     : mkfltconst(t->size == 4 ? VALUE_FLTCONST : VALUE_DBLCONST, 1);
      } else {
        fatal("not a scalar");
      }
      /* one fetch, so no other thread's step is lost: post is the old value, pre the new */
      if (lval.atomic) {
        l = atomicop(
            f, e->op == TINC ? BUILTINATOMICFETCHADD : BUILTINATOMICFETCHSUB, t, lval.addr, r, NULL
        );
        if (e->u.incdec.post)
          return l;
        return funcarith(f, t, e->op == TINC ? TADD : TSUB, qbetype(t).base, l, r);
      }
      /* a pointer steps by its size, as an integer of its width */
      {
        struct type *stepped = t->kind == TYPEPOINTER ? &typeulong : t;

        v = funcoperate(f, e->op == TINC ? TADD : TSUB, stepped, t, stepped, l, r);
      }
      v = funcstore(f, e->type, e->qual, lval, v);
      return e->u.incdec.post ? l : v;
    case EXPRCALL:
      d = (struct decl *)callee(e);
      /* an address nothing reads is not named, or the object it is of has to be written and what
       * that refers to linked in */
      if (d && d->u.func.isempty) {
        for (arg = e->u.call.args; arg; arg = arg->next)
          if (!silent(arg))
            funcexpr(f, arg);
        return NULL;
      }
      argvals = xreallocarray(NULL, e->u.call.nargs, sizeof(argvals[0]));
      for (arg = e->u.call.args, i = 0; arg; arg = arg->next, ++i) {
        emittype(arg->type);
        if (d && i < 64 && d->u.func.ignored >> i & 1 && arg->type->kind == TYPEPOINTER
            && silent(arg))
          argvals[i] = mkintconst(0);
        else
          argvals[i] = funcexpr(f, arg);
      }
      t = e->type;
      emittype(t);
      r = NULL;
      if (pairreturned(t)) {
        /* made ahead of the call, which nothing may part from its arguments */
        r = funcslot(f, t->align, t->size);
        v = funcinst(f, ICALL, 'l', funcexpr(f, e->base), NULL);
      } else {
        v = funcinst(f, ICALL, qbetype(t).base, funcexpr(f, e->base), t->value);
      }
      functype = e->base->type->base;
      if (functype->u.func.msabi)
        funcinst(f, IMSABI, 0, NULL, NULL);
      if (functype->u.func.regparm)
        funcinst(f, IREGPARM, 0, mkintconst(functype->u.func.regparm - 1), NULL);
      for (arg = e->u.call.args, i = 0; arg; arg = arg->next, ++i) {
        if (functype->u.func.isvararg && i == functype->u.func.nparam)
          funcinst(f, IVARARG, 0, NULL, NULL);
        t = arg->type;
        funcinst(f, IARG, qbetype(t).base, argvals[i], t->value);
      }
      if (functype->u.func.noproto && targ->countsvec)
        funcinst(f, IVARARG, 0, NULL, NULL);
      if (r) {
        funcinst(f, ISTOREL, 0, v, r);
        v = r;
      }
      if (d && d->u.func.isnoreturn)
        funchlt(f);
      return v;
    case EXPRUNARY:
      switch (e->op) {
        case TBAND:
          lval = funclval(f, e->base);
          return lval.addr;
        case TMUL:
          r = funcexpr(f, e->base);
          return funcload(
              f,
              e->type,
              (struct lvalue){
                  .addr   = r,
                  .vol    = e->qual & QUALVOLATILE,
                  .atomic = (e->qual & QUALATOMIC) != 0,
              }
          );
        case TSUB:
          r = funcexpr(f, e->base);
          if (e->type->kind == TYPEINT128) {
            /* two's complement negation, same borrow logic as
             * TSUB's binary case with lo_a/hi_a fixed at zero */
            struct int128parts a;
            struct value      *lo, *hi, *carry;
            a     = load128(f, r);
            carry = funcinst(f, ICULTL, 'l', mkintconst(0), a.lo);
            lo    = funcinst(f, ISUB, 'l', mkintconst(0), a.lo);
            hi    = funcinst(f, ISUB, 'l', funcinst(f, ISUB, 'l', mkintconst(0), a.hi), carry);
            return store128(f, lo, hi);
          }
          if (e->type->kind == TYPEVECTOR)
            return funcvectorneg(f, e->type, r);
          if (e->type->kind == TYPECOMPLEX) {
            struct complexparts a;
            a = loadcomplex(f, e->type, r);
            return storecomplex(
                f, e->type, funcneg(f, e->type->base, a.re), funcneg(f, e->type->base, a.im)
            );
          }
          return funcneg(f, e->type, r);
        default:
          break;
      }
      fatal("internal error; unknown unary expression");
      break;
    case EXPRCAST:
      if (e->toeval)
        funcexpr(f, e->toeval);
      l = funcexpr(f, e->base);
      return funcconvert(f, e->type, e->base->type, l);
    case EXPRBINARY:
      if (e->op == TLOR || e->op == TLAND) {
        b[0] = mkblock("logic_true");
        b[1] = mkblock("logic_false");
        b[2] = mkblock("logic_join");

        funcbranch(f, e, b[0], b[1]);
        funclabel(f, b[0]);
        funcjmp(f, b[2]);
        funclabel(f, b[1]);

        b[2]->phi.class  = 'w';
        b[2]->phi.blk[0] = b[0];
        b[2]->phi.val[0] = mkintconst(1);
        b[2]->phi.blk[1] = b[1];
        b[2]->phi.val[1] = mkintconst(0);
        functemp(f, &b[2]->phi.res);
        funclabel(f, b[2]);

        return &b[2]->phi.res;
      }
      if (e->u.binary.l->type->kind == TYPEVECTOR || e->u.binary.r->type->kind == TYPEVECTOR)
        return funcvectorbinary(f, e);
      l = funcexpr(f, e->u.binary.l);
      r = funcexpr(f, e->u.binary.r);
      t = e->u.binary.l->type;
      if (t->kind == TYPEPOINTER)
        t = &typeulong;
      return funcoperate(f, e->op, t, e->type, e->u.binary.r->type, l, r);
    case EXPRCOND:
      b[0] = mkblock("cond_true");
      b[1] = mkblock("cond_false");
      b[2] = mkblock("cond_join");

      v = funcbranch(f, e->base, b[0], b[1]);

      funclabel(f, b[0]);
      if (e->u.cond.t != e->base)
        v = funcexpr(f, e->u.cond.t);
      b[2]->phi.val[0] = funcconvert(f, e->type, e->u.cond.t->type, v);
      b[2]->phi.blk[0] = funcopen(f);
      funcjmp(f, b[2]);

      funclabel(f, b[1]);
      v                = funcexpr(f, e->u.cond.f);
      b[2]->phi.val[1] = funcconvert(f, e->type, e->u.cond.f->type, v);
      b[2]->phi.blk[1] = funcopen(f);

      funclabel(f, b[2]);
      if (e->type == &typevoid)
        return NULL;
      functemp(f, &b[2]->phi.res);
      b[2]->phi.class = qbetype(e->type).base;
      return &b[2]->phi.res;
    case EXPRASSIGN:
      r = funcexpr(f, e->u.assign.r);
      if (e->u.assign.l->kind == EXPRTEMP) {
        e->u.assign.l->u.temp = r;
      } else {
        lval = funclval(f, e->u.assign.l);
        r    = funcstore(f, e->u.assign.l->type, e->u.assign.l->qual, lval, r);
      }
      return r;
    case EXPRCOMMA:
      for (e = e->base; e->next; e = e->next)
        funcexpr(f, e);
      return funcexpr(f, e);
    case EXPRBUILTIN:
      switch (e->u.builtin.kind) {
        case BUILTINMEMCPY:
        case BUILTINMEMSET:
          return memoryinline(f, e);
        case BUILTINCLEARCACHE:
          l = funcexpr(f, e->base);
          r = funcexpr(f, e->u.builtin.val);
          if (!targ->coherenticache)
            runtimecall(f, "__clear_cache", &typevoid, &typeulong, l, &typeulong, r);
          return NULL;
        case BUILTINCOPYSIGNQ: {
          struct int128parts x, y;

          x    = load128(f, funcexpr(f, e->base));
          y    = load128(f, funcexpr(f, e->u.builtin.val));
          x.hi = funcinst(f, IAND, 'l', x.hi, mkintconst(~0ull >> 1));
          return store128(
              f,
              x.lo,
              funcinst(f, IOR, 'l', x.hi, funcinst(f, IAND, 'l', y.hi, mkintconst(1ull << 63)))
          );
        }
        case BUILTINCOMPLEX:
          l = funcexpr(f, e->base);
          r = funcexpr(f, e->u.builtin.val);
          return storecomplex(f, e->type, l, r);
        case BUILTINCONSTANTP:
          l = funcexpr(f, e->base);
          return funcinst(f, IISCON, qbetype(e->base->type).base, l, NULL);
        case BUILTINVASTART:
          l = funcexpr(f, e->base);
          funcinst(f, IVASTART, 0, l, NULL);
          break;
        case BUILTINVAARG:
          if (e->toeval)
            funcexpr(f, e->toeval);
          /* what calls pass as an aggregate type is fetched as one, which
           * gives its address */
          emittype(e->type);
          if (!e->type->value && !(e->type->prop & PROPSCALAR))
            error(&tok.loc, "va_arg cannot fetch this type");
          l = funcexpr(f, e->base);
          return funcinst(f, IVAARG, qbetype(e->type).base, l, e->type->value);
        case BUILTINFRAMEADDRESS:
        case BUILTINRETURNADDRESS: {
          unsigned long long level = e->u.builtin.val->u.constant.u;

          /* a frame begins with that of the caller, then the return address */
          l = funcinst(f, IFRAME, ptrclass, NULL, NULL);
          while (level--)
            l = funcinst(f, ptrload, ptrclass, l, NULL);
          if (e->u.builtin.kind == BUILTINRETURNADDRESS) {
            r = funcinst(f, IADD, ptrclass, l, mkintconst(ptrbytes));
            l = funcinst(f, ptrload, ptrclass, r, NULL);
          }
          return l;
        }
        case BUILTINALLOCA:
          l = funcexpr(f, e->base);
          return funcinst(f, IALLOC16, ptrclass, l, NULL);
        case BUILTINCLZ:
        case BUILTINCTZ:
        case BUILTINFFS:
        case BUILTINCLRSB:
        case BUILTINPOPCOUNT:
        case BUILTINPARITY:
        case BUILTINBSWAP:
          return funcbitop(f, e->u.builtin.kind, e->base->type->size * 8, funcexpr(f, e->base));
        case BUILTINSIGNALFENCE:
          funcasmops(f, "", "memory", NULL, 0);
          return NULL;
        case BUILTINTHREADFENCE:
          funcasmops(f, targ->fence, "memory", NULL, 0);
          return NULL;
        case BUILTINPAUSE:
          funcasmops(f, targ->pause, "memory", NULL, 0);
          return NULL;
        case BUILTINUNREACHABLE:
          funchlt(f);
          return NULL;
        case BUILTINATOMICLOAD:
        case BUILTINATOMICSTORE:
        case BUILTINATOMICEXCHANGE:
        case BUILTINATOMICCOMPAREEXCHANGE:
        case BUILTINATOMICFETCHADD:
        case BUILTINATOMICFETCHSUB:
        case BUILTINATOMICFETCHAND:
        case BUILTINATOMICFETCHOR:
        case BUILTINATOMICFETCHXOR:
        case BUILTINATOMICFETCHNAND:
        case BUILTINATOMICUPDATE:
        case BUILTINATOMICUPDATEPOST:
        case BUILTINSYNCBOOLCAS:
        case BUILTINSYNCVALCAS:
          return funcatomic(f, e);
        default:
          fatal("internal error: unimplemented builtin");
      }
      return NULL;
    case EXPRTEMP:
      assert(e->u.temp);
      return e->u.temp;
    case EXPRSIZEOF:
      t = e->u.szof.type;
      assert(t->kind == TYPEARRAY);
      calcvla(f, t);
      /* if the sizeof operand has VLA type, we must evaluate it */
      if (e->base)
        funcexpr(f, e->base);
      return t->u.array.size;
    default:
      break;
  }
  fatal("unimplemented expression %d", e->kind);
  return NULL;
}

static void
zero(
    struct func       *func,
    struct value      *addr,
    int                align,
    unsigned long long offset,
    unsigned long long end
)
{
  static const enum instkind store[] = {
      [1] = ISTOREB,
      [2] = ISTOREH,
      [4] = ISTOREW,
      [8] = ISTOREL,
  };
  static struct value z = {.kind = VALUE_INTCONST};
  struct value       *tmp;
  int                 a = 1;

  /* no store is wider, whatever the object asks to be aligned to */
  if (align > 8)
    align = 8;
  while (offset < end) {
    if ((align - (offset & (align - 1))) & a) {
      tmp = offset ? funcinst(func, IADD, ptrclass, addr, mkintconst(offset)) : addr;
      funcinst(func, store[a], 0, &z, tmp);
      offset += a;
    }
    if (a < align)
      a <<= 1;
  }
}

/* all of an object, by memset where the stores would be many */
static void
zeroobject(struct func *f, struct decl *d)
{
  if (d->type->prop & PROPVM)
    error(&tok.loc, "a variable length array cannot be zeroed yet");
  if (d->type->size <= 128) {
    zero(f, d->value, d->type->align, 0, d->type->size);
    return;
  }
  funcinst(f, ICALL, ptrclass, mkextfn("memset"), NULL);
  funcinst(f, IARG, ptrclass, d->value, NULL);
  funcinst(f, IARG, 'w', mkintconst(0), NULL);
  funcinst(f, IARG, ptrclass, mkintconst(d->type->size), NULL);
}

void
funcinit(struct func *func, struct decl *d, struct init *init, bool hasinit)
{
  struct lvalue      dst = {0};
  struct value      *src, *v;
  unsigned long long offset = 0, max = 0;
  size_t             i, w;

  if (!d->value)
    funcalloc(func, d);
  if (!hasinit) {
    if (autozero)
      zeroobject(func, d);
    return;
  }
  for (; init; init = init->next) {
    if (init->end > d->type->size)
      error(&tok.loc, "a flexible array member is initialized only in a static object");
    zero(func, d->value, d->type->align, offset, init->start);
    dst.bits = init->bits;
    if (init->expr->kind == EXPRSTRING) {
      w = init->expr->type->base->size;
      for (i = 0; i < init->expr->u.string.size && i * w < init->end - init->start; ++i) {
        v        = mkintconst(init->start + i * w);
        dst.addr = funcinst(func, IADD, ptrclass, d->value, v);
        switch (w) {
          case 1:
            v = mkintconst(((unsigned char *)init->expr->u.string.data)[i]);
            break;
          case 2:
            v = mkintconst(((uint_least16_t *)init->expr->u.string.data)[i]);
            break;
          case 4:
            v = mkintconst(((uint_least32_t *)init->expr->u.string.data)[i]);
            break;
        }
        funcstore(func, init->expr->type->base, QUALNONE, dst, v);
      }
      offset = init->start + i * w;
    } else {
      if (offset < init->end && (dst.bits.before || dst.bits.after))
        zero(func, d->value, d->type->align, offset, init->end);
      dst.addr = d->value;
      /*
       * qbe's memopt does not eliminate the store for ptr + 0,
       * so only emit the add if the offset is non-zero
       */
      if (init->start > 0)
        dst.addr = funcinst(func, IADD, ptrclass, dst.addr, mkintconst(init->start));
      {
        struct init *first = init->of ? init->of : init;

        if (!first->value)
          first->value = funcexpr(func, init->expr);
        src = first->value;
      }
      funcstore(func, init->expr->type, QUALNONE, dst, src);
      offset = init->end;
    }
    if (max < offset)
      max = offset;
  }
  zero(func, d->value, d->type->align, max, d->type->size);
}

static void
casesearch(
    struct func *f,
    int class,
    struct value      *v,
    struct switchcase *c,
    struct block      *defaultlabel,
    unsigned long long min,
    unsigned long long max
)
{
  struct value *res, *key;
  struct block *label[3];

  if (!c) {
    funcjmp(f, defaultlabel);
    return;
  }
  if (c->node.key < min || c->last > max)
    error(&tok.loc, "case ranges overlap");
  if (c->node.key == min && c->last == max) {
    funcjmp(f, c->body);
    return;
  }
  label[0] = mkblock("switch_ne");
  label[1] = mkblock("switch_lt");
  label[2] = mkblock("switch_gt");

  key = mkintconst(c->node.key);
  if (c->last == c->node.key) {
    res = funcinst(f, class == 'w' ? ICEQW : ICEQL, 'w', v, key);
  } else {
    /* in the range when the distance from its first value is */
    res = funcinst(f, ISUB, class, v, key);
    res = funcinst(f, class == 'w' ? ICULEW : ICULEL, 'w', res, mkintconst(c->last - c->node.key));
  }
  funcjnz(f, res, NULL, c->body, label[0]);
  funclabel(f, label[0]);
  res = funcinst(f, class == 'w' ? ICULTW : ICULTL, 'w', v, key);
  funcjnz(f, res, NULL, label[1], label[2]);
  funclabel(f, label[1]);
  casesearch(f, class, v, c->node.child[0], defaultlabel, min, c->node.key - 1);
  funclabel(f, label[2]);
  casesearch(f, class, v, c->node.child[1], defaultlabel, c->last + 1, max);
}

void
funcswitch(struct func *f, struct value *v, struct switchcases *c, struct block *defaultlabel)
{
  if (c->type->kind == TYPEINT128) {
    /* v is where the value is: it is one of the labels only when its high word extends its low one
     */
    struct int128parts p     = load128(f, v);
    struct block      *whole = mkblock("switch_low");
    struct value      *high;

    high = c->type->u.arith.issigned ? funcinst(f, ISAR, 'l', p.lo, mkintconst(63)) : mkintconst(0);
    funcjnz(f, funcinst(f, ICEQL, 'w', p.hi, high), NULL, whole, defaultlabel);
    funclabel(f, whole);
    v = p.lo;
  }
  casesearch(f, qbetype(c->type).base, v, c->root, defaultlabel, 0, -1);
}

/* emit */

static bool
isreferenced(const char *name)
{
  struct mapkey k;
  size_t        i;

  if (!referenced.len)
    return false;
  mapkey(&k, name, strlen(name));
  return mapget(&referenced, &k, &i) != NULL;
}

static void
reference(const char *name)
{
  struct mapkey k;
  size_t        i;

  if (!referenced.len)
    mapinit(&referenced, 64);
  mapkey(&k, name, strlen(name));
  if (mapput(&referenced, &k, &i))
    referenced.vals[i].p = (void *)name;
}

static void
mark(struct value *v)
{
  v->named = true;
  if (!v->id)
    reference(v->u.name);
}

static void
emitname(struct value *v)
{
  if ((v->kind & 0xf) == VALUE_GLOBAL)
    mark(v);
  static const char sigil[] = {
      [VALUE_TEMP]   = '%',
      [VALUE_GLOBAL] = '$',
      [VALUE_TYPE]   = ':',
      [VALUE_LABEL]  = '@',
  };
  int kind;

  kind = v->kind & 0xf;
  if ((size_t)kind >= countof(sigil) || !sigil[kind])
    fatal("invalid value");
  putchar(sigil[kind]);
  if (kind == VALUE_GLOBAL && v->id)
    fputs(".L", stdout);
  if (v->kind & VALUE_QUOTE)
    putchar('"');
  if (v->u.name)
    fputs(v->u.name, stdout);
  if (v->kind & VALUE_QUOTE)
    putchar('"');
  if (v->id)
    printf(".%u", v->id);
}

static void
emitvalue(struct value *v)
{
  switch (v->kind & 0xf) {
    case VALUE_INTCONST:
      printf("%llu", v->u.i);
      break;
    case VALUE_FLTCONST:
      printf("s_%.17g", v->u.f);
      break;
    case VALUE_DBLCONST:
      printf("d_%.17g", v->u.f);
      break;
    case VALUE_GLOBAL:
      if (v->kind & VALUE_EXTERN)
        fputs("extern ", stdout);
      if (v->kind & VALUE_THREAD)
        fputs("thread ", stdout);
      /* fallthrough */
    default:
      emitname(v);
      break;
  }
}

static void
emitclass(int class, struct value *v)
{
  if (v && v->kind == VALUE_TYPE)
    emitname(v);
  else if (class)
    putchar(class);
  else
    fatal("type has no QBE representation");
}

static unsigned emittypeid;

/* declares a synthetic two-word aggregate type for a value this
 * compiler represents as memory (an address) but qbe has no native
 * type for, __int128 (two 'l' words) and complex (two 's' or 'd'
 * words) so far. once qbe sees the declaration, its own aggregate-type
 * abi lowering classifies parameters and return values per the real
 * system v abi (register pair or stack/memory as the fields dictate)
 * exactly the way it already does for a real two-word struct, so
 * neither caller needs any abi classification code of its own */
static void
emitfieldtype(struct type *t, const char *name, const char *fields)
{
  t->value         = xmalloc(sizeof(*t->value));
  t->value->kind   = VALUE_TYPE;
  t->value->u.name = name;
  t->value->id     = ++emittypeid;
  fputs("type ", stdout);
  emitname(t->value);
  printf(" = { %s }\n", fields);
}

/* XXX: need to consider _alignas on struct members */
static void
emittype(struct type *t)
{
  struct member     *m, *other;
  struct type       *sub;
  unsigned long long off;

  if (t->value
      || (t->kind != TYPESTRUCT && t->kind != TYPEUNION && t->kind != TYPEINT128
          && t->kind != TYPECOMPLEX && t->kind != TYPEVECTOR && t->kind != TYPEFLOAT128
          && !isx87(t)))
    return;
  if (t->kind == TYPEVECTOR) {
    /* lanes of the element class, so that qbe classifies the vector as a struct of them */
    t->value         = xmalloc(sizeof(*t->value));
    t->value->kind   = VALUE_TYPE;
    t->value->u.name = "vector";
    t->value->id     = ++emittypeid;
    fputs("type ", stdout);
    emitname(t->value);
    printf(" = align %d vector { %c %llu }\n", t->align, qbetype(t->base).data, t->u.vec.lanes);
    return;
  }
  if (t->kind == TYPEINT128) {
    emitfieldtype(t, t->u.arith.issigned ? "i128" : "u128", "l, l");
    return;
  }
  if (isx87(t)) {
    emitfieldtype(t, "ldouble", "x");
    return;
  }
  if (t->kind == TYPEFLOAT128) {
    emitfieldtype(t, "float128", "q");
    return;
  }
  if (t->kind == TYPECOMPLEX) {
    if (isx87(t->base))
      emitfieldtype(t, "cldouble", "cx");
    else if (t->base == &typefloat)
      emitfieldtype(t, "cfloat", "s, s");
    else if (t->base->kind == TYPEFLOAT128) {
      /* of the two types, and not two q: llvm aligns the pair as it does any aggregate that holds
       * one */
      char fields[64];

      emittype(t->base);
      snprintf(
          fields,
          sizeof fields,
          ":float128.%u, :float128.%u",
          t->base->value->id,
          t->base->value->id
      );
      emitfieldtype(t, "cfloat128", fields);
    } else
      emitfieldtype(t, "cdouble", "d, d");
    return;
  }
  t->value         = xmalloc(sizeof(*t->value));
  t->value->kind   = VALUE_TYPE;
  t->value->u.name = t->u.structunion.tag;
  t->value->id     = ++emittypeid;
  for (m = t->u.structunion.members; m; m = m->next) {
    for (sub = m->type; sub->kind == TYPEARRAY; sub = sub->base)
      ;
    emittype(sub);
  }
  fputs("type ", stdout);
  emitname(t->value);
  if (t == targ->typevalist) {
    printf(" = align %d { %llu }\n", t->align, t->size);
    return;
  }
  fputs(" = { ", stdout);
  for (m = t->u.structunion.members, off = 0; m;) {
    if (t->kind == TYPESTRUCT) {
      /* look for a subsequent member with a larger storage
       * unit */
      for (other = m->next; other; other = other->next) {
        if (other->offset >= ALIGNUP(m->offset + 1, 8))
          break;
        if (other->offset <= m->offset)
          m = other;
      }
      off = m->offset + m->type->size;
    } else {
      fputs("{ ", stdout);
    }
    for (sub = m->type; sub->kind == TYPEARRAY; sub = sub->base)
      ;
    emitclass(qbetype(sub).data, sub->value);
    if (m->type->size > sub->size)
      printf(" %llu", m->type->size / sub->size);
    if (t->kind == TYPESTRUCT) {
      fputs(", ", stdout);
      /* skip subsequent members contained within the same
       * storage unit */
      do
        m = m->next;
      while (m && m->offset < off);
    } else {
      fputs(" } ", stdout);
      m = m->next;
    }
  }
  puts("}");
}

static struct inst **
emitinst(struct inst **instp, struct inst **instend)
{
  int          op, first;
  struct inst *inst = *instp;

  putchar('\t');
  assert(inst->kind < countof(instname));
  if (inst->res.kind) {
    emitvalue(&inst->res);
    fputs(" =", stdout);
    emitclass(inst->class, inst->arg[1]);
    putchar(' ');
  }
  if (inst->kind == IASM) {
    fputs("asm ", stdout);
    quoted(inst->code->tmpl);
    putchar(' ');
    quoted(inst->code->spec);
    putchar(' ');
    quoted(inst->code->clobbers);
    printf(" %zu, ", inst->code->nlabel);
    emitvalue(inst->arg[0]);
    putchar('\n');
    return instp + 1;
  }
  if (inst->vol)
    fputs("volatile ", stdout);
  fputs(instname[inst->kind], stdout);
  if (inst->arg[0]) {
    putchar(' ');
    emitvalue(inst->arg[0]);
  }
  ++instp;
  op = inst->kind;
  switch (op) {
    case ICALL:
      putchar('(');
      for (first = 1; instp != instend; ++instp) {
        inst = *instp;
        if (inst->kind != IARG && inst->kind != IVARARG && inst->kind != IMSABI
            && inst->kind != IREGPARM)
          break;
        if (first)
          first = 0;
        else
          fputs(", ", stdout);
        if (inst->kind == IREGPARM) {
          printf("regparm %llu", inst->arg[0]->u.i);
          continue;
        }
        if (inst->kind != IARG) {
          fputs(inst->kind == IMSABI ? "msabi" : "...", stdout);
          continue;
        }
        emitclass(inst->class, inst->arg[1]);
        putchar(' ');
        emitvalue(inst->arg[0]);
      }
      putchar(')');
      break;
    default:
      /* the type of vaarg was said with its result */
      if (inst->arg[1] && op != IVAARG) {
        fputs(", ", stdout);
        emitvalue(inst->arg[1]);
      }
  }
  putchar('\n');
  return instp;
}

static void
emitjump(struct jump *j)
{
  switch (j->kind) {
    case JUMP_NONE:
      break;
    case JUMP_RET:
      fputs("\tret", stdout);
      if (j->arg) {
        fputc(' ', stdout);
        emitvalue(j->arg);
      }
      putchar('\n');
      break;
    case JUMP_JMP:
      fputs("\tjmp ", stdout);
      emitname(&j->blk[0]->label);
      putchar('\n');
      break;
    case JUMP_JNZ:
      fputs("\tjnz ", stdout);
      emitvalue(j->arg);
      fputs(", ", stdout);
      emitname(&j->blk[0]->label);
      fputs(", ", stdout);
      emitname(&j->blk[1]->label);
      putchar('\n');
      break;
    case JUMP_HLT:
      fputs("\thlt\n", stdout);
      break;
    default:
      assert(0);
  }
}

bool functionsections, datasections;

/* what a definition holds, which is what says where it goes. a symbol with no definition is nowhere
 */
enum place { NOWHERE, TEXT, RODATA, RELRO, DATA, BSS, TDATA, TBSS };

/* a section a source names takes the flags of its contents, const meaning the same for all of them,
 * since two definitions of one section must agree */
static const struct {
  const char *section, *flags, *named;
} places[] = {
    [TEXT]   = {".text", "ax", "ax"},
    [RODATA] = {".rodata", "a", "a"},
    [RELRO]  = {".data.rel.ro", "aw", "a"},
    [DATA]   = {".data", "aw", "aw"},
    [BSS]    = {".bss", "aw", "aw"},
    [TDATA]  = {".tdata", "awT", "awT"},
    [TBSS]   = {".tbss", "awT", "awT"},
};

/* qbe has no word for it, so the assembler is told. only a definition is: a
 * name that is only declared would be asked of the linker */
static void
emitprotected(const struct decl *d)
{
  if (d->attrs & ATTRPROTECTED && d->linkage == LINKEXTERN)
    printf("asm \".protected %s\"\n", d->value->u.name);
}

/* what a definition or a symbol says of how it is placed and seen */
static void
emitlinkage(const struct decl *d, enum place place)
{
  const char *retain = d->attrs & ATTRRETAIN ? "R" : "";
  /* one the linker must keep, or may leave out, has a section of its own */
  bool own = *retain || (place == TEXT ? functionsections : datasections);

  if (place == NOWHERE)
    ;
  else if (d->section)
    printf("section \"%s\" \"%s%s\" ", d->section, places[place].named, retain);
  else if (own)
    printf(
        "section \"%s.%s%s.%u\" \"%s%s\" ",
        places[place].section,
        d->value->id ? ".L" : "",
        d->value->u.name ? d->value->u.name : "",
        d->value->id,
        places[place].flags,
        retain
    );
  else if (place == RODATA || place == RELRO)
    printf("section \"%s\" \"%s\" ", places[place].section, places[place].flags);
  if (d->attrs & ATTRWEAK)
    fputs("weak ", stdout);
  if (d->attrs & ATTRHIDDEN && d->linkage == LINKEXTERN)
    fputs("hidden ", stdout);
}

/* whether qbe may copy it into its callers, which every static function may
 * be. it is then written where it is defined, and qbe holds it back until
 * something is seen to need it */
static bool
copyable(const struct decl *d)
{
  if (d->attrs
      & (ATTRNOINLINE | ATTRWEAK | ATTRUSED | ATTRRETAIN | ATTRCONSTRUCTOR | ATTRDESTRUCTOR
         | ATTRALIAS))
    return false;
  return d->attrs & ATTRALWAYSINLINE || d->u.func.isinline || d->linkage == LINKINTERN;
}

static void
emitfunc(struct func *f, bool global)
{
  struct block *b;
  struct inst **inst, **instend;
  struct decl  *p;
  struct value *v;

  implicitreturn(f);
  emitprotected(f->decl);
  if (global)
    puts("export");
  emitlinkage(f->decl, TEXT);
  if (f->decl->attrs & ATTRNOGUARD)
    fputs("noguard ", stdout);
  if (f->type->u.func.msabi)
    fputs("msabi ", stdout);
  if (f->type->u.func.regparm)
    printf("regparm %d ", f->type->u.func.regparm - 1);
  if (copyable(f->decl)) {
    fputs(f->decl->attrs & ATTRALWAYSINLINE ? "alwaysinline " : "inline ", stdout);
    /* the name is defined by another object */
    if (f->decl->u.func.inlinedefn)
      fputs("extern ", stdout);
  }
  fputs("function ", stdout);
  if (f->type->base != &typevoid) {
    if (pairreturned(f->type->base))
      emitclass('l', NULL);
    else
      emitclass(qbetype(f->type->base).base, f->type->base->value);
    putchar(' ');
  }
  emitname(f->decl->value);
  putchar('(');
  for (p = f->type->u.func.params, v = f->paramtemps; p; p = p->next, ++v) {
    if (p != f->type->u.func.params)
      fputs(", ", stdout);
    emitclass(qbetype(p->type).base, p->type->value);
    putchar(' ');
    emitname(v);
  }
  if (f->type->u.func.isvararg) {
    if (f->type->u.func.params)
      fputs(", ", stdout);
    fputs("...", stdout);
  }
  puts(") {");
  for (b = f->start; b; b = b->next) {
    emitname(&b->label);
    putchar('\n');
    if (b->phi.res.kind) {
      putchar('\t');
      emitvalue(&b->phi.res);
      printf(" =%c phi ", b->phi.class);
      emitname(&b->phi.blk[0]->label);
      putchar(' ');
      emitvalue(b->phi.val[0]);
      fputs(", ", stdout);
      emitname(&b->phi.blk[1]->label);
      putchar(' ');
      emitvalue(b->phi.val[1]);
      putchar('\n');
    }
    instend = (struct inst **)((char *)b->insts.val + b->insts.len);
    for (inst = b->insts.val; inst != instend;)
      inst = emitinst(inst, instend);
    emitjump(&b->jump);
  }
  puts("}");
}

void
addsymbol(struct decl *d)
{
  arrayaddptr(&symbols, d);
}

static void
emitstructor(struct decl *d, const char *section)
{
  static unsigned id;

  printf("section \"%s", section);
  if (d->priority >= 0)
    printf(".%05d", d->priority);
  printf("\" \"aw\" data $.Lstructor.%u = align %d { %c ", ++id, ptrbytes, ptrclass);
  emitname(d->value);
  puts(" }");
}

/* a function nothing outside the unit can ask for, wanted once something
 * here names it */
static bool
waits(const struct decl *d)
{
  return (d->linkage == LINKINTERN || d->u.func.inlinedefn)
         && !(d->attrs & (ATTRUSED | ATTRRETAIN | ATTRCONSTRUCTOR | ATTRDESTRUCTOR));
}

static void
use(struct value *v)
{
  if (v && (v->kind & 0xf) == VALUE_GLOBAL)
    mark(v);
}

/* marks what writing f would name */
static void
funcuses(struct func *f)
{
  struct block *b;
  struct inst **inst;

  for (b = f->start; b; b = b->next) {
    if (b->phi.res.kind) {
      use(b->phi.val[0]);
      use(b->phi.val[1]);
    }
    arrayforeach(&b->insts, inst)
    {
      use((*inst)->arg[0]);
      use((*inst)->arg[1]);
    }
    if (b->jump.kind == JUMP_JNZ || b->jump.kind == JUMP_RET)
      use(b->jump.arg);
  }
}

static void
define(struct func *f)
{
  struct decl *d = f->decl;

  emitfunc(f, d->linkage == LINKEXTERN && !d->u.func.inlinedefn);
  if (d->attrs & ATTRCONSTRUCTOR)
    emitstructor(d, ".init_array");
  if (d->attrs & ATTRDESTRUCTOR)
    emitstructor(d, ".fini_array");
}

void
defunc(struct func *f)
{
  struct def *def = arrayadd(&defs, sizeof(*def));

  *def = (struct def){.f = f};
}

static void
dataitem(struct expr *expr, unsigned long long size)
{
  struct decl *decl;
  size_t       i, w;
  unsigned     c;

  switch (expr->kind) {
    case EXPRUNARY:
      if (expr->op != TBAND)
        fatal("not a address expr");
      expr = expr->base;
      if (expr->kind != EXPRIDENT)
        error(&tok.loc, "initializer is not a constant expression");
      decl = expr->u.ident.decl;
      if (decl->kind == DECLOBJECT && decl->u.obj.storage != SDSTATIC)
        error(&tok.loc, "initializer is not a constant expression");
      emitname(decl->value);
      break;
    case EXPRBINARY:
      if (expr->op != TADD || expr->u.binary.l->kind != EXPRUNARY
          || expr->u.binary.r->kind != EXPRCONST)
        error(&tok.loc, "initializer is not a constant expression");
      dataitem(expr->u.binary.l, 0);
      fputs(" + ", stdout);
      dataitem(expr->u.binary.r, 0);
      break;
    case EXPRCONST:
      if (expr->type->kind == TYPEFLOAT128)
        printf(
            "%llu %llu",
            (unsigned long long)expr->u.constant.q.lo,
            (unsigned long long)expr->u.constant.q.hi
        );
      else if (expr->type->prop & PROPFLOAT)
        printf("%c_%.17g", expr->type->size == 4 ? 's' : 'd', (double)expr->u.constant.f);
      else if (expr->type->kind == TYPEINT128)
        printf("%llu %llu", expr->u.constant.w.u, expr->u.constant.w.hi);
      else
        printf("%llu", expr->u.constant.u);
      break;
    case EXPRSTRING:
      w = expr->type->base->size;
      if (w == 1) {
        fputc('"', stdout);
        for (i = 0; i < expr->u.string.size && i < size; ++i) {
          c = ((unsigned char *)expr->u.string.data)[i];
          if (isprint(c) && c != '"' && c != '\\')
            putchar(c);
          else
            printf("\\%03o", c);
        }
        fputc('"', stdout);
      } else {
        for (i = 0; i < expr->u.string.size && i * w < size; ++i) {
          switch (w) {
            case 2:
              printf("%" PRIuLEAST16 " ", ((uint_least16_t *)expr->u.string.data)[i]);
              break;
            case 4:
              printf("%" PRIuLEAST32 " ", ((uint_least32_t *)expr->u.string.data)[i]);
              break;
            default:
              assert(0);
          }
        }
      }
      if (i * w < size)
        printf(", z %llu", size - (unsigned long long)i * w);
      break;
    default:
      error(&tok.loc, "initializer is not a constant expression");
  }
}

/* the static objects nothing may ever name */
static struct array unnamed;

/* whether every byte of an initializer is zero */
static bool
allzero(const struct init *init)
{
  for (; init; init = init->next) {
    const struct expr *e = init->expr;

    if (e->kind != EXPRCONST)
      return false;
    if (e->type->prop & PROPFLOAT ? constnonzero(e) || constsign(e) : !constzero(e))
      return false;
  }
  return true;
}

/* where the object goes: what never changes is kept from being written, unless an address in it is
 * only known once it is loaded, and what is all zero takes no room in the file */
static enum place
placeof(const struct decl *d, const struct init *init)
{
  enum typequal qual = d->qual;
  struct type  *t;

  if (d->u.obj.storage == SDTHREAD)
    return allzero(init) ? TBSS : TDATA;
  /* what qualifies an array qualifies its elements and is kept with its type */
  for (t = d->type; t->kind == TYPEARRAY; t = t->base)
    qual |= t->qual;
  if (qual & QUALCONST && !(qual & QUALVOLATILE)) {
    for (; init; init = init->next) {
      if (!fixedaddr && init->expr->kind != EXPRCONST && init->expr->kind != EXPRSTRING)
        return RELRO;
    }
    return RODATA;
  }
  return allzero(init) ? BSS : DATA;
}

static void
writedata(struct decl *d, struct init *init)
{
  struct init       *cur;
  struct type       *t;
  unsigned long long offset = 0, start, end, bits = 0;
  size_t             i;
  int                align;

  align = d->u.obj.align;
  emitprotected(d);
  if (d->u.obj.storage == SDTHREAD)
    fputs("thread ", stdout);
  if (d->linkage == LINKEXTERN)
    fputs("export ", stdout);
  emitlinkage(d, placeof(d, init));
  fputs("data ", stdout);
  emitname(d->value);
  printf(" = align %d { ", align);
  /* said as one run of zeros, so that nothing of it is written where it takes no room */
  if (allzero(init)) {
    for (offset = d->type->size; init; init = init->next) {
      if (init->end > offset)
        offset = init->end;
    }
    printf("z %llu }\n", offset);
    return;
  }

  while (init) {
    cur = init;
    while ((init = init->next)
           && init->start * 8 + init->bits.before < cur->end * 8 - cur->bits.after) {
      /*
 * XXX: currently, if multiple union members are
 * initialized, these assertions may not hold
      (https:// todo.sr.ht/~mcf/cproc/38)
 */
      assert(cur->expr->kind == EXPRSTRING);
      assert(init->expr->kind == EXPRCONST);
      i = (init->start - cur->start) / cur->expr->type->base->size;
      switch (cur->expr->type->base->size) {
        case 1:
          ((unsigned char *)cur->expr->u.string.data)[i] = init->expr->u.constant.u;
          break;
        case 2:
          ((uint_least16_t *)cur->expr->u.string.data)[i] = init->expr->u.constant.u;
          break;
        case 4:
          ((uint_least32_t *)cur->expr->u.string.data)[i] = init->expr->u.constant.u;
          break;
      }
    }
    start = cur->start + cur->bits.before / 8;
    end   = cur->end - (cur->bits.after + 7) / 8;
    if (offset < start && bits) {
      printf("b %u, ", (unsigned)bits); /* unfinished byte from previous
                                         * bit-field */
      ++offset;
      bits = 0;
    }
    if (offset < start)
      printf("z %llu, ", start - offset);
    if (cur->bits.before || cur->bits.after) {
      /* little-endian target specific */
      assert(cur->expr->type->prop & PROPINT);
      assert(cur->expr->kind == EXPRCONST);
      bits |= cur->expr->u.constant.u << cur->bits.before % 8;
      for (offset = start; offset < end; ++offset, bits >>= 8)
        printf("b %u, ", (unsigned)bits & 0xff);
      /*
       * clear the upper `after` bits in the last byte,
       * or all bits when `after` is 0 (we ended on a
       * byte boundary)
       */
      bits &= 0x7f >> (cur->bits.after + 7) % 8;
    } else {
      t = cur->expr->type;
      if (t->kind == TYPEARRAY)
        t = t->base;
      if (isx87(t)) {
        x87data(cur->expr->u.constant.f);
      } else {
        /* the two words of a __float128 are longs, where its class is that of an address */
        printf("%c ", t->kind == TYPEFLOAT128 ? 'l' : qbetype(t).data);
        dataitem(cur->expr, cur->end - cur->start);
      }
      fputs(", ", stdout);
    }
    offset = end;
  }
  if (bits) {
    printf("b %u, ", (unsigned)bits);
    ++offset;
  }
  /* a flexible array member goes on past the size of the type */
  if (offset < d->type->size)
    printf("z %llu ", d->type->size - offset);
  puts("}");
}

static void
hold(struct array *held, struct decl *d, struct init *init)
{
  struct deferreddata *x = arrayadd(held, sizeof(*x));

  x->d    = d;
  x->init = init;
}

void
emitdata(struct decl *d, struct init *init, struct func *f)
{
  struct init *cur;

  for (cur = init; cur; cur = cur->next) {
    cur->expr = evalstatic(cur->expr);
    /* a complex constant is written as its two parts */
    if (iscomplexconst(cur->expr)) {
      unsigned long long half = cur->expr->type->base->size;
      struct init *im = mkinit(cur->start + half, cur->end, cur->bits, cur->expr->u.builtin.val);

      im->next  = cur->next;
      cur->next = im;
      cur->end  = cur->start + half;
      cur->expr = cur->expr->base;
      cur       = im;
    }
  }
  /* a scalar that nothing can write and nothing can replace at link time holds its value for good
   */
  if (d->type->prop & PROPSCALAR && d->qual == QUALCONST && !(d->attrs & ATTRWEAK) && init
      && !init->next && !init->bits.before && !init->bits.after
      && (d->type->kind == TYPEPOINTER || init->expr->kind == EXPRCONST))
    d->u.obj.fixed = init->expr;
  if (d->linkage != LINKEXTERN && !(d->attrs & (ATTRUSED | ATTRRETAIN | ATTRALIAS)))
    hold(&unnamed, d, init);
  else if (f && d->linkage != LINKEXTERN && waits(f->decl))
    hold(&f->kept, d, init);
  else
    writedata(d, init);
}

void
emitpending(void)
{
  struct decl        **d, **dend;
  struct def          *def, *fend;
  struct deferreddata *x, *xend;
  struct decl         *fd;
  const char          *name;
  bool                 again;

  dend = (struct decl **)((char *)symbols.val + symbols.len);
  for (d = symbols.val; d != dend; ++d) {
    if ((*d)->attrs & ATTRALIAS)
      reference((*d)->alias);
  }

  /* a static function or object is written only once something that is
   * written names it. an inline definition that may not be copied is
   * another object's to write, whatever names it */
  fend = (struct def *)((char *)defs.val + defs.len);
  xend = (struct deferreddata *)((char *)unnamed.val + unnamed.len);
  do {
    again = false;
    for (def = defs.val; def != fend; ++def) {
      if (!def->f || def->live)
        continue;
      fd = def->f->decl;
      if (fd->u.func.inlinedefn && !copyable(fd))
        continue;
      if (!waits(fd) || isreferenced(fd->value->u.name)) {
        funcuses(def->f);
        arrayforeach(&def->f->kept, x) writedata(x->d, x->init);
        def->live = true;
        again     = true;
      }
    }
    for (x = unnamed.val; x != xend; ++x) {
      name = x->d ? x->d->value->u.name : NULL;
      if (x->d && (x->d->value->named || (!x->d->value->id && isreferenced(name)))) {
        writedata(x->d, x->init);
        x->d  = NULL;
        again = true;
      }
    }
  } while (again);

  for (def = defs.val; def != fend; ++def) {
    if (def->text) {
      fputs("asm ", stdout);
      quoted(def->text);
      putchar('\n');
      continue;
    }
    if (def->live)
      define(def->f);
    delfunc(def->f);
  }

  for (d = symbols.val; d != dend; ++d) {
    /* a definition carries its own linkage, and hiding a name nothing uses
     * would ask the linker for it */
    if (!((*d)->attrs & ATTRALIAS) && ((*d)->defined || !isreferenced((*d)->value->u.name)))
      continue;
    if ((*d)->attrs & ATTRALIAS)
      emitprotected(*d);
    if ((*d)->linkage == LINKEXTERN)
      fputs("export ", stdout);
    emitlinkage(*d, NOWHERE);
    fputs("symbol ", stdout);
    emitname((*d)->value);
    if ((*d)->attrs & ATTRALIAS)
      printf(" = $%s", (*d)->alias);
    putchar('\n');
  }
}
