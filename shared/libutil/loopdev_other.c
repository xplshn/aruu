/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../loopdev.h"
#include "../util.h"

#include <errno.h>

/* a kernel with no file-backed devices of its own to ask for: the mount is told so, as a mount of a file is not
 * made by another means */
int
loopdev_attach(const char *file, const char *want, int *readonly, char *dev, size_t size)
{
  (void)want;
  (void)readonly;
  (void)dev;
  (void)size;
  errno = ENOTSUP;
  weprintf("%s: no loop devices on this kernel:", file);
  return -1;
}

int
loopdev_release(const char *dev)
{
  (void)dev;
  return 0;
}

int
loopdev_behind(const char *target, char *dev, size_t size)
{
  (void)target;
  (void)dev;
  (void)size;
  return 0;
}
