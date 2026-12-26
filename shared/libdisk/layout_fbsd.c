/* see LICENSE file for copyright and license details */
#include "layout.h"

const struct plan_fs layout_filesystems[] = {
    {"ext4", "ext4", "ext4", 1, 16},
    {"vfat", "FAT32 (vfat)", "vfat", 0, 11},
    {"swap", "swap", NULL, 0, 15},
};
const int layout_nfilesystems = (int)(sizeof layout_filesystems / sizeof layout_filesystems[0]);

/* the loader of the kernel reads ext4, and a root of its own ufs waits for a newfs that builds here. the
 * partition types are the ones the kernel and its firmware code know */
const char *const layout_bios_type = "a501";
const char *const layout_swap_type = "a502";

const char *
layout_type_of(const char *fs)
{
  (void)fs;
  return "8300";
}
