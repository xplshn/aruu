/* see LICENSE file for copyright and license details */
#include "../reboot.h"

#include <errno.h>

int
machine_reboot(int how)
{
  (void)how;
  errno = ENOTSUP;
  return -1;
}
