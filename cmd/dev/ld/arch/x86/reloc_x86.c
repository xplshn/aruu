/* i386, whose addends are in the section */

#include "../../../elffmt.h"
#include "../../arch.h"

#include <string.h>

enum {
  I_NONE      = 0,
  I_32        = 1,
  I_PC32      = 2,
  I_GOT32     = 3,
  I_PLT32     = 4,
  I_GOTOFF    = 9,
  I_GOTPC     = 10,
  I_TLS_IE    = 15,
  I_TLS_GOTIE = 16,
  I_TLS_LE    = 17,
  I_16        = 20,
  I_PC16      = 21,
  I_8         = 22,
  I_PC8       = 23,
  I_TLS_LDO   = 32,
  I_TLS_LE_32 = 34,
  I_IRELATIVE = 42,
  I_GOT32X    = 43,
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
    case I_TLS_LDO:
      return R_DTP;
    default:
      return R_UNKNOWN;
  }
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
iplt(uint8_t *code, uint64_t address, uint64_t slot)
{
  (void)address;
  memset(code, 0xcc, 16);
  code[0] = 0xff; /* jmp *slot */
  code[1] = 0x25;
  wr(code + 2, slot, 4);
}

static int64_t
tp_offset(uint64_t off, uint64_t size, uint64_t align)
{
  return (int64_t)off - (int64_t)((size + align - 1) & ~(align - 1));
}

const struct Arch arch_x86 = {
    .machine         = EM_386,
    .wordsize        = 4,
    .irelative       = I_IRELATIVE,
    .iplt_size       = 16,
    .got_base_at_end = 0,
    .kind            = kind,
    .put             = put,
    .addend          = addend,
    .iplt            = iplt,
    .tp_offset       = tp_offset,
};
