/* see LICENSE file for copyright and license details */
#ifndef ARUU_LIBDISK_LAYOUT_H
#define ARUU_LIBDISK_LAYOUT_H

#include "plan.h"

/* what a kernel makes a disk of, a file each (layout_TAG.c): the filesystems it can put on a
 * partition, and the types by which its loader and itself know a partition. it is asked for and
 * not exported, since a program for more than one kernel picks by the call */
struct disk_layout {
  const struct plan_fs *fs;
  int                   nfs;
  /* gpt_types codes: of the partition the BIOS boots from and of swap */
  const char *bios_type;
  const char *swap_type;
  /* the KiB a guided layout gives the BIOS boot partition, and the most one may be for its boot
   * code to start it, 0 where there is no such limit */
  unsigned bios_kib;
  unsigned bios_max_kib;
};

const struct disk_layout *disk_layout(void);
/* the gpt_types code of a partition that holds fs */
const char *layout_type_of(const char *fs);

#endif
