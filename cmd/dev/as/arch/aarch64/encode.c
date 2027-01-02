/* one aarch64 instruction into its word. the numbers are those of the architecture manual */

#include "inst.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define OPERANDS_MAX 5
#define ZR           31

enum RegClass {
  REG_NONE,
  REG_GEN, /* x and w */
  REG_FP,  /* b h s d q */
  REG_VEC, /* v with an arrangement, or one element of it */
};

struct Reg {
  enum RegClass class;
  int n;
  int size;  /* log2 of the bytes of one register or element */
  int sp;    /* 31 is the stack pointer, not the zero register */
  int q;     /* the vector is of 128 bits */
  int index; /* of an element, -1 of a whole vector */
};

/* an operand is text until the instruction says what it wants of it */
struct Ops {
  char       *v[OPERANDS_MAX];
  int         n;
  const char *mnemonic;
};

static int
bad(const struct Ops *o, const char *why)
{
  as_error("%s: %s", o->mnemonic, why);
  return 0;
}

static int
word_eq(const char *s, const char *word)
{
  for (; *word; ++s, ++word)
    if (tolower((unsigned char)*s) != *word)
      return 0;
  return !*s;
}

/* registers */

static int
number(const char **s, int max)
{
  int n = 0;

  if (!isdigit((unsigned char)**s))
    return -1;
  while (isdigit((unsigned char)**s) && n <= max)
    n = n * 10 + *(*s)++ - '0';
  return n <= max ? n : -1;
}

/* the arrangement or the element after a vector register: .16b, .d[1] */
static int
arrangement(const char *s, struct Reg *r)
{
  static const char lanes[] = "bhsd";
  const char       *lane;
  int               count = 0;

  if (*s++ != '.')
    return 0;
  if (isdigit((unsigned char)*s) && (count = number(&s, 16)) < 0)
    return 0;
  if (!*s || !(lane = strchr(lanes, tolower((unsigned char)*s++))))
    return 0;
  r->size = lane - lanes;
  if (count) {
    int bytes = count << r->size;

    if (bytes != 8 && bytes != 16)
      return 0;
    r->q = bytes == 16;
    return !*s;
  }
  if (*s++ != '[' || (r->index = number(&s, 15 >> r->size)) < 0)
    return 0;
  return !strcmp(s, "]");
}

static int
parse_reg(const char *s, struct Reg *r)
{
  static const struct {
    const char *name;
    int         n, size, sp;
  } named[] = {
      {"sp", ZR, 3, 1},
      {"wsp", ZR, 2, 1},
      {"xzr", ZR, 3, 0},
      {"wzr", ZR, 2, 0},
      {"lr", 30, 3, 0},
      {"fp", 29, 3, 0},
      {"ip0", 16, 3, 0},
      {"ip1", 17, 3, 0},
  };
  static const char fp[] = "bhsdq";
  const char       *p    = s + 1, *size;
  int               c    = tolower((unsigned char)*s);

  *r = (struct Reg){.index = -1};
  for (size_t i = 0; i < ARRAY_SIZE(named); ++i)
    if (word_eq(s, named[i].name)) {
      r->class = REG_GEN;
      r->n     = named[i].n;
      r->size  = named[i].size;
      r->sp    = named[i].sp;
      return 1;
    }
  if (!c || (r->n = number(&p, 31)) < 0)
    return 0;
  if ((c == 'x' || c == 'w') && !*p && r->n < 31) {
    r->class = REG_GEN;
    r->size  = c == 'x' ? 3 : 2;
    return 1;
  }
  if (c == 'v') {
    r->class = REG_VEC;
    return arrangement(p, r);
  }
  if (!*p && (size = strchr(fp, c))) {
    r->class = REG_FP;
    r->size  = size - fp;
    return 1;
  }
  return 0;
}

static int
is_reg(const char *s, enum RegClass class)
{
  struct Reg r;

  return parse_reg(s, &r) && r.class == class;
}

/* what a register 31 may be where a general register is wanted */
enum Reg31 { AS_ZR, AS_SP };

/* a general register, whose width in sf must agree with that of those before it unless sf is -1 */
static int
gpr(const struct Ops *o, int i, enum Reg31 as, int *sf, uint32_t *out)
{
  struct Reg r;

  if (i >= o->n || !parse_reg(o->v[i], &r) || r.class != REG_GEN)
    return bad(o, "a general register is needed");
  if (r.n == ZR && r.sp != (as == AS_SP))
    return bad(o, r.sp ? "sp cannot be used here" : "the zero register cannot be used here");
  if (*sf >= 0 && *sf != (r.size == 3))
    return bad(o, "the registers are of different widths");
  *sf  = r.size == 3;
  *out = r.n;
  return 1;
}

static int
fpr(const struct Ops *o, int i, int *size, uint32_t *out)
{
  struct Reg r;

  if (i >= o->n || !parse_reg(o->v[i], &r) || r.class != REG_FP)
    return bad(o, "a floating point register is needed");
  if (*size >= 0 && *size != r.size)
    return bad(o, "the registers are of different sizes");
  *size = r.size;
  *out  = r.n;
  return 1;
}

static int
vec(const struct Ops *o, int i, struct Reg *r)
{
  if (i >= o->n || !parse_reg(o->v[i], r) || r->class != REG_VEC || r->index >= 0)
    return bad(o, "a vector register is needed");
  return 1;
}

/* values */

/* a number, or a symbol with what is written before it. 0 after saying why */
static int
value(const struct Ops *o, const char *s, int64_t *num, struct Expr **expr, int *mod)
{
  static const char *const mods[] = {
      [MOD_LO12]          = "lo12",
      [MOD_GOT]           = "got",
      [MOD_GOT_LO12]      = "got_lo12",
      [MOD_GOTTPREL]      = "gottprel",
      [MOD_GOTTPREL_LO12] = "gottprel_lo12",
      [MOD_TPREL_HI12]    = "tprel_hi12",
      [MOD_TPREL_LO12]    = "tprel_lo12",
      [MOD_TPREL_LO12_NC] = "tprel_lo12_nc",
      [MOD_TLSDESC]       = "tlsdesc",
      [MOD_TLSDESC_LO12]  = "tlsdesc_lo12",
  };
  struct Expr *e;

  s     = skip_space(*s == '#' ? s + 1 : s);
  *mod  = MOD_NONE;
  *expr = NULL;
  *num  = 0;
  if (*s == ':') {
    const char *end = strchr(s + 1, ':');
    size_t      i;

    if (!end)
      return bad(o, "a modifier is written :name:");
    for (i = MOD_LO12; i < ARRAY_SIZE(mods); ++i)
      if (strlen(mods[i]) == (size_t)(end - s - 1) && !strncmp(s + 1, mods[i], end - s - 1))
        break;
    if (i == ARRAY_SIZE(mods))
      return bad(o, "unknown modifier");
    *mod = i;
    s    = end + 1;
  }
  if (!(e = expr_read(&s)))
    return 0;
  if (*skip_space(s))
    return bad(o, "text after the value");
  if (*mod || !expr_constant(e, num))
    *expr = e;
  return 1;
}

static int
constant(const struct Ops *o, int i, int64_t min, int64_t max, int64_t *num)
{
  struct Expr *expr;
  int          mod;

  if (i >= o->n)
    return bad(o, "a number is missing");
  if (!value(o, o->v[i], num, &expr, &mod))
    return 0;
  if (expr)
    return bad(o, "a number is needed here");
  if (*num < min || *num > max)
    return bad(o, "the number is out of range");
  return 1;
}

static int
is_immediate(const char *s)
{
  return *s == '#' || *s == ':' || *s == '-' || *s == '~' || *s == '('
         || isdigit((unsigned char)*s);
}

static void
fixup(struct Inst *in, struct Expr *expr, int field, int mod)
{
  in->fixed = 1;
  in->fix   = (struct Fixup){
        .size   = 4,
        .field  = field,
        .suffix = mod,
        .expr   = expr,
        .pcrel  = field >= FIELD_JUMP && field <= FIELD_ADRP,
        .branch = field >= FIELD_JUMP && field <= FIELD_TEST,
  };
}

/* a symbol or a distance, into the field */
static int
target(const struct Ops *o, int i, struct Inst *in, int field)
{
  struct Expr *expr;
  int64_t      num;
  int          mod;

  if (i >= o->n)
    return bad(o, "a target is missing");
  if (!value(o, o->v[i], &num, &expr, &mod))
    return 0;
  fixup(in, expr ? expr : expr_number(num), field, mod);
  return 1;
}

/* a shift or an extension written as an operand of its own: lsl #3, sxtw */
static const char *const shifts[]  = {"lsl", "lsr", "asr", "ror"};
static const char *const extends[] = {
    "uxtb", "uxth", "uxtw", "uxtx", "sxtb", "sxth", "sxtw", "sxtx"
};

static int
modifier(const struct Ops *o, int i, const char *const *names, int n, int64_t max, int64_t *amount)
{
  const char *s = o->v[i];

  for (int k = 0; k < n; ++k) {
    size_t len = strlen(names[k]);
    size_t j;

    for (j = 0; j < len && tolower((unsigned char)s[j]) == names[k][j]; ++j)
      ;
    if (j < len || isalnum((unsigned char)s[len]))
      continue;
    *amount = 0;
    s       = skip_space(s + len);
    if (*s) {
      struct Expr *expr;
      int          mod;

      if (!value(o, s, amount, &expr, &mod) || expr || *amount < 0 || *amount > max)
        return -2;
    }
    return k;
  }
  return -1;
}

static int
condition(const char *s)
{
  static const char *const names[] = {
      "eq", "ne", "cs", "cc", "mi", "pl", "vs", "vc", "hi", "ls", "ge", "lt", "gt", "le", "al", "nv"
  };

  if (word_eq(s, "hs"))
    return 2;
  if (word_eq(s, "lo"))
    return 3;
  for (size_t i = 0; i < ARRAY_SIZE(names); ++i)
    if (word_eq(s, names[i]))
      return i;
  return -1;
}

/* the immediate of and, orr and eor: a run of ones, rotated, repeated over the register */
static int
bitmask(uint64_t v, int sf, uint32_t *out)
{
  int      size = 64, ones = 0;
  uint64_t mask, element, run;

  if (!sf) {
    if (v >> 32 && v >> 32 != 0xffffffff)
      return 0;
    v &= 0xffffffff;
    v |= v << 32;
  }
  if (!v || !~v)
    return 0;
  while (size > 2) {
    int      half = size / 2;
    uint64_t low  = ((uint64_t)1 << half) - 1;

    if ((v & low) != ((v >> half) & low))
      break;
    size = half;
  }
  mask    = size == 64 ? ~(uint64_t)0 : ((uint64_t)1 << size) - 1;
  element = v & mask;
  for (uint64_t e = element; e; e >>= 1)
    ones += e & 1;
  run = ((uint64_t)1 << ones) - 1;
  for (int r = 0; r < size; ++r) {
    uint64_t turned = r ? ((element >> r) | (element << (size - r))) & mask : element;

    if (turned == run) {
      *out = (uint32_t)(size == 64) << 22 | (uint32_t)((size - r) % size) << 16
             | ((~(unsigned)(size - 1) << 1 | (ones - 1)) & 0x3f) << 10;
      return 1;
    }
  }
  return 0;
}

/* the instructions, a function for each shape of operands. base is the word with its fields empty
 */

/* rd, rn, operand: add, adds, sub, subs, and cmp and cmn with no rd */
static int
add_sub(struct Ops *o, struct Inst *in, uint32_t base, int rd_field, int first)
{
  int        sf = -1, setflags = base >> 29 & 1;
  uint32_t   rd = rd_field, rn, rm;
  int        i  = first;
  int64_t    v, amount = 0;
  struct Reg r, dest   = {0};

  if (rd_field < 0) {
    if (i < o->n)
      parse_reg(o->v[i], &dest);
    if (!gpr(o, i, setflags ? AS_ZR : AS_SP, &sf, &rd))
      return 0;
    ++i;
  }
  if (i < o->n && parse_reg(o->v[i], &r) && r.sp) {
    if (!gpr(o, i, AS_SP, &sf, &rn))
      return 0;
    dest.sp = 1;
  } else if (!gpr(o, i, AS_ZR, &sf, &rn)) {
    return 0;
  }
  ++i;
  if (i >= o->n)
    return bad(o, "an operand is missing");

  if (is_immediate(o->v[i])) {
    struct Expr *expr;
    int          mod, shift = 0;
    uint32_t     word = 0x11000000 | (base & 0x60000000);

    if (!value(o, o->v[i], &v, &expr, &mod))
      return 0;
    if (i + 1 < o->n) {
      if (modifier(o, i + 1, shifts, 1, 12, &amount) || (amount && amount != 12))
        return bad(o, "the immediate is shifted by lsl #0 or #12");
      shift = amount == 12;
    }
    if (expr) {
      fixup(in, expr, FIELD_ADD, mod);
      shift = mod == MOD_TPREL_HI12;
      v     = 0;
    } else {
      if (v < 0) {
        v = -v;
        word ^= 0x40000000;
      }
      if (v > 0xfff && !(v & 0xfff) && !shift) {
        shift = 1;
        v >>= 12;
      }
      if (v > 0xfff)
        return bad(o, "the immediate does not fit");
    }
    in->word = word | (uint32_t)sf << 31 | (uint32_t)shift << 22 | (uint32_t)v << 10 | rn << 5 | rd;
    return 1;
  }

  if (!parse_reg(o->v[i], &r) || r.class != REG_GEN || r.sp)
    return bad(o, "a register or an immediate is needed");
  rm = r.n;
  {
    int kind = -1, shift = 0;

    if (i + 1 < o->n) {
      kind = modifier(o, i + 1, extends, 8, 4, &amount);
      if (kind < 0) {
        shift = modifier(o, i + 1, shifts, 3, sf ? 63 : 31, &amount);
        if (shift < 0)
          return bad(o, "unknown shift");
      }
    }
    /* next to sp there is only the extended form, where lsl stands for the width itself */
    if (kind >= 0 || dest.sp) {
      if (kind < 0) {
        if (shift || amount > 4)
          return bad(o, "only lsl up to 4 next to sp");
        kind = sf ? 3 : 2;
      }
      in->word = base | 0x0b200000 | (uint32_t)sf << 31 | rm << 16 | (uint32_t)kind << 13
                 | (uint32_t)amount << 10 | rn << 5 | rd;
      return 1;
    }
    if (sf != (r.size == 3))
      return bad(o, "the registers are of different widths");
    in->word = base | 0x0b000000 | (uint32_t)sf << 31 | (uint32_t)shift << 22 | rm << 16
               | (uint32_t)amount << 10 | rn << 5 | rd;
  }
  return 1;
}

/* and, orr, eor, ands and their negated forms bic, orn, eon, bics */
static int
logical(struct Ops *o, struct Inst *in, uint32_t base, int rd_field, int rn_field, int first)
{
  int      sf = -1, opc = base >> 29 & 3, negate = base >> 21 & 1;
  uint32_t rd = rd_field, rn = rn_field, rm, bits;
  int      i = first;
  int64_t  v, amount = 0;
  int      shift = 0;

  if (i < o->n && is_immediate(o->v[o->n - 1])) {
    /* the immediate form, whose destination may be sp unless flags are set */
    if (rd_field < 0 && !gpr(o, i++, opc == 3 ? AS_ZR : AS_SP, &sf, &rd))
      return 0;
    if (rn_field < 0 && !gpr(o, i++, AS_ZR, &sf, &rn))
      return 0;
    if (!constant(o, i, INT64_MIN, INT64_MAX, &v))
      return 0;
    if (!bitmask(negate ? ~(uint64_t)v : (uint64_t)v, sf, &bits))
      return bad(o, "not an immediate of a logical instruction");
    in->word = 0x12000000 | (uint32_t)sf << 31 | (uint32_t)opc << 29 | bits | rn << 5 | rd;
    return 1;
  }
  if (rd_field < 0 && !gpr(o, i++, AS_ZR, &sf, &rd))
    return 0;
  if (rn_field < 0 && !gpr(o, i++, AS_ZR, &sf, &rn))
    return 0;
  if (!gpr(o, i++, AS_ZR, &sf, &rm))
    return 0;
  if (i < o->n && (shift = modifier(o, i, shifts, 4, sf ? 63 : 31, &amount)) < 0)
    return bad(o, "unknown shift");
  in->word = base | (uint32_t)sf << 31 | (uint32_t)shift << 22 | rm << 16 | (uint32_t)amount << 10
             | rn << 5 | rd;
  return 1;
}

/* movz, movn and movk with an optional lsl */
static int
wide(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = -1;
  uint32_t rd;
  int64_t  v, amount = 0;

  if (!gpr(o, 0, AS_ZR, &sf, &rd) || !constant(o, 1, 0, 0xffff, &v))
    return 0;
  if (o->n > 2 && (modifier(o, 2, shifts, 1, sf ? 48 : 16, &amount) || amount % 16))
    return bad(o, "the shift is lsl of a multiple of 16");
  in->word = base | (uint32_t)sf << 31 | (uint32_t)(amount / 16) << 21 | (uint32_t)v << 5 | rd;
  return 1;
}

/* the halfword that holds all of v that is set, -1 if more than one does */
static int
halfword(uint64_t v, int sf)
{
  for (int i = 0; i < (sf ? 4 : 2); ++i)
    if (!(v & ~((uint64_t)0xffff << 16 * i)))
      return i;
  return -1;
}

/* mov of a number is movz, movn or orr, the first that can hold it */
static int
mov_number(struct Ops *o, struct Inst *in)
{
  int        sf = -1, h;
  uint32_t   rd, bits;
  int64_t    v;
  uint64_t   u, n;
  struct Reg r;

  if (o->n < 2 || !parse_reg(o->v[0], &r))
    return bad(o, "a register is needed");
  sf = r.size == 3;
  if (!constant(o, 1, INT64_MIN, INT64_MAX, &v))
    return 0;
  u = sf ? (uint64_t)v : (uint64_t)v & 0xffffffff;
  n = sf ? ~u : ~u & 0xffffffff;
  if (!sf && v >> 32 && v >> 32 != -1)
    return bad(o, "the number does not fit");
  if (!r.sp && (h = halfword(u, sf)) >= 0) {
    if (!gpr(o, 0, AS_ZR, &sf, &rd))
      return 0;
    in->word = 0x52800000 | (uint32_t)sf << 31 | (uint32_t)h << 21
               | (uint32_t)(u >> 16 * h & 0xffff) << 5 | rd;
    return 1;
  }
  if (!r.sp && (h = halfword(n, sf)) >= 0) {
    if (!gpr(o, 0, AS_ZR, &sf, &rd))
      return 0;
    in->word = 0x12800000 | (uint32_t)sf << 31 | (uint32_t)h << 21
               | (uint32_t)(n >> 16 * h & 0xffff) << 5 | rd;
    return 1;
  }
  if (!bitmask(u, sf, &bits))
    return bad(o, "the number needs movz and movk");
  if (!gpr(o, 0, AS_SP, &sf, &rd))
    return 0;
  in->word = 0x32000000 | (uint32_t)sf << 31 | bits | ZR << 5 | rd;
  return 1;
}

/* the element moves: umov, smov, ins and dup */
static uint32_t
imm5(const struct Reg *r)
{
  return ((uint32_t)r->index << (r->size + 1) | 1u << r->size) << 16;
}

static int
element_to_general(struct Ops *o, struct Inst *in, int sign)
{
  struct Reg d, s;

  if (o->n != 2 || !parse_reg(o->v[0], &d) || d.class != REG_GEN || d.sp || !parse_reg(o->v[1], &s)
      || s.class != REG_VEC || s.index < 0)
    return bad(o, "a general register and an element are needed");
  if (sign ? s.size >= d.size : (s.size == 3) != (d.size == 3))
    return bad(o, "the element does not match the register");
  in->word =
      (sign ? 0x0e002c00 : 0x0e003c00) | (uint32_t)(d.size == 3) << 30 | imm5(&s) | s.n << 5 | d.n;
  return 1;
}

static int
to_element(struct Ops *o, struct Inst *in)
{
  struct Reg d, s;

  if (o->n != 2 || !parse_reg(o->v[0], &d) || d.class != REG_VEC || d.index < 0
      || !parse_reg(o->v[1], &s))
    return bad(o, "an element and what goes in it are needed");
  if (s.class == REG_GEN && !s.sp && (s.size == 3) == (d.size == 3)) {
    in->word = 0x4e001c00 | imm5(&d) | s.n << 5 | d.n;
    return 1;
  }
  if (s.class == REG_VEC && s.index >= 0 && s.size == d.size) {
    in->word = 0x6e000400 | imm5(&d) | (uint32_t)s.index << s.size << 11 | s.n << 5 | d.n;
    return 1;
  }
  return bad(o, "what goes in the element does not match it");
}

static int
mov(struct Ops *o, struct Inst *in, uint32_t base)
{
  struct Reg d, s;

  UNUSED(base);
  if (o->n != 2 || !parse_reg(o->v[0], &d))
    return bad(o, "two operands are needed, the first a register");
  if (is_immediate(o->v[1]))
    return mov_number(o, in);
  if (!parse_reg(o->v[1], &s))
    return bad(o, "a register or a number is needed");
  if (d.class == REG_GEN && s.class == REG_GEN) {
    int      sf = -1;
    uint32_t rd, rn;

    if (!d.sp && !s.sp)
      return logical(o, in, 0x2a000000, -1, ZR, 0);
    if (!gpr(o, 0, d.sp ? AS_SP : AS_ZR, &sf, &rd) || !gpr(o, 1, s.sp ? AS_SP : AS_ZR, &sf, &rn))
      return 0;
    in->word = 0x11000000 | (uint32_t)sf << 31 | rn << 5 | rd;
    return 1;
  }
  if (d.class == REG_GEN && s.class == REG_VEC)
    return element_to_general(o, in, 0);
  if (d.class == REG_VEC && d.index >= 0)
    return to_element(o, in);
  if (d.class == REG_VEC && s.class == REG_VEC && s.index < 0 && d.size == 0 && s.size == 0
      && d.q == s.q) {
    in->word = 0x0ea01c00 | (uint32_t)d.q << 30 | s.n << 16 | s.n << 5 | d.n;
    return 1;
  }
  if (d.class == REG_FP && s.class == REG_VEC && s.index >= 0 && s.size == d.size) {
    in->word = 0x5e000400 | imm5(&s) | s.n << 5 | d.n;
    return 1;
  }
  return bad(o, "no mov between these");
}

/* rd, rn, rm and no more */
static int
three(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = -1;
  uint32_t rd, rn, rm;

  if (o->n != 3)
    return bad(o, "three registers are needed");
  if (!gpr(o, 0, AS_ZR, &sf, &rd) || !gpr(o, 1, AS_ZR, &sf, &rn) || !gpr(o, 2, AS_ZR, &sf, &rm))
    return 0;
  in->word = base | (uint32_t)sf << 31 | rm << 16 | rn << 5 | rd;
  return 1;
}

/* rd and rn, with the third register field given: rbit, clz, ngc, mul */
static int
two(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = -1;
  uint32_t rd, rn;

  if (o->n != 2)
    return bad(o, "two registers are needed");
  if (!gpr(o, 0, AS_ZR, &sf, &rd) || !gpr(o, 1, AS_ZR, &sf, &rn))
    return 0;
  /* rev of the whole register has another number when it is 64 bits */
  if (base == 0x5ac00800 && sf)
    base = 0x5ac00c00;
  in->word = base | (uint32_t)sf << 31 | rn << 5 | rd;
  return 1;
}

/* neg, negs and mvn: rd, then a register that may be shifted */
static int
negate(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = -1, shift = 0;
  uint32_t rd, rm;
  int64_t  amount = 0;

  if (!gpr(o, 0, AS_ZR, &sf, &rd) || !gpr(o, 1, AS_ZR, &sf, &rm))
    return 0;
  /* mvn is a logical instruction, which may also rotate */
  if (o->n > 2
      && (shift = modifier(
              o, 2, shifts, (base & 0x1f000000) == 0x0a000000 ? 4 : 3, sf ? 63 : 31, &amount
          )) < 0)
    return bad(o, "unknown shift");
  in->word = base | (uint32_t)sf << 31 | (uint32_t)shift << 22 | rm << 16 | (uint32_t)amount << 10
             | ZR << 5 | rd;
  return 1;
}

/* madd and msub take four, mul and mneg three with the zero register as the fourth */
static int
multiply(struct Ops *o, struct Inst *in, uint32_t base)
{
  int sf = -1, narrow = -1;
  /* smaddl and its kind are of two w registers into an x one */
  int      lengthens = (base & 0x00600000) == 0x00200000;
  uint32_t rd, rn, rm, ra = ZR;
  int      four = o->n == 4;

  if (!gpr(o, 0, AS_ZR, &sf, &rd))
    return 0;
  if (lengthens)
    narrow = 0;
  else
    narrow = sf;
  if (!gpr(o, 1, AS_ZR, &narrow, &rn) || !gpr(o, 2, AS_ZR, &narrow, &rm))
    return 0;
  if (four && !gpr(o, 3, AS_ZR, &sf, &ra))
    return 0;
  in->word = base | (uint32_t)(sf && !lengthens && !(base & 0x00400000)) << 31 | rm << 16 | ra << 10
             | rn << 5 | rd;
  return 1;
}

/* sbfm, bfm and ubfm, and the shifts, extensions and field moves that are written with them */
enum Bits { B_RAW, B_LSL, B_LSR, B_ASR, B_ROR, B_EXTEND, B_EXTRACT, B_INSERT };

static int
bitfield(struct Ops *o, struct Inst *in, uint32_t base, enum Bits kind, int width)
{
  int      sf = -1, source = -1;
  uint32_t rd, rn;
  int64_t  r = 0, s = 0, lsb, n;
  uint32_t wide_bits;
  int      bits;

  if (!gpr(o, 0, AS_ZR, &sf, &rd))
    return 0;
  bits      = sf ? 64 : 32;
  wide_bits = (uint32_t)sf << 31 | (uint32_t)sf << 22;
  if (kind == B_EXTEND) {
    /* the source is a w register whatever the destination */
    source = 0;
    if (!gpr(o, 1, AS_ZR, &source, &rn))
      return 0;
    in->word = base | wide_bits | (uint32_t)(width - 1) << 10 | rn << 5 | rd;
    return 1;
  }
  if (!gpr(o, 1, AS_ZR, &sf, &rn))
    return 0;
  if ((kind == B_LSL || kind == B_LSR || kind == B_ASR || kind == B_ROR) && o->n == 3
      && !is_immediate(o->v[2])) {
    static const uint32_t variable[] = {
        [B_LSL] = 0x1ac02000, [B_LSR] = 0x1ac02400, [B_ASR] = 0x1ac02800, [B_ROR] = 0x1ac02c00
    };

    return three(o, in, variable[kind]);
  }
  switch (kind) {
    case B_LSL:
    case B_LSR:
    case B_ASR:
    case B_ROR:
      if (!constant(o, 2, 0, bits - 1, &n))
        return 0;
      if (kind == B_ROR) {
        /* extr of a register with itself */
        in->word = 0x13800000 | wide_bits | rn << 16 | (uint32_t)n << 10 | rn << 5 | rd;
        return 1;
      }
      r = kind == B_LSL ? (bits - n) % bits : n;
      s = kind == B_LSL ? bits - 1 - n : bits - 1;
      break;
    case B_RAW:
      if (!constant(o, 2, 0, bits - 1, &r) || !constant(o, 3, 0, bits - 1, &s))
        return 0;
      break;
    default:
      if (!constant(o, 2, 0, bits - 1, &lsb) || !constant(o, 3, 1, bits - lsb, &n))
        return 0;
      r = kind == B_EXTRACT ? lsb : (bits - lsb) % bits;
      s = kind == B_EXTRACT ? lsb + n - 1 : n - 1;
      break;
  }
  in->word = base | wide_bits | (uint32_t)r << 16 | (uint32_t)s << 10 | rn << 5 | rd;
  return 1;
}

static int
shift_left(struct Ops *o, struct Inst *in, uint32_t base)
{
  return bitfield(o, in, base, B_LSL, 0);
}

static int
shift_right(struct Ops *o, struct Inst *in, uint32_t base)
{
  return bitfield(o, in, base, B_LSR, 0);
}

static int
shift_arithmetic(struct Ops *o, struct Inst *in, uint32_t base)
{
  return bitfield(o, in, base, B_ASR, 0);
}

static int
rotate(struct Ops *o, struct Inst *in, uint32_t base)
{
  return bitfield(o, in, base, B_ROR, 0);
}

static int
extend_byte(struct Ops *o, struct Inst *in, uint32_t base)
{
  return bitfield(o, in, base, B_EXTEND, 8);
}

static int
extend_half(struct Ops *o, struct Inst *in, uint32_t base)
{
  return bitfield(o, in, base, B_EXTEND, 16);
}

static int
extend_word(struct Ops *o, struct Inst *in, uint32_t base)
{
  return bitfield(o, in, base, B_EXTEND, 32);
}

static int
field_raw(struct Ops *o, struct Inst *in, uint32_t base)
{
  return bitfield(o, in, base, B_RAW, 0);
}

static int
field_extract(struct Ops *o, struct Inst *in, uint32_t base)
{
  return bitfield(o, in, base, B_EXTRACT, 0);
}

static int
field_insert(struct Ops *o, struct Inst *in, uint32_t base)
{
  return bitfield(o, in, base, B_INSERT, 0);
}

/* puts the zero register of the width of the first operand at i, for the forms that imply it */
static int
imply_zero(struct Ops *o, int i)
{
  static char zr64[] = "xzr", zr32[] = "wzr";
  struct Reg  d;

  if (o->n < 2 || o->n >= OPERANDS_MAX || !parse_reg(o->v[0], &d))
    return bad(o, "wrong operands");
  memmove(o->v + i + 1, o->v + i, (o->n - i) * sizeof(*o->v));
  o->v[i] = d.size == 3 ? zr64 : zr32;
  ++o->n;
  return 1;
}

/* bfc is bfi of the zero register */
static int
field_clear(struct Ops *o, struct Inst *in, uint32_t base)
{
  return imply_zero(o, 1) && bitfield(o, in, base, B_INSERT, 0);
}

/* ngc is sbc from the zero register */
static int
negate_carry(struct Ops *o, struct Inst *in, uint32_t base)
{
  return imply_zero(o, 1) && three(o, in, base);
}

static int
extr(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = -1;
  uint32_t rd, rn, rm;
  int64_t  lsb;

  if (!gpr(o, 0, AS_ZR, &sf, &rd) || !gpr(o, 1, AS_ZR, &sf, &rn) || !gpr(o, 2, AS_ZR, &sf, &rm)
      || !constant(o, 3, 0, sf ? 63 : 31, &lsb))
    return 0;
  in->word = base | (uint32_t)sf << 31 | (uint32_t)sf << 22 | rm << 16 | (uint32_t)lsb << 10
             | rn << 5 | rd;
  return 1;
}

/* csel and its kind: rd, rn, rm, cond */
static int
select4(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = -1, c;
  uint32_t rd, rn, rm;

  if (!gpr(o, 0, AS_ZR, &sf, &rd) || !gpr(o, 1, AS_ZR, &sf, &rn) || !gpr(o, 2, AS_ZR, &sf, &rm))
    return 0;
  if (o->n != 4 || (c = condition(o->v[3])) < 0)
    return bad(o, "a condition is needed");
  in->word = base | (uint32_t)sf << 31 | rm << 16 | (uint32_t)c << 12 | rn << 5 | rd;
  return 1;
}

/* cset and csetm, with the zero register twice, and cinc, cinv and cneg with rn twice. each
 * selects on the opposite of the condition written */
static int
select_one(struct Ops *o, struct Inst *in, uint32_t base, int operands)
{
  int      sf = -1, c;
  uint32_t rd, rn = ZR;

  if (o->n != operands + 1 || !gpr(o, 0, AS_ZR, &sf, &rd))
    return bad(o, "wrong operands");
  if (operands == 2 && !gpr(o, 1, AS_ZR, &sf, &rn))
    return 0;
  if ((c = condition(o->v[operands])) < 0 || c >= 14)
    return bad(o, "a condition other than al and nv is needed");
  in->word = base | (uint32_t)sf << 31 | rn << 16 | (uint32_t)(c ^ 1) << 12 | rn << 5 | rd;
  return 1;
}

static int
select_set(struct Ops *o, struct Inst *in, uint32_t base)
{
  return select_one(o, in, base, 1);
}

static int
select_change(struct Ops *o, struct Inst *in, uint32_t base)
{
  return select_one(o, in, base, 2);
}

/* ccmp and ccmn: rn, rm or a number up to 31, the flags otherwise, cond */
static int
conditional_compare(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = -1, c;
  uint32_t rn, rm;
  int64_t  flags, imm;

  if (o->n != 4 || !gpr(o, 0, AS_ZR, &sf, &rn))
    return bad(o, "four operands are needed");
  if (is_immediate(o->v[1])) {
    if (!constant(o, 1, 0, 31, &imm))
      return 0;
    rm = imm;
    base |= 0x800;
  } else if (!gpr(o, 1, AS_ZR, &sf, &rm)) {
    return 0;
  }
  if (!constant(o, 2, 0, 15, &flags))
    return 0;
  if ((c = condition(o->v[3])) < 0)
    return bad(o, "a condition is needed");
  in->word = base | (uint32_t)sf << 31 | rm << 16 | (uint32_t)c << 12 | rn << 5 | (uint32_t)flags;
  return 1;
}

static int
branch(struct Ops *o, struct Inst *in, uint32_t base)
{
  in->word = base;
  return o->n == 1 ? target(o, 0, in, base & 0x80000000 ? FIELD_CALL : FIELD_JUMP)
                   : bad(o, "a target is needed");
}

static int
branch_if(struct Ops *o, struct Inst *in, uint32_t base)
{
  in->word = base;
  return o->n == 1 ? target(o, 0, in, FIELD_COND) : bad(o, "a target is needed");
}

static int
compare_branch(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = -1;
  uint32_t rt;

  if (o->n != 2 || !gpr(o, 0, AS_ZR, &sf, &rt))
    return bad(o, "a register and a target are needed");
  in->word = base | (uint32_t)sf << 31 | rt;
  return target(o, 1, in, FIELD_COND);
}

static int
test_branch(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = -1;
  uint32_t rt;
  int64_t  bit;

  /* w names the same bits as x below 32, and x is what a disassembler writes w for */
  if (o->n != 3 || !gpr(o, 0, AS_ZR, &sf, &rt) || !constant(o, 1, 0, sf ? 63 : 31, &bit))
    return bad(o, "a register, a bit and a target are needed");
  in->word = base | (uint32_t)(bit >> 5) << 31 | (uint32_t)(bit & 31) << 19 | rt;
  return target(o, 2, in, FIELD_TEST);
}

/* br, blr and ret, which takes x30 when none is given */
static int
branch_register(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = 1;
  uint32_t rn = 30;

  if ((o->n || base != 0xd65f0000) && !gpr(o, 0, AS_ZR, &sf, &rn))
    return 0;
  in->word = base | rn << 5;
  return 1;
}

static int
address(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      sf = 1;
  uint32_t rd;

  if (o->n != 2 || !gpr(o, 0, AS_ZR, &sf, &rd))
    return bad(o, "a register and a symbol are needed");
  in->word = base | rd;
  return target(o, 1, in, base & 0x80000000 ? FIELD_ADRP : FIELD_ADR);
}

static int
exception(struct Ops *o, struct Inst *in, uint32_t base)
{
  int64_t v = 0;

  if (o->n && !constant(o, 0, 0, 0xffff, &v))
    return 0;
  in->word = base | (uint32_t)v << 5;
  return 1;
}

/* nothing but the mnemonic */
static int
plain(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n)
    return bad(o, "no operand is taken");
  in->word = base;
  return 1;
}

static int
hint(struct Ops *o, struct Inst *in, uint32_t base)
{
  int64_t v;

  if (!constant(o, 0, 0, 127, &v))
    return 0;
  in->word = base | (uint32_t)v << 5;
  return 1;
}

static int
landing(struct Ops *o, struct Inst *in, uint32_t base)
{
  static const char *const kinds[] = {"c", "j", "jc"};
  int                      k       = 0;

  if (o->n) {
    for (k = 0; k < 3 && !word_eq(o->v[0], kinds[k]); ++k)
      ;
    if (k == 3)
      return bad(o, "bti takes c, j or jc");
    ++k;
  }
  in->word = base + ((uint32_t)k << 6);
  return 1;
}

/* the options of dmb, dsb and isb */
static int
barrier(struct Ops *o, struct Inst *in, uint32_t base)
{
  static const struct {
    const char *name;
    int         n;
  } kinds[] = {
      {"sy", 15},
      {"st", 14},
      {"ld", 13},
      {"ish", 11},
      {"ishst", 10},
      {"ishld", 9},
      {"nsh", 7},
      {"nshst", 6},
      {"nshld", 5},
      {"osh", 3},
      {"oshst", 2},
      {"oshld", 1}
  };
  int64_t v = 15;

  if (o->n) {
    size_t i;

    for (i = 0; i < ARRAY_SIZE(kinds) && !word_eq(o->v[0], kinds[i].name); ++i)
      ;
    if (i < ARRAY_SIZE(kinds))
      v = kinds[i].n;
    else if (!constant(o, 0, 0, 15, &v))
      return 0;
  }
  in->word = base | (uint32_t)v << 8;
  return 1;
}

/* a system register by its name, or as s3_3_c13_c0_2 */
static int
system_register(const char *s, uint32_t *out)
{
#define SYS(op0, op1, crn, crm, op2)                                                               \
  ((op0) << 19 | (op1) << 16 | (crn) << 12 | (crm) << 8 | (op2) << 5)
  static const struct {
    const char *name;
    uint32_t    bits;
  } named[] = {
      {"tpidr_el0", SYS(3, 3, 13, 0, 2)},
      {"tpidrro_el0", SYS(3, 3, 13, 0, 3)},
      {"fpcr", SYS(3, 3, 4, 4, 0)},
      {"fpsr", SYS(3, 3, 4, 4, 1)},
      {"nzcv", SYS(3, 3, 4, 2, 0)},
      {"dczid_el0", SYS(3, 3, 0, 0, 7)},
      {"ctr_el0", SYS(3, 3, 0, 0, 1)},
      {"cntvct_el0", SYS(3, 3, 14, 0, 2)},
      {"cntfrq_el0", SYS(3, 3, 14, 0, 0)},
      {"midr_el1", SYS(3, 0, 0, 0, 0)},
      {"mpidr_el1", SYS(3, 0, 0, 0, 5)},
      {"id_aa64pfr0_el1", SYS(3, 0, 0, 4, 0)},
      {"id_aa64isar0_el1", SYS(3, 0, 0, 6, 0)},
      {"id_aa64isar1_el1", SYS(3, 0, 0, 6, 1)},
      {"id_aa64mmfr0_el1", SYS(3, 0, 0, 7, 0)},
      {"rndr", SYS(3, 3, 2, 4, 0)},
  };
  static const int max[5] = {3, 7, 15, 15, 7};
  int              part[5], end = 0;

  for (size_t i = 0; i < ARRAY_SIZE(named); ++i)
    if (word_eq(s, named[i].name)) {
      *out = named[i].bits;
      return 1;
    }
  if (sscanf(
          s,
          "%*1[sS]%d_%d_%*1[cC]%d_%*1[cC]%d_%d%n",
          &part[0],
          &part[1],
          &part[2],
          &part[3],
          &part[4],
          &end
      ) != 5
      || !end || s[end] || part[0] < 2)
    return 0;
  for (int i = 0; i < 5; ++i)
    if (part[i] < 0 || part[i] > max[i])
      return 0;
  *out = SYS(part[0], part[1], part[2], part[3], part[4]);
  return 1;
#undef SYS
}

static int
system_move(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      read = base >> 21 & 1, sf = 1;
  uint32_t rt, reg;

  if (o->n != 2 || !gpr(o, read ? 0 : 1, AS_ZR, &sf, &rt))
    return bad(o, "a system register and a general one are needed");
  if (!system_register(o->v[read ? 1 : 0], &reg))
    return bad(o, "unknown system register");
  in->word = base | reg | rt;
  return 1;
}

/* dc and ic: an operation, and a register for those by address */
static int
cache(struct Ops *o, struct Inst *in, uint32_t base)
{
  static const struct {
    const char *name;
    uint32_t    word;
    int         takes;
  } ops[] = {
      {"zva", 0xd50b7420, 1},
      {"cvau", 0xd50b7b20, 1},
      {"civac", 0xd50b7e20, 1},
      {"cvac", 0xd50b7a20, 1},
      {"ivac", 0xd5087620, 1},
      {"ivau", 0xd50b7520, 1},
      {"iallu", 0xd508751f, 0},
      {"ialluis", 0xd508711f, 0},
  };
  int      sf = 1;
  uint32_t rt = 0;

  UNUSED(base);
  for (size_t i = 0; i < ARRAY_SIZE(ops); ++i) {
    if (!o->n || !word_eq(o->v[0], ops[i].name))
      continue;
    if (o->n != 1 + ops[i].takes || (ops[i].takes && !gpr(o, 1, AS_ZR, &sf, &rt)))
      return bad(o, "wrong operands");
    in->word = ops[i].word | rt;
    return 1;
  }
  return bad(o, "unknown operation");
}

/* addresses */

struct Address {
  uint32_t     rn;
  int64_t      off;
  struct Expr *expr;
  int          mod;
  int          pre; /* written with ! */
  int          indexed;
  uint32_t     rm;
  int          extend, amount, scaled;
};

static int
split(struct Ops *o, char *s, char **v, int max)
{
  int n = 0, depth = 0;

  while (*(s = (char *)skip_space(s))) {
    char *start = s, *end;

    for (; *s && (depth || *s != ','); ++s)
      if (*s == '[' || *s == '{' || *s == '(')
        ++depth;
      else if (*s == ']' || *s == '}' || *s == ')')
        --depth;
    for (end = s; end > start && (end[-1] == ' ' || end[-1] == '\t'); --end)
      ;
    if (*s == ',')
      ++s;
    *end = 0;
    if (n == max)
      return bad(o, "too many operands") - 1;
    v[n++] = start;
  }
  return n;
}

/* [base], [base, #off], [base, #off]! and [base, index{, extend {#amount}}] */
static int
memory(struct Ops *o, int i, struct Address *a)
{
  struct Ops part = {.mnemonic = o->mnemonic};
  char      *s, *close;
  int        sf = 1;

  *a = (struct Address){0};
  if (i >= o->n || *o->v[i] != '[' || !(close = strrchr(o->v[i], ']')))
    return bad(o, "an address in [] is needed");
  s = o->v[i] + 1;
  if (close[1] == '!')
    a->pre = 1;
  else if (close[1])
    return bad(o, "text after the address");
  *close = 0;
  if ((part.n = split(o, s, part.v, 3)) < 1)
    return bad(o, "the address is empty");
  if (!gpr(&part, 0, AS_SP, &sf, &a->rn))
    return 0;
  if (part.n == 1)
    return 1;
  if (is_reg(part.v[1], REG_GEN)) {
    struct Reg r;
    int64_t    amount = 0;
    int        kind   = -1;

    parse_reg(part.v[1], &r);
    if (r.sp)
      return bad(o, "sp cannot be an index");
    a->indexed = 1;
    a->rm      = r.n;
    a->extend  = 3; /* lsl, which is uxtx */
    if (part.n == 3) {
      if (!modifier(&part, 2, shifts, 1, 4, &amount)) {
        a->scaled = 1;
      } else if ((kind = modifier(&part, 2, extends, 8, 4, &amount)) >= 0) {
        a->extend = kind;
        a->scaled = strchr(part.v[2], '#') != NULL || amount;
      } else {
        return bad(o, "unknown extension of the index");
      }
    }
    if ((a->extend & 3) < 2 || (a->extend & 1) != (r.size == 3))
      return bad(o, "the index is extended from its own width");
    a->amount = amount;
    return 1;
  }
  if (part.n != 2)
    return bad(o, "too much in the address");
  return value(o, part.v[1], &a->off, &a->expr, &a->mod);
}

/* a load or a store of one register. size is log2 of the bytes, opc says load, store or sign */
static int
load_store_one(struct Ops *o, struct Inst *in, int vector, int size, int opc, int unscaled_only)
{
  struct Address a;
  uint32_t       rt, word;
  struct Reg     r;
  int64_t        post;

  if (!parse_reg(o->v[0], &r))
    return bad(o, "a register is needed");
  rt   = r.n;
  word = (uint32_t)(size & 3) << 30 | (uint32_t)vector << 26
         | (uint32_t)(opc | (size >> 2) << 1) << 22;

  /* ldr of a symbol reads it relative to here */
  if (o->n == 2 && *o->v[1] != '[') {
    static const uint32_t general[] = {[2] = 0x18000000, [3] = 0x58000000};
    static const uint32_t floats[]  = {[2] = 0x1c000000, [3] = 0x5c000000, [4] = 0x9c000000};

    if (unscaled_only || !(opc == 1 || (opc == 2 && size == 2)) || size < 2
        || (!vector && size > 3))
      return bad(o, "an address in [] is needed");
    in->word = (vector ? floats[size] : opc == 2 ? 0x98000000 : general[size]) | rt;
    return target(o, 1, in, FIELD_LOAD);
  }
  if (!memory(o, 1, &a))
    return 0;
  word |= a.rn << 5 | rt;
  if (o->n == 3) {
    if (a.indexed || a.expr || a.off || a.pre || !constant(o, 2, -256, 255, &post))
      return bad(o, "only [base] is followed by a step of -256 to 255");
    in->word = 0x38000400 | word | (uint32_t)(post & 0x1ff) << 12;
    return 1;
  }
  if (o->n != 2)
    return bad(o, "wrong operands");
  if (a.indexed) {
    if (a.pre || unscaled_only || (a.amount && a.amount != size))
      return bad(o, "the index is shifted by the size of what moves");
    in->word = 0x38200800 | word | a.rm << 16 | (uint32_t)a.extend << 13
               | (uint32_t)(a.scaled && (size ? a.amount == size : 1)) << 12;
    return 1;
  }
  if (a.expr) {
    if (a.pre || unscaled_only)
      return bad(o, "a symbol cannot be used here");
    in->word = 0x39000000 | word;
    fixup(in, a.expr, FIELD_LDST, a.mod);
    in->fix.size = size;
    return 1;
  }
  if (a.pre) {
    if (a.off < -256 || a.off > 255 || unscaled_only)
      return bad(o, "the offset is out of range");
    in->word = 0x38000c00 | word | (uint32_t)(a.off & 0x1ff) << 12;
    return 1;
  }
  if (!unscaled_only && a.off >= 0 && !(a.off & ((1 << size) - 1)) && a.off >> size <= 0xfff) {
    in->word = 0x39000000 | word | (uint32_t)(a.off >> size) << 10;
    return 1;
  }
  /* what the scaled form cannot hold is left to the unscaled one */
  if (a.off < -256 || a.off > 255)
    return bad(o, "the offset is out of range");
  in->word = 0x38000000 | word | (uint32_t)(a.off & 0x1ff) << 12;
  return 1;
}

/* ldr, str, ldur and stur, whose size is that of the register */
static int
load_store(struct Ops *o, struct Inst *in, uint32_t base)
{
  struct Reg r;
  int        load = base & 1, unscaled = base >> 1 & 1;

  if (o->n < 2 || !parse_reg(o->v[0], &r) || r.sp || r.class == REG_VEC)
    return bad(o, "a register and an address are needed");
  if (r.class == REG_FP)
    return load_store_one(o, in, 1, r.size, load, unscaled);
  return load_store_one(o, in, 0, r.size, load, unscaled);
}

/* the byte, halfword and signed forms. base holds size, opc and whether unscaled */
static int
load_store_part(struct Ops *o, struct Inst *in, uint32_t base)
{
  int        size = base & 3, sign = base >> 2 & 1, load = base >> 3 & 1, unscaled = base >> 4 & 1;
  int        opc = load;
  struct Reg r;

  if (o->n < 2 || !parse_reg(o->v[0], &r) || r.class != REG_GEN || r.sp)
    return bad(o, "a general register and an address are needed");
  if (sign) {
    /* into 64 bits or into 32 */
    opc = r.size == 3 ? 2 : 3;
    if (size == 2 && r.size != 3)
      return bad(o, "an x register is needed");
  } else if (r.size != 2) {
    return bad(o, "a w register is needed");
  }
  return load_store_one(o, in, 0, size, opc, unscaled);
}

/* ldp, stp, ldnp, stnp and ldpsw */
static int
load_store_pair(struct Ops *o, struct Inst *in, uint32_t base)
{
  int            load = base & 1, nontemporal = base >> 1 & 1, sign = base >> 2 & 1;
  int            size, mode = 2, vector;
  uint32_t       rt, rt2, opc;
  struct Reg     r, r2;
  struct Address a;
  int64_t        off;

  if (o->n < 3 || !parse_reg(o->v[0], &r) || !parse_reg(o->v[1], &r2)
      || r.class != r2.class || r.size != r2.size || r.sp || r2.sp || r.class == REG_VEC
      || (r.size < 2))
    return bad(o, "two registers of one kind and an address are needed");
  rt     = r.n;
  rt2    = r2.n;
  vector = r.class == REG_FP;
  size   = r.size;
  if (sign) {
    if (vector || size != 3)
      return bad(o, "x registers are needed");
    size = 2;
    opc  = 1;
  } else {
    opc = vector ? size - 2 : (size == 3) << 1;
  }
  if (!memory(o, 2, &a))
    return 0;
  if (a.indexed || a.expr)
    return bad(o, "the offset of a pair is a number");
  off = a.off;
  if (o->n == 4) {
    if (a.off || a.pre || !constant(o, 3, INT32_MIN, INT32_MAX, &off))
      return bad(o, "only [base] is followed by a step");
    mode = 1;
  } else if (a.pre) {
    mode = 3;
  }
  if (nontemporal) {
    if (mode != 2)
      return bad(o, "the offset of ldnp and stnp does not step");
    mode = 0;
  }
  if (off & ((1 << size) - 1) || off >> size < -64 || off >> size > 63)
    return bad(o, "the offset is out of range");
  in->word = 0x28000000 | opc << 30 | (uint32_t)vector << 26 | (uint32_t)mode << 23
             | (uint32_t)load << 22 | (uint32_t)((off >> size) & 0x7f) << 15 | rt2 << 10 | a.rn << 5
             | rt;
  return 1;
}

/* the exclusive and the ordered ones: a status register for a store that may fail, one or two
 * registers and [base]. base holds the word, with the size of b and h in it */
enum {
  X_STATUS = 1, /* a w register first, for how it went */
  X_PAIR   = 2,
  X_SIZED  = 4, /* b or h in the mnemonic */
};

static int
exclusive(struct Ops *o, struct Inst *in, uint32_t base, int kind)
{
  int            sf = -1, w = 0, i = 0;
  uint32_t       rs = ZR, rt, rt2 = ZR;
  struct Address a;

  if (kind & X_STATUS && !gpr(o, i++, AS_ZR, &w, &rs))
    return 0;
  if (!gpr(o, i++, AS_ZR, &sf, &rt))
    return 0;
  if (kind & X_PAIR && !gpr(o, i++, AS_ZR, &sf, &rt2))
    return 0;
  if (o->n != i + 1 || !memory(o, i, &a) || a.indexed || a.expr || a.off || a.pre)
    return bad(o, "[base] is needed last");
  if (kind & X_SIZED) {
    if (sf)
      return bad(o, "a w register is needed");
  } else {
    base |= (uint32_t)(2 + sf) << 30;
  }
  in->word = base | rs << 16 | rt2 << 10 | a.rn << 5 | rt;
  return 1;
}

static int
store_status(struct Ops *o, struct Inst *in, uint32_t base)
{
  return exclusive(o, in, base, X_STATUS);
}

static int
store_status_sized(struct Ops *o, struct Inst *in, uint32_t base)
{
  return exclusive(o, in, base, X_STATUS | X_SIZED);
}

static int
store_status_pair(struct Ops *o, struct Inst *in, uint32_t base)
{
  return exclusive(o, in, base, X_STATUS | X_PAIR);
}

static int
ordered(struct Ops *o, struct Inst *in, uint32_t base)
{
  return exclusive(o, in, base, 0);
}

static int
ordered_sized(struct Ops *o, struct Inst *in, uint32_t base)
{
  return exclusive(o, in, base, X_SIZED);
}

static int
ordered_pair(struct Ops *o, struct Inst *in, uint32_t base)
{
  return exclusive(o, in, base, X_PAIR);
}

static int
prefetch(struct Ops *o, struct Inst *in, uint32_t base)
{
  static const char *const kinds[] = {"pld", "pli", "pst"}, *const levels[] = {"l1", "l2", "l3"},
                           *const when[] = {"keep", "strm"};
  struct Address                  a;
  int                             op = -1;

  for (int i = 0; o->n == 2 && i < 18; ++i) {
    char name[16];

    snprintf(name, sizeof(name), "%s%s%s", kinds[i / 6], levels[i / 2 % 3], when[i % 2]);
    if (word_eq(o->v[0], name))
      op = i / 6 << 3 | i / 2 % 3 << 1 | i % 2;
  }
  if (op < 0 || !memory(o, 1, &a) || a.indexed || a.expr || a.pre || a.off < 0 || a.off % 8
      || a.off / 8 > 0xfff)
    return bad(o, "a kind of prefetch and an address are needed");
  in->word = base | (uint32_t)(a.off / 8) << 10 | a.rn << 5 | op;
  return 1;
}

/* floating point */

/* the type field of s, d and h */
static int
fp_type(const struct Ops *o, int size, uint32_t *type)
{
  if (size < 1 || size > 3)
    return bad(o, "h, s or d registers are needed");
  *type = (uint32_t)(size == 2 ? 0 : size == 3 ? 1 : 3) << 22;
  return 1;
}

static int
fp_two_source(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      size = -1;
  uint32_t rd, rn, rm, type;

  if (o->n != 3 || !fpr(o, 0, &size, &rd) || !fpr(o, 1, &size, &rn) || !fpr(o, 2, &size, &rm)
      || !fp_type(o, size, &type))
    return 0;
  in->word = base | type | rm << 16 | rn << 5 | rd;
  return 1;
}

static int
fp_one_source(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      size = -1;
  uint32_t rd, rn, type;

  if (o->n != 2 || !fpr(o, 0, &size, &rd) || !fpr(o, 1, &size, &rn) || !fp_type(o, size, &type))
    return 0;
  in->word = base | type | rn << 5 | rd;
  return 1;
}

static int
fp_convert(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      to = -1, from = -1;
  uint32_t rd, rn, type, out;

  if (o->n != 2 || !fpr(o, 0, &to, &rd) || !fpr(o, 1, &from, &rn) || !fp_type(o, from, &type))
    return 0;
  if (to == from || to < 1 || to > 3)
    return bad(o, "two different sizes of h, s and d are needed");
  out      = to == 2 ? 4 : to == 3 ? 5 : 7;
  in->word = base | type | out << 15 | rn << 5 | rd;
  return 1;
}

static int
fp_three_source(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      size = -1;
  uint32_t rd, rn, rm, ra, type;

  if (o->n != 4 || !fpr(o, 0, &size, &rd) || !fpr(o, 1, &size, &rn) || !fpr(o, 2, &size, &rm)
      || !fpr(o, 3, &size, &ra) || !fp_type(o, size, &type))
    return 0;
  in->word = base | type | rm << 16 | ra << 10 | rn << 5 | rd;
  return 1;
}

static int
fp_compare(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      size = -1;
  uint32_t rn, rm = 0, type;

  if (o->n != 2 || !fpr(o, 0, &size, &rn) || !fp_type(o, size, &type))
    return 0;
  if (is_immediate(o->v[1])) {
    const char *s = skip_space(*o->v[1] == '#' ? o->v[1] + 1 : o->v[1]);

    if (strtod(s, NULL) != 0)
      return bad(o, "a register or 0.0 is compared with");
    base |= 8;
  } else if (!fpr(o, 1, &size, &rm)) {
    return 0;
  }
  in->word = base | type | rm << 16 | rn << 5;
  return 1;
}

/* fccmp and fccmpe: rn, rm, flags, cond. fcsel: rd, rn, rm, cond */
static int
fp_conditional_compare(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      size = -1, c;
  uint32_t rn, rm, type;
  int64_t  flags;

  if (o->n != 4 || !fpr(o, 0, &size, &rn) || !fpr(o, 1, &size, &rm) || !fp_type(o, size, &type)
      || !constant(o, 2, 0, 15, &flags) || (c = condition(o->v[3])) < 0)
    return bad(o, "two registers, flags and a condition are needed");
  in->word = base | type | rm << 16 | (uint32_t)c << 12 | rn << 5 | (uint32_t)flags;
  return 1;
}

static int
fp_select(struct Ops *o, struct Inst *in, uint32_t base)
{
  int      size = -1, c;
  uint32_t rd, rn, rm, type;

  if (o->n != 4 || !fpr(o, 0, &size, &rd) || !fpr(o, 1, &size, &rn) || !fpr(o, 2, &size, &rm)
      || !fp_type(o, size, &type) || (c = condition(o->v[3])) < 0)
    return bad(o, "three registers and a condition are needed");
  in->word = base | type | rm << 16 | (uint32_t)c << 12 | rn << 5 | rd;
  return 1;
}

/* between a general register and a floating point one: base has the rounding and the operation */
static int
fp_general(const struct Ops *o, struct Inst *in, uint32_t base, int to_general)
{
  int      sf = -1, size = -1;
  uint32_t general, floating, type;

  if (o->n != 2 || !gpr(o, to_general ? 0 : 1, AS_ZR, &sf, &general)
      || !fpr(o, to_general ? 1 : 0, &size, &floating) || !fp_type(o, size, &type))
    return 0;
  in->word = base | (uint32_t)sf << 31 | type
             | (to_general ? floating << 5 | general : general << 5 | floating);
  return 1;
}

static int
fp_to_general(struct Ops *o, struct Inst *in, uint32_t base)
{
  return fp_general(o, in, base, 1);
}

static int
general_to_fp(struct Ops *o, struct Inst *in, uint32_t base)
{
  return fp_general(o, in, base, 0);
}

/* the eight bits of the immediate of fmov: a sign, three bits of exponent and four of fraction */
static int
fp_immediate(const char *s, uint32_t *out)
{
  double v = strtod(s, NULL);

  for (int i = 0; i < 256; ++i) {
    int    e = (i >> 4 & 7) ^ 4;
    double m = (16 + (i & 15)) / 16.0;

    for (int k = 0; k < e; ++k)
      m *= 2;
    m /= 8;
    if (v == (i & 128 ? -m : m)) {
      *out = i;
      return 1;
    }
  }
  return 0;
}

static int
fmov(struct Ops *o, struct Inst *in, uint32_t base)
{
  struct Reg d, s;
  uint32_t   type, imm;

  UNUSED(base);
  if (o->n != 2 || !parse_reg(o->v[0], &d))
    return bad(o, "two operands are needed, the first a register");
  if (is_immediate(o->v[1])) {
    const char *v = skip_space(*o->v[1] == '#' ? o->v[1] + 1 : o->v[1]);

    if (d.class != REG_FP || !fp_type(o, d.size, &type) || !fp_immediate(v, &imm))
      return bad(o, "not an immediate of fmov");
    in->word = 0x1e201000 | type | imm << 13 | d.n;
    return 1;
  }
  if (!parse_reg(o->v[1], &s))
    return bad(o, "a register or a number is needed");
  if (d.class == REG_FP && s.class == REG_FP)
    return fp_one_source(o, in, 0x1e204000);
  /* the upper half of a vector */
  if (d.class == REG_GEN && s.class == REG_VEC && s.size == 3 && s.index == 1 && d.size == 3) {
    in->word = 0x9eae0000 | s.n << 5 | d.n;
    return 1;
  }
  if (s.class == REG_GEN && d.class == REG_VEC && d.size == 3 && d.index == 1 && s.size == 3) {
    in->word = 0x9eaf0000 | s.n << 5 | d.n;
    return 1;
  }
  if ((d.class == REG_GEN && s.class == REG_FP && (s.size == d.size || s.size == 1))
      || (s.class == REG_GEN && d.class == REG_FP && (s.size == d.size || d.size == 1)))
    return d.class == REG_GEN ? fp_general(o, in, 0x1e260000, 1) : fp_general(o, in, 0x1e270000, 0);
  return bad(o, "no fmov between these");
}

/* vectors */

enum Lanes {
  L_ANY,   /* 8b to 2d */
  L_INT,   /* not 2d */
  L_BYTES, /* 8b and 16b only, and the size field is part of the operation */
  L_FLOAT, /* 2s, 4s and 2d */
};

static int
lanes(const struct Ops *o, const struct Reg *r, enum Lanes kind, uint32_t *bits)
{
  if (r->size == 3 && !r->q)
    return bad(o, "no 1d arrangement");
  if ((kind == L_INT && r->size == 3) || (kind == L_BYTES && r->size)
      || (kind == L_FLOAT && r->size < 2))
    return bad(o, "not an arrangement of this instruction");
  *bits = (uint32_t)r->q << 30;
  if (kind == L_FLOAT)
    *bits |= (uint32_t)(r->size == 3) << 22;
  else if (kind != L_BYTES)
    *bits |= (uint32_t)r->size << 22;
  return 1;
}

static int
same_shape(const struct Reg *a, const struct Reg *b)
{
  return a->size == b->size && a->q == b->q;
}

static int
vector_three(struct Ops *o, struct Inst *in, uint32_t base, enum Lanes kind)
{
  struct Reg d, n, m;
  uint32_t   bits;

  if (o->n != 3 || !vec(o, 0, &d) || !vec(o, 1, &n) || !vec(o, 2, &m) || !same_shape(&d, &n)
      || !same_shape(&d, &m) || !lanes(o, &d, kind, &bits))
    return bad(o, "three vectors of one arrangement are needed");
  in->word = base | bits | m.n << 16 | n.n << 5 | d.n;
  return 1;
}

static int
vector_two(struct Ops *o, struct Inst *in, uint32_t base, enum Lanes kind)
{
  struct Reg d, n;
  uint32_t   bits;

  if (o->n < 2 || !vec(o, 0, &d) || !vec(o, 1, &n) || !same_shape(&d, &n)
      || !lanes(o, &d, kind, &bits))
    return bad(o, "two vectors of one arrangement are needed");
  in->word = base | bits | n.n << 5 | d.n;
  return 1;
}

/* dup of a general register or of one element into every lane */
static int
duplicate(struct Ops *o, struct Inst *in, uint32_t base)
{
  struct Reg d, s;

  UNUSED(base);
  if (o->n != 2 || !vec(o, 0, &d) || !parse_reg(o->v[1], &s) || (d.size == 3 && !d.q))
    return bad(o, "a vector and what fills it are needed");
  if (s.class == REG_GEN && !s.sp && (s.size == 3) == (d.size == 3)) {
    in->word = 0x0e000c00 | (uint32_t)d.q << 30 | 1u << (16 + d.size) | s.n << 5 | d.n;
    return 1;
  }
  if (s.class == REG_VEC && s.index >= 0 && s.size == d.size) {
    in->word = 0x0e000400 | (uint32_t)d.q << 30 | imm5(&s) | s.n << 5 | d.n;
    return 1;
  }
  return bad(o, "what fills the vector does not match it");
}

static int
unsigned_to_general(struct Ops *o, struct Inst *in, uint32_t base)
{
  UNUSED(base);
  return element_to_general(o, in, 0);
}

static int
signed_to_general(struct Ops *o, struct Inst *in, uint32_t base)
{
  UNUSED(base);
  return element_to_general(o, in, 1);
}

static int
insert(struct Ops *o, struct Inst *in, uint32_t base)
{
  UNUSED(base);
  return to_element(o, in);
}

/* movi of a byte in every lane, or of all zeros or ones in 64 bit lanes */
static int
move_immediate(struct Ops *o, struct Inst *in, uint32_t base)
{
  struct Reg d;
  int64_t    v;
  uint32_t   abc = 0, cmode = 0xe, op = 0;

  UNUSED(base);
  if (o->n != 2)
    return bad(o, "a vector and a number are needed");
  if (is_reg(o->v[0], REG_FP)) {
    int      size = -1;
    uint32_t rd;

    if (!fpr(o, 0, &size, &rd) || size != 3)
      return bad(o, "a d register is needed");
    d = (struct Reg){.class = REG_VEC, .n = rd, .size = 3};
  } else if (!vec(o, 0, &d)) {
    return 0;
  }
  if (!constant(o, 1, INT64_MIN, INT64_MAX, &v))
    return 0;
  if (d.size == 3) {
    op = 1;
    for (int i = 0; i < 8; ++i) {
      int byte = (uint64_t)v >> (8 * i) & 0xff;

      if (byte && byte != 0xff)
        return bad(o, "each byte of the number is 0 or 0xff");
      abc |= (uint32_t)(byte & 1) << i;
    }
  } else if (d.size == 0) {
    if (v < -128 || v > 255)
      return bad(o, "the number is of a byte");
    abc = v & 0xff;
  } else if (v >= 0 && v <= 0xff) {
    /* lanes of 16 and 32 bits take the number in their lowest byte */
    abc   = v;
    cmode = d.size == 1 ? 8 : 0;
  } else {
    return bad(o, "the number is of a byte");
  }
  in->word = 0x0f000400 | (uint32_t)d.q << 30 | op << 29 | (abc >> 5) << 16 | cmode << 12
             | (abc & 31) << 5 | d.n;
  return 1;
}

/* shifts of every lane by a number. narrow and long change the width of the lanes */
enum VShift { V_RIGHT, V_LEFT, V_NARROW, V_LONG };

static int
vector_shift(struct Ops *o, struct Inst *in, uint32_t base, enum VShift kind)
{
  struct Reg        d, n;
  const struct Reg *small;
  int64_t           shift = 0;
  int               esize, q;

  if (o->n < 2 || !vec(o, 0, &d) || !vec(o, 1, &n))
    return bad(o, "two vectors are needed");
  small = kind == V_LONG ? &n : &d;
  esize = 8 << small->size;
  q     = small->q;
  if (kind == V_NARROW ? n.size != d.size + 1 || !n.q
      : kind == V_LONG ? d.size != n.size + 1 || !d.q
                       : !same_shape(&d, &n) || (d.size == 3 && !d.q))
    return bad(o, "the arrangements do not match");
  /* sxtl and uxtl are a long shift by nothing */
  if (o->n > 2
      && !constant(
          o,
          2,
          kind == V_LEFT || kind == V_LONG ? 0 : 1,
          kind == V_LEFT || kind == V_LONG ? esize - 1 : esize,
          &shift
      ))
    return 0;
  in->word = base | (uint32_t)q << 30
             | (uint32_t)(kind == V_LEFT || kind == V_LONG ? esize + shift : 2 * esize - shift)
                   << 16
             | n.n << 5 | d.n;
  return 1;
}

/* the least and the greatest of the lanes, and their sum, into a scalar */
static int
vector_across(struct Ops *o, struct Inst *in, uint32_t base)
{
  struct Reg n;
  int        size = -1;
  uint32_t   rd;

  if (o->n != 2 || !fpr(o, 0, &size, &rd) || !vec(o, 1, &n) || n.size != size || n.size == 3
      || (n.size == 2 && !n.q))
    return bad(o, "a scalar and a vector of lanes of its size are needed");
  in->word = base | (uint32_t)n.q << 30 | (uint32_t)n.size << 22 | n.n << 5 | rd;
  return 1;
}

/* addp also folds the two halves of one vector into a scalar */
static int
add_pairs(struct Ops *o, struct Inst *in, uint32_t base)
{
  struct Reg n;
  int        size = 3;
  uint32_t   rd;

  if (o->n == 2) {
    if (!fpr(o, 0, &size, &rd) || !vec(o, 1, &n) || n.size != 3 || !n.q)
      return bad(o, "a d register and 2d are needed");
    in->word = 0x5ef1b800 | n.n << 5 | rd;
    return 1;
  }
  return vector_three(o, in, base, L_ANY);
}

/* ld1 and st1 of one to four whole registers, which may step the base */
static int
vector_list(struct Ops *o, struct Inst *in, uint32_t base)
{
  static const uint32_t opcodes[] = {0x7, 0xa, 0x6, 0x2};
  struct Ops            list      = {.mnemonic = o->mnemonic};
  struct Reg            first, r;
  struct Address        a;
  char                 *close;
  uint32_t              word, rm = 0;
  int                   replicate = base >> 30 & 1;

  if (o->n < 2 || *o->v[0] != '{' || !(close = strchr(o->v[0], '}')) || close[1])
    return bad(o, "a list of vectors in {} is needed");
  *close = 0;
  /* a range v0.16b-v3.16b or the registers one by one */
  {
    char *dash = strchr(o->v[0] + 1, '-');

    if (dash) {
      char *v[2] = {o->v[0] + 1, dash + 1};

      for (char *p = dash; p > v[0] && (p[-1] == ' ' || p[-1] == '\t'); --p)
        p[-1] = 0;
      *dash = 0;
      v[0]  = (char *)skip_space(v[0]);
      v[1]  = (char *)skip_space(v[1]);
      if (!parse_reg(v[0], &first) || !parse_reg(v[1], &r) || first.class != REG_VEC
          || r.class != REG_VEC || !same_shape(&first, &r))
        return bad(o, "a range of vectors is needed");
      list.n = ((r.n - first.n) & 31) + 1;
    } else {
      if ((list.n = split(o, o->v[0] + 1, list.v, 4)) < 1)
        return 0;
      for (int i = 0; i < list.n; ++i) {
        if (!vec(&list, i, &r))
          return 0;
        if (!i)
          first = r;
        else if (!same_shape(&first, &r) || r.n != ((first.n + i) & 31))
          return bad(o, "the registers of a list follow one another");
      }
    }
  }
  if (list.n < 1 || list.n > (replicate ? 1 : 4))
    return bad(o, "too many registers");
  if (!memory(o, 1, &a) || a.indexed || a.expr || a.off || a.pre)
    return bad(o, "[base] is needed");
  word = (base & ~0x40000000) | (uint32_t)first.q << 30 | (uint32_t)first.size << 10 | a.rn << 5
         | first.n;
  if (!replicate)
    word |= opcodes[list.n - 1] << 12;
  if (o->n == 3) {
    int64_t step;

    if (is_immediate(o->v[2])) {
      int64_t whole = replicate ? 1 << first.size : list.n * (first.q ? 16 : 8);

      if (!constant(o, 2, whole, whole, &step))
        return 0;
      rm = ZR;
    } else {
      int sf = 1;

      if (!gpr(o, 2, AS_ZR, &sf, &rm))
        return 0;
    }
    word |= 0x00800000 | rm << 16;
  }
  in->word = word;
  return 1;
}

#define VECTOR3(name, lane)                                                                        \
  static int name(struct Ops *o, struct Inst *in, uint32_t base)                                   \
  {                                                                                                \
    return vector_three(o, in, base, lane);                                                        \
  }
VECTOR3(v3_any, L_ANY)
VECTOR3(v3_int, L_INT)
VECTOR3(v3_bytes, L_BYTES)
VECTOR3(v3_float, L_FLOAT)

static int
v2_any(struct Ops *o, struct Inst *in, uint32_t base)
{
  return vector_two(o, in, base, L_ANY);
}

static int
v2_bytes(struct Ops *o, struct Inst *in, uint32_t base)
{
  return vector_two(o, in, base, L_BYTES);
}

/* a compare with zero takes a third operand that says so */
static int
v2_zero(struct Ops *o, struct Inst *in, uint32_t base)
{
  int64_t zero;

  return o->n == 3 && constant(o, 2, 0, 0, &zero) && vector_two(o, in, base, L_ANY);
}

static int
shift_down(struct Ops *o, struct Inst *in, uint32_t base)
{
  return vector_shift(o, in, base, V_RIGHT);
}

static int
shift_up(struct Ops *o, struct Inst *in, uint32_t base)
{
  return vector_shift(o, in, base, V_LEFT);
}

static int
shift_narrow(struct Ops *o, struct Inst *in, uint32_t base)
{
  return vector_shift(o, in, base, V_NARROW);
}

static int
shift_long(struct Ops *o, struct Inst *in, uint32_t base)
{
  return vector_shift(o, in, base, V_LONG);
}

/* mnemonics. where a name has a form of general registers and one of vectors, the first operand
 * says */

typedef int (*Encode)(struct Ops *, struct Inst *, uint32_t);

static int
op_add(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n && is_reg(o->v[0], REG_VEC))
    return vector_three(o, in, base & 0x40000000 ? 0x2e208400 : 0x0e208400, L_ANY);
  return add_sub(o, in, base, -1, 0);
}

static int
op_compare(struct Ops *o, struct Inst *in, uint32_t base)
{
  return add_sub(o, in, base, ZR, 0);
}

static int
op_logical(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n && is_reg(o->v[0], REG_VEC)) {
    /* and, orr, eor, bic and orn, told apart by the size field and u */
    int      opc = base >> 29 & 3, neg = base >> 21 & 1;
    uint32_t v = opc == 2 ? 0x2e201c00 : 0x0e201c00;

    v |= (uint32_t)(opc == 1 ? 2 + neg : neg) << 22;
    if (opc == 3 || (opc == 2 && neg))
      return bad(o, "no such vector instruction");
    return vector_three(o, in, v, L_BYTES);
  }
  return logical(o, in, base, -1, -1, 0);
}

static int
op_test(struct Ops *o, struct Inst *in, uint32_t base)
{
  return logical(o, in, base, ZR, -1, 0);
}

static int
op_not(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n && is_reg(o->v[0], REG_VEC))
    return vector_two(o, in, 0x2e205800, L_BYTES);
  return negate(o, in, base);
}

static int
op_mul(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n && is_reg(o->v[0], REG_VEC))
    return vector_three(o, in, 0x0e209c00, L_INT);
  return multiply(o, in, base);
}

static int
op_neg(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n && is_reg(o->v[0], REG_VEC))
    return vector_two(o, in, 0x2e20b800, L_ANY);
  return negate(o, in, base);
}

static int
op_rbit(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n && is_reg(o->v[0], REG_VEC))
    return vector_two(o, in, 0x2e605800, L_BYTES);
  return two(o, in, base);
}

/* rev16 and rev32 also reverse within lanes of a vector */
static int
op_rev16(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n && is_reg(o->v[0], REG_VEC))
    return vector_two(o, in, 0x0e201800, L_BYTES);
  return two(o, in, base);
}

static int
op_rev32(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n && is_reg(o->v[0], REG_VEC))
    return vector_two(o, in, 0x2e200800, L_ANY);
  return two(o, in, base);
}

static int
op_clz(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n && is_reg(o->v[0], REG_VEC))
    return vector_two(o, in, 0x2e204800, L_ANY);
  return two(o, in, base);
}

/* fadd and its kind are of scalars or of vectors */
static int
op_fp2(struct Ops *o, struct Inst *in, uint32_t base)
{
  static const struct {
    uint32_t scalar, vector;
  } forms[] = {
      {0x1e200800, 0x2e20dc00}, /* fmul */
      {0x1e201800, 0x2e20fc00}, /* fdiv */
      {0x1e202800, 0x0e20d400}, /* fadd */
      {0x1e203800, 0x0ea0d400}, /* fsub */
      {0x1e204800, 0x0e20f400}, /* fmax */
      {0x1e205800, 0x0ea0f400}, /* fmin */
      {0x1e206800, 0x0e20c400}, /* fmaxnm */
      {0x1e207800, 0x0ea0c400}, /* fminnm */
  };
  int i = (base >> 12) & 15;

  if (o->n && is_reg(o->v[0], REG_VEC))
    return vector_three(o, in, forms[i].vector, L_FLOAT);
  return fp_two_source(o, in, forms[i].scalar);
}

static int
op_fp1(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n && is_reg(o->v[0], REG_VEC)) {
    uint32_t v = base == 0x1e20c000 ? 0x0ea0f800 : base == 0x1e214000 ? 0x2ea0f800 : 0x2ea1f800;

    return vector_two(o, in, v, L_FLOAT);
  }
  return fp_one_source(o, in, base);
}

static int
op_cmeq(struct Ops *o, struct Inst *in, uint32_t base)
{
  static const uint32_t zero[] = {0x0e209800 /* eq */, 0x2e208800 /* ge */, 0x0e208800 /* gt */};

  if (o->n == 3 && is_immediate(o->v[2]))
    return v2_zero(o, in, zero[base == 0x2e208c00 ? 0 : base == 0x0e203c00 ? 1 : 2]);
  return v3_any(o, in, base);
}

static const struct Mnemonic {
  const char *name;
  Encode      encode;
  uint32_t    base;
} mnemonics[] = {
    {"adc", three, 0x1a000000},
    {"adcs", three, 0x3a000000},
    {"add", op_add, 0x00000000},
    {"addp", add_pairs, 0x0e20bc00},
    {"adds", op_add, 0x20000000},
    {"addv", vector_across, 0x0e31b800},
    {"adr", address, 0x10000000},
    {"adrp", address, 0x90000000},
    {"and", op_logical, 0x0a000000},
    {"ands", op_logical, 0x6a000000},
    {"asr", shift_arithmetic, 0x13000000},
    {"autiasp", plain, 0xd50323bf},
    {"autibsp", plain, 0xd50323ff},
    {"b", branch, 0x14000000},
    {"bfc", field_clear, 0x33000000},
    {"bfi", field_insert, 0x33000000},
    {"bfm", field_raw, 0x33000000},
    {"bfxil", field_extract, 0x33000000},
    {"bic", op_logical, 0x0a200000},
    {"bics", op_logical, 0x6a200000},
    {"bif", v3_bytes, 0x2ee01c00},
    {"bit", v3_bytes, 0x2ea01c00},
    {"bl", branch, 0x94000000},
    {"blr", branch_register, 0xd63f0000},
    {"br", branch_register, 0xd61f0000},
    {"brk", exception, 0xd4200000},
    {"bsl", v3_bytes, 0x2e601c00},
    {"bti", landing, 0xd503241f},
    {"cbnz", compare_branch, 0x35000000},
    {"cbz", compare_branch, 0x34000000},
    {"ccmn", conditional_compare, 0x3a400000},
    {"ccmp", conditional_compare, 0x7a400000},
    {"cinc", select_change, 0x1a800400},
    {"cinv", select_change, 0x5a800000},
    {"clrex", plain, 0xd5033f5f},
    {"cls", two, 0x5ac01400},
    {"clz", op_clz, 0x5ac01000},
    {"cmeq", op_cmeq, 0x2e208c00},
    {"cmge", op_cmeq, 0x0e203c00},
    {"cmgt", op_cmeq, 0x0e203400},
    {"cmhi", v3_any, 0x2e203400},
    {"cmhs", v3_any, 0x2e203c00},
    {"cmn", op_compare, 0x20000000},
    {"cmp", op_compare, 0x60000000},
    {"cmtst", v3_any, 0x0e208c00},
    {"cneg", select_change, 0x5a800400},
    {"cnt", v2_bytes, 0x0e205800},
    {"csel", select4, 0x1a800000},
    {"cset", select_set, 0x1a800400},
    {"csetm", select_set, 0x5a800000},
    {"csinc", select4, 0x1a800400},
    {"csinv", select4, 0x5a800000},
    {"csneg", select4, 0x5a800400},
    {"dc", cache, 0},
    {"dmb", barrier, 0xd50330bf},
    {"dsb", barrier, 0xd503309f},
    {"dup", duplicate, 0},
    {"eon", op_logical, 0x4a200000},
    {"eor", op_logical, 0x4a000000},
    {"eret", plain, 0xd69f03e0},
    {"extr", extr, 0x13800000},
    {"fabd", v3_float, 0x2ea0d400},
    {"fabs", op_fp1, 0x1e20c000},
    {"fadd", op_fp2, 2 << 12},
    {"faddp", v3_float, 0x2e20d400},
    {"fccmp", fp_conditional_compare, 0x1e200400},
    {"fccmpe", fp_conditional_compare, 0x1e200410},
    {"fcmp", fp_compare, 0x1e202000},
    {"fcmpe", fp_compare, 0x1e202010},
    {"fcsel", fp_select, 0x1e200c00},
    {"fcvt", fp_convert, 0x1e224000},
    {"fcvtas", fp_to_general, 0x1e240000},
    {"fcvtau", fp_to_general, 0x1e250000},
    {"fcvtms", fp_to_general, 0x1e300000},
    {"fcvtmu", fp_to_general, 0x1e310000},
    {"fcvtns", fp_to_general, 0x1e200000},
    {"fcvtnu", fp_to_general, 0x1e210000},
    {"fcvtps", fp_to_general, 0x1e280000},
    {"fcvtpu", fp_to_general, 0x1e290000},
    {"fcvtzs", fp_to_general, 0x1e380000},
    {"fcvtzu", fp_to_general, 0x1e390000},
    {"fdiv", op_fp2, 1 << 12},
    {"fmadd", fp_three_source, 0x1f000000},
    {"fmax", op_fp2, 4 << 12},
    {"fmaxnm", op_fp2, 6 << 12},
    {"fmin", op_fp2, 5 << 12},
    {"fminnm", op_fp2, 7 << 12},
    {"fmov", fmov, 0},
    {"fmsub", fp_three_source, 0x1f008000},
    {"fmul", op_fp2, 0 << 12},
    {"fneg", op_fp1, 0x1e214000},
    {"fnmadd", fp_three_source, 0x1f200000},
    {"fnmsub", fp_three_source, 0x1f208000},
    {"fnmul", fp_two_source, 0x1e208800},
    {"frinta", fp_one_source, 0x1e264000},
    {"frinti", fp_one_source, 0x1e27c000},
    {"frintm", fp_one_source, 0x1e254000},
    {"frintn", fp_one_source, 0x1e244000},
    {"frintp", fp_one_source, 0x1e24c000},
    {"frintx", fp_one_source, 0x1e274000},
    {"frintz", fp_one_source, 0x1e25c000},
    {"fsqrt", op_fp1, 0x1e21c000},
    {"fsub", op_fp2, 3 << 12},
    {"hint", hint, 0xd503201f},
    {"hlt", exception, 0xd4400000},
    {"hvc", exception, 0xd4000002},
    {"ic", cache, 0},
    {"ins", insert, 0},
    {"isb", barrier, 0xd50330df},
    {"ld1", vector_list, 0x0c400000},
    {"ld1r", vector_list, 0x4d40c000},
    {"ldar", ordered, 0x08dffc00},
    {"ldarb", ordered_sized, 0x08dffc00},
    {"ldarh", ordered_sized, 0x48dffc00},
    {"ldaxp", ordered_pair, 0x087f8000},
    {"ldaxr", ordered, 0x085ffc00},
    {"ldaxrb", ordered_sized, 0x085ffc00},
    {"ldaxrh", ordered_sized, 0x485ffc00},
    {"ldnp", load_store_pair, 3},
    {"ldp", load_store_pair, 1},
    {"ldpsw", load_store_pair, 5},
    {"ldr", load_store, 1},
    {"ldrb", load_store_part, 0 | 8},
    {"ldrh", load_store_part, 1 | 8},
    {"ldrsb", load_store_part, 0 | 4 | 8},
    {"ldrsh", load_store_part, 1 | 4 | 8},
    {"ldrsw", load_store_part, 2 | 4 | 8},
    {"ldur", load_store, 1 | 2},
    {"ldurb", load_store_part, 0 | 8 | 16},
    {"ldurh", load_store_part, 1 | 8 | 16},
    {"ldursb", load_store_part, 0 | 4 | 8 | 16},
    {"ldursh", load_store_part, 1 | 4 | 8 | 16},
    {"ldursw", load_store_part, 2 | 4 | 8 | 16},
    {"ldxp", ordered_pair, 0x087f0000},
    {"ldxr", ordered, 0x085f7c00},
    {"ldxrb", ordered_sized, 0x085f7c00},
    {"ldxrh", ordered_sized, 0x485f7c00},
    {"lsl", shift_left, 0x53000000},
    {"lsr", shift_right, 0x53000000},
    {"madd", multiply, 0x1b000000},
    {"mneg", multiply, 0x1b008000},
    {"mov", mov, 0},
    {"movi", move_immediate, 0},
    {"movk", wide, 0x72800000},
    {"movn", wide, 0x12800000},
    {"movz", wide, 0x52800000},
    {"mrs", system_move, 0xd5300000},
    {"msr", system_move, 0xd5100000},
    {"msub", multiply, 0x1b008000},
    {"mul", op_mul, 0x1b000000},
    {"mvn", op_not, 0x2a200000},
    {"neg", op_neg, 0x4b000000},
    {"negs", negate, 0x6b000000},
    {"ngc", negate_carry, 0x5a000000},
    {"ngcs", negate_carry, 0x7a000000},
    {"nop", plain, 0xd503201f},
    {"orn", op_logical, 0x2a200000},
    {"orr", op_logical, 0x2a000000},
    {"paciasp", plain, 0xd503233f},
    {"pacibsp", plain, 0xd503237f},
    {"prfm", prefetch, 0xf9800000},
    {"rbit", op_rbit, 0x5ac00000},
    {"ret", branch_register, 0xd65f0000},
    {"rev", two, 0x5ac00800},
    {"rev16", op_rev16, 0x5ac00400},
    {"rev32", op_rev32, 0xdac00800},
    {"rev64", v2_any, 0x0e200800},
    {"ror", rotate, 0x13800000},
    {"sbc", three, 0x5a000000},
    {"sbcs", three, 0x7a000000},
    {"sbfiz", field_insert, 0x13000000},
    {"sbfm", field_raw, 0x13000000},
    {"sbfx", field_extract, 0x13000000},
    {"scvtf", general_to_fp, 0x1e220000},
    {"sdiv", three, 0x1ac00c00},
    {"sev", plain, 0xd503209f},
    {"sevl", plain, 0xd50320bf},
    {"shl", shift_up, 0x0f005400},
    {"shrn", shift_narrow, 0x0f008400},
    {"smaddl", multiply, 0x9b200000},
    {"smax", v3_int, 0x0e206400},
    {"smaxp", v3_int, 0x0e20a400},
    {"smc", exception, 0xd4000003},
    {"smin", v3_int, 0x0e206c00},
    {"sminp", v3_int, 0x0e20ac00},
    {"smnegl", multiply, 0x9b208000},
    {"smov", signed_to_general, 0},
    {"smsubl", multiply, 0x9b208000},
    {"smulh", multiply, 0x9b400000},
    {"smull", multiply, 0x9b200000},
    {"sshll", shift_long, 0x0f00a400},
    {"sshr", shift_down, 0x0f000400},
    {"st1", vector_list, 0x0c000000},
    {"stlr", ordered, 0x089ffc00},
    {"stlrb", ordered_sized, 0x089ffc00},
    {"stlrh", ordered_sized, 0x489ffc00},
    {"stlxp", store_status_pair, 0x08208000},
    {"stlxr", store_status, 0x0800fc00},
    {"stlxrb", store_status_sized, 0x0800fc00},
    {"stlxrh", store_status_sized, 0x4800fc00},
    {"stnp", load_store_pair, 2},
    {"stp", load_store_pair, 0},
    {"str", load_store, 0},
    {"strb", load_store_part, 0},
    {"strh", load_store_part, 1},
    {"stur", load_store, 2},
    {"sturb", load_store_part, 0 | 16},
    {"sturh", load_store_part, 1 | 16},
    {"stxp", store_status_pair, 0x08200000},
    {"stxr", store_status, 0x08007c00},
    {"stxrb", store_status_sized, 0x08007c00},
    {"stxrh", store_status_sized, 0x48007c00},
    {"sub", op_add, 0x40000000},
    {"subs", op_add, 0x60000000},
    {"svc", exception, 0xd4000001},
    {"sxtb", extend_byte, 0x13000000},
    {"sxth", extend_half, 0x13000000},
    {"sxtl", shift_long, 0x0f00a400},
    {"sxtw", extend_word, 0x13000000},
    {"tbnz", test_branch, 0x37000000},
    {"tbz", test_branch, 0x36000000},
    {"tst", op_test, 0x6a000000},
    {"ubfiz", field_insert, 0x53000000},
    {"ubfm", field_raw, 0x53000000},
    {"ubfx", field_extract, 0x53000000},
    {"ucvtf", general_to_fp, 0x1e230000},
    {"udiv", three, 0x1ac00800},
    {"umaddl", multiply, 0x9ba00000},
    {"umax", v3_int, 0x2e206400},
    {"umaxp", v3_int, 0x2e20a400},
    {"umaxv", vector_across, 0x2e30a800},
    {"umin", v3_int, 0x2e206c00},
    {"uminp", v3_int, 0x2e20ac00},
    {"uminv", vector_across, 0x2e31a800},
    {"umnegl", multiply, 0x9ba08000},
    {"umov", unsigned_to_general, 0},
    {"umsubl", multiply, 0x9ba08000},
    {"umulh", multiply, 0x9bc00000},
    {"umull", multiply, 0x9ba00000},
    {"ushll", shift_long, 0x2f00a400},
    {"ushr", shift_down, 0x2f000400},
    {"uxtb", extend_byte, 0x53000000},
    {"uxth", extend_half, 0x53000000},
    {"uxtl", shift_long, 0x2f00a400},
    {"uxtw", extend_word, 0x53000000},
    {"wfe", plain, 0xd503205f},
    {"wfi", plain, 0xd503207f},
    {"yield", plain, 0xd503203f},
};

static int
compare(const void *key, const void *entry)
{
  return strcmp(key, ((const struct Mnemonic *)entry)->name);
}

/* b.cond, which gas also takes without the dot */
static int
conditional_branch(const char *name)
{
  return name[0] == 'b' ? condition(name + (name[1] == '.' ? 2 : 1)) : -1;
}

struct Inst *
aarch64_parse(const char *text)
{
  char                   line[256], name[16];
  struct Ops             o = {0};
  struct Inst           *in;
  const struct Mnemonic *m;
  size_t                 n;
  int                    c;

  for (n = 0; text[n] && text[n] != ' ' && text[n] != '\t' && n < sizeof(name) - 1; ++n)
    name[n] = tolower((unsigned char)text[n]);
  name[n]    = 0;
  o.mnemonic = name;
  if ((text[n] && text[n] != ' ' && text[n] != '\t') || strlen(text + n) >= sizeof(line)) {
    as_error("instruction too long");
    return NULL;
  }
  strcpy(line, text + n);
  if ((o.n = split(&o, line, o.v, OPERANDS_MAX)) < 0)
    return NULL;
  in = calloc_or_die(sizeof(*in));
  m  = bsearch(name, mnemonics, ARRAY_SIZE(mnemonics), sizeof(*m), compare);
  if (m) {
    if (m->encode(&o, in, m->base))
      return in;
  } else if ((c = conditional_branch(name)) >= 0) {
    if (branch_if(&o, in, 0x54000000 | c))
      return in;
  } else {
    as_error("unknown instruction %s", name);
  }
  free(in);
  return NULL;
}
