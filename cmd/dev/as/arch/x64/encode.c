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
  if (f.suffix == SYM_GOTPC)
    f.skew = b->n;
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
reg_of(const struct Inst *in, int class)
{
  for (int i = 0; i < in->nops; ++i)
    if (in->form->op[i] == class)
      return in->opr[i].reg;
  return 0;
}

/* vex and evex say what the legacy prefixes, rex and the escape bytes say */
static int
vector_prefix(const struct Inst *in, struct Buf *b, int rex, const struct Operand *r,
              const struct Operand *m)
{
  uint32_t flags = in->form->flags;
  int      pp    = flags & F_P66 ? 1 : flags & F_PF3 ? 2 : flags & F_PF2 ? 3 : 0;
  int      map   = flags & F_3A ? 3 : flags & F_38 ? 2 : 1;
  int      vvvv  = reg_of(in, O_V) | reg_of(in, O_VR);
  int      wide  = !!(flags & F_L1), w = !!(rex & 8), high = 0;

  for (int i = 0; i < in->nops; ++i) {
    const struct Operand *o = &in->opr[i];

    if (o->type != T_XMM)
      continue;
    if (o->size >= 32 && wide < o->size >> 5)
      wide = o->size >> 5;
    high |= o->reg >= 16;
  }
  /* a form of both takes the evex encoding only where the operands need it */
  if ((flags & F_EVEX) && (!(flags & F_VEX) || wide == 2 || high || in->mask)) {
    int rx = r ? r->reg >> 4 & 1 : 0;
    int bx = m && m->type != T_MEM ? m->reg >> 4 & 1 : 0;

    put(b, 0x62);
    put(b, ((~rex & 7) ^ bx << 1) << 5 | !rx << 4 | map);
    put(b, w << 7 | (~vvvv & 15) << 3 | 4 | pp);
    put(b, in->zero << 7 | wide << 5 | !(vvvv >> 4 & 1) << 3 | in->mask);
    /* what the byte of a displacement counts in */
    if (flags & F_N1)
      return 1;
    if (flags & F_N16)
      return 16;
    if (flags & (F_N4 | F_N8))
      return flags & F_N8 ? 8 : 4;
    return 16 << wide;
  }
  /* the short form has r alone, the 0f map and no w */
  if (!(rex & 3) && !w && map == 1) {
    put(b, 0xc5);
    put(b, (~rex & 4) << 5 | (~vvvv & 15) << 3 | wide << 2 | pp);
    return 1;
  }
  put(b, 0xc4);
  put(b, (~rex & 7) << 5 | map);
  put(b, w << 7 | (~vvvv & 15) << 3 | wide << 2 | pp);
  return 1;
}

static int
in_reg_field(int class)
{
  return class == O_R || class == O_X || class == O_MM || class == O_K || class == O_R32 || class == O_R64;
}

static int
in_rm_field(int class)
{
  return (class >= O_M && class <= O_RM64) || class == O_XM || class == O_XR || class == O_MMM || class == O_KM || class == O_KR || class == O_G32 || class == O_G64 || class == O_STAR;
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

/* the size in bytes of the addresses an operand is read with */
static int
address_size(const struct Inst *in, const struct Operand *o)
{
  return o->asize ? o->asize : in->mode / 8;
}

/* modrm of 16 bit addresses, which pairs bx or bp with si or di */
static void
modrm16(struct Buf *b, int reg, const struct Operand *o, int known, int64_t disp,
        struct Fixup f)
{
  static const int8_t pairs[][2] = {
      {3, 6}, {3, 7}, {5, 6}, {5, 7}, {6, REG_NONE}, {7, REG_NONE}, {5, REG_NONE}, {3, REG_NONE},
  };
  int rm, mod;

  if (o->base == REG_NONE && o->index == REG_NONE) {
    put(b, reg | 6);
    value(b, o->expr, 2, f);
    return;
  }
  for (rm = 0; rm < 8; ++rm)
    if ((pairs[rm][0] == o->base && pairs[rm][1] == o->index)
        || (pairs[rm][1] == o->base && pairs[rm][0] == o->index))
      break;
  if (rm == 8 || o->scale != 1) {
    as_error("16 bit code cannot address that");
    return;
  }
  disp = (int16_t)disp;
  if (known && disp == 0 && rm != 6)
    mod = 0;
  else if (known && disp >= -0x80 && disp <= 0x7f)
    mod = 1;
  else
    mod = 2;
  put(b, mod << 6 | reg | rm);
  if (mod == 1)
    put(b, disp & 0xff);
  else if (mod == 2)
    value(b, o->expr, 2, f);
}

// the loads, tests, arithmetic, calls and jumps through the got that a linker may rewrite to use the address itself
static int
relaxes(const struct Form *f, int opcode)
{
  static const uint8_t one[] = {0x03, 0x0b, 0x13, 0x1b, 0x23, 0x2b, 0x33, 0x3b, 0x85, 0x8b};

  if (f->flags & (F_0F | F_38 | F_3A | F_VEX | F_EVEX))
    return 0;
  if (opcode == 0xff) // call, jmp and push
    return f->ext == 2 || f->ext == 4 || f->ext == 6;
  return memchr(one, opcode, sizeof(one)) != NULL;
}

static void
modrm(const struct Inst *in, struct Buf *b, int reg, const struct Operand *o, int scale)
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
  f.zero = address_size(in, o) < 8 || (in->form->opcode == 0x8d && in->size < 8);
  if (address_size(in, o) == 2) {
    modrm16(b, reg, o, known, disp, f);
    return;
  }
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
    /* outside 64 bit code an address alone needs no sib byte */
    if (in->mode != 64 && o->index == REG_NONE) {
      put(b, reg | 5);
    } else {
      put(b, reg | 4);
      put(b, sib);
    }
    value(b, o->expr, 4, f);
    return;
  }
  /* rbp and r13 have no form without a displacement */
  if (known && disp == 0 && (o->base & 7) != 5)
    mod = 0;
  else if (known && disp % scale == 0 && disp / scale >= -0x80 && disp / scale <= 0x7f)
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
    put(b, disp / scale & 0xff);
  else if (mod == 2)
    value(b, o->expr, 4, f);
}

static int
locks_or_repeats(uint8_t prefix)
{
  return prefix == 0xf0 || prefix == 0xf2 || prefix == 0xf3;
}

int
x64_encode(const struct Inst *in, int longform, struct Code *code)
{
  const struct Form    *f = in->form;
  const struct Operand *r = NULL, *m = NULL, *mem = NULL;
  struct Buf            b = {.code = code};
  int                   reg, rm, rex = 0, needrex = 0, high = 0, nops, plus = -1;
  int                   opcode, rel = 0, longrel, vector, size66, scale = 1;

  code->n    = 0;
  code->nfix = 0;
  if (!f) {
    for (int i = 0; i < in->nprefix; ++i)
      code->b[code->n++] = in->prefix[i];
    if (in->rexw)
      code->b[code->n++] = 0x48;
    return 1;
  }
  nops   = in->nops;
  vector = !!(f->flags & (F_VEX | F_EVEX));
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
  /* a branch on the counter names its width as an address does */
  if ((mem && address_size(in, mem) != in->mode / 8) || (f->flags & F_CNT && f->ext != in->mode / 8))
    put(&b, 0x67);
  /* in the order gas writes them: segment, then the size of operands, then lock and rep */
  for (int i = 0; i < in->nprefix; ++i)
    if (!locks_or_repeats(in->prefix[i]))
      put(&b, in->prefix[i]);
  /* the prefix picks the size of operands that the code does not have */
  size66 = !vector && ((in->size == (in->mode == 16 ? 4 : 2) && !(f->flags & F_NO66)) || (f->flags & F_P66));
  if (size66)
    put(&b, 0x66);
  for (int i = 0; i < in->nprefix; ++i)
    if (locks_or_repeats(in->prefix[i]))
      put(&b, in->prefix[i]);
  if (!vector) {
    if (f->flags & F_PF2)
      put(&b, 0xf2);
    if (f->flags & F_PF3)
      put(&b, 0xf3);
  }

  if ((in->size == 8 && !(f->flags & F_D64)) || (f->flags & F_W64) || in->rexw)
    rex |= 8;
  if (r && r->reg & 8)
    rex |= 4;
  if (mem) {
    if (mem->index >= 0 && mem->index & 8)
      rex |= 2;
    if (mem->base >= 0 && mem->base & 8)
      rex |= 1;
  }
  if (m && m->type != T_MEM && m->reg & 8)
    rex |= 1;
  if (plus >= 0 && in->opr[plus].reg >= 8)
    rex |= 1;
  if (vector) {
    scale = vector_prefix(in, &b, rex, r, m);
  } else if (rex || needrex) {
    if (high) {
      as_error("ah, ch, dh and bh cannot be used with a rex prefix");
      return 0;
    }
    put(&b, 0x40 | rex);
  }

  if (!vector) {
    if (f->flags & F_0F)
      put(&b, 0x0f);
    if (f->flags & F_38)
      put(&b, 0x38);
    if (f->flags & F_3A)
      put(&b, 0x3a);
  }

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
  if (nops && f->op[0] == O_SEG)
    opcode += 8 * in->opr[0].reg;
  put(&b, opcode);

  if (f->flags & F_LIT)
    put(&b, f->ext + (plus >= 0 ? in->opr[plus].reg & 7 : 0));
  if (m)
    modrm(in, &b, r ? r->reg : f->ext, m, scale);

  for (int n = 0; n < nops; ++n) {
    int          i    = f->flags & F_FAR ? nops - 1 - n : n;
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
      case O_IS4:
        put(&b, in->opr[i].reg << 4);
        continue;
      case O_I16:
        size = 2;
        break;
      case O_I64:
        size = 8;
        break;
      case O_MOFF:
        size     = address_size(in, &in->opr[i]);
        fix.zero = 1;
        break;
      case O_REL:
        size       = !longrel ? 1 : (in->size ? in->size : in->mode / 8) == 2 ? 2 : 4;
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
  for (int i = 0; i < code->nfix; ++i) {
    code->fix[i].end = b.n - code->fix[i].at;
    if (code->fix[i].suffix == SYM_GOTPCREL && in->size != 2 && relaxes(f, opcode & 0xff))
      code->fix[i].relax = rex || needrex ? 2 : 1;
  }
  memcpy(code->b, b.b, b.n);
  code->n = b.n;
  return 1;
}
