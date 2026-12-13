/* see LICENSE file for copyright and license details */
#include "../../source.h"
#include "net_bsd.h"

#include <errno.h>

/* no inet6 alias request this file knows */
int
net_bsd_addr6(enum NetChange op, const struct NetAddrEntry *e, const char *name)
{
  (void)op;
  (void)e;
  (void)name;
  errno = ENOTSUP;
  return -1;
}
