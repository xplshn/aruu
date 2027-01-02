/* see LICENSE file for copyright and license details */

#include "machine.h"

#include "util.h"

const struct Machine *
machine_find(int elf)
{
  static const struct Machine *const all[] = {
      &machine_x64,
      &machine_x86,
      &machine_arm,
      &machine_aarch64,
      &machine_riscv64,
  };

  for (size_t i = 0; i < LEN(all); ++i)
    if (all[i]->elf == elf)
      return all[i];
  return NULL;
}
