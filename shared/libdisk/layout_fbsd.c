/* see LICENSE file for copyright and license details */
#include "layout.h"

#include <string.h>

const struct plan_fs layout_filesystems[] = {
    {"ufs", "UFS2", "ufs", 1, 31},
    {"ext4", "ext4", "ext4", 1, 16},
    {"vfat", "FAT32 (vfat)", "vfat", 0, 11},
    {"swap", "swap", NULL, 0, 15},
};
const int layout_nfilesystems = (int)(sizeof layout_filesystems / sizeof layout_filesystems[0]);

/* ufs comes first, so it is the root where none is named: the kernels own file system, which its
 * loader and the bios boot code read, knowing it by its partition type. an ext4 root is mounted by
 * the ext2fs module of the kernel, and its loader reads no ext4, so what it needs before the kernel
 * runs is on the esp. the other types are the ones the kernel and its boot code know */
const char *const layout_bios_type = "a501";
/* the pmbr reads the partition to 0x90000 from 0x7c00, and past that it loses the sector it is at
 * and never ends */
const unsigned    layout_bios_kib     = 512;
const unsigned    layout_bios_max_kib = 545;
const char *const layout_swap_type    = "a502";

const char *
layout_type_of(const char *fs)
{
  return strcmp(fs, "ufs") == 0 ? "a503" : "8300";
}
