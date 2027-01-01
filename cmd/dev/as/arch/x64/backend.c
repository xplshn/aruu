/* x86-64 as the rest of the assembler sees it */

#include "../../../elffmt.h"
#include "inst.h"

#include <string.h>

/* the relocation numbers of the psabi, of x86-64 and of i386 for --32 */
enum {
#define R(name, number) R_##name = number,
#include "../../../obj/arch/x64/relocs.def"
#undef R
  /* elf has no such thing, the number is only for macho.c */
  R_TLVP = RELOC_TLVP,
};

enum {
#define R(name, number) R_386_##name = number,
#include "../../../obj/arch/x86/relocs.def"
#undef R
};

static int
reloc32(const struct Fixup *f)
{
  /* what each suffix asks for, all of four bytes */
  static const int suffixes[] = {
      [SYM_TPOFF] = R_386_TLS_LE_32,       [SYM_GOTTPOFF] = R_386_TLS_IE_32, [SYM_PLT] = R_386_PLT32,
      [SYM_GOTOFF] = R_386_GOTOFF,         [SYM_NTPOFF] = R_386_TLS_LE,      [SYM_INDNTPOFF] = R_386_TLS_IE,
      [SYM_GOTNTPOFF] = R_386_TLS_GOTIE,   [SYM_DTPOFF] = R_386_TLS_LDO_32,  [SYM_TLSGD] = R_386_TLS_GD,
      [SYM_TLSLDM] = R_386_TLS_LDM,        [SYM_GOTPC] = R_386_GOTPC,
  };

  if (f->suffix) {
    if (f->size != 4)
      return -1;
    /* an instruction that loads from the got is one a linker may rewrite */
    if (f->suffix == SYM_GOT)
      return f->end ? R_386_GOT32X : R_386_GOT32;
    return f->suffix < ARRAY_SIZE(suffixes) && suffixes[f->suffix] ? suffixes[f->suffix] : -1;
  }
  switch (f->size) {
    case 1:
      return f->pcrel ? R_386_PC8 : R_386_8;
    case 2:
      return f->pcrel ? R_386_PC16 : R_386_16;
    case 4:
      return f->pcrel ? R_386_PC32 : R_386_32;
    default:
      return -1;
  }
}

static int
relaxable(const struct Inst *in)
{
  return in->form && in->form->op[0] == O_REL
         && (in->form->opcode == 0xeb || in->form->opcode == 0x70);
}

static int
reloc(const struct Fixup *f)
{
  if (elf32)
    return reloc32(f);
  switch (f->suffix) {
    case SYM_PLAIN:
      break;
    case SYM_GOTPCREL:
      if (!f->pcrel || f->size != 4)
        return -1;
      return f->relax == 2 ? R_REX_GOTPCRELX : f->relax ? R_GOTPCRELX : R_GOTPCREL;
    case SYM_GOTTPOFF:
      return f->pcrel && f->size == 4 ? R_GOTTPOFF : -1;
    case SYM_TPOFF:
      return f->size == 4 ? R_TPOFF32 : f->size == 8 ? R_TPOFF64 : -1;
    case SYM_PLT:
      return f->size == 4 ? R_PLT32 : -1;
    case SYM_TLSGD:
      return f->pcrel && f->size == 4 ? R_TLSGD : -1;
    case SYM_TLSLD:
      return f->pcrel && f->size == 4 ? R_TLSLD : -1;
    case SYM_DTPOFF:
      return f->size == 4 ? R_DTPOFF32 : f->size == 8 ? R_DTPOFF64 : -1;
    case SYM_TLVP:
      return f->pcrel && f->size == 4 ? R_TLVP : -1;
    default:
      return -1;
  }
  if (f->pcrel)
    switch (f->size) {
      case 1:
        return R_PC8;
      case 2:
        return R_PC16;
      case 4:
        return f->branch ? R_PLT32 : R_PC32;
      default:
        return R_PC64;
    }
  switch (f->size) {
    case 1:
      return R_8;
    case 2:
      return R_16;
    case 4:
      return f->zero ? R_32 : R_32S;
    default:
      return R_64;
  }
}

static int
tls_reloc(int type)
{
  /* the numbers of i386 mean other things */
  if (elf32)
    return (type >= R_386_TLS_IE && type <= R_386_TLS_LDM) || type == R_386_TLS_LDO_32 || type == R_386_TLS_IE_32
           || type == R_386_TLS_LE_32;
  return type == R_TPOFF32 || type == R_TPOFF64 || type == R_GOTTPOFF || type == R_TLSGD || type == R_TLSLD
         || type == R_DTPOFF32 || type == R_DTPOFF64;
}

static int
width(int type)
{
  return type == R_386_8 || type == R_386_PC8     ? 1
         : type == R_386_16 || type == R_386_PC16 ? 2
                                                  : 4;
}

/* the got and the plt are per symbol, the others only need an address */
static int
sectionable(int type)
{
  if (elf32)
    return type != R_386_PLT32 && type != R_386_GOT32 && type != R_386_GOT32X && !tls_reloc(type);
  return type != R_PLT32 && type != R_GOTPCREL && type != R_GOTPCRELX && type != R_REX_GOTPCRELX && type != R_TLVP
         && !tls_reloc(type);
}

/* a suffix that changes the relocation asks for the linker */
static int
settles(const struct Fixup *x)
{
  struct Fixup plain = *x;

  plain.suffix = 0;
  return !x->suffix || reloc(&plain) == reloc(x);
}

/* the no operation of each length that gas pads code with */
static void
nops(uint8_t *p, size_t n, int bits)
{
  static const uint8_t nop[][11] = {
      {0x90},
      {0x66, 0x90},
      {0x0f, 0x1f, 0x00},
      {0x0f, 0x1f, 0x40, 0x00},
      {0x0f, 0x1f, 0x44, 0x00, 0x00},
      {0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00},
      {0x0f, 0x1f, 0x80, 0x00, 0x00, 0x00, 0x00},
      {0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00},
      {0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00},
      {0x66, 0x2e, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00},
      {0x66, 0x66, 0x2e, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00},
  };
  /* in 16 bit code those would be other instructions */
  static const uint8_t nop16[][11] = {
      {0x90},
      {0x89, 0xf6},
      {0x8d, 0x74, 0x00},
      {0x8d, 0xb4, 0x00, 0x00},
      {0x2e, 0x8d, 0xb4, 0x00, 0x00},
  };
  const uint8_t(*table)[11] = bits == 16 ? nop16 : nop;
  size_t max                = bits == 16 ? ARRAY_SIZE(nop16) : ARRAY_SIZE(nop);

  /* a long gap of 16 bit code is jumped over, by a near jump when a short one does not reach */
  if (bits == 16 && n > 14) {
    size_t skip = n - 2 <= 127 ? 2 : 6;

    if (skip == 2) {
      p[0] = 0xeb;
      p[1] = n - skip;
    } else {
      p[0] = 0x66;
      p[1] = 0xe9;
      for (int i = 0; i < 4; ++i)
        p[2 + i] = (n - skip) >> (8 * i);
    }
    p += skip;
    n -= skip;
  }
  /* what is left over goes first, as gas does */
  while (n) {
    size_t k = n % max ? n % max : max;

    memcpy(p, table[k - 1], k);
    p += k;
    n -= k;
  }
}

const struct Arch x64_arch = {
    .name          = "x86_64",
    .machine       = EM_X86_64,
    .word          = 2,
    .hash_comment  = 1,
    .binds_globals = 1,
    .settles       = settles,
    .parse       = x64_parse,
    .encode      = x64_encode,
    .relaxable   = relaxable,
    .reloc       = reloc,
    .tls_reloc   = tls_reloc,
    .width       = width,
    .sectionable = sectionable,
    .nops        = nops,
};
