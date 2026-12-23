/* what an elf file of a machine needs said about it by the tools that read
 * and change objects. a machine is its list of relocations and one file
 * beside it */

#ifndef ARUU_DEV_OBJ_MACHINE_H
#define ARUU_DEV_OBJ_MACHINE_H

#include <stddef.h>

struct Machine {
  int                elf;    /* the number in the header */
  const char        *name;   /* as the names of its relocations spell it */
  const char *const *relocs; /* their names by number, with holes */
  size_t             nrelocs;
  /* symbols starting with $ mark where code and data begin */
  int                mapping;
};

extern const struct Machine machine_x64, machine_x86, machine_arm, machine_aarch64,
    machine_riscv64;

/* null for one that is not known */
const struct Machine *machine_find(int elf);

#endif /* ARUU_DEV_OBJ_MACHINE_H */
