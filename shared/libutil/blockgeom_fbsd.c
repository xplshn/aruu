/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../diskutil.h"

#include <sys/stat.h>

/* a character device, sized by its media: geom is left as it was, the disk has no geometry to say
 */
int
blockdev_geometry(
    const struct stat *st, const char *path, int dry, struct BlockDev *dev, struct BlockGeom *geom
)
{
  (void)path;
  (void)dry;
  (void)geom;
  if (!S_ISCHR(st->st_mode))
    return 0;
  blockdev_sys_size(dev);
  return 1;
}
