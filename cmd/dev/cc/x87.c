#include "util.h"
#include "cc.h"
#include "gen.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 2^63 and 2^64 as the bits of a float */
#define FLOAT_2P63 0x5f000000u
#define FLOAT_2P64 0x5f800000u
/* the bits of the control word that make a store to an integer truncate */
#define TRUNCATE "3072"

/* the mantissa, which holds its own leading bit, and the sign and exponent */
static void
split(long double v, unsigned long long *mant, unsigned *se)
{
  long double m;
  int         e, biased;

  *se   = signbit(v) ? 0x8000 : 0;
  *mant = 0;
  if (isinf(v) || isnan(v)) {
    *se |= 0x7fff;
    *mant = isnan(v) ? 3ull << 62 : 1ull << 63;
    return;
  }
  if (v == 0)
    return;
  m      = frexpl(v < 0 ? -v : v, &e);
  biased = e + 16382;
  m      = ldexpl(m, biased > 0 ? 64 : 63 + biased);
  *mant  = m;
  /* a host with a wider long double has bits left over: round to even */
  m -= *mant;
  if (m > 0.5 || (m == 0.5 && *mant & 1)) {
    if (!++*mant) {
      *mant = 1ull << 63;
      ++biased;
    }
  }
  *se |= biased > 0 ? biased : 0;
}

static struct value *
slot(struct func *f)
{
  return funcslot(f, 16, 16);
}

static struct value *
offset(struct func *f, struct value *addr, int n)
{
  return funcinst(f, IADD, ptrclass, addr, mkintconst(n));
}

struct value *
x87constant(struct func *f, long double v)
{
  struct value      *addr = slot(f);
  unsigned long long mant;
  unsigned           se;

  split(v, &mant, &se);
  funcinst(f, ISTOREL, 0, mkintconst(mant), addr);
  funcinst(f, ISTOREH, 0, mkintconst(se), offset(f, addr, 8));
  return addr;
}

void
x87data(long double v)
{
  unsigned long long mant;
  unsigned           se;

  split(v, &mant, &se);
  printf("l %llu, h %u, z %llu", mant, se, typeldouble.size - 10);
}

/* tmpl reads from %1 and leaves a long double in %0 */
static struct value *
unary(struct func *f, const char *tmpl, struct value *a)
{
  struct value *r = slot(f);

  funcasmops(f, tmpl, "", (struct value *[]){r, a}, 2);
  return r;
}

struct value *
x87negate(struct func *f, struct value *a)
{
  return unary(f, "fldt %1\n\tfchs\n\tfstpt %0", a);
}

static struct value *
compare(struct func *f, const char *set, struct value *under, struct value *top)
{
  static const char *const head = "fldt %1\n\tfldt %2\n\tfucomip %%st(1), %%st\n\t"
                                  "fstp %%st(0)\n\t";
  struct value *byte = funcslot(f, 4, 4);
  size_t        n    = strlen(head) + strlen(set) + 1;
  char         *tmpl = xmalloc(n);

  snprintf(tmpl, n, "%s%s", head, set);
  funcasmops(f, tmpl, "cc", (struct value *[]){byte, under, top}, 3);
  return funcinst(f, ILOADUB, 'w', byte, NULL);
}

struct value *
x87binary(struct func *f, enum tokenkind op, struct value *a, struct value *b)
{
  const char   *insn = NULL;
  struct value *r;
  char         *tmpl;
  size_t        n;

  /* the second operand is on top, and what is above holds when it is the
   * greater. unordered sets the parity and the zero flags */
  switch (op) {
    case TLESS:
      return compare(f, "seta %0", a, b);
    case TLEQ:
      return compare(f, "setae %0", a, b);
    case TGREATER:
      return compare(f, "seta %0", b, a);
    case TGEQ:
      return compare(f, "setae %0", b, a);
    case TEQL:
      return compare(f, "setnp %0\n\tjz 1f\n\tmovb $0, %0\n1:", a, b);
    case TNEQ:
      return compare(f, "setp %0\n\tjz 1f\n\tmovb $1, %0\n1:", a, b);
    case TADD:
      insn = "faddp";
      break;
    case TSUB:
      insn = "fsubrp";
      break;
    case TMUL:
      insn = "fmulp";
      break;
    case TDIV:
      insn = "fdivrp";
      break;
    default:
      fatal("internal error; no such operation on a long double");
  }
  r    = slot(f);
  n    = sizeof "fldt %1\n\tfldt %2\n\t\n\tfstpt %0" + strlen(insn);
  tmpl = xmalloc(n);
  snprintf(tmpl, n, "fldt %%1\n\tfldt %%2\n\t%s\n\tfstpt %%0", insn);
  funcasmops(f, tmpl, "", (struct value *[]){r, a, b}, 3);
  return r;
}

/* truncated to a signed 64 bit integer */
static struct value *
tointeger(struct func *f, struct value *v)
{
  struct value *out = funcslot(f, 8, 8), *was = funcslot(f, 4, 4), *now = funcslot(f, 4, 4);

  funcasmops(
      f,
      "fnstcw %2\n\tmovzwl %2, %%eax\n\torl $" TRUNCATE ", %%eax\n\tmovw %%ax, %3\n\t"
      "fldcw %3\n\tfldt %1\n\tfistpll %0\n\tfldcw %2",
      "ax,cc",
      (struct value *[]){out, v, was, now},
      4
  );
  return funcinst(f, ILOADL, 'l', out, NULL);
}

/* a float in memory that is the given power of two where flag is 1, else 0 */
static struct value *
power(struct func *f, struct value *flag, unsigned bits)
{
  struct value *addr = funcslot(f, 4, 4);

  funcinst(f, ISTOREW, 0, funcinst(f, IMUL, 'l', flag, mkintconst(bits)), addr);
  return addr;
}

struct value *
x87convert(struct func *f, struct type *dst, struct type *src, struct value *v)
{
  struct value *tmp, *r, *big;

  if (dst->kind == TYPELDOUBLE) {
    tmp = funcslot(f, 8, 8);
    if (src->prop & PROPFLOAT) {
      funcinst(f, src->size == 4 ? ISTORES : ISTORED, 0, v, tmp);
      return unary(f, src->size == 4 ? "flds %1\n\tfstpt %0" : "fldl %1\n\tfstpt %0", tmp);
    }
    if (src->size < 8)
      v = funcconvert(f, src->u.arith.issigned ? &typellong : &typeullong, src, v);
    funcinst(f, ISTOREL, 0, v, tmp);
    if (src->u.arith.issigned || src->size < 8)
      return unary(f, "fildll %1\n\tfstpt %0", tmp);
    /* read as signed, one with its top bit set comes out 2^64 short */
    big = power(f, funcinst(f, ISHR, 'l', v, mkintconst(63)), FLOAT_2P64);
    r   = slot(f);
    funcasmops(
        f, "fildll %1\n\tfadds %2\n\tfstpt %0", "", (struct value *[]){r, tmp, big}, 3
    );
    return r;
  }
  if (dst->kind == TYPEBOOL)
    return x87binary(f, TNEQ, v, x87constant(f, 0));
  if (dst->prop & PROPFLOAT) {
    tmp = funcslot(f, 8, 8);
    funcasmops(
        f,
        dst->size == 4 ? "fldt %1\n\tfstps %0" : "fldt %1\n\tfstpl %0",
        "",
        (struct value *[]){tmp, v},
        2
    );
    return funcinst(
        f, dst->size == 4 ? ILOADS : ILOADD, dst->size == 4 ? 's' : 'd', tmp, NULL
    );
  }
  if (dst->u.arith.issigned || dst->size < 8)
    return funcconvert(f, dst, &typellong, tointeger(f, v));
  /* from 2^63 up it is converted that much lower and the top bit put back */
  big = funcinst(
      f, IEXTUW, 'l', x87binary(f, TGEQ, v, x87constant(f, 0x1p63L)), NULL
  );
  tmp = slot(f);
  funcasmops(
      f,
      "fldt %1\n\tfsubs %2\n\tfstpt %0",
      "",
      (struct value *[]){tmp, v, power(f, big, FLOAT_2P63)},
      3
  );
  r = tointeger(f, tmp);
  return funcinst(f, IXOR, 'l', r, funcinst(f, ISHL, 'l', big, mkintconst(63)));
}
