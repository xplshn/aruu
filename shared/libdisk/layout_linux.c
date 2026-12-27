/* see LICENSE file for copyright and license details */
#include "layout.h"

const struct plan_fs layout_filesystems[] = {
    {"ext4", "ext4", "ext4", 1, 16},
    {"f2fs", "f2fs", "f2fs", 1, 512},
    {"vfat", "FAT32 (vfat)", "vfat", 0, 11},
    {"swap", "swap", NULL, 0, 15},
};
const int layout_nfilesystems = (int)(sizeof layout_filesystems / sizeof layout_filesystems[0]);

/* limine keeps its BIOS stage in a partition of this type */
const char *const layout_bios_type = "ef02";
const unsigned    layout_bios_kib  = 1024;
const unsigned    layout_bios_max_kib;
const char *const layout_swap_type = "8200";

const char *
layout_type_of(const char *fs)
{
  (void)fs;
  return "8300";
}
