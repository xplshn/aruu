/* see LICENSE file for copyright and license details */
#ifndef ARUU_LIBDISK_LAYOUT_H
#define ARUU_LIBDISK_LAYOUT_H

#include "plan.h"

/* what a kernel makes a disk of, a file each (layout_TAG.c): the filesystems it can put on a
 * partition, and the types by which its loader and itself know a partition */
extern const struct plan_fs layout_filesystems[];
extern const int            layout_nfilesystems;

/* gpt_types codes: of the partition the BIOS boots from, of swap, and of one that holds fs */
extern const char *const layout_bios_type;
/* the KiB a guided layout gives the BIOS boot partition, and the most one may be for its boot code
 * to start it, 0 where there is no such limit */
extern const unsigned    layout_bios_kib;
extern const unsigned    layout_bios_max_kib;
extern const char *const layout_swap_type;
const char              *layout_type_of(const char *fs);

#endif
