/* see LICENSE file for copyright and license details */

#include "util.h"
#include "cc.h"
#include "gen.h"
#include <stdlib.h>
#include <string.h>

/* what a template names: "@s" the suffix of the width, "@a" the accumulator
 * and "@c" the count register in that width */
static char *
widen(const char *tmpl, unsigned size)
{
  static const struct {
    const char *suffix, *a, *c;
  } width[] = {
      [1] = {"b", "%%al", "%%cl"},
      [2] = {"w", "%%ax", "%%cx"},
      [4] = {"l", "%%eax", "%%ecx"},
      [8] = {"q", "%%rax", "%%rcx"},
  };
  struct array out = {0};
  const char  *s;

  for (; *tmpl; tmpl++) {
    if (*tmpl != '@') {
      arrayaddbuf(&out, tmpl, 1);
      continue;
    }
    ++tmpl;
    s = *tmpl == 's' ? width[size].suffix : *tmpl == 'a' ? width[size].a : width[size].c;
    arrayaddbuf(&out, s, strlen(s));
  }
  arrayaddbuf(&out, "", 1);
  return out.val;
}

/* what a template of riscv64 names: "@l" the load of the width, unsigned for a byte or a half
 * and signed for a word, "@t" the store of the width, "@a" the suffix of a word or a double in
 * lr, sc and the amos, and "@m" the mask of a byte or a half in its word */
static char *
widenrv64(const char *tmpl, unsigned size)
{
  struct array out = {0};
  const char  *s;

  for (; *tmpl; tmpl++) {
    if (*tmpl != '@') {
      arrayaddbuf(&out, tmpl, 1);
      continue;
    }
    ++tmpl;
    switch (*tmpl) {
      case 'l':
        s = size == 1 ? "lbu" : size == 2 ? "lhu" : size == 4 ? "lw" : "ld";
        break;
      case 't':
        s = size == 1 ? "sb" : size == 2 ? "sh" : size == 4 ? "sw" : "sd";
        break;
      case 'a':
        s = size == 8 ? "d" : "w";
        break;
      default:
        s = size == 1 ? "255" : "65535";
        break;
    }
    arrayaddbuf(&out, s, strlen(s));
  }
  arrayaddbuf(&out, "", 1);
  return out.val;
}

/* the templates of aarch64 are arm64's, of riscv64 are rv64's, and every other inline target is
 * x86-64's */
static bool
armatomics(void)
{
  return strcmp(targ->name, "aarch64") == 0;
}

static bool
rvatomics(void)
{
  return strcmp(targ->name, "riscv64") == 0;
}

/* what a template of arm64 names:"@s" the suffix of the width of a memory access, "@w" the
 * data register of that width, w for the sizes below eight and x for eight. the rest of the text
 * is copied as it is, the operands among it too */
static char *
widen64(const char *tmpl, unsigned size)
{
  struct array out = {0};
  const char  *s;

  for (; *tmpl; tmpl++) {
    if (*tmpl != '@') {
      arrayaddbuf(&out, tmpl, 1);
      continue;
    }
    ++tmpl;
    if (*tmpl == 's')
      s = size == 1 ? "b" : size == 2 ? "h" : "";
    else
      s = size == 8 ? "x" : "w";
    arrayaddbuf(&out, s, strlen(s));
  }
  arrayaddbuf(&out, "", 1);
  return out.val;
}

/* a place in memory of the width of t, holding v where there is one */
static struct value *
place(struct func *f, struct type *t, struct value *v)
{
  static const enum instkind store[] = {[1] = ISTOREB, [2] = ISTOREH, [4] = ISTOREW, [8] = ISTOREL};
  struct value              *slot    = funcslot(f, 8, 8);

  if (v)
    funcinst(f, store[t->size], 0, v, slot);
  return slot;
}

static struct value *
value(struct func *f, struct type *t, struct value *slot)
{
  bool          issigned = t->kind != TYPEPOINTER && t->u.arith.issigned;
  enum instkind load;

  switch (t->size) {
    case 1:
      load = issigned ? ILOADSB : ILOADUB;
      break;
    case 2:
      load = issigned ? ILOADSH : ILOADUH;
      break;
    case 4:
      load = ILOADW;
      break;
    default:
      load = ILOADL;
      break;
  }
  return funcinst(f, load, t->size == 8 ? 'l' : 'w', slot, NULL);
}

/* arm64 takes the same operations as x86-64 and reads its operands the same way, through the
 * addresses of their slots, so only the templates differ. ldar and stlr are the sequentially
 * consistent accesses and ldaxr with stlxr is the loop of a read-modify-write. x9 to x13 are the
 * scratch registers the templates use, and the clobbers name them so that no operand takes them */
static const char arm64clobbers[] = "x9,x10,x11,x12,x13,cc,memory";

#define ARM64RMW(op)                                                                               \
  "ldr@s @w9, [%2]\n1:\tldaxr@s @w10, [%1]\n\t" op "\n\tstlxr@s w12, @w11, [%1]\n\t"               \
  "cbnz w12, 1b\n\tstr@s @w10, [%0]"

static struct value *
atomicoparm64(
    struct func     *f,
    enum builtinkind kind,
    struct type     *t,
    struct value    *obj,
    struct value    *v,
    struct value    *r,
    struct value    *expected
)
{
  /* %0 is the result slot, %1 the object, %2 the value slot and %3 the desired slot of a
   * compare-exchange, whose expected slot is %2 */
  static const char *const rmw[] = {
      [BUILTINATOMICFETCHADD - BUILTINATOMICFETCHADD] = ARM64RMW("add @w11, @w10, @w9"),
      [BUILTINATOMICFETCHSUB - BUILTINATOMICFETCHADD] = ARM64RMW("sub @w11, @w10, @w9"),
      [BUILTINATOMICFETCHAND - BUILTINATOMICFETCHADD] = ARM64RMW("and @w11, @w10, @w9"),
      [BUILTINATOMICFETCHOR - BUILTINATOMICFETCHADD]  = ARM64RMW("orr @w11, @w10, @w9"),
      [BUILTINATOMICFETCHXOR - BUILTINATOMICFETCHADD] = ARM64RMW("eor @w11, @w10, @w9"),
      [BUILTINATOMICFETCHNAND - BUILTINATOMICFETCHADD] =
          ARM64RMW("and @w11, @w10, @w9\n\tmvn @w11, @w11"),
  };
  struct value *res;

  switch (kind) {
    case BUILTINATOMICLOAD:
      funcasmregs(
          f,
          widen64("ldar@s @w9, [%1]\n\tstr@s @w9, [%0]", t->size),
          arm64clobbers,
          (struct value *[]){r, obj},
          2
      );
      return value(f, t, r);
    case BUILTINATOMICSTORE:
      funcasmregs(
          f,
          widen64("ldr@s @w9, [%1]\n\tstlr@s @w9, [%0]", t->size),
          arm64clobbers,
          (struct value *[]){obj, v},
          2
      );
      return NULL;
    case BUILTINATOMICEXCHANGE:
      funcasmregs(
          f,
          widen64(
              "ldr@s @w9, [%2]\n1:\tldaxr@s @w10, [%1]\n\tstlxr@s w12, @w9, [%1]\n\t"
              "cbnz w12, 1b\n\tstr@s @w10, [%0]",
              t->size
          ),
          arm64clobbers,
          (struct value *[]){r, obj, v},
          3
      );
      return value(f, t, r);
    case BUILTINATOMICCOMPAREEXCHANGE:
      /* the result is a byte, written as 1 when the exchange happened and as 0 when not, and
       * the value found goes to the expected slot when it did not. clrex drops the exclusive
       * monitor the failed ldaxr left open */
      res = funcslot(f, 4, 4);
      funcasmregs(
          f,
          widen64(
              "ldr@s @w9, [%2]\n\tldr@s @w10, [%3]\n1:\tldaxr@s @w11, [%1]\n\t"
              "cmp @w11, @w9\n\tb.ne 2f\n\tstlxr@s w12, @w10, [%1]\n\tcbnz w12, 1b\n\t"
              "mov w13, #1\n\tb 3f\n2:\tclrex\n\tstr@s @w11, [%2]\n\tmov w13, #0\n3:\t"
              "strb w13, [%0]",
              t->size
          ),
          arm64clobbers,
          (struct value *[]){res, obj, expected, v},
          4
      );
      return funcinst(f, ILOADUB, 'w', res, NULL);
    default:
      funcasmregs(
          f,
          widen64(rmw[kind - BUILTINATOMICFETCHADD], t->size),
          arm64clobbers,
          (struct value *[]){r, obj, v},
          3
      );
      return value(f, t, r);
  }
}

/* riscv64 has amo instructions of words and doubles only, so an operation on a byte or a half
 * is a loop of lr.w and sc.w on the aligned word that holds it, with the field masked out of
 * the word. every access keeps the fences of sequential consistency around it, and the
 * operations on words and doubles are amos with aq and rl. t0 to t5 and s1 to s3 are the
 * scratch registers, named as clobbers so that no operand takes them */
static const char rv64clobbers[] = "t0,t1,t2,t3,t4,t5,s1,s2,s3,cc,memory";

/* the byte or half at the address %1 has its value in t0, shifted to its place in the word:
 * t1 is the word, t2 the shift and t3 the mask of the field */
#define RV64SUBPRE                                                                                 \
  "@l t0, 0(%2)\n\tandi t1, %1, -4\n\tandi t2, %1, 3\n\tslli t2, t2, 3\n\tli t3, @m\n\t"           \
  "sll t3, t3, t2\n\tsll t0, t0, t2\n"

#define RV64SUBRMW(op)                                                                             \
  "1:\tlr.w.aqrl t4, (t1)\n\tand s1, t4, t3\n\tsub t5, t4, s1\n\t" op "\n\tand s2, s2, t3\n\t"     \
  "or t5, t5, s2\n\tsc.w.aqrl s2, t5, (t1)\n\tbnez s2, 1b\n\tsrl s1, s1, t2\n\t@t s1, 0(%0)"

static struct value *
atomicoprv64(
    struct func     *f,
    enum builtinkind kind,
    struct type     *t,
    struct value    *obj,
    struct value    *v,
    struct value    *r,
    struct value    *expected
)
{
  /* the words and doubles: the same operations as amos, the expected and desired slots of a
   * compare-exchange being %2 and %3 */
  static const char *const amo[] = {
      [BUILTINATOMICFETCHADD - BUILTINATOMICFETCHADD] =
          "@l t0, 0(%2)\n\tamoadd.@a.aqrl t1, t0, (%1)\n\t@t t1, 0(%0)",
      [BUILTINATOMICFETCHSUB - BUILTINATOMICFETCHADD] =
          "@l t0, 0(%2)\n\tneg t0, t0\n\tamoadd.@a.aqrl t1, t0, (%1)\n\t@t t1, 0(%0)",
      [BUILTINATOMICFETCHAND - BUILTINATOMICFETCHADD] =
          "@l t0, 0(%2)\n\tamoand.@a.aqrl t1, t0, (%1)\n\t@t t1, 0(%0)",
      [BUILTINATOMICFETCHOR - BUILTINATOMICFETCHADD] =
          "@l t0, 0(%2)\n\tamoor.@a.aqrl t1, t0, (%1)\n\t@t t1, 0(%0)",
      [BUILTINATOMICFETCHXOR - BUILTINATOMICFETCHADD] =
          "@l t0, 0(%2)\n\tamoxor.@a.aqrl t1, t0, (%1)\n\t@t t1, 0(%0)",
      /* there is no amo of nand, so it is a load reserved and a store conditional of its own */
      [BUILTINATOMICFETCHNAND - BUILTINATOMICFETCHADD] =
          ("@l t0, 0(%2)\n1:\tlr.@a.aqrl t1, (%1)\n\tand t2, t1, t0\n\tnot t2, t2\n\t"
           "sc.@a.aqrl t3, t2, (%1)\n\tbnez t3, 1b\n\t@t t1, 0(%0)"),
  };
  /* the bytes and halves: the same operations on the field of the word */
  static const char *const sub[] = {
      [BUILTINATOMICFETCHADD - BUILTINATOMICFETCHADD] = RV64SUBPRE RV64SUBRMW("add s2, s1, t0"),
      [BUILTINATOMICFETCHSUB - BUILTINATOMICFETCHADD] = RV64SUBPRE RV64SUBRMW("sub s2, s1, t0"),
      [BUILTINATOMICFETCHAND - BUILTINATOMICFETCHADD] = RV64SUBPRE RV64SUBRMW("and s2, s1, t0"),
      [BUILTINATOMICFETCHOR - BUILTINATOMICFETCHADD]  = RV64SUBPRE  RV64SUBRMW("or s2, s1, t0"),
      [BUILTINATOMICFETCHXOR - BUILTINATOMICFETCHADD] = RV64SUBPRE RV64SUBRMW("xor s2, s1, t0"),
      [BUILTINATOMICFETCHNAND - BUILTINATOMICFETCHADD] =
          RV64SUBPRE RV64SUBRMW("and s2, s1, t0\n\tnot s2, s2"),
  };
  const char   *tmpl;
  bool          word = t->size == 4 || t->size == 8;
  struct value *res;

  switch (kind) {
    case BUILTINATOMICLOAD:
      funcasmregs(
          f,
          widenrv64("fence rw,rw\n\t@l t0, 0(%1)\n\tfence r,rw\n\t@t t0, 0(%0)", t->size),
          rv64clobbers,
          (struct value *[]){r, obj},
          2
      );
      return value(f, t, r);
    case BUILTINATOMICSTORE:
      funcasmregs(
          f,
          widenrv64("fence rw,rw\n\t@l t0, 0(%1)\n\t@t t0, 0(%0)\n\tfence rw,rw", t->size),
          rv64clobbers,
          (struct value *[]){obj, v},
          2
      );
      return NULL;
    case BUILTINATOMICEXCHANGE:
      if (word)
        tmpl = "@l t0, 0(%2)\n\tamoswap.@a.aqrl t1, t0, (%1)\n\t@t t1, 0(%0)";
      else
        tmpl = RV64SUBPRE
            "1:\tlr.w.aqrl t4, (t1)\n\tand s1, t4, t3\n\tsub t5, t4, s1\n\tor t5, t5, t0\n\t"
            "sc.w.aqrl s2, t5, (t1)\n\tbnez s2, 1b\n\tsrl s1, s1, t2\n\t@t s1, 0(%0)";
      funcasmregs(f, widenrv64(tmpl, t->size), rv64clobbers, (struct value *[]){r, obj, v}, 3);
      return value(f, t, r);
    case BUILTINATOMICCOMPAREEXCHANGE:
      /* the bool is a byte, 1 when the exchange happened, and the value found goes to the
       * expected slot when it did not */
      res = funcslot(f, 4, 4);
      if (word)
        tmpl = "@l t0, 0(%2)\n\t@l t1, 0(%3)\n1:\tlr.@a.aqrl t4, (%1)\n\tbne t4, t0, 2f\n\t"
               "sc.@a.aqrl t5, t1, (%1)\n\tbnez t5, 1b\n\tli t5, 1\n\tj 3f\n2:\t@t t4, 0(%2)\n\t"
               "li t5, 0\n3:\tsb t5, 0(%0)";
      else
        tmpl = "@l t0, 0(%2)\n\t@l t1, 0(%3)\n\tandi t2, %1, -4\n\tandi s1, %1, 3\n\tslli s1, s1, "
               "3\n\t"
               "li s2, @m\n\tsll s2, s2, s1\n\tsll t0, t0, s1\n\tsll t1, t1, s1\n"
               "1:\tlr.w.aqrl t4, (t2)\n\tand t5, t4, s2\n\tbne t5, t0, 2f\n\tsub t5, t4, t5\n\t"
               "or t5, t5, t1\n\tsc.w.aqrl s3, t5, (t2)\n\tbnez s3, 1b\n\tli t5, 1\n\tj 3f\n"
               "2:\tand t5, t4, s2\n\tsrl t5, t5, s1\n\t@t t5, 0(%2)\n\tli t5, 0\n3:\tsb t5, 0(%0)";
      funcasmregs(
          f, widenrv64(tmpl, t->size), rv64clobbers, (struct value *[]){res, obj, expected, v}, 4
      );
      return funcinst(f, ILOADUB, 'w', res, NULL);
    default:
      tmpl = word ? amo[kind - BUILTINATOMICFETCHADD] : sub[kind - BUILTINATOMICFETCHADD];
      funcasmregs(f, widenrv64(tmpl, t->size), rv64clobbers, (struct value *[]){r, obj, v}, 3);
      return value(f, t, r);
  }
}

/* i386 has no register of 8 bytes: its atomics of that size are a load through the x87 and
 * cmpxchg8b, and the loops around that are written in the il */
static struct value *
load8(struct func *f, struct value *obj)
{
  struct value *r = funcslot(f, 8, 8);

  funcasmops(f, "fildll %1\n\tfistpll %0", "memory", (struct value *[]){r, obj}, 2);
  return funcinst(f, ILOADL, 'l', r, NULL);
}

/* puts desired at obj where expected is, and gives what was there */
static struct value *
cas8(struct func *f, struct value *obj, struct value *expected, struct value *desired)
{
  static const enum instkind store[] = {ISTOREL, ISTOREW, ISTOREW, ISTOREW};
  struct value              *op[]    = {
      expected,
      obj,
      funcinst(f, ICOPY, 'w', desired, NULL),
      funcinst(f, ICOPY, 'w', funcinst(f, ISHR, 'l', desired, mkintconst(32)), NULL),
  };
  struct value *block;

  block =
      funcasmblock(f, "lock cmpxchg8b %1", "+A:8;m:8;b:4;c:4", "cc,memory", op, store, countof(op));
  return funcinst(f, ILOADL, 'l', block, NULL);
}

static struct value *
atomicop8i386(
    struct func     *f,
    enum builtinkind kind,
    struct value    *obj,
    struct value    *val,
    struct value    *expected
)
{
  static const enum instkind arith[] = {
      [BUILTINATOMICFETCHADD - BUILTINATOMICFETCHADD]  = IADD,
      [BUILTINATOMICFETCHSUB - BUILTINATOMICFETCHADD]  = ISUB,
      [BUILTINATOMICFETCHAND - BUILTINATOMICFETCHADD]  = IAND,
      [BUILTINATOMICFETCHOR - BUILTINATOMICFETCHADD]   = IOR,
      [BUILTINATOMICFETCHXOR - BUILTINATOMICFETCHADD]  = IXOR,
      [BUILTINATOMICFETCHNAND - BUILTINATOMICFETCHADD] = IAND,
  };
  struct block *loop, *done, *differ;
  struct value *old, *was, *new, *found, *same;

  switch (kind) {
    case BUILTINATOMICLOAD:
      return load8(f, obj);
    case BUILTINATOMICCOMPAREEXCHANGE:
      /* the expected one is written only where the two differ */
      differ = mkblock("atomic_differ");
      done   = mkblock("atomic_done");
      was    = funcinst(f, ILOADL, 'l', expected, NULL);
      found  = cas8(f, obj, was, val);
      same   = funcinst(f, ICEQL, 'w', found, was);
      funcjnz(f, same, NULL, done, differ);
      funclabel(f, differ);
      funcinst(f, ISTOREL, 0, found, expected);
      funclabel(f, done);
      return same;
    default:
      loop = mkblock("atomic_loop");
      done = mkblock("atomic_done");
      old  = funcslot(f, 8, 8);
      funcinst(f, ISTOREL, 0, load8(f, obj), old);
      funclabel(f, loop);
      was = funcinst(f, ILOADL, 'l', old, NULL);
      if (kind == BUILTINATOMICSTORE || kind == BUILTINATOMICEXCHANGE) {
        new = val;
      } else {
        new = funcinst(f, arith[kind - BUILTINATOMICFETCHADD], 'l', was, val);
        if (kind == BUILTINATOMICFETCHNAND)
          new = funcinst(f, IXOR, 'l', new, mkintconst(-1));
      }
      found = cas8(f, obj, was, new);
      funcinst(f, ISTOREL, 0, found, old);
      funcjnz(f, funcinst(f, ICEQL, 'w', found, was), NULL, done, loop);
      funclabel(f, done);
      return kind == BUILTINATOMICSTORE ? NULL : funcinst(f, ILOADL, 'l', old, NULL);
  }
}

/* obj is the address of the atomic object of type t. every one of these is
 * sequentially consistent, whatever order was asked for */
struct value *
atomicop(
    struct func     *f,
    enum builtinkind kind,
    struct type     *t,
    struct value    *obj,
    struct value    *val,
    struct value    *expected
)
{
  /* %0 is the result, %1 the object, %2 the value */
  static const char *const rmw[] = {
      [BUILTINATOMICFETCHADD - BUILTINATOMICFETCHADD] =
          "mov@s %2, @a\n\tlock xadd@s @a, %1\n\tmov@s @a, %0",
      [BUILTINATOMICFETCHSUB - BUILTINATOMICFETCHADD] =
          "mov@s %2, @a\n\tneg@s @a\n\tlock xadd@s @a, %1\n\tmov@s @a, %0",
      [BUILTINATOMICFETCHAND - BUILTINATOMICFETCHADD] =
          "mov@s %1, @a\n1:\tmov@s @a, @c\n\tand@s %2, @c\n\t"
          "lock cmpxchg@s @c, %1\n\tjne 1b\n\tmov@s @a, %0",
      [BUILTINATOMICFETCHOR - BUILTINATOMICFETCHADD] =
          "mov@s %1, @a\n1:\tmov@s @a, @c\n\tor@s %2, @c\n\t"
          "lock cmpxchg@s @c, %1\n\tjne 1b\n\tmov@s @a, %0",
      [BUILTINATOMICFETCHXOR - BUILTINATOMICFETCHADD] =
          "mov@s %1, @a\n1:\tmov@s @a, @c\n\txor@s %2, @c\n\t"
          "lock cmpxchg@s @c, %1\n\tjne 1b\n\tmov@s @a, %0",
      [BUILTINATOMICFETCHNAND - BUILTINATOMICFETCHADD] =
          "mov@s %1, @a\n1:\tmov@s @a, @c\n\tand@s %2, @c\n\tnot@s @c\n\t"
          "lock cmpxchg@s @c, %1\n\tjne 1b\n\tmov@s @a, %0",
  };
  static const char *const clobbers = "ax,cx,cc,memory";
  struct value            *r, *v;

  if (t->size != 1 && t->size != 2 && t->size != 4 && t->size != 8)
    error(&tok.loc, "atomic builtins on %d-byte types are not supported", (int)t->size);
  if (t->prop & PROPFLOAT)
    error(&tok.loc, "atomic builtins take an integer or a pointer");
  if (t->size == 8 && strcmp(targ->name, "i386") == 0)
    return atomicop8i386(f, kind, obj, val, expected);
  r = place(f, t, NULL);
  v = val ? place(f, t, val) : NULL;
  if (armatomics())
    return atomicoparm64(f, kind, t, obj, v, r, expected);
  if (rvatomics())
    return atomicoprv64(f, kind, t, obj, v, r, expected);
  switch (kind) {
    case BUILTINATOMICLOAD:
      funcasmops(
          f, widen("mov@s %1, @a\n\tmov@s @a, %0", t->size), clobbers, (struct value *[]){r, obj}, 2
      );
      return value(f, t, r);
    case BUILTINATOMICSTORE:
      funcasmops(
          f,
          widen("mov@s %1, @a\n\txchg@s @a, %0", t->size),
          clobbers,
          (struct value *[]){obj, v},
          2
      );
      return NULL;
    case BUILTINATOMICEXCHANGE:
      funcasmops(
          f,
          widen("mov@s %2, @a\n\txchg@s @a, %1\n\tmov@s @a, %0", t->size),
          clobbers,
          (struct value *[]){r, obj, v},
          3
      );
      return value(f, t, r);
    case BUILTINATOMICCOMPAREEXCHANGE:
      /* what is there goes to the expected one where the two differ */
      r = funcslot(f, 4, 4);
      funcasmops(
          f,
          widen(
              "mov@s %2, @a\n\tmov@s %3, @c\n\tlock cmpxchg@s @c, %1\n\t"
              "sete %0\n\tje 1f\n\tmov@s @a, %2\n1:",
              t->size
          ),
          clobbers,
          (struct value *[]){r, obj, expected, v},
          4
      );
      return funcinst(f, ILOADUB, 'w', r, NULL);
    default:
      funcasmops(
          f,
          widen(rmw[kind - BUILTINATOMICFETCHADD], t->size),
          clobbers,
          (struct value *[]){r, obj, v},
          3
      );
      return value(f, t, r);
  }
}
