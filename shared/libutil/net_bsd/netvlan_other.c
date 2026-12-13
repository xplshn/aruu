/* see LICENSE file for copyright and license details */
#include "../../source.h"
#include "net_bsd.h"

#include <errno.h>

/* no vlan this file can read or set: the link is made and said not to be one */
unsigned
net_bsd_vlan_parent(const char *name)
{
  (void)name;
  return 0;
}

int
net_bsd_vlan_set(const char *made, unsigned under, int tag)
{
  (void)made;
  (void)under;
  (void)tag;
  errno = ENOTSUP;
  return -1;
}
