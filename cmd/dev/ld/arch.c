#include "arch.h"

#include <stddef.h>

const struct Arch *
arch_find(int machine)
{
  static const struct Arch *const all[] = {
      &arch_x64,
      &arch_x86,
      &arch_arm,
      &arch_aarch64,
      &arch_riscv64,
  };

  for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i)
    if (all[i]->machine == machine)
      return all[i];
  return NULL;
}
