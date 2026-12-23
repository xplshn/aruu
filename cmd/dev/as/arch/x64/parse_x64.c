/* x86-64: reads an instruction and picks the first form of table.c it fits */

#include "../../../config.h"
#include "arch.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "inst.h"
#include "parse_asm.h"
#include "tcutil.h"

#define LENGTH(a) (sizeof(a) / sizeof((a)[0]))

struct Keyword {
  const char *name;
  uint8_t     value;
};

static const struct Keyword prefixes[] = {
    {"lock", 0xf0},     {"rep", 0xf3},      {"repe", 0xf3},    {"repz", 0xf3},
    {"repne", 0xf2},    {"repnz", 0xf2},    {"xacquire", 0xf2}, {"xrelease", 0xf3},
    {"data16", 0x66},   {"addr32", 0x67},   {"cs", 0x2e},      {"ds", 0x3e},
    {"es", 0x26},       {"ss", 0x36},       {"fs", 0x64},      {"gs", 0x65},
    {"notrack", 0x3e},  {"rex64", 0x48},
};

static const struct Keyword conditions[] = {
    {"o", 0},    {"no", 1},  {"b", 2},   {"c", 2},   {"nae", 2}, {"ae", 3},  {"nb", 3},
    {"nc", 3},   {"e", 4},   {"z", 4},   {"ne", 5},  {"nz", 5},  {"be", 6},  {"na", 6},
    {"a", 7},    {"nbe", 7}, {"s", 8},   {"ns", 9},  {"p", 10},  {"pe", 10}, {"np", 11},
    {"po", 11},  {"l", 12},  {"nge", 12}, {"ge", 13}, {"nl", 13}, {"le", 14}, {"ng", 14},
    {"g", 15},   {"nle", 15},
};

/* indexed by the number of the register */
static const char *const reg8[]  = {"al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil"};
static const char *const regh[]  = {"ah", "ch", "dh", "bh"};
static const char *const reg16[] = {"ax", "cx", "dx", "bx", "sp", "bp", "si", "di"};
static const char *const reg32[] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};
static const char *const reg64[] = {"rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi"};
static const char *const segs[]  = {"es", "cs", "ss", "ds", "fs", "gs"};
static const uint8_t     segprefix[] = {0x26, 0x2e, 0x36, 0x3e, 0x64, 0x65};

static int
find(const char *const *names, int n, const char *s)
{
  for (int i = 0; i < n; ++i)
    if (strcmp(names[i], s) == 0)
      return i;
  return -1;
}

static const struct Keyword *
keyword(const struct Keyword *k, size_t n, const char *s)
{
  for (size_t i = 0; i < n; ++i)
    if (strcmp(k[i].name, s) == 0)
      return &k[i];
  return NULL;
}

/* the number at the end of a name such as xmm12, -1 if it is not one */
static int
number(const char *s, int max)
{
  char *end;
  long  n;

  if (*s < '0' || *s > '9' || (*s == '0' && s[1]))
    return -1;
  n = strtol(s, &end, 10);
  return *end || n > max ? -1 : (int)n;
}

/* reads a word of letters and digits in lowercase */
static int
word(const char **pp, char *buf, size_t size)
{
  const char *p = *pp;
  size_t      n = 0;

  while (isalnum((unsigned char)*p) || *p == '_') {
    if (n + 1 >= size)
      return 0;
    buf[n++] = tolower((unsigned char)*p++);
  }
  buf[n] = 0;
  *pp    = p;
  return n > 0;
}

/* reads %name into o, 0 if it names no register */
static int
reg(struct ParseInfo *info, struct Operand *o)
{
  const char *p = info->p;
  char        s[8];
  int         n, len;

  if (*p++ != '%' || !word(&p, s, sizeof(s)))
    return 0;
  info->p = p;
  o->type = T_REG;
  if ((n = find(reg64, LENGTH(reg64), s)) >= 0) {
    o->size = 8;
  } else if ((n = find(reg32, LENGTH(reg32), s)) >= 0) {
    o->size = 4;
  } else if ((n = find(reg16, LENGTH(reg16), s)) >= 0) {
    o->size = 2;
  } else if ((n = find(reg8, LENGTH(reg8), s)) >= 0) {
    o->size    = 1;
    o->wantrex = n >= 4;
  } else if ((n = find(regh, LENGTH(regh), s)) >= 0) {
    o->size = 1;
    o->high = 1;
    n += 4;
  } else if ((n = find(segs, LENGTH(segs), s)) >= 0) {
    o->type = T_SEG;
  } else if (strcmp(s, "rip") == 0) {
    o->rip  = 1;
    o->size = 8;
    n       = 0;
  } else if (strncmp(s, "xmm", 3) == 0 && (n = number(s + 3, 15)) >= 0) {
    o->type = T_XMM;
  } else if (strncmp(s, "cr", 2) == 0 && (n = number(s + 2, 15)) >= 0) {
    o->type = T_CR;
  } else if ((strncmp(s, "dr", 2) == 0 || strncmp(s, "db", 2) == 0)
             && (n = number(s + 2, 15)) >= 0) {
    o->type = T_DR;
  } else if (s[0] == 'r' && (len = strlen(s)) > 1) {
    o->size = s[len - 1] == 'b' ? 1 : s[len - 1] == 'w' ? 2 : s[len - 1] == 'd' ? 4 : 8;
    if (o->size != 8)
      s[len - 1] = 0;
    n = number(s + 1, 15);
    if (n < 8)
      return 0;
  } else {
    return 0;
  }
  o->reg = n;
  return 1;
}

int
x64_constant(const struct Expr *e, int64_t *v)
{
  int64_t a, b;

  switch (e->kind) {
    case EX_FIXNUM:
      *v = e->u.fixnum;
      return 1;
    case EX_POS:
      return x64_constant(e->u.unary.sub, v);
    case EX_NEG:
      if (!x64_constant(e->u.unary.sub, &a))
        return 0;
      *v = -(uint64_t)a;
      return 1;
    case EX_ADD:
    case EX_SUB:
    case EX_MUL:
    case EX_DIV:
      if (!x64_constant(e->u.bop.lhs, &a) || !x64_constant(e->u.bop.rhs, &b))
        return 0;
      if (e->kind == EX_DIV && b == 0)
        return 0;
      *v = e->kind == EX_ADD   ? (int64_t)((uint64_t)a + b)
           : e->kind == EX_SUB ? (int64_t)((uint64_t)a - b)
           : e->kind == EX_MUL ? (int64_t)((uint64_t)a * b)
                               : a / b;
      return 1;
    default:
      return 0;
  }
}

/* an expression and the @suffix of its symbol, which may sit inside a sum */
static int
expression(struct ParseInfo *info, struct Operand *o)
{
  static const char *const names[] = {"gotpcrel", "tpoff", "gottpoff", "plt"};
  char                     s[12];
  int                      n;

  if (!(o->expr = parse_expr(info)))
    return 0;
  if (*info->p == '@') {
    const char  *p = info->p + 1;
    struct Expr *sum, *rest;

    if (!word(&p, s, sizeof(s)) || (n = find(names, LENGTH(names), s)) < 0) {
      parse_error(info, "unknown symbol suffix");
      return 0;
    }
    o->suffix = SYM_GOTPCREL + n;
    info->p   = skip_whitespaces(p);
    if (*info->p == '+' || *info->p == '-') {
      if (!(rest = parse_expr(info)))
        return 0;
      sum            = new_expr(EX_ADD);
      sum->u.bop.lhs = o->expr;
      sum->u.bop.rhs = rest;
      o->expr        = sum;
    }
  }
  return 1;
}

/* disp(base, index, scale), each part optional */
static int
memory(struct ParseInfo *info, struct Operand *o)
{
  const char *p, *q;
  int64_t     scale;

  o->type = T_MEM;
  p       = skip_whitespaces(info->p);
  q       = *p == '(' ? skip_whitespaces(p + 1) : p;
  /* a parenthesis opens the registers only before a register or a comma */
  if (*p != '(' || (*q != '%' && *q != ',')) {
    info->p = p;
    if (!expression(info, o))
      return 0;
    info->p = skip_whitespaces(info->p);
  } else {
    info->p = p;
  }
  if (*info->p != '(')
    return o->expr != NULL;
  info->p = skip_whitespaces(info->p + 1);
  if (*info->p == '%') {
    struct Operand r = {0};

    if (!reg(info, &r) || r.type != T_REG || r.size == 1)
      return 0;
    /* (%dx) names the port of in and out */
    if (r.size == 2) {
      *o = r;
      return r.reg == 2 && *info->p++ == ')';
    }
    o->addr32 = r.size == 4;
    if (r.rip)
      o->rip = 1;
    else
      o->base = r.reg;
    info->p = skip_whitespaces(info->p);
  }
  if (*info->p == ',') {
    info->p = skip_whitespaces(info->p + 1);
    if (*info->p == '%') {
      struct Operand r = {0};

      /* %riz spells an absent index */
      if (strncmp(info->p, "%riz", 4) == 0) {
        info->p += 4;
      } else {
        if (!reg(info, &r) || r.type != T_REG || r.size < 4 || r.rip || r.reg == 4)
          return 0;
        if (o->base != REG_NONE && o->addr32 != (r.size == 4))
          return 0;
        o->addr32 = r.size == 4;
        o->index  = r.reg;
      }
      info->p = skip_whitespaces(info->p);
    }
    if (*info->p == ',') {
      struct Expr *e;

      info->p = skip_whitespaces(info->p + 1);
      if (*info->p != ')') {
        if (!(e = parse_expr(info)) || !x64_constant(e, &scale)
            || (scale != 1 && scale != 2 && scale != 4 && scale != 8))
          return 0;
        o->scale = scale;
        info->p  = skip_whitespaces(info->p);
      }
    }
  }
  if (*info->p != ')' || (o->rip && o->index != REG_NONE))
    return 0;
  ++info->p;
  return 1;
}

static int
operand(struct ParseInfo *info, struct Operand *o)
{
  int star = 0;

  *o = (struct Operand){.base = REG_NONE, .index = REG_NONE, .scale = 1};
  if (*info->p == '*') {
    star    = 1;
    info->p = skip_whitespaces(info->p + 1);
  }
  if (*info->p == '$') {
    info->p = skip_whitespaces(info->p + 1);
    o->type = T_IMM;
    return expression(info, o) && !star;
  }
  if (*info->p == '%') {
    if (!reg(info, o) || o->rip)
      return 0;
    if (o->type == T_SEG && *skip_whitespaces(info->p) == ':') {
      uint8_t prefix = segprefix[o->reg];

      info->p     = skip_whitespaces(skip_whitespaces(info->p) + 1);
      *o          = (struct Operand){.base = REG_NONE, .index = REG_NONE, .scale = 1};
      o->segment  = prefix;
      o->star     = star;
      return memory(info, o);
    }
    o->star = star;
    return 1;
  }
  o->star = star;
  return memory(info, o);
}

/* whether v can be an immediate of size bytes, sign extended when that is 8 */
static int
fits(int64_t v, int size)
{
  switch (size) {
    case 1:
      return v >= -0x80 && v <= 0xff;
    case 2:
      return v >= -0x8000 && v <= 0xffff;
    case 8:
      return v >= INT32_MIN && v <= INT32_MAX;
    default:
      return v >= INT32_MIN && v <= (int64_t)UINT32_MAX;
  }
}

/* v as the signed number an operand of size bytes holds */
static int64_t
narrow(int64_t v, int size)
{
  if (size == 2)
    return (int16_t)v;
  if (size == 4)
    return (int32_t)v;
  return v;
}

static int
matches(int class, const struct Operand *o, int size)
{
  int     gpr   = o->type == T_REG && !o->star && !o->rip;
  int     mem   = o->type == T_MEM && !o->star;
  int     known = 0;
  int64_t v     = 0;

  if (o->type == T_IMM)
    known = x64_constant(o->expr, &v);

  switch (class) {
    case O_R:
      return gpr && o->size == size;
    case O_M:
      return mem;
    case O_RM:
      return mem || (gpr && o->size == size);
    case O_RM8:
      return mem || (gpr && o->size == 1);
    case O_RM16:
      return mem || (gpr && o->size == 2);
    case O_RM32:
      return mem || (gpr && o->size == 4);
    case O_RM64:
      return mem || (gpr && o->size == 8);
    case O_R32:
      return gpr && o->size == 4;
    case O_R64:
      return gpr && o->size == 8;
    case O_I:
      return o->type == T_IMM && (!known || fits(v, size));
    case O_I8:
      return known && fits(v, size) && narrow(v, size) >= -0x80 && narrow(v, size) <= 0x7f;
    case O_U8:
      return o->type == T_IMM && (!known || fits(v, 1));
    case O_I16:
      return o->type == T_IMM && (!known || fits(v, 2));
    case O_I64:
      return o->type == T_IMM;
    case O_ONE:
      return known && v == 1;
    case O_CL:
      return gpr && o->size == 1 && o->reg == 1 && !o->high;
    case O_AX:
      return gpr && o->size == size && o->reg == 0;
    case O_DX:
      return gpr && o->size == 2 && o->reg == 2;
    case O_X:
    case O_XR:
      return o->type == T_XMM && !o->star;
    case O_XM:
      return mem || (o->type == T_XMM && !o->star);
    case O_REL:
      return mem && o->expr && o->base == REG_NONE && o->index == REG_NONE && !o->rip
             && !o->segment;
    case O_STAR:
      return o->star && (o->type == T_MEM || (o->type == T_REG && o->size == 8));
    case O_SR:
      return o->type == T_SEG;
    case O_FS:
      return o->type == T_SEG && o->reg == 4;
    case O_GS:
      return o->type == T_SEG && o->reg == 5;
    case O_CR:
      return o->type == T_CR;
    case O_DR:
      return o->type == T_DR;
    default:
      return 0;
  }
}

static int
sizeflag(int size)
{
  return size == 1 ? F_B : size == 2 ? F_W : size == 4 ? F_L : size == 8 ? F_Q : 0;
}

static int
suffixsize(int c)
{
  return c == 'b' ? 1 : c == 'w' ? 2 : c == 'l' ? 4 : c == 'q' ? 8 : 0;
}

/* whether name is this form, with the size its suffix says and its condition */
static int
named(const struct Form *f, const char *name, int *size, int *cc)
{
  const struct Keyword *k;
  size_t                n = strlen(f->name), len = strlen(name);
  char                  rest[8];

  *size = 0;
  *cc   = 0;
  if (strncmp(name, f->name, n) != 0)
    return 0;
  if (!(f->flags & F_CC)) {
    if (len == n || (f->flags & F_NOSFX))
      return len == n;
    *size = suffixsize(name[n]);
    return len == n + 1 && (f->flags & sizeflag(*size));
  }
  if (len == n || len - n >= sizeof(rest))
    return 0;
  memcpy(rest, name + n, len - n + 1);
  if (!(k = keyword(conditions, LENGTH(conditions), rest))) {
    *size = suffixsize(rest[len - n - 1]);
    if (!(f->flags & sizeflag(*size)) && !(f->op[0] == O_RM8 && *size == 1))
      return 0;
    rest[len - n - 1] = 0;
    if (!(k = keyword(conditions, LENGTH(conditions), rest)))
      return 0;
  }
  *cc = k->value;
  return 1;
}

/* picks the form of name for the operands, 0 after saying why none fits */
static int
pick(struct ParseInfo *info, struct Inst *in, const char *name)
{
  int known = 0, ambiguous = 0;

  for (int i = 0; i < x64_nforms; ++i) {
    const struct Form *f = &x64_forms[i];
    int                nops = 0, size, cc, j;
    unsigned           sizes = f->flags & (F_B | F_W | F_L | F_Q);

    if (!named(f, name, &size, &cc))
      continue;
    known = 1;
    while (nops < MAX_OPERANDS && f->op[nops])
      ++nops;
    if (nops != in->nops)
      continue;
    /* registers of the operand size give it when no suffix does */
    for (j = 0; j < nops; ++j) {
      const struct Operand *o = &in->opr[j];

      if ((f->op[j] == O_R || f->op[j] == O_RM || f->op[j] == O_AX) && o->type == T_REG
          && !size)
        size = o->size;
    }
    if (!size && sizes && !(sizes & (sizes - 1)))
      size = sizes == F_B ? 1 : sizes == F_W ? 2 : sizes == F_L ? 4 : 8;
    /* gas reads an integer of no stated width as 32 bits */
    if (!size && strncmp(f->name, "cvtsi2", 6) == 0)
      size = 4;
    if (!size && sizes) {
      ambiguous = 1;
      continue;
    }
    if (size && sizes && !(sizes & sizeflag(size)))
      continue;
    for (j = 0; j < nops && matches(f->op[j], &in->opr[j], size); ++j)
      ;
    if (j < nops)
      continue;
    /* 90 with rax twice is nop, which leaves the upper half alone */
    if (f->opcode == 0x90 && (f->flags & F_PLUS) && size == 4 && !in->opr[0].reg
        && !in->opr[1].reg)
      continue;
    in->form = f;
    in->cc   = cc;
    in->size = sizes ? size : 0;
    return 1;
  }
  parse_error(
      info, !known       ? "unknown instruction"
            : ambiguous  ? "operand size unknown, add a suffix"
                         : "no form of the instruction takes these operands"
  );
  return 0;
}

struct Inst *
x64_parse_inst(struct ParseInfo *info)
{
  struct Inst in = {0}, *out;
  char        name[24];

  for (;;) {
    const char           *p = info->p;
    const struct Keyword *k;

    if (!word(&p, name, sizeof(name))) {
      parse_error(info, "instruction expected");
      return NULL;
    }
    info->p = skip_whitespaces(p);
    if (!(k = keyword(prefixes, LENGTH(prefixes), name)))
      break;
    if (k->value == 0x48)
      in.rexw = 1;
    else if (in.nprefix < LENGTH(in.prefix))
      in.prefix[in.nprefix++] = k->value;
    if (!*info->p) {
      /* a prefix on a line of its own applies to what follows */
      if (!(out = calloc(1, sizeof(*out))))
        error("out of memory");
      *out = in;
      return out;
    }
  }
  while (*info->p) {
    if (in.nops == MAX_OPERANDS) {
      parse_error(info, "too many operands");
      return NULL;
    }
    if (!operand(info, &in.opr[in.nops++])) {
      parse_error(info, "illegal operand");
      return NULL;
    }
    info->p = skip_whitespaces(info->p);
    if (*info->p != ',')
      break;
    info->p = skip_whitespaces(info->p + 1);
  }
  if (*info->p) {
    parse_error(info, "instruction text after operands");
    return NULL;
  }
  if (!pick(info, &in, name))
    return NULL;
  if (!(out = calloc(1, sizeof(*out))))
    error("out of memory");
  *out = in;
  return out;
}
