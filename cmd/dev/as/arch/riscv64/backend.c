/* riscv64 as the rest of the assembler sees it. no instruction is compressed and no relocation asks
 * the linker to shorten one */

#include "../../../elffmt.h"
#include "inst.h"

#include <string.h>

/* the relocation numbers of the psabi */
enum {
#define R(name, number) R_##name = number,
#include "../../../obj/arch/riscv64/relocs.def"
#undef R
};

/* the calling convention of the objects, lp64d, as e_flags says it */
#define FLOAT_ABI_DOUBLE 0x4

int riscv64_pic;

static void
put(uint8_t *p, uint32_t word)
{
  for (int i = 0; i < 4; ++i)
    p[i] = word >> (8 * i);
}

static uint32_t
get(const uint8_t *p)
{
  return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* a branch that does not reach is turned around to step over a jump that does */
static int
encode(const struct Inst *in, int longform, struct Code *code)
{
  int n = in->n;

  for (int i = 0; i < n; ++i)
    put(code->b + 4 * i, in->word[i]);
  code->nfix = in->nfix;
  for (int i = 0; i < in->nfix; ++i)
    code->fix[i] = in->fix[i];
  if (longform) {
    /* funct3 of a branch and its opposite differ in the lowest bit, and the jump is 8 bytes on */
    put(code->b, (in->word[0] ^ 0x1000) | 0x400);
    put(code->b + 4, JAL);
    n                  = 2;
    code->fix[0].field = FIELD_JUMP;
    code->fix[0].at += 4;
  }
  code->n = 4 * n;
  return 1;
}

static int
relaxable(const struct Inst *in)
{
  return in->nfix && in->fix[0].field == FIELD_BRANCH;
}

static int
reloc(const struct Fixup *f)
{
  int m = f->suffix;

  switch (f->field) {
    case FIELD_DATA:
      if (m)
        return -1;
      if (f->pcrel)
        return f->size == 4 ? R_32_PCREL : -1;
      return f->size == 8 ? R_64 : f->size == 4 ? R_32 : -1;
    case FIELD_BRANCH:
      return m ? -1 : R_BRANCH;
    case FIELD_JUMP:
      return m ? -1 : R_JAL;
    case FIELD_CALL:
      return R_CALL_PLT;
    case FIELD_HI:
      return m == MOD_HI          ? R_HI20
             : m == MOD_PCREL_HI  ? R_PCREL_HI20
             : m == MOD_GOT_HI    ? R_GOT_HI20
             : m == MOD_TPREL_HI  ? R_TPREL_HI20
             : m == MOD_TLS_IE_HI ? R_TLS_GOT_HI20
             : m == MOD_TLS_GD_HI ? R_TLS_GD_HI20
                                  : -1;
    case FIELD_I:
      return m == MOD_LO         ? R_LO12_I
             : m == MOD_PCREL_LO ? R_PCREL_LO12_I
             : m == MOD_TPREL_LO ? R_TPREL_LO12_I
                                 : -1;
    case FIELD_S:
      return m == MOD_LO         ? R_LO12_S
             : m == MOD_PCREL_LO ? R_PCREL_LO12_S
             : m == MOD_TPREL_LO ? R_TPREL_LO12_S
                                 : -1;
    case FIELD_ADD:
      return m == MOD_TPREL_ADD ? R_TPREL_ADD : -1;
    default:
      return -1;
  }
}

static int
tls_reloc(int type)
{
  return (type >= R_TLS_DTPMOD32 && type <= R_TLS_TPREL64) || type == R_TLS_GOT_HI20 || type == R_TLS_GD_HI20
         || (type >= R_TPREL_HI20 && type <= R_TPREL_ADD);
}

static int
width(int type)
{
  UNUSED(type);
  return 0;
}

/* a symbol stays as it is: the low half of a relative address names the high half by its label */
static int
sectionable(int type)
{
  UNUSED(type);
  return 0;
}

static void
nops(uint8_t *p, size_t n, int bits)
{
  UNUSED(bits);
  for (; n % 4; --n)
    *p++ = 0;
  for (; n; n -= 4, p += 4)
    put(p, NOP);
}

/* branches, jumps and calls are settled here. the halves of an address are left to the linker */
static int
settles(const struct Fixup *x)
{
  return !x->suffix && (x->field == FIELD_DATA || x->field == FIELD_BRANCH || x->field == FIELD_JUMP
                        || x->field == FIELD_CALL);
}

static int
in_range(int64_t v, int bits)
{
  int64_t half = (int64_t)1 << (bits - 1);

  return v >= -half && v < half;
}

/* what is added to the upper part so that a signed low part of 12 bits makes up v */
static uint32_t
upper(int64_t v)
{
  return (uint32_t)(v + 0x800) & 0xfffff000;
}

static int
patch(uint8_t *p, int64_t v, const struct Fixup *x)
{
  uint32_t u = v;

  switch (x->field) {
    case FIELD_BRANCH:
      if (v & 1 || !in_range(v, 13))
        return 0;
      put(p, get(p) | (u & 0x1000) << 19 | (u & 0x7e0) << 20 | (u & 0x1e) << 7 | (u & 0x800) >> 4);
      return 1;
    case FIELD_JUMP:
      if (v & 1 || !in_range(v, 21))
        return 0;
      put(p, get(p) | (u & 0x100000) << 11 | (u & 0x7fe) << 20 | (u & 0x800) << 9 | (u & 0xff000));
      return 1;
    case FIELD_CALL:
      if (v & 1 || !in_range(v, 32))
        return 0;
      put(p, get(p) | upper(v));
      put(p + 4, get(p + 4) | (u & 0xfff) << 20);
      return 1;
    default:
      return 0;
  }
}

/* .option push, pop, pic and nopic. the others allow or forbid what is never written here */
static int
directive(const char *name, const char *args)
{
  static int stack[16], depth;

  if (strcmp(name, "option"))
    return 0;
  args = skip_space(args);
  if (!strcmp(args, "push")) {
    if (depth == ARRAY_SIZE(stack))
      as_error(".option push nested too deep");
    else
      stack[depth++] = riscv64_pic;
  } else if (!strcmp(args, "pop")) {
    if (!depth)
      as_error(".option pop without push");
    else
      riscv64_pic = stack[--depth];
  } else if (!strcmp(args, "pic")) {
    riscv64_pic = 1;
  } else if (!strcmp(args, "nopic")) {
    riscv64_pic = 0;
  } else if (strcmp(args, "rvc") && strcmp(args, "norvc") && strcmp(args, "relax") && strcmp(args, "norelax")
             && strncmp(args, "arch", 4)) {
    as_error("unknown .option %s", args);
  }
  return 1;
}

const struct Arch riscv64_arch = {
    .name         = "riscv64",
    .machine      = EM_RISCV,
    .eflags       = FLOAT_ABI_DOUBLE,
    .word         = 4,
    .align_log2   = 1,
    .hash_comment = 1,
    .parse        = riscv64_parse,
    .encode       = encode,
    .relaxable    = relaxable,
    .reloc        = reloc,
    .tls_reloc    = tls_reloc,
    .width        = width,
    .sectionable  = sectionable,
    .nops         = nops,
    .settles      = settles,
    .patch        = patch,
    .directive    = directive,
};
