/* riscv64, without relaxation */

#include "../../../elffmt.h"
#include "../../arch.h"

enum {
#define R(name, number) V_##name = number,
#include "../../../obj/arch/riscv64/relocs.def"
#undef R
};

static int
kind(uint32_t type)
{
  switch (type) {
    /* nothing is relaxed, so the padding made for alignment stays as it is */
    case V_NONE:
    case V_ALIGN:
    case V_RELAX:
    case V_TPREL_ADD:
      return R_SKIP;
    case V_32:
    case V_64:
    case V_HI20:
    case V_LO12_I:
    case V_LO12_S:
      return R_ABS;
    case V_SET_ULEB128:
    case V_SUB_ULEB128:
      return R_PART;
    case V_BRANCH:
    case V_JAL:
    case V_CALL:
    case V_CALL_PLT:
    case V_PCREL_HI20:
    case V_RVC_BRANCH:
    case V_RVC_JUMP:
    case V_32_PCREL:
      return R_PC;
    case V_PCREL_LO12_I:
    case V_PCREL_LO12_S:
      return R_PCREL_LO;
    case V_GOT_HI20:
      return R_GOT_PC;
    case V_TLS_GD_HI20:
      return R_TLSGD;
    case V_TLS_GOT_HI20:
      return R_GOTTP_PC;
    case V_TPREL_HI20:
    case V_TPREL_LO12_I:
    case V_TPREL_LO12_S:
      return R_TP;
    default:
      if ((type >= V_ADD8 && type <= V_SUB64) || (type >= V_SUB6 && type <= V_SET32))
        return R_PART;
      return R_UNKNOWN;
  }
}

static void
patch(uint8_t *at, uint32_t mask, uint32_t bits)
{
  wr(at, (rd32(at) & ~mask) | (bits & mask), 4);
}

/* the upper 20 bits, rounded so that the signed low 12 complete them */
static int
hi20(uint8_t *at, uint64_t v)
{
  patch(at, 0xfffff000, (uint32_t)(v + 0x800));
  return fits_signed(v + 0x800, 32);
}

static void
lo12_i(uint8_t *at, uint64_t v)
{
  patch(at, 0xfff00000, (uint32_t)v << 20);
}

static void
lo12_s(uint8_t *at, uint64_t v)
{
  patch(at, 0xfe000f80, (uint32_t)(v >> 5 & 0x7f) << 25 | (uint32_t)(v & 0x1f) << 7);
}

static uint32_t
bit(uint64_t v, int n, int to)
{
  return (uint32_t)(v >> n & 1) << to;
}

/* rewrites the uleb128 at in the same number of bytes */
static void
uleb(uint8_t *at, uint64_t v)
{
  for (; at[0] & 0x80; ++at, v >>= 7)
    *at = 0x80 | (v & 0x7f);
  *at = v & 0x7f;
}

static uint64_t
uleb_value(const uint8_t *at)
{
  uint64_t v     = 0;
  int      shift = 0;

  do {
    v |= (uint64_t)(*at & 0x7f) << shift;
    shift += 7;
  } while (*at++ & 0x80);
  return v;
}

static int
put(uint8_t *at, uint32_t type, uint64_t v)
{
  switch (type) {
    case V_32:
    case V_32_PCREL:
      wr(at, v, 4);
      return fits_any(v, 32);
    case V_64:
      wr(at, v, 8);
      return 1;
    case V_HI20:
    case V_PCREL_HI20:
    case V_GOT_HI20:
    case V_TLS_GOT_HI20:
    case V_TLS_GD_HI20:
    case V_TPREL_HI20:
      return hi20(at, v);
    case V_LO12_I:
    case V_PCREL_LO12_I:
    case V_TPREL_LO12_I:
      lo12_i(at, v);
      return 1;
    case V_LO12_S:
    case V_PCREL_LO12_S:
    case V_TPREL_LO12_S:
      lo12_s(at, v);
      return 1;
    case V_CALL:
    case V_CALL_PLT: /* auipc and jalr */
      lo12_i(at + 4, v);
      return hi20(at, v);
    case V_BRANCH:
      patch(
          at,
          0xfe000f80,
          bit(v, 12, 31) | (uint32_t)(v >> 5 & 0x3f) << 25 | (uint32_t)(v >> 1 & 0xf) << 8
              | bit(v, 11, 7)
      );
      return fits_signed(v, 13);
    case V_JAL:
      patch(
          at,
          0xfffff000,
          bit(v, 20, 31) | (uint32_t)(v >> 1 & 0x3ff) << 21 | bit(v, 11, 20)
              | (uint32_t)(v >> 12 & 0xff) << 12
      );
      return fits_signed(v, 21);
    case V_RVC_BRANCH:
      wr(at,
         (rd16(at) & 0xe383) | bit(v, 8, 12) | (uint32_t)(v >> 3 & 3) << 10
             | (uint32_t)(v >> 6 & 3) << 5 | (uint32_t)(v >> 1 & 3) << 3 | bit(v, 5, 2),
         2);
      return fits_signed(v, 9);
    case V_RVC_JUMP:
      wr(at,
         (rd16(at) & 0xe003) | bit(v, 11, 12) | bit(v, 4, 11) | (uint32_t)(v >> 8 & 3) << 9
             | bit(v, 10, 8) | bit(v, 6, 7) | bit(v, 7, 6) | (uint32_t)(v >> 1 & 7) << 3
             | bit(v, 5, 2),
         2);
      return fits_signed(v, 12);
    case V_ADD8:
      at[0] += v;
      return 1;
    case V_ADD16:
      wr(at, rd16(at) + v, 2);
      return 1;
    case V_ADD32:
      wr(at, rd32(at) + v, 4);
      return 1;
    case V_ADD64:
      wr(at, rd64(at) + v, 8);
      return 1;
    case V_SUB8:
      at[0] -= v;
      return 1;
    case V_SUB16:
      wr(at, rd16(at) - v, 2);
      return 1;
    case V_SUB32:
      wr(at, rd32(at) - v, 4);
      return 1;
    case V_SUB64:
      wr(at, rd64(at) - v, 8);
      return 1;
    case V_SUB6:
      at[0] = (at[0] & 0xc0) | ((at[0] - v) & 0x3f);
      return 1;
    case V_SET6:
      at[0] = (at[0] & 0xc0) | (v & 0x3f);
      return 1;
    case V_SET8:
      at[0] = v;
      return 1;
    case V_SET16:
      wr(at, v, 2);
      return 1;
    case V_SET32:
      wr(at, v, 4);
      return 1;
    /* a pair: the first sets, the second subtracts */
    case V_SET_ULEB128:
      uleb(at, v);
      return 1;
    case V_SUB_ULEB128:
      uleb(at, uleb_value(at) - v);
      return 1;
    default:
      return 0;
  }
}

static void
iplt(uint8_t *code, uint64_t address, uint64_t slot, uint64_t got)
{
  (void)got;
  uint64_t off = slot - address;

  wr(code, 0x00000e17, 4); /* auipc t3, hi */
  hi20(code, off);
  wr(code + 4, 0x000e3e03, 4); /* ld t3, lo(t3) */
  lo12_i(code + 4, off);
  wr(code + 8, 0x000e0367, 4); /* jalr t1, t3 */
  wr(code + 12, 0x00000013, 4);
}

/* variant i with the thread pointer at the start of the block */
static int64_t
tp_offset(uint64_t off, uint64_t size, uint64_t align)
{
  (void)size;
  (void)align;
  return (int64_t)off;
}

const struct Arch arch_riscv64 = {
    .machine    = EM_RISCV,
    .wordsize   = 8,
    .irelative  = V_IRELATIVE,
    .relative   = V_RELATIVE,
    .absolute   = {V_64},
    .dtpmod     = V_TLS_DTPMOD64,
    .dtpoff     = V_TLS_DTPREL64,
    .tpoff      = V_TLS_TPREL64,
    .dtv_offset = 0x800,
    .tls_pc     = 1,
    .iplt_size  = 16,
    .kind       = kind,
    .put        = put,
    .iplt       = iplt,
    .tp_offset  = tp_offset,
};
