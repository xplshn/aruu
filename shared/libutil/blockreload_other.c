/* see LICENSE file for copyright and license details */
#include "../diskutil.h"

/* no reload is asked of this kernel: what a check writes goes through the cache
 * of the device that the mounted filesystem reads */
int
blockdev_reload(const struct FilesystemMount *mount)
{
  (void)mount;
  return 0;
}
