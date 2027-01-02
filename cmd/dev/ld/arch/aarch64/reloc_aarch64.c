/* aarch64 */

#include "../../../elffmt.h"
#include "../../arch.h"

enum {
#define R(name, number) A_##name = number,
#include "../../../obj/arch/aarch64/relocs.def"
#undef R
};

static int
kind(uint32_t type)
{
  switch (type) {
    case A_NONE:
    case 256: /* the withdrawn number that some old objects use for none */
      return R_SKIP;
    case A_ABS64:
    case A_ABS32:
    case A_ABS16:
      return R_ABS;
    /* a program is loaded by whole pages, so these stay right wherever it is */
    case A_ADD_ABS_LO12_NC:
    case A_LDST8_ABS_LO12_NC:
    case A_LDST16_ABS_LO12_NC:
    case A_LDST32_ABS_LO12_NC:
    case A_LDST64_ABS_LO12_NC:
    case A_LDST128_ABS_LO12_NC:
      return R_LOW;
    case A_PREL64:
    case A_PREL32:
    case A_PREL16:
    case A_LD_PREL_LO19:
    case A_ADR_PREL_LO21:
    case A_TSTBR14:
    case A_CONDBR19:
    case A_JUMP26:
    case A_CALL26:
      return R_PC;
    case A_ADR_PREL_PG_HI21:
    case A_ADR_PREL_PG_HI21_NC:
      return R_PAGE_PC;
    case A_ADR_GOT_PAGE:
      return R_GOT_PAGE;
    case A_LD64_GOT_LO12_NC:
      return R_GOT_LOW;
    case A_TLSDESC_ADR_PAGE21:
      return R_TLSDESC_PAGE;
    case A_TLSDESC_LD64_LO12:
    case A_TLSDESC_ADD_LO12:
      return R_TLSDESC_LOW;
    case A_TLSDESC_CALL:
      return R_TLSDESC_CALL;
    case A_TLSLE_MOVW_TPREL_G1:
    case A_TLSLE_MOVW_TPREL_G0_NC:
      return R_TP;
    case A_TLSIE_ADR_GOTTPREL_PAGE21:
      return R_GOTTP_PAGE;
    case A_TLSIE_LD64_GOTTPREL_LO12_NC:
      return R_GOTTP_LOW;
    default:
      if (type >= A_MOVW_UABS_G0 && type <= A_MOVW_UABS_G3)
        return R_ABS;
      if ((type >= A_TLSLE_ADD_TPREL_HI12 && type <= A_TLSLE_LDST64_TPREL_LO12_NC)
          || type == A_TLSLE_LDST128_TPREL_LO12 || type == A_TLSLE_LDST128_TPREL_LO12_NC)
        return R_TP;
      return R_UNKNOWN;
  }
}

/* replaces the bits of the instruction under mask */
static void
patch(uint8_t *at, uint32_t mask, uint32_t bits)
{
  wr(at, (rd32(at) & ~mask) | (bits & mask), 4);
}

static void
adr(uint8_t *at, uint64_t v)
{
  patch(at, 0x60ffffe0, (uint32_t)(v & 3) << 29 | (uint32_t)(v >> 2 & 0x7ffff) << 5);
}

/* the low 12 bits, divided by the width of the access */
static void
lo12(uint8_t *at, uint64_t v, int shift)
{
  patch(at, 0x3ffc00, (uint32_t)((v & 0xfff) >> shift) << 10);
}

static int
branch(uint8_t *at, uint64_t v, int bits, int where)
{
  patch(at, ((1u << bits) - 1) << where, (uint32_t)(v >> 2) << where);
  return !(v & 3) && fits_signed(v, bits + 2);
}

static int
put(uint8_t *at, uint32_t type, uint64_t v)
{
  switch (type) {
    case A_ABS64:
    case A_PREL64:
      wr(at, v, 8);
      return 1;
    case A_ABS32:
    case A_PREL32:
      wr(at, v, 4);
      return fits_any(v, 32);
    case A_ABS16:
    case A_PREL16:
      wr(at, v, 2);
      return fits_any(v, 16);
    case A_ADR_PREL_LO21:
      adr(at, v);
      return fits_signed(v, 21);
    case A_ADR_PREL_PG_HI21:
    case A_ADR_PREL_PG_HI21_NC:
    case A_ADR_GOT_PAGE:
    case A_TLSIE_ADR_GOTTPREL_PAGE21:
    case A_TLSDESC_ADR_PAGE21:
      adr(at, (uint64_t)((int64_t)v >> 12));
      return type == A_ADR_PREL_PG_HI21_NC || fits_signed(v, 33);
    case A_ADD_ABS_LO12_NC:
    case A_TLSDESC_ADD_LO12:
    case A_LDST8_ABS_LO12_NC:
    case A_TLSLE_LDST8_TPREL_LO12:
    case A_TLSLE_LDST8_TPREL_LO12_NC:
    case A_TLSLE_ADD_TPREL_LO12_NC:
      lo12(at, v, 0);
      return 1;
    case A_TLSLE_ADD_TPREL_LO12:
      lo12(at, v, 0);
      return fits_unsigned(v, 12);
    case A_TLSLE_ADD_TPREL_HI12:
      patch(at, 0x3ffc00, (uint32_t)(v >> 12 & 0xfff) << 10);
      return fits_unsigned(v, 24);
    case A_LDST16_ABS_LO12_NC:
    case A_TLSLE_LDST16_TPREL_LO12:
    case A_TLSLE_LDST16_TPREL_LO12_NC:
      lo12(at, v, 1);
      return !(v & 1);
    case A_LDST32_ABS_LO12_NC:
    case A_TLSLE_LDST32_TPREL_LO12:
    case A_TLSLE_LDST32_TPREL_LO12_NC:
      lo12(at, v, 2);
      return !(v & 3);
    case A_LDST64_ABS_LO12_NC:
    case A_TLSLE_LDST64_TPREL_LO12:
    case A_TLSLE_LDST64_TPREL_LO12_NC:
    case A_LD64_GOT_LO12_NC:
    case A_TLSIE_LD64_GOTTPREL_LO12_NC:
    case A_TLSDESC_LD64_LO12:
      lo12(at, v, 3);
      return !(v & 7);
    case A_LDST128_ABS_LO12_NC:
    case A_TLSLE_LDST128_TPREL_LO12:
    case A_TLSLE_LDST128_TPREL_LO12_NC:
      lo12(at, v, 4);
      return !(v & 15);
    case A_JUMP26:
    case A_CALL26:
      return branch(at, v, 26, 0);
    case A_CONDBR19:
    case A_LD_PREL_LO19:
      return branch(at, v, 19, 5);
    case A_TSTBR14:
      return branch(at, v, 14, 5);
    case A_TLSDESC_CALL:
      return 1;
    case A_TLSLE_MOVW_TPREL_G1:
      patch(at, 0x1fffe0, (uint32_t)(v >> 16) << 5);
      return fits_unsigned(v, 32);
    case A_TLSLE_MOVW_TPREL_G0_NC:
      patch(at, 0x1fffe0, (uint32_t)v << 5);
      return 1;
    default:
      /* movw: 16 bits of the value, even types check nothing is above */
      {
        int group = (type - A_MOVW_UABS_G0) / 2;

        patch(at, 0x1fffe0, (uint32_t)(v >> (16 * group)) << 5);
        return type & 1 ? fits_unsigned(v, 16 * (group + 1)) : 1;
      }
  }
}

static void
iplt(uint8_t *code, uint64_t address, uint64_t slot, uint64_t got)
{
  (void)got;
  /* adrp x16, slot; ldr x17, [x16, :lo12:slot]; br x17; nop */
  wr(code, 0x90000010, 4);
  adr(code, (uint64_t)((int64_t)((slot & ~0xfffull) - (address & ~0xfffull)) >> 12));
  wr(code + 4, 0xf9400211, 4);
  lo12(code + 4, slot, 3);
  wr(code + 8, 0xd61f0220, 4);
  wr(code + 12, 0xd503201f, 4);
}

/* the sequence leaves T in x0, by a movz and movk of it or by a load of its
 * slot, and the rest does nothing */
static uint32_t
relax_desc(uint8_t *at, uint32_t type, int local)
{
  switch (type) {
    case A_TLSDESC_ADR_PAGE21:
      wr(at, local ? 0xd2a00000 : 0x90000000, 4); /* movz x0, lsl 16 or adrp x0 */
      return local ? A_TLSLE_MOVW_TPREL_G1 : A_TLSIE_ADR_GOTTPREL_PAGE21;
    case A_TLSDESC_LD64_LO12:
      wr(at, local ? 0xf2800000 : 0xf9400000, 4); /* movk x0 or ldr x0, [x0] */
      return local ? A_TLSLE_MOVW_TPREL_G0_NC : A_TLSIE_LD64_GOTTPREL_LO12_NC;
    default:
      wr(at, 0xd503201f, 4); /* nop */
      return A_NONE;
  }
}

/* variant i: two words for the thread, then the block */
static int64_t
tp_offset(uint64_t off, uint64_t size, uint64_t align)
{
  (void)size;
  return (int64_t)off + (int64_t)((16 + align - 1) & ~(align - 1));
}

const struct Arch arch_aarch64 = {
    .machine    = EM_AARCH64,
    .wordsize   = 8,
    .irelative  = A_IRELATIVE,
    .relative   = A_RELATIVE,
    .absolute   = {A_ABS64},
    .dtpmod     = A_TLS_DTPMOD64,
    .dtpoff     = A_TLS_DTPREL64,
    .tpoff      = A_TLS_TPREL64,
    .tlsdesc    = A_TLSDESC,
    .iplt_size  = 16,
    .kind       = kind,
    .put        = put,
    .iplt       = iplt,
    .tp_offset  = tp_offset,
    .relax_desc = relax_desc,
};
