/* see LICENSE file for copyright and license details */
#include "../diskutil.h"

#include <errno.h>

/* a system with no way to eject a disk or cut its usb port: the poweroff is absent there */
int
blockdev_poweroff(const char *disk)
{
  (void)disk;
  errno = ENOTSUP;
  return -1;
}
