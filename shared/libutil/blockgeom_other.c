/* see LICENSE file for copyright and license details */
#include "../diskutil.h"

/* no device this system can size and place: the caller takes only files */
int
blockdev_geometry(
    const struct stat *st, const char *path, int dry, struct BlockDev *dev, struct BlockGeom *geom
)
{
  (void)st;
  (void)path;
  (void)dry;
  (void)dev;
  (void)geom;
  return 0;
}
