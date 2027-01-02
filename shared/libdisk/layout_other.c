/* see LICENSE file for copyright and license details */
#include "layout.h"

/* no layout of this kernel is known: no filesystem is offered, so no plan can be made or checked */
const struct disk_layout *
disk_layout(void)
{
  static const struct disk_layout layout = {.bios_type = "", .swap_type = ""};

  return &layout;
}

const char *
layout_type_of(const char *fs)
{
  (void)fs;
  return "";
}
