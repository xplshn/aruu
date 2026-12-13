/* see LICENSE file for copyright and license details */
#include "../../source.h"
#include "net_bsd.h"

#include <errno.h>

/* no bridge driver this file speaks */
int
net_bsd_bridge_set(const char *name, const char *master)
{
  (void)name;
  (void)master;
  errno = ENOTSUP;
  return -1;
}
