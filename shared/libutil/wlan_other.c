/* see LICENSE file for copyright and license details */
#include "../wlan.h"

#include <errno.h>

int
wlan_add(const char *name, const char *device)
{
  (void)name;
  (void)device;
  errno = ENOTSUP;
  return -1;
}
