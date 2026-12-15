/* see LICENSE file for copyright and license details */
/* tcsetsid is not in the standard, the libc says it for the systems that have it */
#define _DEFAULT_SOURCE
#include <unistd.h>

#include "../util.h"

/* MICE has no ioctl: the terminal of the session is taken by the function of the libc, which does not take it
 * from another session, so steal is not asked */
int
takectty(int fd, int steal)
{
  (void)steal;
  return tcsetsid(fd, getsid(0));
}
