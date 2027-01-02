/* see LICENSE file for copyright and license details */
#include "layout.h"

static const struct plan_fs filesystems[] = {
    {"ext4", "ext4", "ext4", 1, 16},
    {"f2fs", "f2fs", "f2fs", 1, 512},
    {"vfat", "FAT32 (vfat)", "vfat", 0, 11},
    {"swap", "swap", NULL, 0, 15},
};
const struct disk_layout *
disk_layout(void)
{
  static const struct disk_layout layout = {
      .fs  = filesystems,
      .nfs = (int)(sizeof filesystems / sizeof filesystems[0]),
      /* limine keeps its BIOS stage in a partition of this type */
      .bios_type = "ef02",
      .swap_type = "8200",
      .bios_kib  = 1024,
  };

  return &layout;
}

const char *
layout_type_of(const char *fs)
{
  (void)fs;
  return "8300";
}
