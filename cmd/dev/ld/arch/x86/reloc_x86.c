/* i386, whose addends are in the section */

#include "../../../elffmt.h"
#include "../../arch.h"

#include <string.h>

enum {
#define R(name, number) I_##name = number,
#include "../../../obj/arch/x86/relocs.def"
#undef R
};

static int
kind(uint32_t type)
{
  switch (type) {
    case I_NONE:
      return R_SKIP;
    case I_32:
    case I_16:
    case I_8:
      return R_ABS;
    case I_PC32:
    case I_PLT32:
    case I_PC16:
    case I_PC8:
      return R_PC;
    case I_GOT32:
    case I_GOT32X:
      return R_GOT_OFF;
    case I_GOTOFF:
      return R_GOT_REL;
    case I_GOTPC:
      return R_GOTBASE_PC;
    case I_TLS_LE:
      return R_TP;
    case I_TLS_LE_32:
      return R_TP_NEG;
    case I_TLS_IE:
      return R_GOTTP_ABS;
    case I_TLS_GOTIE:
      return R_GOTTP_OFF;
    case I_TLS_LDO_32:
      return R_DTP;
    case I_TLS_GD:
      return R_TLSGD;
    case I_TLS_LDM:
      return R_TLSLD;
    default:
      return R_UNKNOWN;
  }
}

/* a load from the got that names no register to hold its address takes the address of the slot
 * itself. the byte before the displacement says so: mode 0 with rm 5 */
static int
coded(int kind, const uint8_t *place)
{
  return kind == R_GOT_OFF && (place[-1] & 0xc7) == 0x05 ? R_GOT_ABS : kind;
}

static int
size_of(uint32_t type)
{
  switch (type) {
    case I_16:
    case I_PC16:
      return 2;
    case I_8:
    case I_PC8:
      return 1;
    default:
      return 4;
  }
}

static int
put(uint8_t *at, uint32_t type, uint64_t v)
{
  int n = size_of(type);

  wr(at, v, n);
  /* 32 bit arithmetic wraps, so only the narrow ones can be checked */
  return n == 4 || fits_any(v, 8 * n);
}

static int64_t
addend(const uint8_t *at, uint32_t type)
{
  switch (size_of(type)) {
    case 1:
      return (int8_t)at[0];
    case 2:
      return (int16_t)rd16(at);
    default:
      return (int32_t)rd32(at);
  }
}

static void
iplt(uint8_t *code, uint64_t address, uint64_t slot, uint64_t got)
{
  (void)address;
  memset(code, 0xcc, 16);
  code[0] = 0xff; /* jmp *slot, or jmp *(slot - got)(%ebx) */
  code[1] = got ? 0xa3 : 0x25;
  wr(code + 2, slot - got, 4);
}

static int64_t
tp_offset(uint64_t off, uint64_t size, uint64_t align)
{
  return (int64_t)off - (int64_t)((size + align - 1) & ~(align - 1));
}

/* the sequences of the psabi, at is at the displacement of their lea. a call by
 * the plt has a nop after it where the lea has no index byte to be as long */
static int
relax_tls(uint8_t *at, uint32_t type, uint32_t next, int64_t tp)
{
  /* mov %gs:0, %eax */
  static const uint8_t gs[] = {0x65, 0xa1, 0, 0, 0, 0};
  /* nop; lea 0(%esi,%eiz,1), %esi and lea 0(%esi), %esi */
  static const uint8_t pad5[] = {0x90, 0x8d, 0x74, 0x26, 0x00};
  static const uint8_t pad6[] = {0x8d, 0xb6, 0, 0, 0, 0};
  int                  got    = next == I_GOT32X || next == I_GOT32;
  int                  sib;

  if (next != I_PLT32 && next != I_PC32 && !got)
    return 0;
  /* lea x@tlsgd(,%reg,1), %eax is 8d 04 sib, and lea x@tlsgd(%reg), %eax is 8d 8reg */
  sib = type == I_TLS_GD && at[-3] == 0x8d && at[-2] == 0x04 && (at[-1] & 0xc7) == 0x05;
  if (!sib && !(at[-2] == 0x8d && (at[-1] & 0xf8) == 0x80))
    return 0;
  at -= sib ? 3 : 2;
  memcpy(at, gs, sizeof(gs));
  if (type == I_TLS_GD) {
    /* add $x@ntpoff, %eax */
    at[6] = 0x81;
    at[7] = 0xc0;
    wr(at + 8, tp, 4);
  } else if (got) {
    memcpy(at + sizeof(gs), pad6, sizeof(pad6));
  } else {
    memcpy(at + sizeof(gs), pad5, sizeof(pad5));
  }
  return 2;
}

const struct Arch arch_x86 = {
    .machine         = EM_386,
    .wordsize        = 4,
    .irelative       = I_IRELATIVE,
    .relative        = I_RELATIVE,
    .absolute        = {I_32},
    .dtpmod          = I_TLS_DTPMOD32,
    .dtpoff          = I_TLS_DTPOFF32,
    .tpoff           = I_TLS_TPOFF,
    .iplt_size       = 16,
    .stub_call       = I_PLT32,
    .got_base_at_end = 0,
    .kind            = kind,
    .coded           = coded,
    .put             = put,
    .addend          = addend,
    .iplt            = iplt,
    .tp_offset       = tp_offset,
    .relax_tls       = relax_tls,
};
