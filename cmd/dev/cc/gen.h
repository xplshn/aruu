/* what the files that build the ir share. include cc.h first */

enum instkind {
  INONE,

#define OP(op, name) op,
#include "ops.h"
#undef OP

  IARG,
  IVARARG,
  IMSABI,   /* the call before is of the windows x64 convention */
  IREGPARM, /* the call before passes so many words in registers */
};

struct value *funcinst(struct func *, int, int, struct value *, struct value *);
/* room in the frame, taken once however often the code around it runs */
struct value *funcslot(struct func *, int, unsigned long long);
struct value *funcconvert(struct func *, struct type *, struct type *, struct value *);
/* an assembly of the compiler itself, whose operands are all memory: %0 is at
 * the first address, %1 at the second */
/* atomic.c: the atomic builtins where they are written as assembly */
struct value *atomicop(
    struct func *,
    enum builtinkind,
    struct type *,
    struct value *obj,
    struct value *val,
    struct value *expected
);
struct value *funcasmblock(
    struct func *,
    const char *,
    const char *,
    const char *,
    struct value *const *,
    const enum instkind *,
    size_t
);
void
funcasmops(struct func *, const char *tmpl, const char *clobbers, struct value *const *, size_t);
void
funcasmregs(struct func *, const char *tmpl, const char *clobbers, struct value *const *, size_t);

/* long double where it is that of the x87. qbe has no operation on it, so a
 * value is the address of its 16 bytes and each of these takes and gives
 * addresses, but for the comparisons, which give a word */
struct value *x87constant(struct func *, long double);
struct value *x87binary(struct func *, enum tokenkind, struct value *, struct value *);
struct value *x87negate(struct func *, struct value *);
struct value *x87convert(struct func *, struct type *, struct type *, struct value *);
/* the items of static data that hold one */
void x87data(long double);
