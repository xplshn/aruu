/* see LICENSE file for copyright and license details */

#include "../../arch.h"
#include "../../../obj/elfobj.h"
#include "util.h"

#include <string.h>

enum {
#define R(name, number) X_##name = number,
#include "../../../obj/arch/x64/relocs.def"
#undef R
};

enum {
  CALL32     = 0xe8,
  JMP32      = 0xe9,
  JMP8       = 0xeb,
  TWO_BYTE   = 0x0f, /* opens the conditional jumps of 32 bits */
  JCC32      = 0x80, /* and the high half of their second byte */
  OPERAND16  = 0x66,
  REL8_JUMP  = 2,
  REL32_JUMP = 5,
  REL32_JCC  = 6,
};

/* the no operations the manual recommends, by length */
static const unsigned char nops[][9] = {
    {0x90},
    {0x66, 0x90},
    {0x0f, 0x1f, 0x00},
    {0x0f, 0x1f, 0x40, 0x00},
    {0x0f, 0x1f, 0x44, 0x00, 0x00},
    {0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00},
    {0x0f, 0x1f, 0x80, 0x00, 0x00, 0x00, 0x00},
    {0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00},
};

static int
branch(const unsigned char *code, uint64_t size, uint64_t off, uint32_t type, struct Insn *in)
{
  if ((type != X_PC32 && type != X_PLT32) || off < 1 || off + 4 > size)
    return 0;
  in->call = code[off - 1] == CALL32;
  if (code[off - 1] == CALL32 || code[off - 1] == JMP32) {
    in->at     = off - 1;
    in->length = REL32_JUMP;
  } else if (off >= 2 && code[off - 2] == TWO_BYTE && (code[off - 1] & 0xf0) == JCC32) {
    in->at     = off - 2;
    in->length = REL32_JCC;
  } else {
    return 0;
  }
  return 1;
}

static int
jump(const unsigned char *code, uint64_t left)
{
  if (code[0] == JMP8 && left >= REL8_JUMP)
    return REL8_JUMP;
  return code[0] == JMP32 && left >= REL32_JUMP ? REL32_JUMP : 0;
}

static int
idle(const unsigned char *code, uint64_t left)
{
  for (size_t i = 0; i < LEN(nops); ++i)
    if (i < left && memcmp(code, nops[i], i + 1) == 0)
      return 1;
  return 0;
}

static void
nop(unsigned char *code, int length)
{
  while (length) {
    int n = length < (int)LEN(nops) ? length : (int)LEN(nops);

    memcpy(code, nops[n - 1], n);
    code += n;
    length -= n;
  }
}

const struct Arch arch_x64 = {
    .machine        = &machine_x64,
    .pc32           = X_PC32,
    .branch         = branch,
    .jump           = jump,
    .idle           = idle,
    .nop            = nop,
    .indirect_thunk = "__x86_indirect_",
    .return_thunk   = "__x86_return_thunk",
};
