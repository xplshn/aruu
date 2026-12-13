/* see LICENSE file for copyright and license details */
#include "../../source.h"
#include "net_bsd.h"

#include <errno.h>

/* one routing table: any but the main one is asked of a system that has no more */
int
net_bsd_fib_mib(int fib, int mib[7])
{
  (void)mib;
  if (fib != 0) {
    errno = ENOTSUP;
    return -1;
  }
  return 0;
}

int
net_bsd_fib_socket(int s, int fib)
{
  (void)s;
  if (fib != 0) {
    errno = ENOTSUP;
    return -1;
  }
  return 0;
}
