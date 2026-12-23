/* aarch64 */

#include "../../../elffmt.h"
#include "../../arch.h"

enum {
  A_NONE                  = 0,
  A_ABS64                 = 257,
  A_ABS32                 = 258,
  A_ABS16                 = 259,
  A_PREL64                = 260,
  A_PREL32                = 261,
  A_PREL16                = 262,
  A_MOVW_UABS_G0          = 263,
  A_MOVW_UABS_G0_NC       = 264,
  A_MOVW_UABS_G1          = 265,
  A_MOVW_UABS_G1_NC       = 266,
  A_MOVW_UABS_G2          = 267,
  A_MOVW_UABS_G2_NC       = 268,
  A_MOVW_UABS_G3          = 269,
  A_LD_PREL_LO19          = 273,
  A_ADR_PREL_LO21         = 274,
  A_ADR_PREL_PG_HI21      = 275,
  A_ADR_PREL_PG_HI21_NC   = 276,
  A_ADD_ABS_LO12_NC       = 277,
  A_LDST8_ABS_LO12_NC     = 278,
  A_TSTBR14               = 279,
  A_CONDBR19              = 280,
  A_JUMP26                = 282,
  A_CALL26                = 283,
  A_LDST16_ABS_LO12_NC    = 284,
  A_LDST32_ABS_LO12_NC    = 285,
  A_LDST64_ABS_LO12_NC    = 286,
  A_LDST128_ABS_LO12_NC   = 299,
  A_ADR_GOT_PAGE          = 311,
  A_LD64_GOT_LO12_NC      = 312,
  A_GOTTPREL_PAGE21       = 541,
  A_GOTTPREL_LO12_NC      = 542,
  A_TPREL_HI12            = 549,
  A_TPREL_LO12            = 550,
  A_TPREL_LO12_NC         = 551,
  A_TPREL_LDST8_LO12      = 552,
  A_TPREL_LDST8_LO12_NC   = 553,
  A_TPREL_LDST16_LO12     = 554,
  A_TPREL_LDST16_LO12_NC  = 555,
  A_TPREL_LDST32_LO12     = 556,
  A_TPREL_LDST32_LO12_NC  = 557,
  A_TPREL_LDST64_LO12     = 558,
  A_TPREL_LDST64_LO12_NC  = 559,
  A_TPREL_LDST128_LO12    = 570,
  A_TPREL_LDST128_LO12_NC = 571,
  A_IRELATIVE             = 1032,
};

static int
kind(uint32_t type)
{
  switch (type) {
    case A_NONE:
    case 256:
      return R_SKIP;
    case A_ABS64:
    case A_ABS32:
    case A_ABS16:
    case A_ADD_ABS_LO12_NC:
    case A_LDST8_ABS_LO12_NC:
    case A_LDST16_ABS_LO12_NC:
    case A_LDST32_ABS_LO12_NC:
    case A_LDST64_ABS_LO12_NC:
    case A_LDST128_ABS_LO12_NC:
      return R_ABS;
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
      return R_GOT_ABS;
    case A_GOTTPREL_PAGE21:
      return R_GOTTP_PAGE;
    case A_GOTTPREL_LO12_NC:
      return R_GOTTP_ABS;
    default:
      if (type >= A_MOVW_UABS_G0 && type <= A_MOVW_UABS_G3)
        return R_ABS;
      if ((type >= A_TPREL_HI12 && type <= A_TPREL_LDST64_LO12_NC)
          || type == A_TPREL_LDST128_LO12 || type == A_TPREL_LDST128_LO12_NC)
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
    case A_GOTTPREL_PAGE21:
      adr(at, (uint64_t)((int64_t)v >> 12));
      return type == A_ADR_PREL_PG_HI21_NC || fits_signed(v, 33);
    case A_ADD_ABS_LO12_NC:
    case A_LDST8_ABS_LO12_NC:
    case A_TPREL_LDST8_LO12:
    case A_TPREL_LDST8_LO12_NC:
    case A_TPREL_LO12_NC:
      lo12(at, v, 0);
      return 1;
    case A_TPREL_LO12:
      lo12(at, v, 0);
      return fits_unsigned(v, 12);
    case A_TPREL_HI12:
      patch(at, 0x3ffc00, (uint32_t)(v >> 12 & 0xfff) << 10);
      return fits_unsigned(v, 24);
    case A_LDST16_ABS_LO12_NC:
    case A_TPREL_LDST16_LO12:
    case A_TPREL_LDST16_LO12_NC:
      lo12(at, v, 1);
      return !(v & 1);
    case A_LDST32_ABS_LO12_NC:
    case A_TPREL_LDST32_LO12:
    case A_TPREL_LDST32_LO12_NC:
      lo12(at, v, 2);
      return !(v & 3);
    case A_LDST64_ABS_LO12_NC:
    case A_TPREL_LDST64_LO12:
    case A_TPREL_LDST64_LO12_NC:
    case A_LD64_GOT_LO12_NC:
    case A_GOTTPREL_LO12_NC:
      lo12(at, v, 3);
      return !(v & 7);
    case A_LDST128_ABS_LO12_NC:
    case A_TPREL_LDST128_LO12:
    case A_TPREL_LDST128_LO12_NC:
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
iplt(uint8_t *code, uint64_t address, uint64_t slot)
{
  /* adrp x16, slot; ldr x17, [x16, :lo12:slot]; br x17; nop */
  wr(code, 0x90000010, 4);
  adr(code, (uint64_t)((int64_t)((slot & ~0xfffull) - (address & ~0xfffull)) >> 12));
  wr(code + 4, 0xf9400211, 4);
  lo12(code + 4, slot, 3);
  wr(code + 8, 0xd61f0220, 4);
  wr(code + 12, 0xd503201f, 4);
}

/* variant i: two words for the thread, then the block */
static int64_t
tp_offset(uint64_t off, uint64_t size, uint64_t align)
{
  (void)size;
  return (int64_t)off + (int64_t)((16 + align - 1) & ~(align - 1));
}

const struct Arch arch_aarch64 = {
    .machine   = EM_AARCH64,
    .wordsize  = 8,
    .irelative = A_IRELATIVE,
    .iplt_size = 16,
    .kind      = kind,
    .put       = put,
    .iplt      = iplt,
    .tp_offset = tp_offset,
};
