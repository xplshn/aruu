/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../diskutil.h"
#include "../util.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/disklabel.h>
#include <sys/dkio.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include "aruu_paths.h"

/* a partition mounted, by the raw device the mount table's block device name gives */
static void
refuse_mounted(const struct stat *st, const char *path)
{
  struct statvfs *mp;
  struct stat     raw;
  char            name[PATH_MAX];
  int             n = getvfsstat(NULL, 0, ST_NOWAIT);

  if (n < 0)
    eprintf("getvfsstat:");
  mp = ecalloc(n ? n : 1, sizeof(*mp));
  if ((n = getvfsstat(mp, n * sizeof(*mp), ST_NOWAIT)) < 0)
    eprintf("getvfsstat:");
  for (struct statvfs *e = mp; n--; e++) {
    if (strncmp(e->f_mntfromname, ARUU_PATH_DEV "/", sizeof(ARUU_PATH_DEV)))
      continue;
    if (snprintf(name, sizeof name, ARUU_PATH_DEV "/r%s", e->f_mntfromname + sizeof(ARUU_PATH_DEV))
        >= (int)sizeof name)
      eprintf("mounted device name too long\n");
    if (stat(name, &raw) == 0 && S_ISCHR(raw.st_mode) && raw.st_rdev == st->st_rdev)
      eprintf("%s is mounted on %s\n", path, e->f_mntonname);
  }
  free(mp);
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
    refuse_mounted(st, path);
  dev->sec_size = dl.d_secsize;
  dev->size     = (uint64_t)dl.d_partitions[part].p_size * dl.d_secsize;
  geom->start   = (uint64_t)dl.d_partitions[part].p_offset * dl.d_secsize;
  // a geometry the BPB cannot hold is none
  if (dl.d_nsectors <= 63)
    geom->spt = dl.d_nsectors;
  if (dl.d_ntracks <= UINT16_MAX)
    geom->hds = dl.d_ntracks;
  return 1;
}
