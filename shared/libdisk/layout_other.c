/* see LICENSE file for copyright and license details */
#include "layout.h"

/* no layout of this kernel is known: no filesystem is offered, so no plan can be made or checked */
const struct plan_fs layout_filesystems[] = {{0}};
const int            layout_nfilesystems  = 0;

const char *const layout_bios_type = "";
const unsigned    layout_bios_kib;
const unsigned    layout_bios_max_kib;
const char *const layout_swap_type = "";

const char *
layout_type_of(const char *fs)
{
  (void)fs;
  return "";
}
