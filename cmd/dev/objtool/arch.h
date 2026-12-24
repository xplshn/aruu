/* what objtool asks of an architecture. every call and jump of interest names
 * another object or section, so it is found by its relocation and nothing has
 * to decode a whole section */

#ifndef ARUU_DEV_OBJTOOL_ARCH_H
#define ARUU_DEV_OBJTOOL_ARCH_H

#include "../obj/machine.h"

#include <stdint.h>

/* a call or jump whose target a relocation names */
struct Insn {
  uint64_t at;
  int      length;
  int      call; /* or else a jump */
};

struct Arch {
  const struct Machine *machine;
  /* the relocation of 32 bits relative to where it is written, for tables */
  uint32_t pc32;
  /* the linker may shrink code, so a place in it is named by a symbol of its
   * own instead of by how far it is into its section */
  int labels;
  /* whether the relocation at off of a section of code of size bytes is that
   * of a call or jump, and if so which */
  int (*branch)(const unsigned char *code, uint64_t size, uint64_t off, uint32_t type,
                struct Insn *);
  /* the length of the jump at code, 0 when there is none */
  int (*jump)(const unsigned char *code, uint64_t left);
  /* whether what is at code already does nothing */
  int (*idle)(const unsigned char *code, uint64_t left);
  /* fills length bytes with instructions that do nothing */
  void (*nop)(unsigned char *code, int length);
  /* how the names of thunks for indirect jumps begin, and the name of the one
   * for returns. null where there are none */
  const char *indirect_thunk, *return_thunk;
};

extern const struct Arch arch_x64, arch_aarch64, arch_riscv64;

#endif /* ARUU_DEV_OBJTOOL_ARCH_H */
