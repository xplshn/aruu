/* 32 bit arm, whose addends are in the section */

#include "../../../elffmt.h"
#include "../../arch.h"

#include <string.h>

enum {
  M_NONE         = 0,
  M_PC24         = 1,
  M_ABS32        = 2,
  M_REL32        = 3,
  M_ABS16        = 5,
  M_THM_CALL     = 10,
  M_GOTOFF32     = 24,
  M_BASE_PREL    = 25,
  M_GOT_BREL     = 26,
  M_PLT32        = 27,
  M_CALL         = 28,
  M_JUMP24       = 29,
  M_THM_JUMP24   = 30,
  M_TARGET1      = 38,
  M_V4BX         = 40,
  M_TARGET2      = 41,
  M_PREL31       = 42,
  M_MOVW_ABS_NC  = 43,
  M_MOVT_ABS     = 44,
  M_MOVW_PREL_NC = 45,
  M_MOVT_PREL    = 46,
  M_THM_MOVW_ABS = 47,
  M_THM_MOVT_ABS = 48,
  M_GOT_PREL     = 96,
  M_TLS_LDO32    = 106,
  M_TLS_IE32     = 107,
  M_TLS_LE32     = 108,
  M_IRELATIVE    = 160,
};

static int
kind(uint32_t type)
{
  switch (type) {
    case M_NONE:
    case M_V4BX:
      return R_SKIP;
    case M_ABS32:
    case M_ABS16:
    case M_TARGET1:
    case M_MOVW_ABS_NC:
    case M_MOVT_ABS:
    case M_THM_MOVW_ABS:
    case M_THM_MOVT_ABS:
      return R_ABS;
    case M_REL32:
    case M_PC24:
    case M_PLT32:
    case M_CALL:
    case M_JUMP24:
    case M_THM_CALL:
    case M_THM_JUMP24:
    case M_PREL31:
    case M_MOVW_PREL_NC:
    case M_MOVT_PREL:
      return R_PC;
    case M_GOTOFF32:
      return R_GOT_REL;
    case M_BASE_PREL:
      return R_GOTBASE_PC;
    case M_GOT_BREL:
      return R_GOT_OFF;
    case M_GOT_PREL:
    case M_TARGET2:
      return R_GOT_PC;
    case M_TLS_LDO32:
      return R_DTP;
    case M_TLS_IE32:
      return R_GOTTP_PC;
    case M_TLS_LE32:
      return R_TP;
    default:
      return R_UNKNOWN;
  }
}

/* bl and blx, or b, of thumb 2. the low bit of the target says which state it
 * is in, and bl changes to arm through blx */
static int
thumb_branch(uint8_t *at, uint64_t v, int call)
{
  uint32_t lo = rd16(at + 2), s, j1, j2;

  if (call) {
    if (!(v & 1)) {
      lo &= ~0x1000u; /* blx, whose target is relative to the word */
      v = (v + 2) & ~3ull;
    } else {
      lo |= 0x1000u;
    }
  }
  s  = v >> 24 & 1;
  j1 = !(v >> 23 & 1) ^ s;
  j2 = !(v >> 22 & 1) ^ s;
  wr(at, (rd16(at) & 0xf800) | s << 10 | (v >> 12 & 0x3ff), 2);
  wr(at + 2, (lo & 0xd000) | j1 << 13 | j2 << 11 | (v >> 1 & 0x7ff), 2);
  return fits_signed(v, 25);
}

static int
put(uint8_t *at, uint32_t type, uint64_t v)
{
  uint32_t w;

  switch (type) {
    case M_ABS16:
      wr(at, v, 2);
      return fits_any(v, 16);
    case M_PC24:
    case M_PLT32:
    case M_CALL:
    case M_JUMP24:
      w = rd32(at);
      /* an unconditional bl to thumb becomes blx, with half a word in h */
      if (v & 1) {
        if (type != M_CALL && (w >> 24) != 0xeb)
          return 0;
        wr(at, 0xfa000000 | (v >> 1 & 1) << 24 | (v >> 2 & 0xffffff), 4);
      } else {
        wr(at, (w & 0xff000000) | (v >> 2 & 0xffffff), 4);
      }
      return fits_signed(v, 26);
    case M_THM_CALL:
      return thumb_branch(at, v, 1);
    case M_THM_JUMP24:
      return (v & 1) && thumb_branch(at, v, 0);
    case M_PREL31:
      wr(at, (rd32(at) & 0x80000000) | (v & 0x7fffffff), 4);
      return fits_signed(v, 31);
    case M_MOVT_ABS:
    case M_MOVT_PREL:
      v >>= 16;
      /* fallthrough */
    case M_MOVW_ABS_NC:
    case M_MOVW_PREL_NC:
      wr(at, (rd32(at) & 0xfff0f000) | (v & 0xf000) << 4 | (v & 0xfff), 4);
      return 1;
    case M_THM_MOVT_ABS:
      v >>= 16;
      /* fallthrough */
    case M_THM_MOVW_ABS:
      wr(at, (rd16(at) & 0xfbf0) | (v >> 1 & 0x400) | (v >> 12 & 0xf), 2);
      wr(at + 2, (rd16(at + 2) & 0x8f00) | (v << 4 & 0x7000) | (v & 0xff), 2);
      return 1;
    default:
      wr(at, v, 4);
      return 1;
  }
}

static int64_t
movw(uint32_t w)
{
  return (int16_t)((w >> 4 & 0xf000) | (w & 0xfff));
}

static int64_t
addend(const uint8_t *at, uint32_t type)
{
  uint32_t hi, lo, s, i1, i2;

  switch (type) {
    case M_ABS16:
      return (int16_t)rd16(at);
    case M_PC24:
    case M_PLT32:
    case M_CALL:
    case M_JUMP24:
      return (int64_t)((int32_t)(rd32(at) << 8) >> 6);
    case M_THM_CALL:
    case M_THM_JUMP24:
      hi = rd16(at);
      lo = rd16(at + 2);
      s  = hi >> 10 & 1;
      i1 = !((lo >> 13 & 1) ^ s);
      i2 = !((lo >> 11 & 1) ^ s);
      lo = s << 24 | i1 << 23 | i2 << 22 | (hi & 0x3ff) << 12 | (lo & 0x7ff) << 1;
      return (int32_t)(lo << 7) >> 7;
    case M_PREL31:
      return (int32_t)(rd32(at) << 1) >> 1;
    case M_MOVW_ABS_NC:
    case M_MOVT_ABS:
    case M_MOVW_PREL_NC:
    case M_MOVT_PREL:
      return movw(rd32(at));
    case M_THM_MOVW_ABS:
    case M_THM_MOVT_ABS:
      hi = rd16(at);
      lo = rd16(at + 2);
      return (int16_t)((hi & 0xf) << 12 | (hi & 0x400) << 1 | (lo & 0x7000) >> 4 | (lo & 0xff));
    case M_V4BX:
    case M_NONE:
      return 0;
    default:
      return (int32_t)rd32(at);
  }
}

static void
iplt(uint8_t *code, uint64_t address, uint64_t slot)
{
  /* ldr ip, [pc, #4]; add ip, ip, pc; ldr pc, [ip]; .word slot - . */
  wr(code, 0xe59fc004, 4);
  wr(code + 4, 0xe08cc00f, 4);
  wr(code + 8, 0xe59cf000, 4);
  wr(code + 12, slot - (address + 12), 4);
}

/* variant i: two words for the thread, then the block */
static int64_t
tp_offset(uint64_t off, uint64_t size, uint64_t align)
{
  (void)size;
  return (int64_t)off + (int64_t)((8 + align - 1) & ~(align - 1));
}

const struct Arch arch_arm = {
    .machine   = EM_ARM,
    .wordsize  = 4,
    .irelative = M_IRELATIVE,
    .iplt_size = 16,
    .kind      = kind,
    .put       = put,
    .addend    = addend,
    .iplt      = iplt,
    .tp_offset = tp_offset,
};
