/* see LICENSE file for copyright and license details */
#include "../diskutil.h"

#include <linux/hdreg.h>
#include <sys/ioctl.h>
#include <sys/stat.h>

int
blockdev_geometry(
    const struct stat *st, const char *path, int dry, struct BlockDev *dev, struct BlockGeom *geom
)
{
  struct hd_geometry geo;

  (void)path;
  (void)dry;
  if (!S_ISBLK(st->st_mode))
    return 0;
  blockdev_sys_size(dev);
  if (ioctl(dev->fd, HDIO_GETGEO, &geo) == 0) {
    geom->start = (uint64_t)geo.start * 512;
    geom->spt   = geo.sectors;
    geom->hds   = geo.heads;
  }
  return 1;
}
