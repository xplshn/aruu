/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../diskutil.h"
#include "../util.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#include <sys/disklabel.h>
#include <sys/dkio.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include "aruu_paths.h"

/* the raw device of a partition mounted, by the name the mount table gives it */
static void
refuse_mounted(const struct stat *st, const char *path, size_t part)
{
  struct statfs *mp;
  struct stat    raw;
  char           name[PATH_MAX];
  int            n;

  if (!(n = getmntinfo(&mp, MNT_NOWAIT)))
    eprintf("getmntinfo:");
  for (; n--; mp++) {
    if (strncmp(mp->f_mntfromname, ARUU_PATH_DEV "/", sizeof(ARUU_PATH_DEV)))
      continue;
    if (snprintf(name, sizeof name, ARUU_PATH_DEV "/r%s", mp->f_mntfromname + sizeof(ARUU_PATH_DEV))
        >= (int)sizeof name)
      eprintf("mounted device name too long\n");
    if (stat(name, &raw) == 0 && S_ISCHR(raw.st_mode)
        && (raw.st_rdev == st->st_rdev
            || (part == RAW_PART && DISKLABELDEV(raw.st_rdev) == DISKLABELDEV(st->st_rdev))))
      eprintf("%s is mounted on %s\n", path, mp->f_mntonname);
  }
}

int
blockdev_geometry(
    const struct stat *st, const char *path, int dry, struct BlockDev *dev, struct BlockGeom *geom
)
{
  struct disklabel dl;
  size_t           part = DISKPART(st->st_rdev);

  if (!S_ISCHR(st->st_mode))
    return 0;
  if (ioctl(dev->fd, DIOCGDINFO, &dl) < 0)
    eprintf("%s: disklabel:", path);
  if (part >= dl.d_npartitions)
    eprintf("%s: partition unavailable\n", path);
  if (!dry)
    refuse_mounted(st, path, part);
  dev->sec_size = dl.d_secsize;
  dev->size     = DL_GETPSIZE(&dl.d_partitions[part]) * (uint64_t)dl.d_secsize;
  geom->start   = DL_GETPOFFSET(&dl.d_partitions[part]) * (uint64_t)dl.d_secsize;
  // a geometry the BPB cannot hold is none
  if (dl.d_nsectors <= 63)
    geom->spt = dl.d_nsectors;
  if (dl.d_ntracks <= UINT16_MAX)
    geom->hds = dl.d_ntracks;
  return 1;
}
