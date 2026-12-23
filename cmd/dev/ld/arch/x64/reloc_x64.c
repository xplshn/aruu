/* x86-64 */

#include "../../../elffmt.h"
#include "../../arch.h"

#include <string.h>

enum {
  X_NONE          = 0,
  X_64            = 1,
  X_PC32          = 2,
  X_GOT32         = 3,
  X_PLT32         = 4,
  X_GOTPCREL      = 9,
  X_32            = 10,
  X_32S           = 11,
  X_16            = 12,
  X_PC16          = 13,
  X_8             = 14,
  X_PC8           = 15,
  X_DTPOFF64      = 17,
  X_TPOFF64       = 18,
  X_TLSGD         = 19,
  X_TLSLD         = 20,
  X_DTPOFF32      = 21,
  X_GOTTPOFF      = 22,
  X_TPOFF32       = 23,
  X_PC64          = 24,
  X_GOTOFF64      = 25,
  X_GOTPC32       = 26,
  X_GOT64         = 27,
  X_GOTPCREL64    = 28,
  X_GOTPC64       = 29,
  X_SIZE32        = 32,
  X_SIZE64        = 33,
  X_IRELATIVE     = 37,
  X_GOTPCRELX     = 41,
  X_REX_GOTPCRELX = 42,
};

static int
kind(uint32_t type)
{
  switch (type) {
    case X_NONE:
      return R_SKIP;
    case X_64:
    case X_32:
    case X_32S:
    case X_16:
    case X_8:
      return R_ABS;
    case X_PC32:
    case X_PLT32:
    case X_PC16:
    case X_PC8:
    case X_PC64:
      return R_PC;
    case X_GOTPCREL:
    case X_GOTPCRELX:
    case X_REX_GOTPCRELX:
    case X_GOTPCREL64:
      return R_GOT_PC;
    case X_GOT32:
    case X_GOT64:
      return R_GOT_OFF;
    case X_GOTOFF64:
      return R_GOT_REL;
    case X_GOTPC32:
    case X_GOTPC64:
      return R_GOTBASE_PC;
    case X_TPOFF32:
    case X_TPOFF64:
      return R_TP;
    case X_GOTTPOFF:
      return R_GOTTP_PC;
    case X_DTPOFF32:
    case X_DTPOFF64:
      return R_DTP;
    case X_TLSGD:
      return R_TLSGD;
    case X_TLSLD:
      return R_TLSLD;
    case X_SIZE32:
    case X_SIZE64:
      return R_SIZE;
    default:
      return R_UNKNOWN;
  }
}

static int
put(uint8_t *at, uint32_t type, uint64_t v)
{
  switch (type) {
    case X_64:
    case X_PC64:
    case X_DTPOFF64:
    case X_TPOFF64:
    case X_GOTOFF64:
    case X_SIZE64:
    case X_GOT64:
    case X_GOTPCREL64:
    case X_GOTPC64:
      wr(at, v, 8);
      return 1;
    case X_32:
    case X_SIZE32:
      wr(at, v, 4);
      return fits_unsigned(v, 32);
    case X_16:
      wr(at, v, 2);
      return fits_any(v, 16);
    case X_PC16:
      wr(at, v, 2);
      return fits_signed(v, 16);
    case X_8:
      wr(at, v, 1);
      return fits_any(v, 8);
    case X_PC8:
      wr(at, v, 1);
      return fits_signed(v, 8);
    default:
      wr(at, v, 4);
      return fits_signed(v, 32);
  }
}

static void
iplt(uint8_t *code, uint64_t address, uint64_t slot)
{
  memset(code, 0xcc, 16);
  code[0] = 0xff; /* jmp *slot(%rip) */
  code[1] = 0x25;
  wr(code + 2, slot - (address + 6), 4);
}

/* variant ii: the block ends where the thread pointer is */
static int64_t
tp_offset(uint64_t off, uint64_t size, uint64_t align)
{
  return (int64_t)off - (int64_t)((size + align - 1) & ~(align - 1));
}

/* the sequences of the psabi, whose bytes around at are fixed */
static int
relax_tls(uint8_t *at, uint32_t type, uint32_t next, int64_t tp)
{
  /* mov %fs:0, %rax */
  static const uint8_t fs[] = {0x64, 0x48, 0x8b, 0x04, 0x25, 0, 0, 0, 0};
  static const uint8_t pad[] = {0x66, 0x66, 0x66};
  int                  got   = next == X_GOTPCRELX || next == X_REX_GOTPCRELX
            || next == X_GOTPCREL;

  if (next != X_PLT32 && next != X_PC32 && !got)
    return 0;
  if (type == X_TLSGD) {
    /* data16 lea x@tlsgd(%rip), %rdi; data16 data16 rex64 call __tls_get_addr
     * becomes mov %fs:0, %rax; lea x@tpoff(%rax), %rax */
    memcpy(at - 4, fs, sizeof(fs));
    at[5] = 0x48;
    at[6] = 0x8d;
    at[7] = 0x80;
    wr(at + 8, tp, 4);
    return 2;
  }
  /* lea x@tlsld(%rip), %rdi; call __tls_get_addr, 12 bytes, or 13 when the
   * call is through the got */
  memcpy(at - 3, pad, sizeof(pad));
  memcpy(at, fs, sizeof(fs));
  if (got)
    at[9] = 0x90;
  return 2;
}

const struct Arch arch_x64 = {
    .machine   = EM_X86_64,
    .wordsize  = 8,
    .irelative = X_IRELATIVE,
    .iplt_size = 16,
    .kind      = kind,
    .put       = put,
    .iplt      = iplt,
    .tp_offset = tp_offset,
    .relax_tls = relax_tls,
};
