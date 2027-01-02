/* riscv64 instructions and the pseudo instructions that stand for them: rv64imafd, zicsr and
 * zifencei */

#include "inst.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define OPERANDS_MAX 5

enum { X0, RA, SP, GP, TP, T0, T1 };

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

static void
word(struct Inst *in, uint32_t w)
{
  in->word[in->n++] = w;
}

/* the formats */

static uint32_t
r_type(uint32_t base, uint32_t rd, uint32_t rs1, uint32_t rs2)
{
  return base | rs2 << 20 | rs1 << 15 | rd << 7;
}

static uint32_t
i_type(uint32_t base, uint32_t rd, uint32_t rs1, int64_t imm)
{
  return base | (uint32_t)(imm & 0xfff) << 20 | rs1 << 15 | rd << 7;
}

static uint32_t
s_type(uint32_t base, uint32_t rs2, uint32_t rs1, int64_t imm)
{
  return base | (uint32_t)((imm >> 5) & 0x7f) << 25 | rs2 << 20 | rs1 << 15
         | (uint32_t)(imm & 31) << 7;
}

/* registers, by number or by the name the calling convention gives them */

static int
named(const char *s, const char *const *names, char prefix)
{
  for (int i = 0; i < 32; ++i)
    if (!strcmp(s, names[i]))
      return i;
  if (*s == prefix && isdigit((unsigned char)s[1])) {
    char *end;
    long  n = strtol(s + 1, &end, 10);

    if (!*end && n < 32)
      return n;
  }
  return -1;
}

static int
x_register(const char *s)
{
  static const char *const names[32] = {
      "zero", "ra", "sp", "gp", "tp",  "t0",  "t1", "t2", "s0", "s1", "a0",
      "a1",   "a2", "a3", "a4", "a5",  "a6",  "a7", "s2", "s3", "s4", "s5",
      "s6",   "s7", "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6",
  };

  return !strcmp(s, "fp") ? 8 : named(s, names, 'x');
}

static int
f_register(const char *s)
{
  static const char *const names[32] = {
      "ft0", "ft1", "ft2", "ft3", "ft4",  "ft5",  "ft6", "ft7", "fs0",  "fs1",  "fa0",
      "fa1", "fa2", "fa3", "fa4", "fa5",  "fa6",  "fa7", "fs2", "fs3",  "fs4",  "fs5",
      "fs6", "fs7", "fs8", "fs9", "fs10", "fs11", "ft8", "ft9", "ft10", "ft11",
  };

  return named(s, names, 'f');
}

static int
gpr(const struct Ops *o, int i, uint32_t *r)
{
  int n = i < o->n ? x_register(o->v[i]) : -1;

  if (n < 0)
    return bad(o, "an integer register is needed");
  *r = n;
  return 1;
}

static int
fpr(const struct Ops *o, int i, uint32_t *r)
{
  int n = i < o->n ? f_register(o->v[i]) : -1;

  if (n < 0)
    return bad(o, "a floating point register is needed");
  *r = n;
  return 1;
}

/* values: a number, a symbol, or %name(symbol) */
static int
value(const struct Ops *o, const char *s, int64_t *num, struct Expr **expr, int *mod)
{
  static const char *const mods[] = {
      [MOD_HI]        = "hi",
      [MOD_LO]        = "lo",
      [MOD_PCREL_HI]  = "pcrel_hi",
      [MOD_PCREL_LO]  = "pcrel_lo",
      [MOD_GOT_HI]    = "got_pcrel_hi",
      [MOD_TPREL_HI]  = "tprel_hi",
      [MOD_TPREL_LO]  = "tprel_lo",
      [MOD_TPREL_ADD] = "tprel_add",
      [MOD_TLS_IE_HI] = "tls_ie_pcrel_hi",
      [MOD_TLS_GD_HI] = "tls_gd_pcrel_hi",
  };
  struct Expr *e;

  s     = skip_space(s);
  *mod  = MOD_NONE;
  *expr = NULL;
  *num  = 0;
  if (*s == '%') {
    const char *open = strchr(s, '(');
    size_t      i, len = strlen(s);

    if (!open || s[len - 1] != ')')
      return bad(o, "a modifier is written %name(symbol)");
    for (i = MOD_HI; i < ARRAY_SIZE(mods); ++i)
      if (strlen(mods[i]) == (size_t)(open - s - 1) && !strncmp(s + 1, mods[i], open - s - 1))
        break;
    if (i == ARRAY_SIZE(mods))
      return bad(o, "unknown modifier");
    *mod = i;
    /* the parenthesis stays, and the value is read with it */
    s = open;
  }
  if (!(e = expr_read(&s)))
    return 0;
  if (*skip_space(s))
    return bad(o, "text after the value");
  if (!expr_constant(e, num))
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
  if (expr || mod)
    return bad(o, "a number is needed here");
  if (*num < min || *num > max)
    return bad(o, "the number is out of range");
  return 1;
}

static void
fixup(struct Inst *in, struct Expr *expr, int field, int mod, int at)
{
  in->fix[in->nfix++] = (struct Fixup){
      .at     = at,
      .size   = field == FIELD_CALL ? 8 : 4,
      .field  = field,
      .suffix = mod,
      .expr   = expr,
      .pcrel  = field == FIELD_BRANCH || field == FIELD_JUMP || field == FIELD_CALL
               || mod == MOD_PCREL_HI || mod == MOD_GOT_HI || mod == MOD_TLS_IE_HI
               || mod == MOD_TLS_GD_HI,
      .branch = field == FIELD_BRANCH || field == FIELD_JUMP || field == FIELD_CALL,
  };
}

/* the low half of a value into an i or s field: a number, or a symbol for the linker */
static int
low_part(const struct Ops *o, const char *s, struct Inst *in, int field, int64_t *imm)
{
  struct Expr *expr;
  int          mod;

  if (!value(o, s, imm, &expr, &mod))
    return 0;
  if (mod == MOD_LO && !expr) {
    *imm = (int64_t)((uint64_t)*imm << 52) >> 52;
    return 1;
  }
  if (mod) {
    fixup(in, expr ? expr : expr_number(*imm), field, mod, 4 * in->n);
    *imm = 0;
    return 1;
  }
  if (expr)
    return bad(o, "a symbol needs a modifier here");
  if (*imm < -2048 || *imm > 2047)
    return bad(o, "the number does not fit in 12 bits");
  return 1;
}

/* off(reg), (reg) or %lo(sym)(reg). 0 without a word if the operand is no such thing */
static int
address(char *s, uint32_t *base, const char **off)
{
  size_t len = strlen(s);
  char  *open;
  int    r;

  if (!len || s[len - 1] != ')' || !(open = strrchr(s, '(')))
    return 0;
  s[len - 1] = 0;
  r          = x_register(skip_space(open + 1));
  if (r < 0) {
    s[len - 1] = ')';
    return 0;
  }
  *open = 0;
  *base = r;
  *off  = *skip_space(s) ? s : "0";
  return 1;
}

static int
target(const struct Ops *o, int i, struct Inst *in, int field)
{
  struct Expr *expr;
  int64_t      num;
  int          mod;

  if (i >= o->n)
    return bad(o, "a target is missing");
  if (!value(o, o->v[i], &num, &expr, &mod) || mod)
    return bad(o, "a symbol is needed");
  fixup(in, expr ? expr : expr_number(num), field, MOD_NONE, 4 * in->n);
  return 1;
}

/* auipc of a symbol into reg, and the label that the low half names it by */
static struct Expr *
pc_relative(struct Inst *in, struct Expr *expr, int mod, uint32_t reg)
{
  struct Symbol *label = symbol_here();

  fixup(in, expr, FIELD_HI, mod, 4 * in->n);
  word(in, AUIPC | reg << 7);
  return expr_symbol(label);
}

/* a load or a store of a symbol written as it is, through a register that holds its high half */
static int
symbol_access(
    struct Ops *o, struct Inst *in, uint32_t base, uint32_t data, uint32_t via, int store, int mod
)
{
  struct Expr *expr, *label;
  int64_t      num;
  int          written;

  if (!value(o, o->v[1], &num, &expr, &written))
    return 0;
  if (written || !expr)
    return bad(o, "a symbol is needed");
  label = pc_relative(in, expr, mod, via);
  fixup(in, label, store ? FIELD_S : FIELD_I, MOD_PCREL_LO, 4 * in->n);
  word(in, store ? s_type(base, data, via, 0) : i_type(base, data, via, 0));
  return 1;
}

/* the instructions, a function for each shape of operands */

static int
immediate_form(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs1;
  int64_t  imm;

  if (o->n != 3 || !gpr(o, 0, &rd) || !gpr(o, 1, &rs1))
    return bad(o, "two registers and a value are needed");
  if (!low_part(o, o->v[2], in, FIELD_I, &imm))
    return 0;
  word(in, i_type(base, rd, rs1, imm));
  return 1;
}

static int
shift_immediate(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs1;
  int64_t  imm;

  /* shifts of words count to 31 */
  if (o->n != 3 || !gpr(o, 0, &rd) || !gpr(o, 1, &rs1)
      || !constant(o, 2, 0, (base & 0x7f) == 0x1b ? 31 : 63, &imm))
    return 0;
  word(in, i_type(base, rd, rs1, imm));
  return 1;
}

static int
register_form(struct Ops *o, struct Inst *in, uint32_t base, uint32_t immediate)
{
  uint32_t rd, rs1, rs2;

  /* add of tp may name the symbol it is for, which only the linker reads */
  if (o->n == 4 && base == 0x33) {
    struct Expr *expr;
    int64_t      num;
    int          mod;

    if (!gpr(o, 0, &rd) || !gpr(o, 1, &rs1) || !gpr(o, 2, &rs2)
        || !value(o, o->v[3], &num, &expr, &mod) || mod != MOD_TPREL_ADD || !expr)
      return bad(o, "%tprel_add(symbol) is needed");
    fixup(in, expr, FIELD_ADD, mod, 0);
    word(in, r_type(base, rd, rs1, rs2));
    return 1;
  }
  if (o->n != 3)
    return bad(o, "three operands are needed");
  /* a number last is the immediate form, as gas reads it */
  if (immediate && x_register(o->v[2]) < 0) {
    uint32_t function = immediate >> 12 & 7;

    return function == 1 || function == 5 ? shift_immediate(o, in, immediate)
                                          : immediate_form(o, in, immediate);
  }
  if (!gpr(o, 0, &rd) || !gpr(o, 1, &rs1) || !gpr(o, 2, &rs2))
    return 0;
  word(in, r_type(base, rd, rs1, rs2));
  return 1;
}

static int
load_any(struct Ops *o, struct Inst *in, uint32_t base, int floating)
{
  uint32_t    rd, rs1, via;
  const char *off;
  int64_t     imm;

  if (o->n < 2 || !(floating ? fpr(o, 0, &rd) : gpr(o, 0, &rd)))
    return bad(o, "a register and an address are needed");
  if (address(o->v[1], &rs1, &off)) {
    if (o->n != 2 || !low_part(o, off, in, FIELD_I, &imm))
      return 0;
    word(in, i_type(base, rd, rs1, imm));
    return 1;
  }
  /* of a symbol: through the register loaded, or through the one named for a float */
  via = rd;
  if (floating ? o->n != 3 || !gpr(o, 2, &via) : o->n != 2)
    return bad(o, "wrong operands");
  return symbol_access(o, in, base, rd, via, 0, MOD_PCREL_HI);
}

static int
load(struct Ops *o, struct Inst *in, uint32_t base)
{
  return load_any(o, in, base, 0);
}

static int
load_float(struct Ops *o, struct Inst *in, uint32_t base)
{
  return load_any(o, in, base, 1);
}

static int
store_any(struct Ops *o, struct Inst *in, uint32_t base, int floating)
{
  uint32_t    rs2, rs1, via;
  const char *off;
  int64_t     imm;

  if (o->n < 2 || !(floating ? fpr(o, 0, &rs2) : gpr(o, 0, &rs2)))
    return bad(o, "a register and an address are needed");
  if (address(o->v[1], &rs1, &off)) {
    if (o->n != 2 || !low_part(o, off, in, FIELD_S, &imm))
      return 0;
    word(in, s_type(base, rs2, rs1, imm));
    return 1;
  }
  if (o->n != 3 || !gpr(o, 2, &via))
    return bad(o, "a store to a symbol names a register to reach it with");
  return symbol_access(o, in, base, rs2, via, 1, MOD_PCREL_HI);
}

static int
store(struct Ops *o, struct Inst *in, uint32_t base)
{
  return store_any(o, in, base, 0);
}

static int
store_float(struct Ops *o, struct Inst *in, uint32_t base)
{
  return store_any(o, in, base, 1);
}

static int
upper_immediate(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t     rd;
  int64_t      num;
  struct Expr *expr;
  int          mod;

  if (o->n != 2 || !gpr(o, 0, &rd) || !value(o, o->v[1], &num, &expr, &mod))
    return 0;
  if (mod == MOD_HI && !expr) {
    num = (int64_t)(((uint64_t)num + 0x800) >> 12) & 0xfffff;
  } else if (mod) {
    fixup(in, expr ? expr : expr_number(num), FIELD_HI, mod, 0);
    num = 0;
  } else if (expr || num < 0 || num > 0xfffff) {
    return bad(o, "a number of 20 bits is needed");
  }
  word(in, base | (uint32_t)num << 12 | rd << 7);
  return 1;
}

/* two registers to compare and a target. swap writes them the other way round, and one gives
 * which side the zero register takes when only one is written */
static int
branch_any(struct Ops *o, struct Inst *in, uint32_t base, int swap, int zero)
{
  uint32_t a, b = X0;
  int      n = zero ? 1 : 2;

  if (o->n != n + 1 || !gpr(o, 0, &a) || (!zero && !gpr(o, 1, &b)))
    return bad(o, "wrong operands");
  if (swap) {
    uint32_t t = a;

    a = b;
    b = t;
  }
  if (!target(o, n, in, FIELD_BRANCH))
    return 0;
  word(in, r_type(base, 0, a, b));
  return 1;
}

static int
branch(struct Ops *o, struct Inst *in, uint32_t base)
{
  return branch_any(o, in, base, 0, 0);
}

static int
branch_swapped(struct Ops *o, struct Inst *in, uint32_t base)
{
  return branch_any(o, in, base, 1, 0);
}

static int
branch_zero(struct Ops *o, struct Inst *in, uint32_t base)
{
  return branch_any(o, in, base, 0, 1);
}

/* blez and bgtz compare the zero register with the one written */
static int
branch_from_zero(struct Ops *o, struct Inst *in, uint32_t base)
{
  return branch_any(o, in, base, 1, 1);
}

static int
jal(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd = RA;

  UNUSED(base);
  if (o->n == 2 && !gpr(o, 0, &rd))
    return 0;
  if (o->n < 1 || o->n > 2 || !target(o, o->n - 1, in, FIELD_JUMP))
    return bad(o, "a target is needed");
  word(in, JAL | rd << 7);
  return 1;
}

static int
jump(struct Ops *o, struct Inst *in, uint32_t base)
{
  UNUSED(base);
  if (o->n != 1 || !target(o, 0, in, FIELD_JUMP))
    return bad(o, "a target is needed");
  word(in, JAL);
  return 1;
}

/* jalr rs, jalr rd, rs, jalr rd, off(rs) and jalr rd, rs, off */
static int
jalr(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t    rd = RA, rs;
  const char *off;
  int64_t     imm = 0;
  int         i   = o->n > 1;

  if (o->n < 1 || o->n > 3 || (i && !gpr(o, 0, &rd)))
    return bad(o, "wrong operands");
  if (address(o->v[i], &rs, &off)) {
    if (o->n != i + 1 || !low_part(o, off, in, FIELD_I, &imm))
      return 0;
  } else if (!gpr(o, i, &rs) || (o->n == 3 && !low_part(o, o->v[2], in, FIELD_I, &imm))) {
    return 0;
  }
  word(in, i_type(base, rd, rs, imm));
  return 1;
}

static int
jr(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t    rs;
  const char *off;
  int64_t     imm = 0;

  if (o->n != 1)
    return bad(o, "one operand is needed");
  if (address(o->v[0], &rs, &off)) {
    if (!low_part(o, off, in, FIELD_I, &imm))
      return 0;
  } else if (!gpr(o, 0, &rs)) {
    return 0;
  }
  word(in, i_type(base, X0, rs, imm));
  return 1;
}

static int
ret(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n)
    return bad(o, "no operand is taken");
  word(in, i_type(base, X0, RA, 0));
  return 1;
}

/* call sym, call rd, sym and tail sym: auipc and jalr, which the linker sees as one */
static int
far_jump(struct Ops *o, struct Inst *in, uint32_t link, uint32_t via)
{
  int last = o->n - 1;

  if (last < 0 || !target(o, last, in, FIELD_CALL))
    return bad(o, "a symbol is needed");
  word(in, AUIPC | via << 7);
  word(in, i_type(0x67, link, via, 0));
  return 1;
}

static int
call(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd = RA;

  UNUSED(base);
  if (o->n == 2 && !gpr(o, 0, &rd))
    return 0;
  return far_jump(o, in, rd, rd);
}

static int
tail(struct Ops *o, struct Inst *in, uint32_t base)
{
  UNUSED(base);
  return far_jump(o, in, X0, T1);
}

/* lla takes the address, la goes through the got when .option pic asks, and lga and the tls
 * ones always through what the linker keeps for the symbol. base is the modifier */
static int
load_address(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd;
  int      mod = base ? (int)base : in->pic ? MOD_GOT_HI : MOD_PCREL_HI;

  if (o->n != 2 || !gpr(o, 0, &rd))
    return bad(o, "a register and a symbol are needed");
  /* ld from where it is kept, or addi to the address itself */
  if (mod == MOD_PCREL_HI || mod == MOD_TLS_GD_HI)
    return symbol_access(o, in, 0x13, rd, rd, 0, mod);
  return symbol_access(o, in, 0x3003, rd, rd, 0, mod);
}

/* the parts of a number, the highest first, as gas builds it */
static void
load_number(struct Inst *in, uint32_t rd, int64_t v)
{
  int64_t low = (int64_t)((uint64_t)v << 52) >> 52;
  int     shift;

  if (v >= INT32_MIN && v <= INT32_MAX) {
    uint32_t high = (uint32_t)((v + 0x800) >> 12) & 0xfffff;

    if (high)
      word(in, 0x37 | high << 12 | rd << 7);
    /* after lui the sum is of 32 bits, so that one near the top stays as it is */
    if (low || !high)
      word(in, i_type(high ? 0x1b : 0x13, rd, high ? rd : X0, low));
    return;
  }
  v     = (int64_t)((uint64_t)v - (uint64_t)low) >> 12;
  shift = 12;
  while (!(v & 1)) {
    v >>= 1;
    ++shift;
  }
  load_number(in, rd, v);
  word(in, i_type(0x1013, rd, rd, shift));
  if (low)
    word(in, i_type(0x13, rd, rd, low));
}

static int
load_immediate(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd;
  int64_t  v;

  UNUSED(base);
  if (o->n != 2 || !gpr(o, 0, &rd) || !constant(o, 1, INT64_MIN, INT64_MAX, &v))
    return 0;
  load_number(in, rd, v);
  return 1;
}

/* rd and rs, with the other register or the immediate already in base */
static int
unary(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs;

  if (o->n != 2 || !gpr(o, 0, &rd) || !gpr(o, 1, &rs))
    return bad(o, "two registers are needed");
  word(in, base | rs << 15 | rd << 7);
  return 1;
}

/* the same with the register written second in the second place */
static int
unary_second(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs;

  if (o->n != 2 || !gpr(o, 0, &rd) || !gpr(o, 1, &rs))
    return bad(o, "two registers are needed");
  word(in, r_type(base, rd, X0, rs));
  return 1;
}

static int
swapped_compare(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs1, rs2;

  if (o->n != 3 || !gpr(o, 0, &rd) || !gpr(o, 1, &rs1) || !gpr(o, 2, &rs2))
    return bad(o, "three registers are needed");
  word(in, r_type(base, rd, rs2, rs1));
  return 1;
}

/* two shifts that keep the low bits: zext.h, zext.w, sext.b and sext.h. base is the count,
 * with bit 8 set to carry the sign */
static int
extend(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs, count = base & 63;

  if (o->n != 2 || !gpr(o, 0, &rd) || !gpr(o, 1, &rs))
    return bad(o, "two registers are needed");
  word(in, i_type(0x1013, rd, rs, count));
  word(in, i_type(base & 0x100 ? 0x40005013 : 0x5013, rd, rd, count));
  return 1;
}

static int
plain(struct Ops *o, struct Inst *in, uint32_t base)
{
  if (o->n)
    return bad(o, "no operand is taken");
  word(in, base);
  return 1;
}

/* the sets of fence: any of i, o, r and w */
static int
fence_set(const char *s, uint32_t *set)
{
  static const char order[] = "wroi";

  *set = 0;
  if (!strcmp(s, "0"))
    return 1;
  for (; *s; ++s) {
    const char *p = strchr(order, *s);

    if (!p)
      return 0;
    *set |= 1u << (p - order);
  }
  return *set != 0;
}

static int
fence(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t pred = 15, succ = 15;

  if (o->n && (o->n != 2 || !fence_set(o->v[0], &pred) || !fence_set(o->v[1], &succ)))
    return bad(o, "two sets of iorw are needed");
  word(in, base | pred << 24 | succ << 20);
  return 1;
}

static int
sfence(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t a = X0, b = X0;

  if ((o->n > 0 && !gpr(o, 0, &a)) || (o->n > 1 && !gpr(o, 1, &b)) || o->n > 2)
    return 0;
  word(in, r_type(base, 0, a, b));
  return 1;
}

/* control registers, by name or by number */
static int
csr(const struct Ops *o, int i, uint32_t *n)
{
  static const struct {
    const char *name;
    int         n;
  } names[] = {
      {"fflags", 1},      {"frm", 2},          {"fcsr", 3},        {"cycle", 0xc00},
      {"time", 0xc01},    {"instret", 0xc02},  {"sstatus", 0x100}, {"sie", 0x104},
      {"stvec", 0x105},   {"sscratch", 0x140}, {"sepc", 0x141},    {"scause", 0x142},
      {"stval", 0x143},   {"sip", 0x144},      {"satp", 0x180},    {"mstatus", 0x300},
      {"misa", 0x301},    {"mie", 0x304},      {"mtvec", 0x305},   {"mscratch", 0x340},
      {"mepc", 0x341},    {"mcause", 0x342},   {"mtval", 0x343},   {"mip", 0x344},
      {"mhartid", 0xf14},
  };
  int64_t v;

  for (size_t k = 0; i < o->n && k < ARRAY_SIZE(names); ++k)
    if (!strcmp(o->v[i], names[k].name)) {
      *n = names[k].n;
      return 1;
    }
  if (!constant(o, i, 0, 0xfff, &v))
    return 0;
  *n = v;
  return 1;
}

/* the source of a csr instruction: a register, or a number of 5 bits in the immediate forms */
static int
csr_source(const struct Ops *o, int i, int immediate, uint32_t *rs)
{
  int64_t v;

  if (!immediate)
    return gpr(o, i, rs);
  if (!constant(o, i, 0, 31, &v))
    return 0;
  *rs = v;
  return 1;
}

#define CSR_IMMEDIATE 0x4000

/* csrrw and its kind: rd, csr, source */
static int
csr_full(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs, n;

  if (o->n != 3 || !gpr(o, 0, &rd) || !csr(o, 1, &n)
      || !csr_source(o, 2, base & CSR_IMMEDIATE, &rs))
    return bad(o, "wrong operands");
  word(in, i_type(base, rd, rs, n));
  return 1;
}

/* csrr rd, csr */
static int
csr_read(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, n;

  if (o->n != 2 || !gpr(o, 0, &rd) || !csr(o, 1, &n))
    return bad(o, "a register and a control register are needed");
  word(in, i_type(base, rd, X0, n));
  return 1;
}

/* csrw, csrs, csrc and their immediate forms: csr, source */
static int
csr_write(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rs, n;

  if (o->n != 2 || !csr(o, 0, &n) || !csr_source(o, 1, base & CSR_IMMEDIATE, &rs))
    return bad(o, "a control register and a source are needed");
  word(in, i_type(base, X0, rs, n));
  return 1;
}

/* frcsr, frrm, frflags and the counters: rd. the csr is in base */
static int
named_read(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd;

  if (o->n != 1 || !gpr(o, 0, &rd))
    return bad(o, "a register is needed");
  word(in, base | rd << 7);
  return 1;
}

/* fscsr, fsrm and fsflags: source, or rd and source for the old value */
static int
named_write(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd = X0, rs;

  if (o->n < 1 || o->n > 2 || (o->n == 2 && !gpr(o, 0, &rd))
      || !csr_source(o, o->n - 1, base & CSR_IMMEDIATE, &rs))
    return bad(o, "wrong operands");
  word(in, base | rs << 15 | rd << 7);
  return 1;
}

/* the atomics: rd, rs2, (rs1). lr has no rs2 */
static int
atomic(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t    rd, rs2 = X0, rs1;
  int         lr = base >> 27 == 2;
  const char *off;

  if (o->n != (lr ? 2 : 3) || !gpr(o, 0, &rd) || (!lr && !gpr(o, 1, &rs2))
      || !address(o->v[o->n - 1], &rs1, &off) || strcmp(off, "0"))
    return bad(o, "registers and (register) are needed");
  word(in, r_type(base, rd, rs1, rs2));
  return 1;
}

/* floating point */

#define RM_DYNAMIC 7

/* the rounding mode written last, dyn when none is */
static int
rounding(const struct Ops *o, int i, uint32_t *rm)
{
  static const char *const names[] = {"rne", "rtz", "rdn", "rup", "rmm", NULL, NULL, "dyn"};

  if (i >= o->n)
    return 1;
  for (int k = 0; k < 8; ++k)
    if (names[k] && !strcmp(o->v[i], names[k])) {
      *rm = k;
      return 1;
    }
  return bad(o, "unknown rounding mode");
}

static int
float_three(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs1, rs2;

  if (o->n != 3 || !fpr(o, 0, &rd) || !fpr(o, 1, &rs1) || !fpr(o, 2, &rs2))
    return bad(o, "three registers are needed");
  word(in, r_type(base, rd, rs1, rs2));
  return 1;
}

static int
float_rounded(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs1, rs2, rm = RM_DYNAMIC;

  if (o->n < 3 || o->n > 4 || !fpr(o, 0, &rd) || !fpr(o, 1, &rs1) || !fpr(o, 2, &rs2)
      || !rounding(o, 3, &rm))
    return bad(o, "three registers are needed");
  word(in, r_type(base | rm << 12, rd, rs1, rs2));
  return 1;
}

static int
float_fused(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs1, rs2, rs3, rm = RM_DYNAMIC;

  if (o->n < 4 || !fpr(o, 0, &rd) || !fpr(o, 1, &rs1) || !fpr(o, 2, &rs2) || !fpr(o, 3, &rs3)
      || !rounding(o, 4, &rm))
    return bad(o, "four registers are needed");
  word(in, r_type(base | rm << 12 | rs3 << 27, rd, rs1, rs2));
  return 1;
}

/* fsqrt and the conversions. which registers are which comes from the function field */
static int
float_one(
    struct Ops *o, struct Inst *in, uint32_t base, int integer_rd, int integer_rs, uint32_t rm
)
{
  uint32_t rd, rs;

  if (o->n < 2 || o->n > 3 || !(integer_rd ? gpr(o, 0, &rd) : fpr(o, 0, &rd))
      || !(integer_rs ? gpr(o, 1, &rs) : fpr(o, 1, &rs)) || !rounding(o, 2, &rm))
    return bad(o, "two registers are needed");
  word(in, base | rm << 12 | rs << 15 | rd << 7);
  return 1;
}

static int
float_unary(struct Ops *o, struct Inst *in, uint32_t base)
{
  return float_one(o, in, base, 0, 0, RM_DYNAMIC);
}

static int
float_to_integer(struct Ops *o, struct Inst *in, uint32_t base)
{
  return float_one(o, in, base, 1, 0, RM_DYNAMIC);
}

static int
integer_to_float(struct Ops *o, struct Inst *in, uint32_t base)
{
  return float_one(o, in, base, 0, 1, RM_DYNAMIC);
}

/* every value of the source is one of the result, so nothing rounds unless asked to */
static int
widen(struct Ops *o, struct Inst *in, uint32_t base)
{
  return float_one(o, in, base, 0, 0, 0);
}

static int
widen_integer(struct Ops *o, struct Inst *in, uint32_t base)
{
  return float_one(o, in, base, 0, 1, 0);
}

/* the moves of bits and fclass */
static int
float_bits_out(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs;

  if (o->n != 2 || !gpr(o, 0, &rd) || !fpr(o, 1, &rs))
    return bad(o, "an integer and a floating point register are needed");
  word(in, base | rs << 15 | rd << 7);
  return 1;
}

static int
float_bits_in(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs;

  if (o->n != 2 || !fpr(o, 0, &rd) || !gpr(o, 1, &rs))
    return bad(o, "a floating point and an integer register are needed");
  word(in, base | rs << 15 | rd << 7);
  return 1;
}

/* fmv, fabs and fneg are sign injections of a register into itself */
static int
float_sign(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs;

  if (o->n != 2 || !fpr(o, 0, &rd) || !fpr(o, 1, &rs))
    return bad(o, "two registers are needed");
  word(in, r_type(base, rd, rs, rs));
  return 1;
}

static int
float_compare(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs1, rs2;

  if (o->n != 3 || !gpr(o, 0, &rd) || !fpr(o, 1, &rs1) || !fpr(o, 2, &rs2))
    return bad(o, "an integer and two floating point registers are needed");
  word(in, r_type(base, rd, rs1, rs2));
  return 1;
}

static int
float_compare_swapped(struct Ops *o, struct Inst *in, uint32_t base)
{
  uint32_t rd, rs1, rs2;

  if (o->n != 3 || !gpr(o, 0, &rd) || !fpr(o, 1, &rs1) || !fpr(o, 2, &rs2))
    return bad(o, "an integer and two floating point registers are needed");
  word(in, r_type(base, rd, rs2, rs1));
  return 1;
}

typedef int (*Encode)(struct Ops *, struct Inst *, uint32_t);

/* the integer operations that also have an immediate form, which a number last asks for */
#define REGISTER_FORM(name, immediate)                                                             \
  static int name(struct Ops *o, struct Inst *in, uint32_t base)                                   \
  {                                                                                                \
    return register_form(o, in, base, immediate);                                                  \
  }
REGISTER_FORM(op_plain, 0)
REGISTER_FORM(op_add, 0x13)
REGISTER_FORM(op_and, 0x7013)
REGISTER_FORM(op_or, 0x6013)
REGISTER_FORM(op_xor, 0x4013)
REGISTER_FORM(op_slt, 0x2013)
REGISTER_FORM(op_sltu, 0x3013)
REGISTER_FORM(op_sll, 0x1013)
REGISTER_FORM(op_srl, 0x5013)
REGISTER_FORM(op_sra, 0x40005013)
REGISTER_FORM(op_addw, 0x1b)
REGISTER_FORM(op_sllw, 0x101b)
REGISTER_FORM(op_srlw, 0x501b)
REGISTER_FORM(op_sraw, 0x4000501b)

static const struct Mnemonic {
  const char *name;
  Encode      encode;
  uint32_t    base;
} mnemonics[] = {
    {"add", op_add, 0x33},
    {"addi", immediate_form, 0x13},
    {"addiw", immediate_form, 0x1b},
    {"addw", op_addw, 0x3b},
    {"and", op_and, 0x7033},
    {"andi", immediate_form, 0x7013},
    {"auipc", upper_immediate, AUIPC},
    {"beq", branch, 0x63},
    {"beqz", branch_zero, 0x63},
    {"bge", branch, 0x5063},
    {"bgeu", branch, 0x7063},
    {"bgez", branch_zero, 0x5063},
    {"bgt", branch_swapped, 0x4063},
    {"bgtu", branch_swapped, 0x6063},
    {"bgtz", branch_from_zero, 0x4063},
    {"ble", branch_swapped, 0x5063},
    {"bleu", branch_swapped, 0x7063},
    {"blez", branch_from_zero, 0x5063},
    {"blt", branch, 0x4063},
    {"bltu", branch, 0x6063},
    {"bltz", branch_zero, 0x4063},
    {"bne", branch, 0x1063},
    {"bnez", branch_zero, 0x1063},
    {"call", call, 0},
    {"csrc", csr_write, 0x3073},
    {"csrci", csr_write, 0x7073},
    {"csrr", csr_read, 0x2073},
    {"csrrc", csr_full, 0x3073},
    {"csrrci", csr_full, 0x7073},
    {"csrrs", csr_full, 0x2073},
    {"csrrsi", csr_full, 0x6073},
    {"csrrw", csr_full, 0x1073},
    {"csrrwi", csr_full, 0x5073},
    {"csrs", csr_write, 0x2073},
    {"csrsi", csr_write, 0x6073},
    {"csrw", csr_write, 0x1073},
    {"csrwi", csr_write, 0x5073},
    {"div", op_plain, 0x02004033},
    {"divu", op_plain, 0x02005033},
    {"divuw", op_plain, 0x0200503b},
    {"divw", op_plain, 0x0200403b},
    {"ebreak", plain, 0x00100073},
    {"ecall", plain, 0x73},
    {"fabs.d", float_sign, 0x22002053},
    {"fabs.s", float_sign, 0x20002053},
    {"fadd.d", float_rounded, 0x02000053},
    {"fadd.s", float_rounded, 0x00000053},
    {"fclass.d", float_bits_out, 0xe2001053},
    {"fclass.s", float_bits_out, 0xe0001053},
    {"fcvt.d.l", integer_to_float, 0xd2200053},
    {"fcvt.d.lu", integer_to_float, 0xd2300053},
    {"fcvt.d.s", widen, 0x42000053},
    {"fcvt.d.w", widen_integer, 0xd2000053},
    {"fcvt.d.wu", widen_integer, 0xd2100053},
    {"fcvt.l.d", float_to_integer, 0xc2200053},
    {"fcvt.l.s", float_to_integer, 0xc0200053},
    {"fcvt.lu.d", float_to_integer, 0xc2300053},
    {"fcvt.lu.s", float_to_integer, 0xc0300053},
    {"fcvt.s.d", float_unary, 0x40100053},
    {"fcvt.s.l", integer_to_float, 0xd0200053},
    {"fcvt.s.lu", integer_to_float, 0xd0300053},
    {"fcvt.s.w", integer_to_float, 0xd0000053},
    {"fcvt.s.wu", integer_to_float, 0xd0100053},
    {"fcvt.w.d", float_to_integer, 0xc2000053},
    {"fcvt.w.s", float_to_integer, 0xc0000053},
    {"fcvt.wu.d", float_to_integer, 0xc2100053},
    {"fcvt.wu.s", float_to_integer, 0xc0100053},
    {"fdiv.d", float_rounded, 0x1a000053},
    {"fdiv.s", float_rounded, 0x18000053},
    {"fence", fence, 0x0f},
    {"fence.i", plain, 0x0000100f},
    {"fence.tso", plain, 0x8330000f},
    {"feq.d", float_compare, 0xa2002053},
    {"feq.s", float_compare, 0xa0002053},
    {"fge.d", float_compare_swapped, 0xa2000053},
    {"fge.s", float_compare_swapped, 0xa0000053},
    {"fgt.d", float_compare_swapped, 0xa2001053},
    {"fgt.s", float_compare_swapped, 0xa0001053},
    {"fld", load_float, 0x3007},
    {"fle.d", float_compare, 0xa2000053},
    {"fle.s", float_compare, 0xa0000053},
    {"flt.d", float_compare, 0xa2001053},
    {"flt.s", float_compare, 0xa0001053},
    {"flw", load_float, 0x2007},
    {"fmadd.d", float_fused, 0x02000043},
    {"fmadd.s", float_fused, 0x00000043},
    {"fmax.d", float_three, 0x2a001053},
    {"fmax.s", float_three, 0x28001053},
    {"fmin.d", float_three, 0x2a000053},
    {"fmin.s", float_three, 0x28000053},
    {"fmsub.d", float_fused, 0x02000047},
    {"fmsub.s", float_fused, 0x00000047},
    {"fmul.d", float_rounded, 0x12000053},
    {"fmul.s", float_rounded, 0x10000053},
    {"fmv.d", float_sign, 0x22000053},
    {"fmv.d.x", float_bits_in, 0xf2000053},
    {"fmv.s", float_sign, 0x20000053},
    {"fmv.s.x", float_bits_in, 0xf0000053},
    {"fmv.w.x", float_bits_in, 0xf0000053},
    {"fmv.x.d", float_bits_out, 0xe2000053},
    {"fmv.x.s", float_bits_out, 0xe0000053},
    {"fmv.x.w", float_bits_out, 0xe0000053},
    {"fneg.d", float_sign, 0x22001053},
    {"fneg.s", float_sign, 0x20001053},
    {"fnmadd.d", float_fused, 0x0200004f},
    {"fnmadd.s", float_fused, 0x0000004f},
    {"fnmsub.d", float_fused, 0x0200004b},
    {"fnmsub.s", float_fused, 0x0000004b},
    {"frcsr", named_read, 0x00302073},
    {"frflags", named_read, 0x00102073},
    {"frrm", named_read, 0x00202073},
    {"fscsr", named_write, 0x00301073},
    {"fsd", store_float, 0x3027},
    {"fsflags", named_write, 0x00101073},
    {"fsflagsi", named_write, 0x00105073},
    {"fsgnj.d", float_three, 0x22000053},
    {"fsgnj.s", float_three, 0x20000053},
    {"fsgnjn.d", float_three, 0x22001053},
    {"fsgnjn.s", float_three, 0x20001053},
    {"fsgnjx.d", float_three, 0x22002053},
    {"fsgnjx.s", float_three, 0x20002053},
    {"fsqrt.d", float_unary, 0x5a000053},
    {"fsqrt.s", float_unary, 0x58000053},
    {"fsrm", named_write, 0x00201073},
    {"fsrmi", named_write, 0x00205073},
    {"fsub.d", float_rounded, 0x0a000053},
    {"fsub.s", float_rounded, 0x08000053},
    {"fsw", store_float, 0x2027},
    {"j", jump, 0},
    {"jal", jal, 0},
    {"jalr", jalr, 0x67},
    {"jr", jr, 0x67},
    {"la", load_address, MOD_NONE},
    {"la.tls.gd", load_address, MOD_TLS_GD_HI},
    {"la.tls.ie", load_address, MOD_TLS_IE_HI},
    {"lb", load, 0x0003},
    {"lbu", load, 0x4003},
    {"ld", load, 0x3003},
    {"lga", load_address, MOD_GOT_HI},
    {"lh", load, 0x1003},
    {"lhu", load, 0x5003},
    {"li", load_immediate, 0},
    {"lla", load_address, MOD_PCREL_HI},
    {"lui", upper_immediate, 0x37},
    {"lw", load, 0x2003},
    {"lwu", load, 0x6003},
    {"mul", op_plain, 0x02000033},
    {"mulh", op_plain, 0x02001033},
    {"mulhsu", op_plain, 0x02002033},
    {"mulhu", op_plain, 0x02003033},
    {"mulw", op_plain, 0x0200003b},
    {"mv", unary, 0x13},
    {"neg", unary_second, 0x40000033},
    {"negw", unary_second, 0x4000003b},
    {"nop", plain, NOP},
    {"not", unary, 0xfff04013},
    {"or", op_or, 0x6033},
    {"ori", immediate_form, 0x6013},
    {"pause", plain, 0x0100000f},
    {"rdcycle", named_read, 0xc0002073},
    {"rdinstret", named_read, 0xc0202073},
    {"rdtime", named_read, 0xc0102073},
    {"rem", op_plain, 0x02006033},
    {"remu", op_plain, 0x02007033},
    {"remuw", op_plain, 0x0200703b},
    {"remw", op_plain, 0x0200603b},
    {"ret", ret, 0x67},
    {"sb", store, 0x0023},
    {"sd", store, 0x3023},
    {"seqz", unary, 0x00103013},
    {"sext.b", extend, 56 | 0x100},
    {"sext.h", extend, 48 | 0x100},
    {"sext.w", unary, 0x1b},
    {"sfence.vma", sfence, 0x12000073},
    {"sgt", swapped_compare, 0x2033},
    {"sgtu", swapped_compare, 0x3033},
    {"sgtz", unary_second, 0x2033},
    {"sh", store, 0x1023},
    {"sll", op_sll, 0x1033},
    {"slli", shift_immediate, 0x1013},
    {"slliw", shift_immediate, 0x101b},
    {"sllw", op_sllw, 0x103b},
    {"slt", op_slt, 0x2033},
    {"slti", immediate_form, 0x2013},
    {"sltiu", immediate_form, 0x3013},
    {"sltu", op_sltu, 0x3033},
    {"sltz", unary, 0x2033},
    {"snez", unary_second, 0x3033},
    {"sra", op_sra, 0x40005033},
    {"srai", shift_immediate, 0x40005013},
    {"sraiw", shift_immediate, 0x4000501b},
    {"sraw", op_sraw, 0x4000503b},
    {"srl", op_srl, 0x5033},
    {"srli", shift_immediate, 0x5013},
    {"srliw", shift_immediate, 0x501b},
    {"srlw", op_srlw, 0x503b},
    {"sub", op_plain, 0x40000033},
    {"subw", op_plain, 0x4000003b},
    {"sw", store, 0x2023},
    {"tail", tail, 0},
    {"unimp", plain, 0xc0001073},
    {"wfi", plain, 0x10500073},
    {"xor", op_xor, 0x4033},
    {"xori", immediate_form, 0x4013},
    {"zext.b", unary, 0x0ff07013},
    {"zext.h", extend, 48},
    {"zext.w", extend, 32},
};

static int
compare(const void *key, const void *entry)
{
  return strcmp(key, ((const struct Mnemonic *)entry)->name);
}

/* lr, sc and the amo ones, with the width and the ordering after dots */
static int
atomic_base(const char *name, uint32_t *base)
{
  static const struct {
    const char *name;
    uint32_t    function;
  } ops[] = {
      {"lr", 2},
      {"sc", 3},
      {"amoswap", 1},
      {"amoadd", 0},
      {"amoxor", 4},
      {"amoand", 12},
      {"amoor", 8},
      {"amomin", 16},
      {"amomax", 20},
      {"amominu", 24},
      {"amomaxu", 28}
  };
  static const char *const order[] = {"", ".rl", ".aq", ".aqrl"};
  const char              *dot     = strchr(name, '.');

  if (!dot || (dot[1] != 'w' && dot[1] != 'd'))
    return 0;
  for (size_t i = 0; i < ARRAY_SIZE(ops); ++i) {
    if (strlen(ops[i].name) != (size_t)(dot - name) || strncmp(name, ops[i].name, dot - name))
      continue;
    for (int o = 0; o < 4; ++o)
      if (!strcmp(dot + 2, order[o])) {
        *base = 0x2f | ops[i].function << 27 | (uint32_t)o << 25
                | (uint32_t)(dot[1] == 'd' ? 3 : 2) << 12;
        return 1;
      }
  }
  return 0;
}

/* splits at the commas that are in no parentheses */
static int
split(struct Ops *o, char *s)
{
  int depth = 0;

  while (*(s = (char *)skip_space(s))) {
    char *start = s, *end;

    for (; *s && (depth || *s != ','); ++s)
      depth += *s == '(' ? 1 : *s == ')' ? -1 : 0;
    for (end = s; end > start && (end[-1] == ' ' || end[-1] == '\t'); --end)
      ;
    if (*s == ',')
      ++s;
    *end = 0;
    if (o->n == OPERANDS_MAX)
      return bad(o, "too many operands");
    o->v[o->n++] = start;
  }
  return 1;
}

struct Inst *
riscv64_parse(const char *text)
{
  char                   line[256], name[16];
  struct Ops             o = {0};
  struct Inst           *in;
  const struct Mnemonic *m;
  uint32_t               base;
  size_t                 n;
  int                    ok = 0;

  for (n = 0; text[n] && text[n] != ' ' && text[n] != '\t' && n < sizeof(name) - 1; ++n)
    name[n] = tolower((unsigned char)text[n]);
  name[n]    = 0;
  o.mnemonic = name;
  if ((text[n] && text[n] != ' ' && text[n] != '\t') || strlen(text + n) >= sizeof(line)) {
    as_error("instruction too long");
    return NULL;
  }
  strcpy(line, text + n);
  if (!split(&o, line))
    return NULL;
  in      = calloc_or_die(sizeof(*in));
  in->pic = riscv64_pic;
  if ((m = bsearch(name, mnemonics, ARRAY_SIZE(mnemonics), sizeof(*m), compare)))
    ok = m->encode(&o, in, m->base);
  else if (atomic_base(name, &base))
    ok = atomic(&o, in, base);
  else
    as_error("unknown instruction %s", name);
  if (ok)
    return in;
  free(in);
  return NULL;
}
