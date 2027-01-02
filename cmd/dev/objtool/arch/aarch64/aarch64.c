/* see LICENSE file for copyright and license details */

#include "../../arch.h"
#include "../../../obj/elfobj.h"

enum {
#define R(name, number) A_##name = number,
#include "../../../obj/arch/aarch64/relocs.def"
#undef R
};

enum { LENGTH = 4 };
#define NOP      0xd503201fu
#define B_MASK   0xfc000000u
#define B_OPCODE 0x14000000u

static int
branch(const unsigned char *code, uint64_t size, uint64_t off, uint32_t type, struct Insn *in)
{
  (void)code;
  if ((type != A_CALL26 && type != A_JUMP26) || off + LENGTH > size)
    return 0;
  in->at     = off;
  in->length = LENGTH;
  in->call   = type == A_CALL26;
  return 1;
}

static int
jump(const unsigned char *code, uint64_t left)
{
  return left >= LENGTH && (elf_get(code, LENGTH) & B_MASK) == B_OPCODE ? LENGTH : 0;
}

static int
idle(const unsigned char *code, uint64_t left)
{
  return left >= LENGTH && elf_get(code, LENGTH) == NOP;
}

static void
nop(unsigned char *code, int length)
{
  for (int i = 0; i + LENGTH <= length; i += LENGTH)
    elf_put(code + i, LENGTH, NOP);
}

const struct Arch arch_aarch64 = {
    .machine = &machine_aarch64,
    .pc32    = A_PREL32,
    .branch  = branch,
    .jump    = jump,
    .idle    = idle,
    .nop     = nop,
};
