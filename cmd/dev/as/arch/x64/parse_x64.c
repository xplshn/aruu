/* x86-64: reads an instruction and picks the first form of table.c it fits */

#include "as.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "inst.h"

#define LENGTH(a) (sizeof(a) / sizeof((a)[0]))

struct Keyword {
  const char *name;
  uint8_t     value;
};

static const struct Keyword prefixes[] = {
    {"lock", 0xf0},
    {"rep", 0xf3},
    {"repe", 0xf3},
    {"repz", 0xf3},
    {"repne", 0xf2},
    {"repnz", 0xf2},
    {"xacquire", 0xf2},
    {"xrelease", 0xf3},
    {"data16", 0x66},
    {"addr32", 0x67},
    {"cs", 0x2e},
    {"ds", 0x3e},
    {"es", 0x26},
    {"ss", 0x36},
    {"fs", 0x64},
    {"gs", 0x65},
    {"notrack", 0x3e},
    {"rex64", 0x48},
};

static const char *const waits[] = {"fstcw", "fstsw", "finit", "fstenv", "fsave", "fclex"};

static const struct Keyword conditions[] = {
    {"o", 0},   {"no", 1},  {"b", 2},   {"c", 2},   {"nae", 2}, {"ae", 3},   {"nb", 3}, {"nc", 3},
    {"e", 4},   {"z", 4},   {"ne", 5},  {"nz", 5},  {"be", 6},  {"na", 6},   {"a", 7},  {"nbe", 7},
    {"s", 8},   {"ns", 9},  {"p", 10},  {"pe", 10}, {"np", 11}, {"po", 11},  {"l", 12}, {"nge", 12},
    {"ge", 13}, {"nl", 13}, {"le", 14}, {"ng", 14}, {"g", 15},  {"nle", 15},
};

/* indexed by the number of the register */
static const char *const reg8[]      = {"al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil"};
static const char *const regh[]      = {"ah", "ch", "dh", "bh"};
static const char *const reg16[]     = {"ax", "cx", "dx", "bx", "sp", "bp", "si", "di"};
static const char *const reg32[]     = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};
static const char *const reg64[]     = {"rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi"};
static const char *const segs[]      = {"es", "cs", "ss", "ds", "fs", "gs"};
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

/* whether p begins with a register, or a name set to stand for one */
static int
is_register(const char *p)
{
  const struct Name *name;
  struct Symbol     *s;

  if (*p == '%')
    return 1;
  return is_name_start((unsigned char)*p) && (name = read_name(&p)) && (s = symbol_find(name))
         && s->reg;
}

/* reads %name into o, 0 if it names no register */
static int
reg(const char **pp, struct Operand *o)
{
  const char *p = *pp;
  char        s[8];
  int         n, len;

  if (*p != '%' && is_register(p)) {
    const char *text = symbol_find(read_name(pp))->reg;

    return reg(&text, o);
  }
  if (*p++ != '%')
    return 0;
  p = skip_space(p);
  if (!word(&p, s, sizeof(s)))
    return 0;
  *pp     = p;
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
  } else if (strcmp(s, "st") == 0) {
    /* %st is the top and %st(n) the one n below it */
    n       = 0;
    o->type = T_ST;
    if (*p == '(' && p[1] >= '0' && p[1] <= '7' && p[2] == ')') {
      n   = p[1] - '0';
      *pp = p + 3;
    }
  } else if ((n = find(segs, LENGTH(segs), s)) >= 0) {
    o->type = T_SEG;
  } else if (strcmp(s, "rip") == 0) {
    o->rip  = 1;
    o->size = 8;
    n       = 0;
  } else if (s[0] >= 'x' && s[0] <= 'z' && strncmp(s + 1, "mm", 2) == 0
             && (n = number(s + 3, 31)) >= 0) {
    o->type = T_XMM;
    o->size = 16 << (s[0] - 'x');
  } else if (strncmp(s, "mm", 2) == 0 && (n = number(s + 2, 7)) >= 0) {
    o->type = T_MM;
  } else if (s[0] == 'k' && (n = number(s + 1, 7)) >= 0) {
    o->type = T_K;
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

/* an expression and the @suffix of its symbol, which may sit inside a sum */
static int
expression(const char **pp, struct Operand *o)
{
  static const char *const names[] = {
      "gotpcrel",
      "tpoff",
      "gottpoff",
      "plt",
      "tlvp",
      "got",
      "gotoff",
      "ntpoff",
      "indntpoff",
      "gotntpoff",
      "dtpoff",
      "tlsgd",
      "tlsldm",
      "tlsld"
  };
  static const char table[] = "_GLOBAL_OFFSET_TABLE_";
  char              s[12];
  int               n;

  /* i386 code adds the distance to the got to the address of the instruction */
  if (elf32 && strncmp(skip_space(*pp), table, sizeof(table) - 1) == 0)
    o->suffix = SYM_GOTPC;
  if (!(o->expr = expr_read(pp)))
    return 0;
  if (**pp == '@') {
    const char  *p = *pp + 1;
    struct Expr *rest;

    if (!word(&p, s, sizeof(s)) || (n = find(names, LENGTH(names), s)) < 0) {
      as_error("unknown symbol suffix");
      return 0;
    }
    o->suffix = SYM_GOTPCREL + n;
    p         = skip_space(p);
    if (*p == '+' || *p == '-') {
      if (!(rest = expr_read(&p)))
        return 0;
      o->expr = expr_new(E_ADD, o->expr, rest);
    }
    *pp = p;
  }
  return 1;
}

/* disp(base, index, scale), each part optional */
static int
memory(const char **pp, struct Operand *o)
{
  const char *p, *q;
  int64_t     scale;

  o->type = T_MEM;
  p       = skip_space(*pp);
  q       = *p == '(' ? skip_space(p + 1) : p;
  *pp     = p;
  /* a parenthesis opens the registers only before a register or a comma */
  if (*p != '(' || (!is_register(q) && *q != ',')) {
    if (!expression(pp, o))
      return 0;
    *pp = skip_space(*pp);
  }
  if (**pp != '(')
    return o->expr != NULL;
  *pp = skip_space(*pp + 1);
  if (is_register(*pp)) {
    struct Operand r = {0};

    if (!reg(pp, &r) || r.type != T_REG || r.size == 1)
      return 0;
    /* (%dx) names the port of in and out, and addresses nothing */
    if (r.size == 2 && r.reg == 2) {
      *o = r;
      return *(*pp)++ == ')';
    }
    o->asize = r.size;
    if (r.rip)
      o->rip = 1;
    else
      o->base = r.reg;
    *pp = skip_space(*pp);
  }
  if (**pp == ',') {
    *pp = skip_space(*pp + 1);
    if (is_register(*pp)) {
      struct Operand r = {0};

      /* %riz spells an absent index */
      if (strncmp(*pp, "%riz", 4) == 0) {
        *pp += 4;
      } else {
        if (!reg(pp, &r) || r.type != T_REG || r.size == 1 || r.rip || r.reg == 4)
          return 0;
        if (o->base != REG_NONE && o->asize != r.size)
          return 0;
        o->asize = r.size;
        o->index = r.reg;
      }
      *pp = skip_space(*pp);
    }
    if (**pp == ',') {
      struct Expr *e;

      *pp = skip_space(*pp + 1);
      if (**pp != ')') {
        if (!(e = expr_read(pp)) || !expr_constant(e, &scale)
            || (scale != 1 && scale != 2 && scale != 4 && scale != 8))
          return 0;
        o->scale = scale;
        *pp      = skip_space(*pp);
      }
    }
  }
  if (**pp != ')' || (o->rip && o->index != REG_NONE))
    return 0;
  ++*pp;
  return 1;
}

static int
operand(const char **pp, struct Operand *o)
{
  int star = 0;

  *o = (struct Operand){.base = REG_NONE, .index = REG_NONE, .scale = 1};
  if (**pp == '*') {
    star = 1;
    *pp  = skip_space(*pp + 1);
  }
  if (**pp == '$') {
    *pp     = skip_space(*pp + 1);
    o->type = T_IMM;
    return expression(pp, o) && !star;
  }
  if (is_register(*pp)) {
    if (!reg(pp, o) || o->rip)
      return 0;
    if (o->type == T_SEG && *skip_space(*pp) == ':') {
      uint8_t prefix = segprefix[o->reg];

      *pp        = skip_space(skip_space(*pp) + 1);
      *o         = (struct Operand){.base = REG_NONE, .index = REG_NONE, .scale = 1};
      o->segment = prefix;
      o->star    = star;
      return memory(pp, o);
    }
    o->star = star;
    return 1;
  }
  o->star = star;
  return memory(pp, o);
}

/* whether v can be an immediate of size bytes, sign extended when that is 8 */
static int
fits(int64_t v, int size)
{
  /* a negative number printed as 32 bits is still that number, as gas has it */
  if (size < 4 && v > INT32_MAX && v <= (int64_t)UINT32_MAX)
    v = (int32_t)v;
  switch (size) {
    case 1:
      return v >= -0x80 && v <= 0xff;
    case 2:
      return v >= -0x8000 && v <= 0xffff;
    case 8:
      return v >= INT32_MIN && v <= INT32_MAX;
    default:
      /* gas drops the sign bits of one that 32 bits hold without them */
      return v >= -(int64_t)UINT32_MAX && v <= (int64_t)UINT32_MAX;
  }
}

/* v as the signed number an operand of size bytes holds */
static int64_t
narrow(int64_t v, int size)
{
  if (size == 1)
    return (int8_t)v;
  if (size == 2)
    return (int16_t)v;
  if (size == 4)
    return (int32_t)v;
  return v;
}

/* ptr is the size of a register where the form wants one of an address */
static int
matches(int class, const struct Operand *o, int size, int ptr)
{
  int     gpr   = o->type == T_REG && !o->star && !o->rip;
  int     mem   = o->type == T_MEM && !o->star;
  int     known = 0;
  int64_t v     = 0;

  if (o->type == T_IMM)
    known = expr_constant(o->expr, &v);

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
    case O_G32:
      return gpr && o->size == 4;
    case O_R64:
      return gpr && o->size == ptr;
    case O_G64:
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
    case O_K:
      return o->type == T_K && !o->star;
    case O_KM:
      return mem || (o->type == T_K && !o->star);
    case O_KR:
      return o->type == T_K && !o->star;
    case O_MM:
      return o->type == T_MM && !o->star;
    case O_MMM:
      return mem || (o->type == T_MM && !o->star);
    case O_XMM0:
      return o->type == T_XMM && o->reg == 0 && !o->star;
    case O_X:
    case O_XR:
    case O_V:
      return o->type == T_XMM && !o->star;
    case O_IS4:
      return o->type == T_XMM && !o->star;
    case O_VR:
      return gpr && o->size == size;
    case O_SEG:
      return o->type == T_SEG && o->reg < 4;
    case O_MOFF:
      /* a load from the got keeps the byte a linker reads to see that it names no base */
      return mem && o->base == REG_NONE && o->index == REG_NONE && !o->rip && o->suffix != SYM_GOT;
    case O_XM:
      return mem || (o->type == T_XMM && !o->star);
    case O_REL:
      return mem && o->expr && o->base == REG_NONE && o->index == REG_NONE && !o->rip
             && !o->segment;
    case O_STAR:
      return o->star && (o->type == T_MEM || (o->type == T_REG && o->size == ptr));
    case O_ST0:
      return o->type == T_ST && o->reg == 0;
    case O_STI:
      return o->type == T_ST;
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
named(const struct Form *f, unsigned sizes, const char *name, int *size, int *cc)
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
    return len == n + 1 && (sizes & sizeflag(*size));
  }
  if (len == n || len - n >= sizeof(rest))
    return 0;
  memcpy(rest, name + n, len - n + 1);
  if (!(k = keyword(conditions, LENGTH(conditions), rest))) {
    *size = suffixsize(rest[len - n - 1]);
    if (!(sizes & sizeflag(*size)) && !(f->op[0] == O_RM8 && *size == 1))
      return 0;
    rest[len - n - 1] = 0;
    if (!(k = keyword(conditions, LENGTH(conditions), rest)))
      return 0;
  }
  *cc = k->value;
  return 1;
}

/* whether the code being read has the registers of the operands */
static int
in_mode(const struct Inst *in)
{
  if (in->mode == 64)
    return 1;
  for (int i = 0; i < in->nops; ++i) {
    const struct Operand *o = &in->opr[i];

    if ((o->type == T_REG && (o->size == 8 || o->wantrex || o->reg > 7))
        || (o->type == T_XMM && o->reg > 7) || o->asize == 8 || o->rip
        || (o->type == T_MEM && (o->base > 7 || o->index > 7)))
      return 0;
  }
  return 1;
}

/* picks the form of name for the operands, 0 after saying why none fits */
static int
pick(struct Inst *in, const char *name)
{
  int known = 0, ambiguous = 0, native = in->mode == 16 ? 2 : 4;

  if (!in_mode(in)) {
    as_error("%s: no such register in %d bit code", name, in->mode);
    return 0;
  }
  for (int i = 0; i < x64_nforms; ++i) {
    const struct Form *f     = &x64_forms[i];
    int                nops  = 0, size, cc, j, ptr;
    unsigned           sizes = f->flags & (F_B | F_W | F_L | F_Q);
    uint8_t class[MAX_OPERANDS];

    if (in->mode == 64 ? f->flags & F_I64 : sizes == F_Q && !(f->flags & F_D64))
      continue;
    /* 64 bit code cannot count in cx, and no other can in rcx */
    if (f->flags & F_CNT && f->ext == (in->mode == 64 ? 2 : 8))
      continue;
    /* the stack and branches work in the size of the code */
    if (in->mode != 64 && sizes)
      sizes = (sizes & ~(unsigned)F_Q) | (f->flags & F_D64 ? F_W | F_L : 0);
    if (!named(f, sizes, name, &size, &cc))
      continue;
    known = 1;
    while (nops < MAX_OPERANDS && f->op[nops])
      ++nops;
    if (nops != in->nops)
      continue;
    for (j = 0; j < nops; ++j) {
      class[j] = f->op[j];
      if (class[j] == O_R64 && (f->flags & F_D64) && in->mode != 64)
        class[j] = O_R;
    }
    /* registers of the operand size give it when no suffix does */
    for (j = 0; j < nops; ++j) {
      const struct Operand *o = &in->opr[j];

      if ((class[j] == O_R || class[j] == O_RM || class[j] == O_AX || class[j] == O_STAR)
          && o->type == T_REG && !size)
        size = o->size;
    }
    if (!size && sizes && !(sizes & (sizes - 1)))
      size = sizes == F_B ? 1 : sizes == F_W ? 2 : sizes == F_L ? 4 : 8;
    /* code16gcc widens the stack and calls, and leaves jumps and iret short */
    if (!size && sizes && (f->flags & (F_DEF | F_D64)) && in->mode != 64)
      size = in->wide && f->name[0] != 'j' && strcmp(f->name, "iret") != 0 ? 4 : native;
    if (!size && (f->flags & F_DEF))
      size = 4;
    /* gas reads an integer of no stated width as 32 bits */
    if (!size && strncmp(f->name, "cvtsi2", 6) == 0)
      size = 4;
    if (!size && sizes) {
      ambiguous = 1;
      continue;
    }
    if (size && sizes && !(sizes & sizeflag(size)))
      continue;
    ptr = in->mode == 64 ? 8 : size ? size : native;
    for (j = 0; j < nops && matches(class[j], &in->opr[j], size, ptr); ++j)
      /* wider vectors and the registers past 15 need the encoding for them */
      if (in->opr[j].type == T_XMM
          && ((in->opr[j].size == 32 && !(f->flags & (F_VEX | F_EVEX)))
              || ((in->opr[j].size == 64 || in->opr[j].reg >= 16) && !(f->flags & F_EVEX))))
        break;
    if (j < nops || ((in->mask || in->zero) && !(f->flags & F_EVEX)))
      continue;
    /* 90 with rax twice is nop, which leaves the upper half alone */
    if (f->opcode == 0x90 && (f->flags & F_PLUS) && size == 4 && !in->opr[0].reg && !in->opr[1].reg
        && in->mode == 64)
      continue;
    in->form = f;
    in->cc   = cc;
    in->size = sizes ? size : 0;
    return 1;
  }
  as_error(
      "%s: %s",
      name,
      !known      ? "unknown instruction"
      : ambiguous ? "operand size unknown, add a suffix"
                  : "no form takes these operands"
  );
  return 0;
}

/* the sse compares take their predicate as an immediate, so cmpeqsd is cmpsd with $0 first. a name
 * that is not a predicate is left as it is */
static int
sse_predicate(struct Inst *in, char *name)
{
  static const struct Keyword predicates[] = {
      {"eq", 0},
      {"lt", 1},
      {"le", 2},
      {"unord", 3},
      {"neq", 4},
      {"nlt", 5},
      {"nle", 6},
      {"ord", 7},
  };
  static const char *const suffixes[] = {"ps", "pd", "ss", "sd"};
  size_t                   len        = strlen(name);
  char                     pred[8];
  const struct Keyword    *k;

  if (len < 7 || len - 5 >= sizeof(pred) || strncmp(name, "cmp", 3) != 0)
    return 1;
  if (find(suffixes, LENGTH(suffixes), name + len - 2) < 0)
    return 1;
  memcpy(pred, name + 3, len - 5);
  pred[len - 5] = 0;
  if (!(k = keyword(predicates, LENGTH(predicates), pred)))
    return 1;
  if (in->nops == MAX_OPERANDS) {
    as_error("%s: too many operands", name);
    return 0;
  }
  memmove(&in->opr[1], &in->opr[0], in->nops * sizeof(in->opr[0]));
  in->opr[0] = (struct Operand
  ){.type = T_IMM, .base = REG_NONE, .index = REG_NONE, .scale = 1, .expr = expr_number(k->value)};
  in->nops++;
  memmove(name + 3, name + len - 2, 3);
  return 1;
}

/* the {%k} and {z} that may follow the operand written to */
static int
decorations(const char **pp, struct Inst *in)
{
  const char *p = *pp;

  while (*p == '{') {
    p = skip_space(p + 1);
    if (*p == 'z') {
      ++p;
      in->zero = 1;
    } else if (p[0] == '%' && p[1] == 'k' && p[2] >= '1' && p[2] <= '7' && !in->mask) {
      in->mask = p[2] - '0';
      p += 3;
    } else {
      return 0;
    }
    p = skip_space(p);
    if (*p != '}')
      return 0;
    p = skip_space(p + 1);
  }
  *pp = p;
  return 1;
}

struct Inst *
x64_parse(const char *text)
{
  struct Inst in = {.mode = code_bits, .wide = code_gcc}, *out;
  char        name[24];
  const char *p, *q, **pp = &p;

  p = skip_space(text);
  for (;;) {
    const struct Keyword *k;

    q = p;
    if (!word(&q, name, sizeof(name))) {
      as_error("instruction expected");
      return NULL;
    }
    p = skip_space(q);
    if (!(k = keyword(prefixes, LENGTH(prefixes), name)))
      break;
    if (k->value == 0x48)
      in.rexw = 1;
    else if (in.nprefix < LENGTH(in.prefix))
      in.prefix[in.nprefix++] = k->value;
    /* a prefix alone applies to the statement that follows */
    if (!*p)
      goto done;
  }
  /* an x87 form that waits is the wait and then the one that does not */
  if (find(waits, LENGTH(waits), name) >= 0 && in.nprefix < LENGTH(in.prefix)) {
    memmove(name + 2, name + 1, strlen(name));
    name[1]                 = 'n';
    in.prefix[in.nprefix++] = 0x9b;
  }
  while (*p) {
    if (in.nops == MAX_OPERANDS) {
      as_error("%s: too many operands", name);
      return NULL;
    }
    if (!operand(pp, &in.opr[in.nops++])) {
      as_error("%s: bad operand", name);
      return NULL;
    }
    p = skip_space(p);
    if (*p != ',')
      break;
    p = skip_space(p + 1);
  }
  if (!decorations(&p, &in)) {
    as_error("%s: a mask is {%%k1} to {%%k7}, then {z} at most", name);
    return NULL;
  }
  if (*p) {
    as_error("%s: text after the operands", name);
    return NULL;
  }
  if (!sse_predicate(&in, name) || !pick(&in, name))
    return NULL;
done:
  out  = malloc_or_die(sizeof(*out));
  *out = in;
  return out;
}
