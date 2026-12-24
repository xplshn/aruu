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

/* a place in memory of the width of t, holding v where there is one */
static struct value *
place(struct func *f, struct type *t, struct value *v)
{
  static const enum instkind store[] = {
      [1] = ISTOREB, [2] = ISTOREH, [4] = ISTOREW, [8] = ISTOREL
  };
  struct value *slot = funcslot(f, 8, 8);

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

/* obj is the address of the atomic object of type t. every one of these is
 * sequentially consistent, whatever order was asked for */
struct value *
atomicop(
    struct func *f, enum builtinkind kind, struct type *t, struct value *obj,
    struct value *val, struct value *expected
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
  };
  static const char *const clobbers = "rax,rcx,cc,memory";
  struct value            *r, *v;

  if (t->size != 1 && t->size != 2 && t->size != 4 && t->size != 8)
    error(&tok.loc, "atomic builtins on %d-byte types are not supported", (int)t->size);
  if (t->prop & PROPFLOAT)
    error(&tok.loc, "atomic builtins take an integer or a pointer");
  r = place(f, t, NULL);
  v = val ? place(f, t, val) : NULL;
  switch (kind) {
    case BUILTINATOMICLOAD:
      funcasmops(
          f, widen("mov@s %1, @a\n\tmov@s @a, %0", t->size), clobbers,
          (struct value *[]){r, obj}, 2
      );
      return value(f, t, r);
    case BUILTINATOMICSTORE:
      funcasmops(
          f, widen("mov@s %1, @a\n\txchg@s @a, %0", t->size), clobbers,
          (struct value *[]){obj, v}, 2
      );
      return NULL;
    case BUILTINATOMICEXCHANGE:
      funcasmops(
          f, widen("mov@s %2, @a\n\txchg@s @a, %1\n\tmov@s @a, %0", t->size), clobbers,
          (struct value *[]){r, obj, v}, 3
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
          clobbers, (struct value *[]){r, obj, expected, v}, 4
      );
      return funcinst(f, ILOADUB, 'w', r, NULL);
    default:
      funcasmops(
          f, widen(rmw[kind - BUILTINATOMICFETCHADD], t->size), clobbers,
          (struct value *[]){r, obj, v}, 3
      );
      return value(f, t, r);
  }
}
