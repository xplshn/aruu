/* see LICENSE file for copyright and license details */

#include "../../arch.h"
#include "../../../obj/elfobj.h"

enum {
#define R(name, number) V_##name = number,
#include "../../../obj/arch/riscv64/relocs.def"
#undef R
};

enum {
  WIDE       = 4,
  SHORT      = 2,
  PAIR       = 8, /* auipc and jalr, a call of any reach */
  OPCODE     = 0x7f,
  JAL        = 0x6f,
  LINK       = 0xf80, /* the register a jump keeps the return address in */
  C_J        = 0xa001,
  C_J_MASK   = 0xe003,
};
#define NOP   0x00000013u /* addi x0, x0, 0 */
#define C_NOP 0x0001u

static int
branch(const unsigned char *code, uint64_t size, uint64_t off, uint32_t type, struct Insn *in)
{
  in->at = off;
  if ((type == V_CALL || type == V_CALL_PLT) && off + PAIR <= size) {
    in->length = PAIR;
    in->call   = (elf_get(code + off + WIDE, WIDE) & LINK) != 0;
    return 1;
  }
  if (type == V_JAL && off + WIDE <= size) {
    in->length = WIDE;
    in->call   = (elf_get(code + off, WIDE) & LINK) != 0;
    return 1;
  }
  return 0;
}

static int
jump(const unsigned char *code, uint64_t left)
{
  if (left >= SHORT && (elf_get(code, SHORT) & C_J_MASK) == C_J)
    return SHORT;
  if (left < WIDE)
    return 0;
  return (elf_get(code, WIDE) & (OPCODE | LINK)) == JAL ? WIDE : 0;
}

static int
idle(const unsigned char *code, uint64_t left)
{
  return (left >= SHORT && elf_get(code, SHORT) == C_NOP)
         || (left >= WIDE && elf_get(code, WIDE) == NOP);
}

static void
nop(unsigned char *code, int length)
{
  int i = 0;

  for (; i + WIDE <= length; i += WIDE)
    elf_put(code + i, WIDE, NOP);
  if (i + SHORT <= length)
    elf_put(code + i, SHORT, C_NOP);
}

const struct Arch arch_riscv64 = {
    .machine = &machine_riscv64,
    .pc32    = V_32_PCREL,
    .labels  = 1,
    .branch  = branch,
    .jump    = jump,
    .idle    = idle,
    .nop     = nop,
};
