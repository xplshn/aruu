/* see LICENSE file for copyright and license details */
#include <sys/ioctl.h>

#include "../util.h"

/* the terminal of the session is taken by ioctl, and from another session when steal is 1 */
int
takectty(int fd, int steal)
{
  return ioctl(fd, TIOCSCTTY, (void *)(long)steal);
}
