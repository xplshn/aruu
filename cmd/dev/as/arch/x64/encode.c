/* x86-64: the bytes of an instruction, as its form in table.c says */

#include "inst.h"

#include <string.h>

/* the longest instruction of the architecture */
#define X64_MAX 15

struct Buf {
  uint8_t      b[X64_MAX + 1];
  int          n;
  struct Code *code;
};

static void
put(struct Buf *b, int v)
{
  if (b->n <= X64_MAX)
    b->b[b->n++] = v;
}

static void
putn(struct Buf *b, uint64_t v, int n)
{
  while (n--) {
    put(b, v & 0xff);
    v >>= 8;
  }
}

/* writes size bytes of an expression, or leaves them for the symbol pass */
static void
fixup(struct Buf *b, struct Expr *e, int size, struct Fixup f)
{
  f.at                          = b->n;
  f.size                        = size;
  f.expr                        = e;
  b->code->fix[b->code->nfix++] = f;
}

static void
value(struct Buf *b, struct Expr *e, int size, struct Fixup f)
{
  int64_t v = 0;

  if (e && !expr_constant(e, &v))
    fixup(b, e, size, f);
  putn(b, v, size);
}

static int
in_reg_field(int class)
{
  return class == O_R || class == O_X || class == O_R32 || class == O_R64;
}

static int
in_rm_field(int class)
{
  return (class >= O_M && class <= O_RM64) || class == O_XM || class == O_XR || class == O_STAR;
}

/* the operands that go in modrm.reg and modrm.rm, -1 for none */
static void
fields(const struct Form *f, int nops, int *reg, int *rm)
{
  *reg = *rm = -1;
  for (int i = 0; i < nops; ++i)
    if (f->op[i] == O_SR || f->op[i] == O_CR || f->op[i] == O_DR)
      *reg = i;
  if (f->ext == EXT_R)
    for (int i = 0; i < nops && *reg < 0; ++i)
      if (in_reg_field(f->op[i]))
        *reg = i;
  for (int i = 0; i < nops; ++i)
    if (i != *reg && in_rm_field(f->op[i]))
      *rm = i;
  for (int i = 0; i < nops && *rm < 0; ++i)
    if (i != *reg && in_reg_field(f->op[i]))
      *rm = i;
}

static void
modrm(const struct Inst *in, struct Buf *b, int reg, const struct Operand *o)
{
  struct Fixup f = {0};
  int64_t      disp  = 0;
  int          known = 1, mod, sib, ss;

  reg = (reg & 7) << 3;
  if (o->type != T_MEM) {
    put(b, 0xc0 | reg | (o->reg & 7));
    return;
  }
  if (o->expr)
    known = expr_constant(o->expr, &disp);
  f.suffix = o->suffix;
  /* lea into less than 64 bits drops the upper half of the address */
  f.zero = o->addr32 || (in->form->opcode == 0x8d && in->size < 8);
  if (o->rip) {
    put(b, reg | 5);
    f.pcrel = 1;
    value(b, o->expr, 4, f);
    return;
  }
  ss  = o->scale == 8 ? 3 : o->scale == 4 ? 2 : o->scale == 2 ? 1 : 0;
  sib = ss << 6 | (o->index == REG_NONE ? 4 : o->index & 7) << 3
        | (o->base == REG_NONE ? 5 : o->base & 7);
  if (o->base == REG_NONE) {
    put(b, reg | 4);
    put(b, sib);
    value(b, o->expr, 4, f);
    return;
  }
  /* rbp and r13 have no form without a displacement */
  if (known && disp == 0 && (o->base & 7) != 5)
    mod = 0;
  else if (known && disp >= -0x80 && disp <= 0x7f)
    mod = 1;
  else
    mod = 2;
  if (o->index != REG_NONE || (o->base & 7) == 4) {
    put(b, mod << 6 | reg | 4);
    put(b, sib);
  } else {
    put(b, mod << 6 | reg | (o->base & 7));
  }
  if (mod == 1)
    put(b, disp & 0xff);
  else if (mod == 2)
    value(b, o->expr, 4, f);
}

int
x64_encode(const struct Inst *in, int longform, struct Code *code)
{
  const struct Form    *f = in->form;
  const struct Operand *r = NULL, *m = NULL, *mem = NULL;
  struct Buf            b = {.code = code};
  int                   reg, rm, rex = 0, needrex = 0, high = 0, nops, plus = -1;
  int                   opcode, rel = 0, longrel;

  code->n    = 0;
  code->nfix = 0;
  if (!f) {
    for (int i = 0; i < in->nprefix; ++i)
      code->b[code->n++] = in->prefix[i];
    if (in->rexw)
      code->b[code->n++] = 0x48;
    return 1;
  }
  nops = in->nops;
  fields(f, nops, &reg, &rm);
  if (f->flags & (F_PLUS | F_LIT))
    reg = rm = -1;
  if (f->flags & F_PLUS)
    for (int i = 0; i < nops; ++i)
      if (f->op[i] == O_R || f->op[i] == O_R64 || f->op[i] == O_STI)
        plus = i;
  if (reg >= 0)
    r = &in->opr[reg];
  if (rm >= 0)
    m = &in->opr[rm];
  if (f->flags & F_DUP)
    m = r;

  for (int i = 0; i < nops; ++i) {
    const struct Operand *o = &in->opr[i];

    if (o->type == T_MEM && f->op[i] != O_REL)
      mem = o;
    if (o->type == T_REG && o->wantrex)
      needrex = 1;
    if (o->type == T_REG && o->high)
      high = 1;
    if (f->op[i] == O_REL)
      rel = 1;
  }

  if (mem && mem->segment)
    put(&b, mem->segment);
  if (mem && mem->addr32)
    put(&b, 0x67);
  for (int i = 0; i < in->nprefix; ++i)
    put(&b, in->prefix[i]);
  if ((in->size == 2 && !(f->flags & F_NO66)) || (f->flags & F_P66))
    put(&b, 0x66);
  if (f->flags & F_PF2)
    put(&b, 0xf2);
  if (f->flags & F_PF3)
    put(&b, 0xf3);

  if ((in->size == 8 && !(f->flags & F_D64)) || (f->flags & F_W64) || in->rexw)
    rex |= 8;
  if (r && r->reg >= 8)
    rex |= 4;
  if (mem) {
    if (mem->index >= 8)
      rex |= 2;
    if (mem->base >= 8)
      rex |= 1;
  }
  if (m && m->type != T_MEM && m->reg >= 8)
    rex |= 1;
  if (plus >= 0 && in->opr[plus].reg >= 8)
    rex |= 1;
  if (rex || needrex) {
    if (high) {
      as_error("ah, ch, dh and bh cannot be used with a rex prefix");
      return 0;
    }
    put(&b, 0x40 | rex);
  }

  if (f->flags & F_0F)
    put(&b, 0x0f);
  if (f->flags & F_38)
    put(&b, 0x38);
  if (f->flags & F_3A)
    put(&b, 0x3a);

  opcode  = f->opcode + in->cc;
  longrel = rel && (longform || f->opcode == 0xe8);
  if (longrel && f->opcode == 0xeb)
    opcode = 0xe9;
  if (longrel && f->opcode == 0x70) {
    put(&b, 0x0f);
    opcode += 0x10;
  }
  if (in->size == 1 && !(f->flags & F_CC))
    opcode -= (f->flags & F_PLUS) ? 8 : 1;
  /* of an opcode of two bytes the register is in the second */
  if (plus >= 0 && !(f->flags & F_LIT))
    opcode += in->opr[plus].reg & 7;
  put(&b, opcode);

  if (f->flags & F_LIT)
    put(&b, f->ext + (plus >= 0 ? in->opr[plus].reg & 7 : 0));
  if (m)
    modrm(in, &b, r ? r->reg : f->ext, m);

  for (int i = 0; i < nops; ++i) {
    struct Fixup fix  = {0};
    int          size = 0;

    fix.suffix = in->opr[i].suffix;
    switch (f->op[i]) {
      case O_I:
        size     = in->size == 1 || in->size == 2 ? in->size : 4;
        fix.zero = in->size == 4;
        break;
      case O_I8:
      case O_U8:
        size = 1;
        break;
      case O_I16:
        size = 2;
        break;
      case O_I64:
        size = 8;
        break;
      case O_REL:
        size       = longrel ? 4 : 1;
        fix.pcrel  = 1;
        fix.branch = 1;
        break;
      default:
        continue;
    }
    /* a branch target is an address even when it is a plain number */
    if (f->op[i] == O_REL) {
      fixup(&b, in->opr[i].expr, size, fix);
      putn(&b, 0, size);
    } else {
      value(&b, in->opr[i].expr, size, fix);
    }
  }

  if (b.n > X64_MAX) {
    as_error("instruction too long");
    return 0;
  }
  for (int i = 0; i < code->nfix; ++i)
    code->fix[i].end = b.n - code->fix[i].at;
  memcpy(code->b, b.b, b.n);
  code->n = b.n;
  return 1;
}
