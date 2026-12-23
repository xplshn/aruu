/* x86-64 as the rest of the assembler sees it */

#include "inst.h"

#include <string.h>

/* the relocation numbers of the elf psabi */
enum {
  R_64        = 1,
  R_PC32      = 2,
  R_PLT32     = 4,
  R_GOTPCREL  = 9,
  R_32        = 10,
  R_32S       = 11,
  R_16        = 12,
  R_PC16      = 13,
  R_8         = 14,
  R_PC8       = 15,
  R_TPOFF64   = 18,
  R_GOTTPOFF  = 22,
  R_TPOFF32   = 23,
  R_PC64      = 24,
  /* elf has no such thing, the number is only for macho.c */
  R_TLVP      = RELOC_TLVP,
};

#define EM_X86_64 62

static int
relaxable(const struct Inst *in)
{
  return in->form && in->form->op[0] == O_REL
         && (in->form->opcode == 0xeb || in->form->opcode == 0x70);
}

static int
reloc(const struct Fixup *f)
{
  switch (f->suffix) {
    case SYM_GOTPCREL:
      return f->pcrel && f->size == 4 ? R_GOTPCREL : -1;
    case SYM_GOTTPOFF:
      return f->pcrel && f->size == 4 ? R_GOTTPOFF : -1;
    case SYM_TPOFF:
      return f->size == 4 ? R_TPOFF32 : f->size == 8 ? R_TPOFF64 : -1;
    case SYM_PLT:
      return f->size == 4 ? R_PLT32 : -1;
    case SYM_TLVP:
      return f->pcrel && f->size == 4 ? R_TLVP : -1;
    default:
      break;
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
  return type == R_TPOFF32 || type == R_TPOFF64 || type == R_GOTTPOFF;
}

/* the got and the plt are per symbol, the others only need an address */
static int
sectionable(int type)
{
  return type != R_PLT32 && type != R_GOTPCREL && type != R_TLVP && !tls_reloc(type);
}

/* the no operation of each length that gas pads code with */
static void
nops(uint8_t *p, size_t n)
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

  /* what is left over goes first, as gas does */
  while (n) {
    size_t k = n % ARRAY_SIZE(nop) ? n % ARRAY_SIZE(nop) : ARRAY_SIZE(nop);

    memcpy(p, nop[k - 1], k);
    p += k;
    n -= k;
  }
}

const struct Arch arch = {
    .machine     = EM_X86_64,
    .parse       = x64_parse,
    .encode      = x64_encode,
    .relaxable   = relaxable,
    .reloc       = reloc,
    .tls_reloc   = tls_reloc,
    .sectionable = sectionable,
    .nops        = nops,
};
