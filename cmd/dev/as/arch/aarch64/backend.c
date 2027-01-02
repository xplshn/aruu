/* aarch64 as the rest of the assembler sees it */

#include "../../../elffmt.h"
#include "inst.h"

#include <stdlib.h>
#include <string.h>

/* the relocation numbers of the psabi */
enum {
#define R(name, number) R_##name = number,
#include "../../../obj/arch/aarch64/relocs.def"
#undef R
};

#define NOP 0xd503201f

static int
encode(const struct Inst *in, int longform, struct Code *code)
{
  UNUSED(longform);
  for (int i = 0; i < 4; ++i)
    code->b[i] = in->word >> (8 * i);
  code->n    = 4;
  code->nfix = in->fixed;
  if (in->fixed)
    code->fix[0] = in->fix;
  return 1;
}

static int
relaxable(const struct Inst *in)
{
  UNUSED(in);
  return 0;
}

static int
reloc(const struct Fixup *f)
{
  static const int lo12[]  = {R_LDST8_ABS_LO12_NC, R_LDST16_ABS_LO12_NC, R_LDST32_ABS_LO12_NC,
                              R_LDST64_ABS_LO12_NC, R_LDST128_ABS_LO12_NC};
  static const int tprel[] = {R_TLSLE_LDST8_TPREL_LO12_NC, R_TLSLE_LDST16_TPREL_LO12_NC,
                              R_TLSLE_LDST32_TPREL_LO12_NC, R_TLSLE_LDST64_TPREL_LO12_NC,
                              R_TLSLE_LDST128_TPREL_LO12_NC};
  int m = f->suffix;

  switch (f->field) {
    case FIELD_DATA:
      if (m)
        return -1;
      return f->size == 8   ? (f->pcrel ? R_PREL64 : R_ABS64)
             : f->size == 4 ? (f->pcrel ? R_PREL32 : R_ABS32)
             : f->size == 2 ? (f->pcrel ? R_PREL16 : R_ABS16)
                            : -1;
    case FIELD_JUMP:
      return m ? -1 : R_JUMP26;
    case FIELD_CALL:
      return m ? -1 : R_CALL26;
    case FIELD_COND:
      return m ? -1 : R_CONDBR19;
    case FIELD_TEST:
      return m ? -1 : R_TSTBR14;
    case FIELD_LOAD:
      return m == MOD_GOT ? R_GOT_LD_PREL19 : m ? -1 : R_LD_PREL_LO19;
    case FIELD_ADR:
      return m ? -1 : R_ADR_PREL_LO21;
    case FIELD_ADRP:
      return m == MOD_NONE       ? R_ADR_PREL_PG_HI21
             : m == MOD_GOT      ? R_ADR_GOT_PAGE
             : m == MOD_GOTTPREL ? R_TLSIE_ADR_GOTTPREL_PAGE21
             : m == MOD_TLSDESC  ? R_TLSDESC_ADR_PAGE21
                                 : -1;
    case FIELD_ADD:
      return m == MOD_LO12            ? R_ADD_ABS_LO12_NC
             : m == MOD_TPREL_HI12    ? R_TLSLE_ADD_TPREL_HI12
             : m == MOD_TPREL_LO12    ? R_TLSLE_ADD_TPREL_LO12
             : m == MOD_TPREL_LO12_NC ? R_TLSLE_ADD_TPREL_LO12_NC
             : m == MOD_TLSDESC_LO12  ? R_TLSDESC_ADD_LO12
                                      : -1;
    case FIELD_LDST:
      if (m == MOD_LO12)
        return lo12[f->size];
      if (m == MOD_TPREL_LO12_NC)
        return tprel[f->size];
      if (f->size != 3)
        return -1;
      return m == MOD_GOT_LO12        ? R_LD64_GOT_LO12_NC
             : m == MOD_GOTTPREL_LO12 ? R_TLSIE_LD64_GOTTPREL_LO12_NC
             : m == MOD_TLSDESC_LO12  ? R_TLSDESC_LD64_LO12
                                      : -1;
    default:
      return -1;
  }
}

static int
tls_reloc(int type)
{
  return type >= R_TLSGD_ADR_PREL21 && type <= R_TLSLD_LDST128_DTPREL_LO12_NC;
}

/* the object is 64 bit, whose addends are in the relocations */
static int
width(int type)
{
  UNUSED(type);
  return 0;
}

/* the got and the tls offsets are per symbol, the others only need an address */
static int
sectionable(int type)
{
  return type != R_ADR_GOT_PAGE && type != R_LD64_GOT_LO12_NC && type != R_GOT_LD_PREL19 && !tls_reloc(type);
}

static void
nops(uint8_t *p, size_t n, int bits)
{
  UNUSED(bits);
  for (; n % 4; --n)
    *p++ = 0;
  for (size_t i = 0; i < n; ++i)
    p[i] = (uint32_t)NOP >> (8 * (i % 4));
}

/* a page and the low bits of an address are of where the program is loaded */
static int
settles(const struct Fixup *x)
{
  return !x->suffix && x->field != FIELD_ADRP && x->field != FIELD_ADD && x->field != FIELD_LDST;
}

static int
in_range(int64_t v, int bits)
{
  int64_t half = (int64_t)1 << (bits - 1);

  return v >= -half && v < half;
}

static int
patch(uint8_t *p, int64_t v, const struct Fixup *x)
{
  uint32_t word = 0, set = 0;

  switch (x->field) {
    case FIELD_JUMP:
    case FIELD_CALL:
      if (v & 3 || !in_range(v, 28))
        return 0;
      set = (v >> 2) & 0x3ffffff;
      break;
    case FIELD_COND:
    case FIELD_LOAD:
      if (v & 3 || !in_range(v, 21))
        return 0;
      set = ((v >> 2) & 0x7ffff) << 5;
      break;
    case FIELD_TEST:
      if (v & 3 || !in_range(v, 16))
        return 0;
      set = ((v >> 2) & 0x3fff) << 5;
      break;
    case FIELD_ADR:
      if (!in_range(v, 21))
        return 0;
      set = (uint32_t)(v & 3) << 29 | ((v >> 2) & 0x7ffff) << 5;
      break;
    case FIELD_ADD:
      set = (v & 0xfff) << 10;
      break;
    case FIELD_LDST:
      if (v & ((1 << x->size) - 1))
        return 0;
      set = ((v & 0xfff) >> x->size) << 10;
      break;
    default:
      return 0;
  }
  for (int i = 0; i < 4; ++i)
    word |= (uint32_t)p[i] << (8 * i);
  word |= set;
  for (int i = 0; i < 4; ++i)
    p[i] = word >> (8 * i);
  return 1;
}

/* .inst writes a word as it is */
static int
directive(const char *name, const char *args)
{
  int64_t v;

  if (strcmp(name, "inst"))
    return 0;
  do {
    if (!expr_absolute(&args, &v))
      break;
    emit_value(v, 4);
    args = skip_space(args);
  } while (*args == ',' && (args = skip_space(args + 1)));
  return 1;
}

const struct Arch aarch64_arch = {
    .name        = "aarch64",
    .machine     = EM_AARCH64,
    .word        = 4,
    .align_log2  = 1,
    .parse       = aarch64_parse,
    .encode      = encode,
    .relaxable   = relaxable,
    .reloc       = reloc,
    .tls_reloc   = tls_reloc,
    .width       = width,
    .sectionable = sectionable,
    .nops        = nops,
    .settles     = settles,
    .patch       = patch,
    .directive   = directive,
};
